#include "../game/FreeRunTimerState.h"

#include <cmath>
#include <cstdint>
#include <iostream>

namespace
{
	int failures = 0;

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
}

int main()
{
	using namespace free_run;

	Check(IsFreeRunMissionName("SF_RD_0922_Parkour"),
		"an internal Parkour side-mission name identifies Free Run");
	Check(IsFreeRunMissionName("NY_DT_1924_Parkour"),
		"Free Run classification is independent of the course district");
	Check(!IsFreeRunMissionName("ParkourChallenge"),
		"ordinary parkour gameplay does not identify a Free Run challenge");
	Check(!IsFreeRunMissionName("SF_RD_0922_ParkourExtra"),
		"the Parkour marker must be the complete mission-name suffix");
	Check(!IsFreeRunMissionName(nullptr),
		"a missing native mission name cannot activate timer scaling");

	constexpr std::uintptr_t FirstPlayerMissions = 0x1000;
	constexpr std::uintptr_t SecondPlayerMissions = 0x2000;
	TimerState doubled(2.0f);
	Check(!doubled.IsActive(), "timer scaling starts outside Free Run");
	CheckNear(doubled.ScaleDuration(30.0f), 30.0f,
		"other challenges retain their initial timer duration");
	CheckNear(doubled.ScaleElapsed(12.0f), 12.0f,
		"other challenges retain native elapsed time");
	Check(doubled.ShouldShowTimer(true),
		"other challenges retain their requested timer visibility");
	Check(doubled.ShouldEnableLoudTick(true),
		"other challenges retain their requested low-time warning");

	Check(doubled.SetCurrent(FirstPlayerMissions, "SF_RD_0922_Parkour"),
		"selecting a Free Run records its player-side mission controller");
	Check(doubled.IsActive(), "a selected Free Run activates timer scaling");
	CheckNear(doubled.ScaleDuration(30.0f), 60.0f,
		"the initial Free Run duration is multiplied");
	CheckNear(doubled.ScaleDuration(20.0f), 40.0f,
		"a time-icon duration reset is multiplied");
	CheckNear(doubled.ScaleElapsed(18.0f), 9.0f,
		"scaled elapsed time is converted back to script time");
	Check(doubled.ShouldShowTimer(true),
		"finite multipliers retain the visible Free Run countdown");
	Check(doubled.ShouldEnableLoudTick(true),
		"finite multipliers retain the native low-time warning");

	Check(doubled.SetCurrent(SecondPlayerMissions, "NY_CT_1717_Parkour"),
		"a second player context can select a Free Run independently");
	Check(doubled.ClearCurrent(FirstPlayerMissions),
		"exiting one player context removes that Free Run");
	Check(doubled.IsActive(),
		"the second player context keeps Free Run timing active");
	Check(doubled.SetCurrent(SecondPlayerMissions, "NY_CT_1717_TimeTrial") == false,
		"selecting a non-Parkour mission does not report Free Run activation");
	Check(!doubled.IsActive(),
		"reusing a controller for another mission clears Free Run timing");
	Check(!doubled.ClearCurrent(FirstPlayerMissions),
		"clearing an inactive controller reports no state change");

	TimerState nativeTiming(1.0f);
	nativeTiming.SetCurrent(FirstPlayerMissions, "IS_SC_3422_Parkour");
	CheckNear(nativeTiming.ScaleDuration(30.0f), 30.0f,
		"multiplier one preserves the native duration exactly");
	CheckNear(nativeTiming.ScaleElapsed(7.25f), 7.25f,
		"multiplier one preserves native elapsed time exactly");

	TimerState unlimited(0.0f);
	CheckNear(unlimited.ScaleElapsed(9.0f), 9.0f,
		"unlimited behavior remains scoped outside Free Run");
	unlimited.SetCurrent(FirstPlayerMissions, "WI_FO_0602_Parkour");
	Check(unlimited.IsUnlimited(),
		"zero multiplier selects unlimited time during Free Run");
	CheckNear(unlimited.ScaleDuration(30.0f), 30.0f,
		"unlimited mode keeps a valid positive native timer internally");
	CheckNear(unlimited.ScaleElapsed(29.9f), 0.0f,
		"unlimited mode prevents the script timeout comparison");
	Check(!unlimited.ShouldShowTimer(true),
		"unlimited mode hides the misleading countdown");
	Check(!unlimited.ShouldEnableLoudTick(true),
		"unlimited mode suppresses the misleading low-time warning");
	Check(!unlimited.ShouldShowTimer(false),
		"unlimited mode preserves native requests to hide the timer");
	unlimited.Clear();
	Check(!unlimited.IsActive(), "teardown clears every tracked Free Run");
	Check(!unlimited.IsUnlimited(),
		"zero multiplier is not treated as active outside Free Run");

	if (failures != 0)
	{
		std::cerr << failures << " test(s) failed\n";
		return 1;
	}

	std::cout << "FreeRunTimerStateTests passed\n";
	return 0;
}
