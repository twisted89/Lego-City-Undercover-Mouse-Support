#pragma once

#include <array>
#include <atomic>
#include <optional>

namespace lcu_minimap
{
	struct Point
	{
		float x;
		float y;
	};

	struct Bounds
	{
		float left;
		float top;
		float right;
		float bottom;
	};

	// In N/E/S/W order, using the PDA's angle convention in radians.
	std::optional<std::array<Point, 4>> CompassLabels(Bounds bounds, float mapAngle);

	class OrientationMode
	{
	public:
		void Enable(bool northUp);
		void Disable();
		// Reports whether the hook is available and the bound key should be consumed.
		bool HandleToggleKey(bool firstPress);
		float CameraFollowTarget(float nativeAngle) const;

	private:
		enum class Mode { Unavailable, Rotating, NorthUp };
		std::atomic<Mode> mode{ Mode::Unavailable };
	};
}
