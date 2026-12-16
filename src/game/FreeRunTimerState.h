#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace free_run
{
	// Free Runs are stored as Parkour side missions internally. Matching the full
	// suffix avoids treating ordinary parkour moves or training areas as courses.
	bool IsFreeRunMissionName(const char* missionName);

	class TimerState
	{
	public:
		explicit TimerState(float multiplier);

		// Controllers identify the per-player CitySideMissions instances passed by
		// native SetCurrent/ExitCurrent/CompleteCurrent calls. SetCurrent returns
		// whether the supplied mission is a Free Run, not merely whether state changed.
		bool SetCurrent(std::uintptr_t controller, const char* missionName);
		bool ClearCurrent(std::uintptr_t controller);
		bool IsActive() const;
		bool IsUnlimited() const;

		// The native HUD counts real elapsed seconds. Durations are multiplied on
		// entry, then elapsed values are divided on exit so the script continues to
		// compare values in its original, unscaled time domain.
		float ScaleDuration(float seconds) const;
		float ScaleElapsed(float seconds) const;
		bool ShouldShowTimer(bool requestedVisibility) const;
		bool ShouldEnableLoudTick(bool requestedEnabled) const;

		// Hook teardown clears published game pointers only after MinHook has removed
		// every detour, preventing stale mission state from surviving DLL cleanup.
		void Clear();

	private:
		// Two slots cover both local players; two transition slots tolerate an old
		// controller overlapping its replacement without allocating in a detour.
		static constexpr std::size_t Capacity = 4;
		const float multiplier;
		std::array<std::atomic<std::uintptr_t>, Capacity> controllers;
	};
}
