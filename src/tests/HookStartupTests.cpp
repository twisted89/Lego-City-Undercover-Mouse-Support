// Exercise the production attach/cleanup control flow without patching game
// memory. Only the backend, diagnostics and MinHook boundary are substituted.
#include "../game/dllmain.cpp"

#include <iostream>
#include <stdexcept>

namespace
{
	std::string scenario;
	// Camera/window (2), modal scanner (2), and Free Run timer (7) hooks are one
	// atomic startup transaction. Red Brick hooks remain optional after layout checks.
	constexpr int CoreHookCount = 11;
	int createdHooks = 0;
	int enableCalls = 0;
	int activeHooks = 0;
	int cleanupCalls = 0;
	bool cleanupFails = false;
	LPVOID hookTargets[CoreHookCount] = {};
	LPVOID hookDetours[CoreHookCount] = {};

	void Check(bool condition, const char* message)
	{
		if (!condition)
		{
			throw std::runtime_error(message);
		}
	}

	void BackendExport() {}

	void __fastcall LeaveCameraPositionsUnchanged(__int64, float*, float*, float, int, int, char, char, __int64)
	{
	}

	void __fastcall ReenableMouseDuringCameraUpdate(__int64, float*, float*, float, int, int, char, char, __int64)
	{
		desiredState.ToggleEnabled();
		desiredState.ToggleEnabled();
		fpUpdateCam = LeaveCameraPositionsUnchanged;
	}

	void CheckMouseReenableAfterRide()
	{
		const HWND window = CreateWindowExW(0, L"STATIC", L"Camera test", 0,
			0, 0, 0, 0, HWND_MESSAGE, nullptr, GetModuleHandleW(nullptr), nullptr);
		Check(window != nullptr, "the mouse test needs a valid window");
		fpWndProc = DefWindowProcW;
		fpUpdateCam = LeaveCameraPositionsUnchanged;
		int gameFirstPerson = 0;
		isFirstPerson = &gameFirstPerson;
		initialised = true;
		float camPos[] = { -1.0f, 1.0f, -1.0f };
		float playerPos[] = { 0.0f, 0.0f, 0.0f };
		const auto updateCamera = [&]
		{
			// The ride and re-enable happen without a loading-sized update gap.
			lastCameraUpdateTick = GetTickCount64();
			UpdateCamDetour(0, camPos, playerPos, 0.0f, 0, 0, 0, 0, 0);
		};
		WndProc(window, WM_ACTIVATE, WA_ACTIVE, 0);
		updateCamera();
		Check(mouseInput.accepting, "ordinary third-person gameplay should accept the mouse");

		gameFirstPerson = 1;
		updateCamera();
		Check(!mouseInput.accepting, "a flagged camera should suspend the mouse");
		WndProc(window, WM_ACTIVATE, WA_INACTIVE, 0);
		WndProc(window, WM_ACTIVATE, WA_ACTIVE, 0);
		updateCamera();
		Check(!mouseInput.accepting, "a focus change without a gap should not bypass the camera check");

		WndProc(window, WM_KEYDOWN, configSettings.mouseToggleKey, 0);
		updateCamera();
		Check(!mouseInput.accepting, "toggling the mouse off should keep capture suspended");
		WndProc(window, WM_KEYDOWN, configSettings.mouseToggleKey, 0);
		updateCamera();
		Check(mouseInput.accepting, "explicit re-enable should recover the third-person orbit after a ride");
		Check(gameFirstPerson == 1, "mouse recovery must leave the game-owned flag intact");

		camPos[0] = playerPos[0];
		camPos[2] = playerPos[2];
		updateCamera();
		Check(!mouseInput.accepting, "a genuine first-person orbit should revoke recovery");
		WndProc(window, WM_KEYDOWN, configSettings.mouseToggleKey, 0);
		WndProc(window, WM_KEYDOWN, configSettings.mouseToggleKey, 0);
		updateCamera();
		Check(!mouseInput.accepting, "explicit re-enable should leave a genuine first-person orbit alone");
		camPos[0] = -1.0f;
		camPos[2] = -1.0f;
		updateCamera();
		Check(!mouseInput.accepting, "a failed re-enable should not arm a later recovery");

		gameFirstPerson = 0;
		updateCamera();
		Check(mouseInput.accepting, "returning to normal camera mode restores the mouse");
		gameFirstPerson = 1;
		fpUpdateCam = ReenableMouseDuringCameraUpdate;
		updateCamera();
		Check(!mouseInput.accepting, "an in-flight update cannot apply a newer re-enable");
		updateCamera();
		Check(mouseInput.accepting, "the next update applies the previously unhandled re-enable");
		DestroyWindow(window);
	}

