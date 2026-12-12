#include "../input/MouseDisguiseWheel.h"

#include <iostream>

using namespace lcu_disguise_wheel;

namespace
{
	int failures = 0;

	void Check(bool condition, const char* description)
	{
		if (!condition)
		{
			std::cerr << "FAIL: " << description << '\n';
			++failures;
		}
	}
}

int main()
{
	const struct { int x; int y; Category category; } centers[] = {
		{ 0, -100, Category::Police }, { 70, -70, Category::Criminal },
		{ 100, 0, Category::Miner }, { 70, 70, Category::Astronaut },
		{ 0, 100, Category::Farmer }, { -70, 70, Category::Firefighter },
		{ -100, 0, Category::Construction }, { -70, -70, Category::Civilian }
	};
	for (const auto& center : centers)
	{
		Gesture gesture;
		gesture.Move(center.x, center.y, 1.0f, 24.0f, 5.0f);
		Check(gesture.Selection() == center.category, "each icon direction maps to its native category");
	}

	Gesture gesture;
	gesture.Move(-90, 0, 1.0f, 24.0f, 5.0f);
	Check(gesture.Selection() == Category::Construction, "straight left highlights Construction on the live wheel");
	gesture.Move(0, 40, 1.0f, 24.0f, 5.0f);
	Check(gesture.Selection() == Category::Construction, "a slight downward wobble keeps the left sector selected");
	gesture.Reset();
	gesture.Move(0, -20, 1.0f, 24.0f, 5.0f);
	Check(!gesture.OwnsSelection(), "movement within the dead zone preserves native navigation");
	gesture.Move(0, -8, 1.0f, 24.0f, 5.0f);
	Check(gesture.OwnsSelection() && gesture.Selection() == Category::Police, "crossing the dead zone selects an icon");
	gesture.Move(0, 10, 1.0f, 24.0f, 5.0f);
	Check(gesture.OwnsSelection() && gesture.Selection() == Category::None, "return to center cancels the mouse highlight");
	gesture.Reset();
	Check(!gesture.OwnsSelection(), "native input or a new wheel clears the old gesture");
	gesture.Move(0, -15, 2.0f, 24.0f, 5.0f);
	Check(gesture.Selection() == Category::Police, "sensitivity scales the displacement");
	gesture.Freeze();
	gesture.Move(0, 30, 1.0f, 24.0f, 5.0f);
	Check(gesture.IsFrozen() && gesture.Selection() == Category::Police,
		"motion after physical release cannot change the release selection");

	gesture.Reset();
	Check(!gesture.IsFrozen(), "a new wheel can move after the previous physical release");
	gesture.Move(0, -80, 1.0f, 24.0f, 5.0f);
	gesture.Move(-36, 0, 1.0f, 24.0f, 5.0f);
	Check(gesture.Selection() == Category::Police, "hysteresis holds across the wraparound boundary");
	gesture.Move(-10, 0, 1.0f, 24.0f, 5.0f);
	Check(gesture.Selection() == Category::Civilian, "movement past hysteresis highlights the adjacent icon");
	gesture.Reset();
	gesture.Move(1000000, 0, 1.0f, 24.0f, 5.0f);
	gesture.Move(-90, 0, 1.0f, 24.0f, 5.0f);
	Check(gesture.Selection() == Category::None, "saturation lets a large gesture return to center");

	Check(CanConfirm(true, false, true, Category::Miner, Category::Miner, true), "release confirms the displayed unlocked mouse target");
	Check(!CanConfirm(true, false, true, Category::None, Category::Miner, true), "center cancels the previous displayed highlight");
	Check(!CanConfirm(true, false, true, Category::Miner, Category::Police, true), "a stale native highlight is not confirmed");
	Check(!CanConfirm(true, false, true, Category::Miner, Category::Miner, false), "locked mouse target is not confirmed");
	Check(!CanConfirm(false, false, true, Category::Miner, Category::Miner, true), "forced closure is not a release");
	Check(!CanConfirm(true, true, false, Category::None, Category::Police, true), "Escape and focus loss cancel native and mouse selection");
	Check(CanConfirm(true, false, false, Category::None, Category::Police, true), "native selection remains available without a mouse gesture");
	unsigned char bindings[32 * 4]{};
	bindings[0] = 7;
	bindings[2] = 2;
	Check(!HasNativeMouseBinding(bindings, 2), "a keyboard mapping with the same code is not a mouse conflict");
	bindings[31 * 4] = 4;
	bindings[31 * 4 + 2] = 2;
	Check(HasNativeMouseBinding(bindings, 2), "an existing middle mouse action prevents claiming the button");
	Check(!HasNativeMouseBinding(bindings, 3), "the conflict leaves side buttons available");
	return failures == 0 ? 0 : 1;
}
