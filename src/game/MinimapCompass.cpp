#include "MinimapCompass.h"

#include <algorithm>
#include <cmath>

namespace lcu_minimap
{
	std::optional<std::array<Point, 4>> CompassLabels(Bounds bounds, float mapAngle)
	{
		const float halfWidth = (bounds.right - bounds.left) * 0.5f;
		const float halfHeight = (bounds.bottom - bounds.top) * 0.5f;
		if (!std::isfinite(mapAngle) || !std::isfinite(halfWidth) || !std::isfinite(halfHeight) ||
			halfWidth <= 0.0f || halfHeight <= 0.0f)
		{
			return std::nullopt;
		}

		const float centerX = bounds.left + halfWidth;
		const float centerY = bounds.top + halfHeight;
		const float sinAngle = std::sin(mapAngle);
		const float cosAngle = std::cos(mapAngle);
		const auto project = [&](float x, float y) -> Point
		{
			// The HUD has a flat-topped hexagon. Intersect the heading ray
			// with either a horizontal edge or one of the four sloped edges.
			const float horizontal = std::fabs(x) / halfWidth;
			const float vertical = std::fabs(y) / halfHeight;
			const float distance = 1.0f / (std::max)(vertical, horizontal + 0.5f * vertical);
			return { centerX + x * distance, centerY + y * distance };
		};
		return std::array<Point, 4>{ {
			project(-sinAngle, -cosAngle), project(cosAngle, -sinAngle),
			project(sinAngle, cosAngle), project(-cosAngle, sinAngle)
		} };
	}

	void OrientationMode::Enable(bool northUp)
	{
		mode.store(northUp ? Mode::NorthUp : Mode::Rotating, std::memory_order_relaxed);
	}

	void OrientationMode::Disable()
	{
		mode.store(Mode::Unavailable, std::memory_order_relaxed);
	}

	bool OrientationMode::HandleToggleKey(bool firstPress)
	{
		auto current = mode.load(std::memory_order_relaxed);
		while (current != Mode::Unavailable)
		{
			const auto next = current == Mode::Rotating ? Mode::NorthUp : Mode::Rotating;
			if (!firstPress || mode.compare_exchange_weak(current, next, std::memory_order_relaxed))
			{
				return true;
			}
		}
		return false;
	}

	float OrientationMode::CameraFollowTarget(float nativeAngle) const
	{
		return mode.load(std::memory_order_relaxed) == Mode::NorthUp ? 0.0f : nativeAngle;
	}
}
