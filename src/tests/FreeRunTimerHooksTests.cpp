// Compile the production detours into this test translation unit so native game
// calls can be replaced at the ABI boundary without exposing test-only methods.
#include "../game/FreeRunTimerHooks.cpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>

namespace
{
	int failures = 0;
	std::array<void*, 7> createdTargets{};
	std::array<void*, 7> enabledTargets{};
	int createdCount = 0;
	int enabledCount = 0;
	int setCurrentCalls = 0;
	int clearCurrentCalls = 0;
	float nativeDuration = -1.0f;
	int nativeTimerMode = -1;
	float nativeElapsed = 0.0f;
	bool nativeVisibility = false;
	bool nativeLoudTick = false;

	void Check(bool condition, const char* message)
	{
		if (!condition)
		{
			std::cerr << "FAIL: " << message << '\n';
			++failures;
		}
	}

	void CheckNear(float actual, float expected, const char* message)
	{
		Check(std::fabs(actual - expected) < 0.0001f, message);
	}

	void __fastcall RecordSetCurrent(void*, const char*, bool)
	{
		++setCurrentCalls;
	}

	void __fastcall RecordClearCurrent(void*)
	{
		++clearCurrentCalls;
	}

	void __fastcall RecordDuration(void*, float seconds, int mode)
	{
		nativeDuration = seconds;
		nativeTimerMode = mode;
	}

	float __fastcall ReturnElapsed(void*)
	{
		return nativeElapsed;
	}

	void __fastcall RecordVisibility(void*, bool visible)
	{
		nativeVisibility = visible;
	}

	int __fastcall EnableNativeLoudTick(void*, void*)
	{
		nativeLoudTick = true;
		return 7;
	}
}

extern "C" MH_STATUS WINAPI MH_CreateHook(LPVOID target, LPVOID, LPVOID* original)
{
	createdTargets[createdCount++] = target;
	if (original != nullptr)
	{
		*original = reinterpret_cast<LPVOID>(&RecordClearCurrent);
	}
	return MH_OK;
}

extern "C" MH_STATUS WINAPI MH_EnableHook(LPVOID target)
{
	enabledTargets[enabledCount++] = target;
	return MH_OK;
}

int main()
{
	using namespace lcu_free_run;
	constexpr std::uintptr_t ModuleBase = 0x140000000;
	Check(PrepareHooks(ModuleBase, 2.0f) == MH_OK,
		"Free Run hooks prepare as one startup transaction");
	Check(createdCount == 7, "Free Run preparation creates all seven native hooks");
	constexpr std::uintptr_t ExpectedRvas[] =
	{
		0xD0BA0, 0xCF590, 0xCE900, 0x20E4E0, 0x20C110, 0x20E790, 0x27AA00
	};
	for (int index = 0; index < createdCount; ++index)
	{
		Check(reinterpret_cast<std::uintptr_t>(createdTargets[index]) ==
			ModuleBase + ExpectedRvas[index],
			"each hook targets its verified executable RVA in documented order");
	}
	Check(EnableHooks() == MH_OK, "prepared Free Run hooks enable successfully");
	Check(enabledCount == createdCount,
		"Free Run enabling covers every hook created during preparation");
	for (int index = 0; index < enabledCount; ++index)
	{
		Check(enabledTargets[index] == createdTargets[index],
			"Free Run hooks enable in their creation order");
	}

	// Replace the external native boundary after exercising hook registration.
	// The detours and TimerState remain the production implementations under test.
	originalSetCurrent = &RecordSetCurrent;
	originalExitCurrent = &RecordClearCurrent;
	originalCompleteCurrent = &RecordClearCurrent;
	originalSetHudTimer = &RecordDuration;
	originalGetHudTimerTime = &ReturnElapsed;
	originalShowHudTimer = &RecordVisibility;
	originalSetLoudTick = &EnableNativeLoudTick;
	constexpr std::uintptr_t FirstPlayerMissions = 0x1000;
	auto* controller = reinterpret_cast<void*>(FirstPlayerMissions);

	SetCurrentDetour(controller, "NY_DT_1924_Parkour", false);
	Check(setCurrentCalls == 1, "SetCurrent detour preserves the native side effect");
	SetHudTimerDetour(nullptr, 30.0f, 1);
	CheckNear(nativeDuration, 60.0f,
		"SetHudTimer detour doubles the Free Run initial duration");
	Check(nativeTimerMode == 1, "SetHudTimer detour preserves the native timer mode");
	nativeElapsed = 18.0f;
	CheckNear(GetHudTimerTimeDetour(nullptr), 9.0f,
		"GetHudTimerTime detour returns logical elapsed time to the script");
	ShowHudTimerDetour(nullptr, true);
	Check(nativeVisibility, "a finite multiplier preserves countdown visibility");
	CompleteCurrentDetour(controller);
	Check(clearCurrentCalls == 1, "completion detour preserves native completion");
	nativeDuration = -1.0f;
	SetHudTimerDetour(nullptr, 30.0f, 1);
	CheckNear(nativeDuration, 30.0f,
		"completion removes Free Run scaling before another timer starts");

	ReleaseHooks();
	createdCount = 0;
	enabledCount = 0;
	Check(PrepareHooks(ModuleBase, 0.0f) == MH_OK,
		"unlimited Free Run hooks prepare successfully");
	originalSetCurrent = &RecordSetCurrent;
	originalExitCurrent = &RecordClearCurrent;
	originalCompleteCurrent = &RecordClearCurrent;
	originalSetHudTimer = &RecordDuration;
	originalGetHudTimerTime = &ReturnElapsed;
	originalShowHudTimer = &RecordVisibility;
	originalSetLoudTick = &EnableNativeLoudTick;
	SetCurrentDetour(controller, "WI_FO_0602_Parkour", false);
	nativeDuration = -1.0f;
	SetHudTimerDetour(nullptr, 30.0f, 1);
	CheckNear(nativeDuration, 30.0f,
		"unlimited detour keeps a valid native countdown internally");
	nativeElapsed = 29.9f;
	CheckNear(GetHudTimerTimeDetour(nullptr), 0.0f,
		"unlimited detour prevents the script from reaching its time limit");
	nativeVisibility = true;
	ShowHudTimerDetour(nullptr, true);
	Check(!nativeVisibility, "unlimited detour hides the countdown");

	// Point the verified global RVA at test storage. The action detour must allow
	// native execution first, then turn off the warning selected by that action.
	gameModuleBase = reinterpret_cast<std::uintptr_t>(&nativeLoudTick) - LoudTickEnabledRva;
	nativeLoudTick = false;
	Check(SetLoudTickDetour(nullptr, nullptr) == 7,
		"loud-tick detour preserves the native action result");
	Check(!nativeLoudTick, "unlimited detour suppresses native low-time ticking");
	ExitCurrentDetour(controller);
	Check(clearCurrentCalls == 2, "exit detour preserves native mission teardown");

	ReleaseHooks();
	if (failures != 0)
	{
		std::cerr << failures << " test(s) failed\n";
		return 1;
	}
	std::cout << "FreeRunTimerHooksTests passed\n";
	return 0;
}
