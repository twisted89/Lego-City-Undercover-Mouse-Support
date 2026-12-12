#include "MouseDisguiseWheel.h"

#include <cmath>

namespace lcu_disguise_wheel
{
	void Gesture::Move(int dx, int dy, float sensitivity, float deadZone, float hysteresisDegrees)
	{
		if (frozen)
		{
			return;
		}
		x += static_cast<float>(dx) * sensitivity;
		y += static_cast<float>(dy) * sensitivity;
		const float radius = std::hypot(x, y);
		if (radius <= deadZone)
		{
			sector = -1;
			return;
		}

		const float maximumRadius = 4.0f * deadZone;
		if (radius > maximumRadius)
		{
			const float scale = maximumRadius / radius;
			x *= scale;
			y *= scale;
		}

		ownsSelection = true;
		constexpr float degreesPerRadian = 57.2957795f;
		constexpr float sectorWidth = 45.0f;
		const float angle = std::atan2(x, -y) * degreesPerRadian;
		if (sector >= 0 && std::fabs(std::remainder(angle - sector * sectorWidth, 360.0f)) <=
			sectorWidth / 2.0f + hysteresisDegrees)
		{
			return;
		}
		sector = static_cast<int>(std::floor((angle + sectorWidth / 2.0f) / sectorWidth) + 8) % 8;
	}

	void Gesture::Reset()
	{
		*this = {};
	}

	Category Gesture::Selection() const
	{
		// The live gameplay wheel follows the native category order clockwise from the top.
		return sector < 0 ? Category::None : static_cast<Category>(sector);
	}

	bool CanConfirm(bool released, bool canceled, bool mouseOwnsSelection,
		Category requested, Category highlighted, bool unlocked)
	{
		return released && !canceled && (!mouseOwnsSelection ||
			(requested != Category::None && requested == highlighted && unlocked));
	}

	bool HasNativeMouseBinding(const unsigned char* actionBindings, unsigned char button)
	{
		// Native PC configurations have 32 four-byte bindings. Type 4 uses a
		// zero-based mouse button number in the 16-bit field at +2.
		for (int offset = 0; offset < 32 * 4; offset += 4)
		{
			if (actionBindings[offset] == 4 && actionBindings[offset + 2] == button &&
				actionBindings[offset + 3] == 0)
			{
				return true;
			}
		}
		return false;
	}
}
