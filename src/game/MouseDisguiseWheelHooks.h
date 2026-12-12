#pragma once

#include <cstdint>

namespace lcu_config { struct Settings; }

namespace lcu_disguise_wheel
{
	void InstallHooks(std::uintptr_t base, const lcu_config::Settings& settings);
	void ReleaseHooks();
	bool IsInstalled();
	void SetFocused(bool focused);
	bool RouteMouseMove(int dx, int dy);
	void HandleMouseButtons(unsigned short flags);
	bool HandleEscape(bool down, bool firstPress);

	// The low bit indicates wheel ownership. Each handoff changes the value.
	std::uint64_t RoutingState();
}
