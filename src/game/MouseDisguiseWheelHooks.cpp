#include <windows.h>
#include <intrin.h>
#include <MinHook.h>

#include "MouseDisguiseWheelHooks.h"
#include "MouseDisguiseWheel.h"
#include "Settings.h"

#include <atomic>
#include <cstring>
#include <mutex>

namespace lcu_disguise_wheel
{
	namespace
	{
		using HudUpdate = bool (*)(void*, void*, float);
		using HeldAction = bool (*)(void*, void*);
		using AnalogSelect = int (*)(void*, void*, int);
		using Confirm = void (*)(void*);
		using NativePredicate = bool (*)(void*);

		constexpr std::uintptr_t hudRva = 0x20EDA0;
		constexpr std::uintptr_t heldRva = 0x20B3B0;
		constexpr std::uintptr_t analogRva = 0xA17960;
		constexpr std::uintptr_t confirmRva = 0x218AF0;
		constexpr std::uintptr_t canPauseRva = 0x8EB460;
		constexpr std::uintptr_t heldCaller = 0x20EE5D;
		constexpr std::uintptr_t analogCaller = 0x20769E;
		constexpr std::uintptr_t confirmCaller = 0x20EEFF;
		constexpr std::uintptr_t pauseCaller = 0x79264;
		constexpr std::uintptr_t playerSlots = 0x1C74920;
		constexpr std::uintptr_t playerManager = 0x1C7D410;
		constexpr std::uintptr_t wheelRva = 0x183D680;
		constexpr std::uintptr_t hudVtable = 0xC74238;
		constexpr std::uintptr_t wheelVtable = 0xC76468;
		constexpr std::uintptr_t nativeMagnitude = 0x1C9D158;
		constexpr float nativeDeadZone = 0.25f;
		constexpr ULONGLONG maxHudGap = 125;

		enum class Trigger { None, Native, Mouse };

		struct Frame
		{
			void* hud;
			void* player;
			bool eligible;
			bool heldSampled = false;
			bool released = false;
			Trigger opening = Trigger::None;
		};

		std::uintptr_t gameBase = 0;
		HudUpdate originalHud = nullptr;
		HeldAction originalHeld = nullptr;
		AnalogSelect originalAnalog = nullptr;
		Confirm originalConfirm = nullptr;
		NativePredicate originalCanPause = nullptr;
		thread_local Frame* currentFrame = nullptr;
		std::atomic<bool> installed{ false };
		std::atomic<std::uint64_t> routingState{ 0 };
		lcu_config::Settings settings;
		unsigned short buttonDownFlag = 0;
		unsigned short buttonUpFlag = 0;
		unsigned char nativeButtonCode = 0;
		std::mutex inputMutex;
		Gesture gesture;
		Trigger trigger = Trigger::None;
		bool focused = false;
		bool mouseHeld = false;
		std::atomic<bool> mouseArmed{ false };
		bool canceled = false;
		bool waitForRelease = false;
		bool escapeConsumed = false;
		bool buttonAvailable = false;
		bool reportedButtonConflict = false;
		ULONGLONG blockPauseUntil = 0;
		ULONGLONG lastEligibleHud = 0;

		template<class T>
		T Read(const void* object, std::size_t offset = 0)
		{
			T value;
			std::memcpy(&value, static_cast<const unsigned char*>(object) + offset, sizeof(value));
			return value;
		}

		void* Address(std::uintptr_t rva)
		{
			return reinterpret_cast<void*>(gameBase + rva);
		}

		template<class Function>
		Function Native(std::uintptr_t rva)
		{
			return reinterpret_cast<Function>(Address(rva));
		}

		bool Active()
		{
			return (routingState.load(std::memory_order_acquire) & 1) != 0;
		}

		// Called with inputMutex held so the camera cannot see the old gesture after a handoff.
		void PublishActive(bool active)
		{
			if (active != Active())
			{
				routingState.fetch_add(1, std::memory_order_release);
			}
		}

		bool IsSolo(void* player)
		{
			return player && Read<unsigned char>(player, 0x3E1) &&
				Native<int (*)(void*)>(0x7E4320)(Address(playerManager)) == 1;
		}

		bool WheelOpen()
		{
			const auto* wheel = Address(wheelRva);
			return Read<std::uintptr_t>(wheel) == gameBase + wheelVtable &&
				Read<int>(wheel, 0x24) == 0 && Read<unsigned char>(wheel, 0x18) &&
				!Read<unsigned char>(wheel, 0x28) && Read<void*>(wheel, 0x40);
		}

