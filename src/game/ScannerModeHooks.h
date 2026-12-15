#pragma once

#include <cstdint>
#include <MinHook.h>

namespace lcu_scanner
{
	// Scanner hooks participate in the DLL's two-phase hook transaction: create
	// every core hook first, then enable them only after all creation succeeds.
	MH_STATUS PrepareHooks(std::uintptr_t moduleBase);
	MH_STATUS EnableHooks();

	// Called only after MinHook has removed the detours, so no callback can race
	// the reset of original function pointers and published scanner state.
	void ReleaseHooks() noexcept;
	bool IsModalScanActive();
}