	void CheckModalScannerLifecycle()
	{
		const HWND window = CreateWindowExW(0, L"STATIC", L"Scanner test", 0,
			0, 0, 0, 0, HWND_MESSAGE, nullptr, GetModuleHandleW(nullptr), nullptr);
		Check(window != nullptr, "the scanner test needs a valid window");
		fpWndProc = DefWindowProcW;
		fpUpdateCam = LeaveCameraPositionsUnchanged;
		int gameFirstPerson = 0;
		isFirstPerson = &gameFirstPerson;
		initialised = true;
		float camPos[] = { -1.0f, 1.0f, -1.0f };
		float playerPos[] = { 0.0f, 0.0f, 0.0f };
		const auto updateCamera = [&]
		{
			lastCameraUpdateTick = GetTickCount64();
			UpdateCamDetour(0, camPos, playerPos, 0.0f, 0, 0, 0, 0, 0);
		};

		// Core hook order is part of startup ownership: camera and window first,
		// followed by the common scanner activation and deactivation routines.
		using ScannerTransition = void(__fastcall*)(void*);
		const auto activateScanner = reinterpret_cast<ScannerTransition>(hookDetours[2]);
		const auto deactivateScanner = reinterpret_cast<ScannerTransition>(hookDetours[3]);
		Check(activateScanner != nullptr && deactivateScanner != nullptr,
			"scanner detours must be recorded after camera and window detours");

		// A native mode object begins with its vtable pointer. Using the supported
		// executable's PhysicalMode vtable reproduces criminal-scanner activation.
		std::uintptr_t physicalModeObject = reinterpret_cast<std::uintptr_t>(
			GetModuleHandleW(nullptr)) + 0xC8A0C8;
		WndProc(window, WM_ACTIVATE, WA_ACTIVE, 0);
		updateCamera();
		Check(mouseInput.accepting, "ordinary gameplay accepts mouse input before scanning");

		activateScanner(&physicalModeObject);
		Check(lcu_scanner::IsModalScanActive(),
			"physical scanner activation publishes modal scanning");
		updateCamera();
		Check(!mouseInput.accepting, "modal scanning suspends mouse-camera input");
		Check(desiredState.Get().enabled,
			"scanner suspension preserves the user's enabled preference");

		deactivateScanner(&physicalModeObject);
		Check(!lcu_scanner::IsModalScanActive(),
			"physical scanner teardown removes modal scanning");
		updateCamera();
		Check(mouseInput.accepting,
			"first post-scan update rebases and restores mouse-camera input");

		activateScanner(&physicalModeObject);
		updateCamera();
		WndProc(window, WM_KEYDOWN, configSettings.mouseToggleKey, 0);
		Check(!desiredState.Get().enabled, "F8 still changes the preference during scanning");
		deactivateScanner(&physicalModeObject);
		updateCamera();
		Check(!mouseInput.accepting,
			"scanner teardown does not override an F8 disable made during scanning");

		// Leave one object published so DLL teardown proves that ReleaseHooks()
		// clears stale scanner state after MinHook has removed every detour.
		activateScanner(&physicalModeObject);
		Check(lcu_scanner::IsModalScanActive(),
			"teardown test leaves a modal scanner published");
		DestroyWindow(window);
	}
}

namespace lcu_proxy
{
	const char* const ExportNames[ExportCount] = {};

	bool GetModuleDirectory(HMODULE, std::wstring& directory, Failure&)
	{
		directory = L".";
		return true;
	}

	bool LoadOriginal(const std::wstring&, bool, Module& result, Failure&)
	{
		// Use a real owned module reference so cleanup still calls FreeLibrary.
		result.handle = LoadLibraryW(L"kernel32.dll");
		result.functions.fill(reinterpret_cast<FARPROC>(&BackendExport));
		return result.handle != nullptr;
	}

	void ReportFailure(const std::wstring&, const Failure& failure, const wchar_t*)
	{
		if (scenario == "startup-log-failure" ||
			(scenario == "rollback-log-failure" && failure.path == L"MinHook rollback"))
		{
			throw std::bad_alloc();
		}
	}
}

extern "C" MH_STATUS WINAPI MH_Initialize()
{
	return scenario == "init-failure" ? MH_ERROR_MEMORY_ALLOC :
		scenario == "already-initialized" ? MH_ERROR_ALREADY_INITIALIZED : MH_OK;
}

extern "C" MH_STATUS WINAPI MH_CreateHook(LPVOID target, LPVOID detour, LPVOID* original)
{
	Check(createdHooks < CoreHookCount, "startup created an unexpected core hook");
	hookTargets[createdHooks] = target;
	hookDetours[createdHooks] = detour;
	++createdHooks;
	if ((scenario == "create-first-failure" && createdHooks == 1) ||
		(scenario == "create-second-failure" && createdHooks == 2) ||
		(scenario == "create-third-failure" && createdHooks == 3) ||
		(scenario == "create-fourth-failure" && createdHooks == 4) ||
		(scenario == "create-fifth-failure" && createdHooks == 5) ||
		(scenario == "create-eleventh-failure" && createdHooks == 11))
	{
		return MH_ERROR_UNSUPPORTED_FUNCTION;
	}
	*original = reinterpret_cast<LPVOID>(&BackendExport);
	return MH_OK;
}

