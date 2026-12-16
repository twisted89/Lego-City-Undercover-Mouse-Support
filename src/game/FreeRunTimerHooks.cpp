#include "FreeRunTimerHooks.h"
#include "FreeRunTimerState.h"

#include <array>
#include <optional>

namespace lcu_free_run
{
	namespace
	{
		// All RVAs below were recovered from Steam executable 1.0.0.15609011.
		// docs/free-run-time-multiplier.md records the script and disassembly evidence.
		constexpr std::uintptr_t SetCurrentRva = 0xD0BA0;
		constexpr std::uintptr_t ExitCurrentRva = 0xCF590;
		constexpr std::uintptr_t CompleteCurrentRva = 0xCE900;
		constexpr std::uintptr_t SetHudTimerRva = 0x20E4E0;
		constexpr std::uintptr_t GetHudTimerTimeRva = 0x20C110;
		constexpr std::uintptr_t ShowHudTimerRva = 0x20E790;
		constexpr std::uintptr_t SetLoudTickRva = 0x27AA00;
		constexpr std::uintptr_t LoudTickEnabledRva = 0x1803BB8;

		// D0BA0 receives the selected per-player CitySideMissions object, an
		// internal mission name, and the script's already-completed flag.
		using SetCurrent = void(__fastcall*)(void*, const char*, bool);
		using ClearCurrent = void(__fastcall*)(void*);
		// SetHudTimer's second parameter is passed in XMM1 under the Win64 ABI;
		// declaring it as float is necessary to preserve that register assignment.
		using SetHudTimer = void(__fastcall*)(void*, float, int);
		using GetHudTimerTime = float(__fastcall*)(void*);
		using ShowHudTimer = void(__fastcall*)(void*, bool);
		using SetLoudTick = int(__fastcall*)(void*, void*);

		std::uintptr_t gameModuleBase = 0;
		SetCurrent originalSetCurrent = nullptr;
		ClearCurrent originalExitCurrent = nullptr;
		ClearCurrent originalCompleteCurrent = nullptr;
		SetHudTimer originalSetHudTimer = nullptr;
		GetHudTimerTime originalGetHudTimerTime = nullptr;
		ShowHudTimer originalShowHudTimer = nullptr;
		SetLoudTick originalSetLoudTick = nullptr;
		std::optional<free_run::TimerState> timerState;
		std::array<void*, 7> hookTargets{};

		void __fastcall SetCurrentDetour(void* sideMissions, const char* missionName,
			bool alreadyCompleted)
		{
			originalSetCurrent(sideMissions, missionName, alreadyCompleted);
			if (timerState)
			{
				// Publish only after the game accepts the mission. The script cannot start
				// its HUD timer until this action returns, so no timer call is missed.
				timerState->SetCurrent(reinterpret_cast<std::uintptr_t>(sideMissions), missionName);
			}
		}

		void __fastcall ExitCurrentDetour(void* sideMissions)
		{
			// Keep Free Run classification valid throughout native teardown; the script
			// hides and stops its timer before issuing SideMissions_ExitCurrent.
			originalExitCurrent(sideMissions);
			if (timerState)
			{
				timerState->ClearCurrent(reinterpret_cast<std::uintptr_t>(sideMissions));
			}
		}

		void __fastcall CompleteCurrentDetour(void* sideMissions)
		{
			// Completion is never synthesized by this mod. The original call performs
			// the game's objective, save, token, and Gold Brick reward processing.
			originalCompleteCurrent(sideMissions);
			if (timerState)
			{
				timerState->ClearCurrent(reinterpret_cast<std::uintptr_t>(sideMissions));
			}
		}

		void __fastcall SetHudTimerDetour(void* hud, float seconds, int mode)
		{
			// This routine backs the two-argument UI_SetHUDTimer overload used at both
			// Free Run start and every time icon. Other callers pass through unchanged.
			const float nativeSeconds = timerState ? timerState->ScaleDuration(seconds) : seconds;
			originalSetHudTimer(hud, nativeSeconds, mode);
		}

