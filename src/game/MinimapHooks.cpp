#include <windows.h>
#include <d3d11_1.h>
#include <intrin.h>
#include <wrl/client.h>

#include <MinHook.h>

#include "MinimapCompass.h"
#include "MinimapHooks.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <iterator>
#include <limits>

namespace lcu_minimap
{
	namespace
	{
		using Microsoft::WRL::ComPtr;
		using MapSubmit = void (*)(void*);
		using RotationTarget = void (*)(void*, float, float, float);
		using FrameEnd = HRESULT (*)(const void*);
		using Present = HRESULT (STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);

		// Steam DX11 1.0.0.15609011. See docs/minimap-compass.md.
		constexpr uintptr_t mapSubmitRva = 0x23D280;
		constexpr uintptr_t mapSubmitReturnRva = 0x254B85;
		constexpr uintptr_t mapVtableRva = 0xC800A8;
		constexpr uintptr_t rotationTargetRva = 0x2384B0;
		constexpr uintptr_t cameraFollowReturnRva = 0x23E1C5;
		constexpr uintptr_t cameraResetReturnRva = 0x23E05D;
		constexpr uintptr_t frameEndRva = 0x442610;
		constexpr uintptr_t presentReturnRva = 0x442B53;
		constexpr uintptr_t primarySwapChainRva = 0x1C2DED8;
		constexpr size_t mapModelOffset = 0x100;
		constexpr size_t mapAngleOffset = 0x16C;
		constexpr size_t mapSurfaceOffset = 0x68;
		constexpr size_t mapActiveOffset = 0xE30;
		constexpr size_t mapPlayerOffset = 0xE34;
		// The render caller owns UIPlayerMap at +0xB0 and the PDA overlay at +0xEF0.
		constexpr size_t pdaOpenFromPlayerMap = 0xEF0 - 0xB0 + 0x7C;
		constexpr float noAngle = std::numeric_limits<float>::quiet_NaN();

		uintptr_t gameBase = 0;
		MapSubmit originalMapSubmit = nullptr;
		RotationTarget originalRotationTarget = nullptr;
		FrameEnd originalFrameEnd = nullptr;
		Present originalPresent = nullptr;
		std::atomic_flag presentAttempted = ATOMIC_FLAG_INIT;
		std::atomic<float> pendingAngle{ noAngle };
		OrientationMode orientationMode;

		template<class T>
		T Read(const void* object, size_t offset)
		{
			T value;
			std::memcpy(&value, static_cast<const unsigned char*>(object) + offset, sizeof(value));
			return value;
		}

		template<size_t N>
		bool Matches(uintptr_t base, uintptr_t rva, const unsigned char (&code)[N])
		{
			return std::memcmp(reinterpret_cast<const void*>(base + rva), code, N) == 0;
		}

		template<class Function>
		bool Enable(uintptr_t address, Function detour, Function& original)
		{
			auto target = reinterpret_cast<void*>(address);
			return MH_CreateHook(target, reinterpret_cast<void*>(detour), reinterpret_cast<void**>(&original)) == MH_OK &&
				MH_EnableHook(target) == MH_OK;
		}

		// Small upright glyphs drawn with the game's immediate context. Two
		// ClearView calls draw the outline and foreground without changing pipeline state.
		constexpr char glyphs[4][8][6] = {
			{ "#...#", "##..#", "##..#", "#.#.#", "#.#.#", "#..##", "#..##", "#...#" },
			{ "#####", "#....", "#....", "####.", "#....", "#....", "#....", "#####" },
			{ ".####", "#....", "#....", ".###.", "....#", "....#", "....#", "####." },
			{ "#...#", "#...#", "#...#", "#...#", "#.#.#", "#.#.#", "#.#.#", ".#.#." }
		};

