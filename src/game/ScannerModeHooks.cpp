#include "ScannerModeHooks.h"
#include "../camera/ScannerModeState.h"

namespace
{
	// Both routines and all classified vtables were verified in executable
	// 1.0.0.15609011. They are deliberately unavailable to other game builds.
	constexpr std::uintptr_t ScannerActivateRva = 0x28D740;
	constexpr std::uintptr_t ScannerDeactivateRva = 0x28D790;

	// Win64 passes the native scanner object in RCX. The common routines return
	// no value, which makes this signature valid for all three modal subclasses.
	using ScannerTransition = void(__fastcall*)(void* modeObject);
	ScannerTransition originalActivate = nullptr;
	ScannerTransition originalDeactivate = nullptr;
	void* activateTarget = nullptr;
	void* deactivateTarget = nullptr;
	std::uintptr_t gameModuleBase = 0;
	scanner_mode::ActiveModes activeModes;

	void __fastcall ActivateDetour(void* modeObject)
	{
		if (modeObject != nullptr)
		{
			// RTTI analysis shows the vtable is the object's first pointer. Publish
			// before native setup so camera work concurrent with setup is suspended.
			const auto vtable = *reinterpret_cast<const std::uintptr_t*>(modeObject);
			activeModes.Activate(reinterpret_cast<std::uintptr_t>(modeObject),
				scanner_mode::ClassifyModeVtable(gameModuleBase, vtable));
		}
		originalActivate(modeObject);
	}

	void __fastcall DeactivateDetour(void* modeObject)
	{
		// Keep capture suspended through all native teardown. Removing by object
		// identity after the call also avoids dereferencing an object being retired.
		originalDeactivate(modeObject);
		activeModes.Deactivate(reinterpret_cast<std::uintptr_t>(modeObject));
	}
}

MH_STATUS lcu_scanner::PrepareHooks(std::uintptr_t moduleBase)
{
	activeModes.Clear();
	gameModuleBase = moduleBase;
	activateTarget = reinterpret_cast<void*>(moduleBase + ScannerActivateRva);
	deactivateTarget = reinterpret_cast<void*>(moduleBase + ScannerDeactivateRva);

	auto status = MH_CreateHook(activateTarget, &ActivateDetour,
		reinterpret_cast<void**>(&originalActivate));
	if (status != MH_OK)
	{
		return status;
	}

	return MH_CreateHook(deactivateTarget, &DeactivateDetour,
		reinterpret_cast<void**>(&originalDeactivate));
}

MH_STATUS lcu_scanner::EnableHooks()
{
	auto status = MH_EnableHook(activateTarget);
	if (status == MH_OK)
	{
		status = MH_EnableHook(deactivateTarget);
	}
	return status;
}

void lcu_scanner::ReleaseHooks() noexcept
{
	activeModes.Clear();
	originalActivate = nullptr;
	originalDeactivate = nullptr;
	activateTarget = nullptr;
	deactivateTarget = nullptr;
	gameModuleBase = 0;
}

bool lcu_scanner::IsModalScanActive()
{
	return activeModes.IsActive();
}