extern "C" MH_STATUS WINAPI MH_EnableHook(LPVOID target)
{
	Check(createdHooks == CoreHookCount, "all core hooks must be created before enabling any");
	Check(enableCalls < CoreHookCount && target == hookTargets[enableCalls],
		"core hooks must be enabled in their creation order");
	++enableCalls;
	if ((scenario == "enable-first-failure" && enableCalls == 1) ||
		(enableCalls == 2 && (scenario == "enable-second-failure" ||
			scenario == "startup-log-failure" || scenario == "rollback-failure" ||
			scenario == "rollback-log-failure")) ||
		(scenario == "enable-third-failure" && enableCalls == 3) ||
		(scenario == "enable-fourth-failure" && enableCalls == 4) ||
		(scenario == "enable-fifth-failure" && enableCalls == 5) ||
		(scenario == "enable-eleventh-failure" && enableCalls == 11))
	{
		return MH_ERROR_MEMORY_PROTECT;
	}
	++activeHooks;
	return MH_OK;
}

extern "C" MH_STATUS WINAPI MH_Uninitialize()
{
	++cleanupCalls;
	if (cleanupFails)
	{
		Check(activeHooks > 0 && minHookInitialized && originalProxy.handle,
			"failed cleanup must retain ownership of live detours and backend");
		return MH_ERROR_MEMORY_PROTECT;
	}
	activeHooks = 0;
	return MH_OK;
}

extern "C" const char* WINAPI MH_StatusToString(MH_STATUS)
{
	return "injected MinHook failure";
}

int main(int argc, char** argv)
{
	if (argc != 2) { return 1; }
	scenario = argv[1];
	cleanupFails = scenario == "rollback-failure" || scenario == "rollback-log-failure";
	try
	{
		if (scenario == "reenable-mouse-after-ride")
		{
			CheckMouseReenableAfterRide();
			std::cout << "HookStartupTests: " << scenario << " passed\n";
			return 0;
		}
		Check(IsSupportedExecutable(), "test host must carry the supported-version fixture resource");
		const bool attach = DllMain(GetModuleHandleW(nullptr), DLL_PROCESS_ATTACH, nullptr) != FALSE;
		const bool successfulAttach = scenario == "success" || scenario == "detach-failure" ||
			scenario == "termination-detach" || scenario == "modal-scanner-lifecycle";
		Check(attach == successfulAttach, "attach result did not match injected startup outcome");
		if (successfulAttach)
		{
			Check(activeHooks == CoreHookCount && minHookInitialized && modInitialized,
				"successful attach must own every enabled core hook");
			mINI::INIFile generatedConfig("lcu.ini");
			mINI::INIStructure generatedIni;
			Check(generatedConfig.read(generatedIni) && generatedIni.has("freerun") &&
				generatedIni.get("freerun").get("FreeRunTimeMultiplier") == "1.0",
				"first launch must document the default Free Run multiplier in lcu.ini");
			if (scenario == "modal-scanner-lifecycle")
			{
				CheckModalScannerLifecycle();
			}
			cleanupFails = scenario == "detach-failure";
			DllMain(GetModuleHandleW(nullptr), DLL_PROCESS_DETACH,
				scenario == "termination-detach" ? reinterpret_cast<LPVOID>(1) : nullptr);
			if (scenario == "modal-scanner-lifecycle")
			{
				Check(!lcu_scanner::IsModalScanActive(),
					"successful hook teardown clears published scanner state");
			}
		}
		if (scenario == "termination-detach")
		{
			Check(cleanupCalls == 0, "process termination must not suspend terminating threads");
		}
		else
		{
			Check(!cleanupFails, "failed cleanup returned instead of terminating");
			Check(activeHooks == 0 && !minHookInitialized && !originalProxy.handle,
				"returning from rollback/detach must leave no enabled hooks or backend reference");
			for (auto function : proxyFunctions)
			{
				Check(function == nullptr, "cleanup must clear published backend pointers");
			}
			const int expectedCleanups = scenario == "init-failure" ||
				scenario == "already-initialized" ? 0 : 1;
			Check(cleanupCalls == expectedCleanups, "only owned MinHook state may be cleaned up");
			DllMain(GetModuleHandleW(nullptr), DLL_PROCESS_DETACH, nullptr);
			Check(cleanupCalls == expectedCleanups, "cleanup must be idempotent");
		}
		std::cout << "HookStartupTests: " << scenario << " passed\n";
		return 0;
	}
	catch (const std::exception& error)
	{
		std::cerr << "FAIL: " << scenario << ": " << error.what() << '\n';
		return 1;
	}
}