		bool WorldAcceptsInput(void* player)
		{
			const auto* game = Read<void*>(Address(0x1C69EB8));
			if (!game || Read<int>(game, 0x2424) != 0 || !Read<void*>(player, 0x890))
			{
				return false;
			}
			const auto* ui = Native<void* (*)(void*)>(0x252D20)(player);
			return ui && !Read<unsigned char>(ui, 0x16C8) && !Read<unsigned char>(ui, 0x16C9);
		}

		bool ButtonAvailable()
		{
			const auto* manager = Read<const unsigned char*>(Address(0x1C2D438));
			if (!manager || buttonDownFlag == 0)
			{
				return false;
			}
			// Ports 10 and 11 are player one's KeyboardMouse1 and Keyboard1 profiles.
			// Read only active mappings so an unused scheme cannot reserve the button.
			for (const int port : { 10, 11 })
			{
				const auto* profile = manager + 0x188 * port;
				if (profile[0x4E70] && HasNativeMouseBinding(profile + 0x4EB8, nativeButtonCode))
				{
					return false;
				}
			}
			return true;
		}

		Category GetCategory(const void* wheelEntry)
		{
			const auto category = wheelEntry ? Read<unsigned int>(wheelEntry, 8) : 8;
			return category < 8 ? static_cast<Category>(category) : Category::None;
		}

		bool IsUnlocked(Category category)
		{
			const int slot = static_cast<int>(category);
			return slot >= 0 && Native<bool (*)(const int*)>(0x25400)(&slot);
		}

		bool HudDetour(void* hud, void* event, float elapsed)
		{
			if (!IsInstalled() || Read<std::uintptr_t>(hud) != gameBase + hudVtable || Read<int>(hud, 0x20) != 0)
			{
				return originalHud(hud, event, elapsed);
			}
			void* player = Read<void*>(Address(playerSlots));
			Frame frame{ hud, player, event && Read<unsigned char>(hud, 0x18) && IsSolo(player) && WorldAcceptsInput(player) };
			{
				std::lock_guard<std::mutex> lock(inputMutex);
				if (!frame.eligible || !focused)
				{
					mouseArmed = false;
					canceled = canceled || trigger != Trigger::None;
					waitForRelease = waitForRelease || canceled;
				}
			}

			Frame* previousFrame = currentFrame;
			currentFrame = &frame;
			const bool result = originalHud(hud, event, elapsed);
			currentFrame = previousFrame;

			const bool open = WheelOpen();
			std::lock_guard<std::mutex> lock(inputMutex);
			if (frame.eligible && result && focused)
			{
				lastEligibleHud = GetTickCount64();
				buttonAvailable = ButtonAvailable();
			}
			else
			{
				lastEligibleHud = 0;
			}
			if (open && trigger == Trigger::None && !canceled && focused && frame.eligible)
			{
				trigger = frame.opening;
				if (trigger != Trigger::Mouse)
				{
					gesture.Reset();
				}
				else if (!mouseHeld)
				{
					gesture.Freeze();
				}
			}
			if (!open)
			{
				if (frame.opening == Trigger::Mouse || trigger != Trigger::None)
				{
					mouseArmed = false;
				}
				trigger = Trigger::None;
				canceled = false;
				if (!mouseArmed)
				{
					gesture.Reset();
				}
			}
			PublishActive(open && frame.eligible && focused && trigger != Trigger::None);
			return result;
		}

		bool HeldDetour(void* action, void* player)
		{
			const bool nativeHeld = originalHeld(action, player);
			Frame* frame = currentFrame;
			if (!frame || player != frame->player ||
				reinterpret_cast<std::uintptr_t>(_ReturnAddress()) != gameBase + heldCaller)
			{
				return nativeHeld;
			}
			std::lock_guard<std::mutex> lock(inputMutex);
			frame->heldSampled = true;
			if (waitForRelease)
			{
				if (frame->eligible && focused)
				{
					waitForRelease = nativeHeld || mouseHeld;
				}
				return false;
			}
			if (trigger == Trigger::None)
			{
				if (frame->eligible && focused && !canceled)
				{
					if (nativeHeld)
					{
						frame->opening = Trigger::Native;
					}
					else if (mouseArmed && mouseHeld && ButtonAvailable())
					{
						frame->opening = Trigger::Mouse;
					}
				}
				return nativeHeld || frame->opening == Trigger::Mouse;
			}
			const bool held = trigger == Trigger::Mouse ? mouseHeld && !gesture.IsFrozen() : nativeHeld;
			frame->released = !held && !canceled && frame->eligible && focused;
			return held && !canceled && frame->eligible && focused;
		}

