#pragma once

#include <cstdint>

namespace lcu_minimap
{
	void InstallHooks(std::uintptr_t base, bool compass, bool northUp, bool allowOrientationToggle);
	bool HandleOrientationToggleKey(bool firstPress);
	void ReleaseHooks();
}
