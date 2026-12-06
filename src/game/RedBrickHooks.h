#pragma once

#include <cstdint>
#include <string>
#include <MinHook.h>

namespace lcu_red_bricks
{
	MH_STATUS PrepareHooks(uintptr_t moduleBase, const std::wstring& modDirectory);
	MH_STATUS EnableHooks();
	void ReleaseHooks() noexcept;
}
