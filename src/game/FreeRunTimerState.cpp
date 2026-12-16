#include "FreeRunTimerState.h"

#include <cstring>

namespace
{
	constexpr char FreeRunMissionSuffix[] = "_Parkour";
}

bool free_run::IsFreeRunMissionName(const char* missionName)
{
	if (missionName == nullptr)
	{
		return false;
	}

	const std::size_t nameLength = std::strlen(missionName);
	constexpr std::size_t suffixLength = sizeof(FreeRunMissionSuffix) - 1;
	return nameLength >= suffixLength &&
		std::memcmp(missionName + nameLength - suffixLength,
			FreeRunMissionSuffix, suffixLength) == 0;
}

free_run::TimerState::TimerState(float configuredMultiplier) :
	multiplier(configuredMultiplier)
{
	Clear();
}

bool free_run::TimerState::SetCurrent(std::uintptr_t controller, const char* missionName)
{
	if (controller == 0)
	{
		return false;
	}

	if (!IsFreeRunMissionName(missionName))
	{
		// The game reuses a CitySideMissions instance for later side missions. Clear
		// its old Parkour entry before the next challenge can touch the shared HUD.
		ClearCurrent(controller);
		return false;
	}

	for (const auto& activeController : controllers)
	{
		if (activeController.load(std::memory_order_acquire) == controller)
		{
			return true;
		}
	}

	for (auto& activeController : controllers)
	{
		std::uintptr_t empty = 0;
		if (activeController.compare_exchange_strong(empty, controller,
			std::memory_order_release, std::memory_order_relaxed))
		{
			return true;
		}
		if (empty == controller)
		{
			return true;
		}
	}

	// Failing open is safest if an unsupported build ever exceeds capacity:
	// leave the unknown timer native instead of scaling an unrelated challenge.
	return false;
}

bool free_run::TimerState::ClearCurrent(std::uintptr_t controller)
{
	if (controller == 0)
	{
		return false;
	}

	bool changed = false;
	for (auto& activeController : controllers)
	{
		std::uintptr_t expected = controller;
		if (activeController.compare_exchange_strong(expected, 0,
			std::memory_order_release, std::memory_order_relaxed))
		{
			// Clear every match so teardown self-heals if a future race ever publishes
			// the same per-player controller into more than one transition slot.
			changed = true;
		}
	}
	return changed;
}

bool free_run::TimerState::IsActive() const
{
	for (const auto& activeController : controllers)
	{
		if (activeController.load(std::memory_order_acquire) != 0)
		{
			return true;
		}
	}
	return false;
}

bool free_run::TimerState::IsUnlimited() const
{
	return multiplier == 0.0f && IsActive();
}

float free_run::TimerState::ScaleDuration(float seconds) const
{
	// Unlimited mode deliberately retains a positive internal countdown. Its
	// elapsed value is masked and its UI hidden, avoiding the native zero-duration
	// edge case while preserving the script's collection and completion flow.
	if (!IsActive() || multiplier == 0.0f || multiplier == 1.0f)
	{
		return seconds;
	}
	return seconds * multiplier;
}

float free_run::TimerState::ScaleElapsed(float seconds) const
{
	if (!IsActive() || multiplier == 1.0f)
	{
		return seconds;
	}
	if (multiplier == 0.0f)
	{
		// The Free Run script owns failure and checks elapsed >= logical limit.
		// Returning zero suppresses only that branch; it does not complete the course.
		return 0.0f;
	}
	return seconds / multiplier;
}

bool free_run::TimerState::ShouldShowTimer(bool requestedVisibility) const
{
	return requestedVisibility && !IsUnlimited();
}

bool free_run::TimerState::ShouldEnableLoudTick(bool requestedEnabled) const
{
	return requestedEnabled && !IsUnlimited();
}

void free_run::TimerState::Clear()
{
	for (auto& activeController : controllers)
	{
		activeController.store(0, std::memory_order_release);
	}
}