		float __fastcall GetHudTimerTimeDetour(void* hud)
		{
			const float nativeElapsed = originalGetHudTimerTime(hud);
			// Dividing here keeps the script's nTimeLimit and bonus arithmetic in their
			// original time domain while the HUD counts multiplied real seconds.
			return timerState ? timerState->ScaleElapsed(nativeElapsed) : nativeElapsed;
		}

		void __fastcall ShowHudTimerDetour(void* hud, bool visible)
		{
			// A hidden timer is the only native presentation that does not imply a
			// finite deadline; the shipped HUD has no infinity glyph or sentinel value.
			const bool nativeVisibility = timerState ? timerState->ShouldShowTimer(visible) : visible;
			originalShowHudTimer(hud, nativeVisibility);
		}

		int __fastcall SetLoudTickDetour(void* action, void* executionContext)
		{
			const int result = originalSetLoudTick(action, executionContext);
			if (timerState && !timerState->ShouldEnableLoudTick(true))
			{
				// The script enables ticking immediately after every timer reset. Clear the
				// native global after the action writes it so unlimited mode stays silent.
				*reinterpret_cast<bool*>(gameModuleBase + LoudTickEnabledRva) = false;
			}
			return result;
		}

		template<typename Function>
		MH_STATUS CreateHook(std::size_t index, std::uintptr_t rva, Function detour,
			Function& original)
		{
			hookTargets[index] = reinterpret_cast<void*>(gameModuleBase + rva);
			return MH_CreateHook(hookTargets[index], reinterpret_cast<void*>(detour),
				reinterpret_cast<void**>(&original));
		}
	}

	MH_STATUS PrepareHooks(std::uintptr_t moduleBase, float multiplier)
	{
		gameModuleBase = moduleBase;
		timerState.emplace(multiplier);

		// Creation order is also enable order, making rollback diagnostics and the
		// startup transaction deterministic if a particular native routine rejects
		// a trampoline on a future toolchain.
		MH_STATUS status = CreateHook(0, SetCurrentRva, &SetCurrentDetour, originalSetCurrent);
		if (status == MH_OK)
		{
			status = CreateHook(1, ExitCurrentRva, &ExitCurrentDetour, originalExitCurrent);
		}
		if (status == MH_OK)
		{
			status = CreateHook(2, CompleteCurrentRva, &CompleteCurrentDetour, originalCompleteCurrent);
		}
		if (status == MH_OK)
		{
			status = CreateHook(3, SetHudTimerRva, &SetHudTimerDetour, originalSetHudTimer);
		}
		if (status == MH_OK)
		{
			status = CreateHook(4, GetHudTimerTimeRva,
				&GetHudTimerTimeDetour, originalGetHudTimerTime);
		}
		if (status == MH_OK)
		{
			status = CreateHook(5, ShowHudTimerRva, &ShowHudTimerDetour, originalShowHudTimer);
		}
		if (status == MH_OK)
		{
			status = CreateHook(6, SetLoudTickRva, &SetLoudTickDetour, originalSetLoudTick);
		}
		return status;
	}

	MH_STATUS EnableHooks()
	{
		for (void* target : hookTargets)
		{
			const MH_STATUS status = MH_EnableHook(target);
			if (status != MH_OK)
			{
				return status;
			}
		}
		return MH_OK;
	}

	void ReleaseHooks() noexcept
	{
		if (timerState)
		{
			timerState->Clear();
		}
		timerState.reset();
		originalSetCurrent = nullptr;
		originalExitCurrent = nullptr;
		originalCompleteCurrent = nullptr;
		originalSetHudTimer = nullptr;
		originalGetHudTimerTime = nullptr;
		originalShowHudTimer = nullptr;
		originalSetLoudTick = nullptr;
		hookTargets.fill(nullptr);
		gameModuleBase = 0;
	}
}