		void DrawLabels(IDXGISwapChain* chain, float angle)
		{
			ComPtr<ID3D11Texture2D> backBuffer;
			if (FAILED(chain->GetBuffer(0, IID_PPV_ARGS(&backBuffer))))
			{
				return;
			}
			D3D11_TEXTURE2D_DESC desc{};
			backBuffer->GetDesc(&desc);
			if (desc.Width < 320 || desc.Height < 240)
			{
				return;
			}

			// The shipped PC HUD anchors the hexagon to the lower left. Values
			// here are in 1280x720 HUD units, inset to keep waypoints legible at the edge.
			const float scale = (std::min)(desc.Width / 1280.0f, desc.Height / 720.0f);
			const float bottom = static_cast<float>(desc.Height);
			const auto labels = CompassLabels({ 76.0f * scale, bottom - 215.0f * scale,
				250.0f * scale, bottom - 67.0f * scale }, angle);
			if (!labels)
			{
				return;
			}

			ComPtr<ID3D11Device> device;
			backBuffer->GetDevice(&device);
			D3D11_FEATURE_DATA_D3D11_OPTIONS options{};
			if (FAILED(device->CheckFeatureSupport(D3D11_FEATURE_D3D11_OPTIONS, &options, sizeof(options))) || !options.ClearView)
			{
				return;
			}
			ComPtr<ID3D11DeviceContext> immediate;
			device->GetImmediateContext(&immediate);
			ComPtr<ID3D11DeviceContext1> context;
			ComPtr<ID3D11RenderTargetView> target;
			if (FAILED(immediate.As(&context)) || FAILED(device->CreateRenderTargetView(backBuffer.Get(), nullptr, &target)))
			{
				return;
			}

			D3D11_RECT foreground[4 * 8 * 5];
			D3D11_RECT outline[std::size(foreground)];
			const float step = (std::max)(1.0f, 1.55f * scale);
			const LONG stroke = (std::max)(1L, std::lround(scale));
			UINT count = 0;
			for (size_t i = 0; i < labels->size(); ++i)
			{
				const auto& label = (*labels)[i];
				for (size_t y = 0; y < 8; ++y)
				{
					for (size_t x = 0; x < 5; ++x)
					{
						if (glyphs[i][y][x] == '#')
						{
							const float left = label.x + (static_cast<float>(x) - 2.5f) * step;
							const float top = label.y + (static_cast<float>(y) - 4.0f) * step;
							const D3D11_RECT rect{ std::lround(left), std::lround(top),
								std::lround(left + step), std::lround(top + step) };
							foreground[count] = rect;
							outline[count++] = { rect.left - stroke, rect.top - stroke,
								rect.right + stroke, rect.bottom + stroke };
						}
					}
				}
			}
			constexpr float dark[] = { 0.03f, 0.07f, 0.12f, 1.0f };
			constexpr float light[] = { 1.0f, 1.0f, 1.0f, 1.0f };
			context->ClearView(target.Get(), dark, outline, count);
			context->ClearView(target.Get(), light, foreground, count);
		}

		HRESULT STDMETHODCALLTYPE PresentDetour(IDXGISwapChain* chain, UINT interval, UINT flags)
		{
			if (!(flags & DXGI_PRESENT_TEST) && reinterpret_cast<uintptr_t>(_ReturnAddress()) == gameBase + presentReturnRva)
			{
				const float angle = pendingAngle.exchange(noAngle, std::memory_order_relaxed);
				if (std::isfinite(angle))
				{
					DrawLabels(chain, angle);
				}
			}
			return originalPresent(chain, interval, flags);
		}

		HRESULT FrameEndDetour(const void* renderer)
		{
			// The game resolves DXGI dynamically. The frame-end routine supplies
			// the actual swap chain without creating a dummy device or window.
			if (!presentAttempted.test_and_set(std::memory_order_relaxed))
			{
				const auto chain = Read<unsigned char>(renderer, 0x19)
					? Read<IDXGISwapChain*>(reinterpret_cast<const void*>(gameBase), primarySwapChainRva)
					: Read<IDXGISwapChain*>(renderer, 0x68);
				if (chain)
				{
					const auto vtable = Read<const uintptr_t*>(chain, 0);
					if (!Enable(vtable[8], &PresentDetour, originalPresent))
					{
						OutputDebugStringW(L"LCUP: DXGI Present hook unavailable.\n");
					}
				}
				else
				{
					presentAttempted.clear(std::memory_order_relaxed);
				}
			}
			return originalFrameEnd(renderer);
		}