		int AnalogDetour(void* selector, void* input, int player)
		{
			if (!IsInstalled() || player != 0 || !Active() || !WheelOpen() ||
				reinterpret_cast<std::uintptr_t>(_ReturnAddress()) != gameBase + analogCaller)
			{
				return originalAnalog(selector, input, player);
			}
			auto* wheel = Address(wheelRva);
			auto* controller = Read<void*>(wheel, 0x40);
			void* playerObject = Read<void*>(Address(playerSlots));
			if (Read<void*>(controller, 8) != selector || !IsSolo(playerObject))
			{
				return originalAnalog(selector, input, player);
			}
			const float magnitude = Read<float>(Address(nativeMagnitude));
			Category requested = Category::None;
			bool mouseOwnsSelection = false;
			{
				std::lock_guard<std::mutex> lock(inputMutex);
				if (magnitude > nativeDeadZone && !gesture.IsFrozen())
				{
					gesture.Reset();
				}
				mouseOwnsSelection = !canceled && gesture.OwnsSelection();
				requested = gesture.Selection();
			}
			if (!mouseOwnsSelection)
			{
				return originalAnalog(selector, input, player);
			}
			// The stick resolver can step through an intermediate category and delay
			// while the stick remains held. A mouse gesture already resolves a category.
			// Use the game's highlight setter and let its caller run the native preview.
			const bool unlocked = IsUnlocked(requested);
			const Category highlight = unlocked ? requested : GetCategory(Read<void*>(wheel, 0x48));
			if (highlight == Category::None)
			{
				return originalAnalog(selector, input, player);
			}
			const auto index = static_cast<unsigned int>(highlight);
			if (index >= Read<unsigned int>(controller, 0x10) ||
				GetCategory(Read<void*>(controller, 0x18 + index * sizeof(void*))) != highlight)
			{
				return originalAnalog(selector, input, player);
			}
			const auto* previousEntry = Read<void*>(controller, 0x618);
			Native<void (*)(void*, unsigned int)>(0x207420)(controller, index);
			if (unlocked && Read<void*>(controller, 0x618) != previousEntry)
			{
				// The stick resolver plays this sound separately from the highlight setter.
				const auto* sound = reinterpret_cast<const short*>(static_cast<const unsigned char*>(selector) + 0x2E2);
				if (*sound < 0)
				{
					sound = static_cast<const short*>(Address(0x11963CC));
				}
				using PlayHoverSound = void (*)(void*, const short*, const void*, void*, float, float, bool, int);
				Native<PlayHoverSound>(0x66C300)(playerObject, sound, nullptr, nullptr, 1.0f, 1.0f, false, 0);
			}
			// The caller uses the selector's highlighted entry after this call.
			return 0;
		}

		void ConfirmDetour(void* wheel)
		{
			Frame* frame = currentFrame;
			if (frame && wheel == Address(wheelRva) &&
				reinterpret_cast<std::uintptr_t>(_ReturnAddress()) == gameBase + confirmCaller)
			{
				const auto highlighted = GetCategory(Read<void*>(wheel, 0x50));
				const bool unlocked = IsUnlocked(highlighted);
				bool tracked = false;
				{
					std::lock_guard<std::mutex> lock(inputMutex);
					tracked = trigger != Trigger::None;
					if (tracked && !CanConfirm(frame->heldSampled && frame->released,
						canceled || !focused, gesture.OwnsSelection(), gesture.Selection(), highlighted, unlocked))
					{
						return;
					}
				}
				if (tracked && !Native<void* (*)(void*)>(0x7EEFE0)(frame->player))
				{
					return;
				}
			}
			originalConfirm(wheel);
		}

		bool CanPauseDetour(void* state)
		{
			if (IsInstalled() && reinterpret_cast<std::uintptr_t>(_ReturnAddress()) == gameBase + pauseCaller)
			{
				std::lock_guard<std::mutex> lock(inputMutex);
				if (escapeConsumed || (blockPauseUntil != 0 && GetTickCount64() <= blockPauseUntil))
				{
					return false;
				}
			}
			return originalCanPause(state);
		}

