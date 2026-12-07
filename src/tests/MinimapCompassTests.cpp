#include "../game/MinimapCompass.h"

#include <cmath>
#include <iostream>
#include <limits>

int main()
{
	using namespace lcu_minimap;
	int failures = 0;
	const auto check = [&](bool condition, const char* message)
	{
		if (!condition)
		{
			++failures;
			std::cerr << "FAIL: " << message << '\n';
		}
	};
	const auto near = [](Point p, float x, float y)
	{
		return std::fabs(p.x - x) < 0.01f && std::fabs(p.y - y) < 0.01f;
	};
	constexpr Bounds bounds{ 80, 200, 120, 240 };
	constexpr float quarter = 1.57079632679f;
	const auto northUp = CompassLabels(bounds, 0.0f);
	check(northUp && near((*northUp)[0], 100, 200) && near((*northUp)[1], 120, 220) &&
		near((*northUp)[2], 100, 240) && near((*northUp)[3], 80, 220), "zero follows PDA north and N/E/S/W order");
	const auto rotated = CompassLabels(bounds, quarter);
	check(rotated && near((*rotated)[0], 80, 220) && near((*rotated)[1], 100, 200),
		"a positive map angle rotates labels counterclockwise on screen");
	const auto inverse = CompassLabels(bounds, -quarter);
	check(inverse && near((*inverse)[0], 120, 220), "a negative angle rotates north clockwise");
	const auto wrapped = CompassLabels(bounds, 5 * quarter);
	check(wrapped && near((*wrapped)[0], 80, 220), "a full turn preserves positions");
	const auto diagonal = CompassLabels({ 60, 200, 140, 240 }, quarter / 2);
	check(diagonal && near((*diagonal)[0], 80, 200),
		"a diagonal ray preserves its screen bearing on a wider hexagon");
	check(!CompassLabels(bounds, std::numeric_limits<float>::quiet_NaN()), "invalid angles suppress labels");
	check(!CompassLabels({ 100, 200, 100, 240 }, 0.0f), "empty bounds suppress labels");

	OrientationMode mode;
	check(!mode.HandleToggleKey(true), "the shortcut passes through before the rotation hook is available");
	mode.Enable(false);
	check(mode.CameraFollowTarget(quarter) == quarter, "the regular mode forwards the native angle");
	check(mode.HandleToggleKey(true) && mode.CameraFollowTarget(quarter) == 0.0f,
		"pressing the shortcut switches the camera-follow target to north");
	check(mode.HandleToggleKey(false) && mode.CameraFollowTarget(quarter) == 0.0f,
		"repeat and release are consumed without switching back");
	check(mode.HandleToggleKey(true) && mode.CameraFollowTarget(quarter) == quarter,
		"a second press restores native rotation");
	mode.Disable();
	check(!mode.HandleToggleKey(true) && mode.CameraFollowTarget(quarter) == quarter,
		"shortcut and override are unavailable after hook cleanup");
	mode.Enable(true);
	check(mode.CameraFollowTarget(quarter) == 0.0f, "north-up startup setting applies without a key press");
	if (!failures)
	{
		std::cout << "MinimapCompassTests passed\n";
	}
	return failures ? 1 : 0;
}