		void MapSubmitDetour(void* playerMap)
		{
			const auto caller = reinterpret_cast<uintptr_t>(_ReturnAddress());
			originalMapSubmit(playerMap);
			if (caller != gameBase + mapSubmitReturnRva ||
				Read<uintptr_t>(playerMap, 0) != gameBase + mapVtableRva ||
				Read<int>(playerMap, mapPlayerOffset) != 0)
			{
				return;
			}
			const bool mapVisible = Read<unsigned char>(playerMap, mapActiveOffset) != 0 &&
				Read<unsigned char>(playerMap, pdaOpenFromPlayerMap) == 0 &&
				Read<uintptr_t>(playerMap, mapModelOffset + mapSurfaceOffset) != 0;
			const float angle = mapVisible ? Read<float>(playerMap, mapModelOffset + mapAngleOffset) : noAngle;
			pendingAngle.store(angle, std::memory_order_relaxed);
		}

		void RotationTargetDetour(void* manipulator, float angle, float speed, float other)
		{
			const auto caller = reinterpret_cast<uintptr_t>(_ReturnAddress()) - gameBase;
			if (caller == cameraFollowReturnRva || caller == cameraResetReturnRva)
			{
				angle = orientationMode.CameraFollowTarget(angle);
			}
			originalRotationTarget(manipulator, angle, speed, other);
		}
	}

	void InstallHooks(uintptr_t base, bool compass, bool northUp, bool allowOrientationToggle)
	{
		const bool needsOrientationHook = northUp || allowOrientationToggle;
		if (!compass && !needsOrientationHook)
		{
			return;
		}
		const auto* exe = reinterpret_cast<const void*>(base);
		const auto dos = Read<IMAGE_DOS_HEADER>(exe, 0);
		if (dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew <= 0)
		{
			return;
		}
		const auto nt = Read<IMAGE_NT_HEADERS64>(exe, static_cast<size_t>(dos.e_lfanew));
		if (nt.Signature != IMAGE_NT_SIGNATURE || nt.FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
			nt.OptionalHeader.SizeOfImage < primarySwapChainRva + sizeof(uintptr_t))
		{
			return;
		}

		gameBase = base;
		const bool compassLayout = compass &&
			Matches(base, mapSubmitRva, { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x80, 0xB9, 0x30, 0x0E, 0x00, 0x00, 0x00 }) &&
			Matches(base, mapSubmitReturnRva - 5, { 0xE8, 0xFB, 0x86, 0xFE, 0xFF }) &&
			Matches(base, frameEndRva, { 0x48, 0x8B, 0xC4, 0x55, 0x57, 0x41, 0x56, 0x48, 0x8D, 0x68, 0xA1 }) &&
			Matches(base, 0x442B26, { 0x80, 0x7F, 0x19, 0x00, 0x74, 0x15, 0x48, 0x8B, 0x0D, 0xA5, 0xB3, 0x7E, 0x01 }) &&
			Matches(base, presentReturnRva - 9, { 0x48, 0x8B, 0x01, 0x45, 0x33, 0xC0, 0xFF, 0x50, 0x40 });
		if (compass && (!compassLayout ||
			!Enable(base + mapSubmitRva, &MapSubmitDetour, originalMapSubmit) ||
			!Enable(base + frameEndRva, &FrameEndDetour, originalFrameEnd)))
		{
			OutputDebugStringW(L"LCUP: Could not initialize the minimap compass.\n");
		}
		const bool northUpLayout = needsOrientationHook &&
			Matches(base, rotationTargetRva, { 0x80, 0xB9, 0x38, 0x04, 0x00, 0x00, 0x00, 0x0F, 0x28, 0xE1 }) &&
			Matches(base, cameraFollowReturnRva - 5, { 0xE8, 0xEB, 0xA2, 0xFF, 0xFF }) &&
			Matches(base, cameraResetReturnRva - 5, { 0xE8, 0x53, 0xA4, 0xFF, 0xFF });
		if (northUpLayout && Enable(base + rotationTargetRva, &RotationTargetDetour, originalRotationTarget))
		{
			orientationMode.Enable(northUp);
		}
		else if (needsOrientationHook)
		{
			OutputDebugStringW(L"LCUP: Could not initialize the north-up minimap.\n");
		}
	}

	bool HandleOrientationToggleKey(bool firstPress)
	{
		return orientationMode.HandleToggleKey(firstPress);
	}

	void ReleaseHooks()
	{
		orientationMode.Disable();
		presentAttempted.clear(std::memory_order_relaxed);
		pendingAngle.store(noAngle, std::memory_order_relaxed);
	}
}