		template<std::size_t N>
		bool Matches(std::uintptr_t rva, const unsigned char (&code)[N])
		{
			return std::memcmp(Address(rva), code, N) == 0;
		}

		bool VerifiedLayout()
		{
			const auto dos = Read<IMAGE_DOS_HEADER>(Address(0));
			if (dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew <= 0)
			{
				return false;
			}
			const auto nt = Read<IMAGE_NT_HEADERS64>(Address(dos.e_lfanew));
			return nt.Signature == IMAGE_NT_SIGNATURE && nt.FileHeader.Machine == IMAGE_FILE_MACHINE_AMD64 &&
				nt.OptionalHeader.SizeOfImage >= nativeMagnitude + sizeof(float) &&
				Read<std::uintptr_t>(Address(hudVtable), 0x20) == gameBase + hudRva &&
				Matches(hudRva, { 0x48, 0x8B, 0xC4, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55 }) &&
				Matches(heldRva, { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20 }) &&
				Matches(analogRva, { 0x40, 0x53, 0x55, 0x41, 0x54, 0x41, 0x56, 0x41, 0x57 }) &&
				Matches(confirmRva, { 0x48, 0x8B, 0x41, 0x50, 0x48, 0x85, 0xC0, 0x74, 0x08 }) &&
				Matches(canPauseRva, { 0x48, 0x83, 0xEC, 0x28, 0x48, 0x83, 0xB9, 0xD8, 0x00 }) &&
				Matches(heldCaller - 5, { 0xE8, 0x53, 0xC5, 0xFF, 0xFF }) &&
				Matches(analogCaller - 5, { 0xE8, 0xC2, 0x02, 0x81, 0x00 }) &&
				Matches(confirmCaller - 5, { 0xE8, 0xF1, 0x9B, 0x00, 0x00 }) &&
				Matches(pauseCaller - 5, { 0xE8, 0xFC, 0x21, 0x87, 0x00 }) &&
				Matches(0x7E4320, { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57 }) &&
				Matches(0x252D20, { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9 }) &&
				Matches(0x7EEFE0, { 0x48, 0x83, 0xEC, 0x28, 0x48, 0x83, 0xC1, 0x10 }) &&
				Matches(0x4419BF, { 0x46, 0x88, 0x8C, 0x18, 0x70, 0x4E, 0x00, 0x00 }) &&
				Matches(0x43DAA5, { 0x0F, 0xB6, 0x84, 0x8D, 0xB8, 0x4E, 0x00, 0x00, 0x0F, 0xBF, 0xBC, 0x8D, 0xBA, 0x4E, 0x00, 0x00 }) &&
				Matches(0x444C01, { 0x4C, 0x8B, 0x44, 0x24, 0x30, 0x42, 0x0F, 0xB6, 0x74, 0x02, 0x38 }) &&
				Matches(0x25400, { 0x83, 0x39, 0x07, 0x7D, 0x07, 0x33, 0xD2 }) &&
				Matches(0x66C300, { 0x0F, 0xB6, 0x44, 0x24, 0x38, 0x48, 0x8D, 0x0D, 0xF0, 0xB7, 0x60, 0x01 }) &&
				Matches(0x207420, { 0x48, 0x89, 0x5C, 0x24, 0x10, 0x56, 0x48, 0x83, 0xEC, 0x20 });
		}

		template<class Function>
		bool Create(std::uintptr_t rva, Function detour, Function& original)
		{
			return MH_CreateHook(Address(rva), reinterpret_cast<void*>(detour), reinterpret_cast<void**>(&original)) == MH_OK;
		}
	}

