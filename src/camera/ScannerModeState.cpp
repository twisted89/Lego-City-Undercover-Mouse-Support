#include "ScannerModeState.h"

namespace
{
	// These vtables were recovered from RTTI in executable 1.0.0.15609011. The
	// game's PhysicalMode implements the criminal scanner presented to players.
	constexpr std::uintptr_t CriminalScannerVtableRva = 0xC8A0C8;
	constexpr std::uintptr_t DataScannerVtableRva = 0xC8A548;
	constexpr std::uintptr_t AudioScannerVtableRva = 0xC8B118;

	// CameraMode has a nearby vtable at 0xC8AA18, but intentionally has no case:
	// it does not open one of the modal screens that should suspend mouse orbit.
}

scanner_mode::Mode scanner_mode::ClassifyModeVtable(std::uintptr_t moduleBase, std::uintptr_t vtable)
{
	// Comparing before subtraction rejects null/below-base pointers without an
	// unsigned wrap that could accidentally resemble a valid executable RVA.
	if (moduleBase == 0 || vtable < moduleBase)
	{
		return Mode::None;
	}

	switch (vtable - moduleBase)
	{
	case CriminalScannerVtableRva:
		return Mode::Criminal;
	case DataScannerVtableRva:
		return Mode::Data;
	case AudioScannerVtableRva:
		return Mode::Audio;
	default:
		return Mode::None;
	}
}

scanner_mode::ActiveModes::ActiveModes()
{
	Clear();
}

bool scanner_mode::ActiveModes::Activate(std::uintptr_t object, Mode mode)
{
	if (object == 0 || mode == Mode::None)
	{
		return false;
	}

	// Native activation can be reported more than once for one object. Suppress
	// it before consuming another slot so one matching teardown always suffices.
	for (const auto& activeObject : objects)
	{
		if (activeObject.load(std::memory_order_acquire) == object)
		{
			return false;
		}
	}

	for (auto& activeObject : objects)
	{
		std::uintptr_t empty = 0;
		if (activeObject.compare_exchange_strong(empty, object,
			std::memory_order_release, std::memory_order_relaxed))
		{
			return true;
		}

		// Activators compete for slots in the same order. Seeing our object as
		// the failed exchange value closes the small race after the first scan.
		if (empty == object)
		{
			return false;
		}
	}

	// Exhaustion fails closed: an already occupied registry remains active, so
	// mouse capture cannot resume merely because an unexpected fifth object arose.
	return false;
}

bool scanner_mode::ActiveModes::Deactivate(std::uintptr_t object)
{
	if (object == 0)
	{
		return false;
	}

	bool changed = false;
	for (auto& activeObject : objects)
	{
		std::uintptr_t expected = object;
		if (activeObject.compare_exchange_strong(expected, 0,
			std::memory_order_release, std::memory_order_relaxed))
		{
			// Clearing every match makes teardown self-healing even if a future
			// concurrency change accidentally publishes the same object twice.
			changed = true;
		}
	}

	return changed;
}

bool scanner_mode::ActiveModes::IsActive() const
{
	for (const auto& activeObject : objects)
	{
		// Acquire pairs with hook-side release publication so the camera worker
		// observes entry and exit in a defined order across native threads.
		if (activeObject.load(std::memory_order_acquire) != 0)
		{
			return true;
		}
	}

	return false;
}

void scanner_mode::ActiveModes::Clear()
{
	for (auto& activeObject : objects)
	{
		activeObject.store(0, std::memory_order_release);
	}
}