	void InstallHooks(std::uintptr_t base, const lcu_config::Settings& config)
	{
		if (!config.mouseDisguiseWheelEnabled)
		{
			return;
		}
		gameBase = base;
		if (!VerifiedLayout() || !Create(hudRva, &HudDetour, originalHud) ||
			!Create(heldRva, &HeldDetour, originalHeld) || !Create(analogRva, &AnalogDetour, originalAnalog) ||
			!Create(confirmRva, &ConfirmDetour, originalConfirm) || !Create(canPauseRva, &CanPauseDetour, originalCanPause))
		{
			OutputDebugStringW(L"LCUP: Mouse disguise wheel hooks unavailable.\n");
			return;
		}
		settings = config;
		switch (config.mouseDisguiseWheelButton)
		{
		case lcu_config::DisguiseWheelButton::Middle:
			nativeButtonCode = 2;
			buttonDownFlag = RI_MOUSE_MIDDLE_BUTTON_DOWN;
			buttonUpFlag = RI_MOUSE_MIDDLE_BUTTON_UP;
			break;
		case lcu_config::DisguiseWheelButton::X1:
			nativeButtonCode = 3;
			buttonDownFlag = RI_MOUSE_BUTTON_4_DOWN;
			buttonUpFlag = RI_MOUSE_BUTTON_4_UP;
			break;
		case lcu_config::DisguiseWheelButton::X2:
			nativeButtonCode = 4;
			buttonDownFlag = RI_MOUSE_BUTTON_5_DOWN;
			buttonUpFlag = RI_MOUSE_BUTTON_5_UP;
			break;
		default:
			break;
		}
		for (auto rva : { hudRva, heldRva, analogRva, confirmRva, canPauseRva })
		{
			if (MH_EnableHook(Address(rva)) != MH_OK)
			{
				// Any enabled detours forward to their originals until the entire set is ready.
				OutputDebugStringW(L"LCUP: Mouse disguise wheel disabled after hook initialization failed.\n");
				return;
			}
		}
		installed.store(true, std::memory_order_release);
	}

	void ReleaseHooks()
	{
		installed.store(false, std::memory_order_release);
		routingState.store(0, std::memory_order_release);
		mouseArmed.store(false, std::memory_order_release);
	}

	bool IsInstalled()
	{
		return installed.load(std::memory_order_acquire);
	}

	void SetFocused(bool isFocused)
	{
		std::lock_guard<std::mutex> lock(inputMutex);
		focused = isFocused;
		if (!focused)
		{
			lastEligibleHud = 0;
			mouseHeld = false;
			mouseArmed = false;
			escapeConsumed = false;
			blockPauseUntil = 0;
			canceled = canceled || trigger != Trigger::None;
			waitForRelease = waitForRelease || canceled;
			gesture.Reset();
			PublishActive(false);
		}
	}

	bool RouteMouseMove(int dx, int dy)
	{
		if (!Active() && !mouseArmed.load(std::memory_order_acquire))
		{
			return false;
		}
		std::lock_guard<std::mutex> lock(inputMutex);
		if ((Active() || mouseArmed) && !canceled)
		{
			gesture.Move(dx, dy, settings.mouseDisguiseWheelSensitivity,
				settings.mouseDisguiseWheelDeadZone, settings.mouseDisguiseWheelHysteresisDegrees);
		}
		return true;
	}

	void HandleMouseButtons(unsigned short flags)
	{
		if (!IsInstalled() || !(flags & (buttonDownFlag | buttonUpFlag)))
		{
			return;
		}
		std::lock_guard<std::mutex> lock(inputMutex);
		if ((flags & buttonDownFlag) && !mouseHeld)
		{
			mouseHeld = true;
			const bool canStart = focused && !waitForRelease && lastEligibleHud != 0 &&
				GetTickCount64() - lastEligibleHud <= maxHudGap && trigger == Trigger::None;
			mouseArmed = canStart && buttonAvailable;
			if (canStart && !buttonAvailable && !reportedButtonConflict)
			{
				reportedButtonConflict = true;
				OutputDebugStringW(L"LCUP: Disguise wheel opening button unavailable in the active game controls.\n");
			}
			if (mouseArmed)
			{
				gesture.Reset();
			}
		}
		if (flags & buttonUpFlag)
		{
			if (trigger == Trigger::Mouse && mouseHeld)
			{
				gesture.Freeze();
			}
			mouseHeld = false;
			mouseArmed = false;
		}
	}

	bool HandleEscape(bool down, bool firstPress)
	{
		if (!IsInstalled())
		{
			return false;
		}
		std::lock_guard<std::mutex> lock(inputMutex);
		if (!down && escapeConsumed)
		{
			escapeConsumed = false;
			blockPauseUntil = GetTickCount64() + maxHudGap;
			return true;
		}
		if (down && firstPress)
		{
			blockPauseUntil = 0;
			if (Active())
			{
				escapeConsumed = true;
				canceled = true;
				waitForRelease = true;
				mouseArmed = false;
			}
		}
		return escapeConsumed;
	}

	std::uint64_t RoutingState()
	{
		return routingState.load(std::memory_order_acquire);
	}
}
