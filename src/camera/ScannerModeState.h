#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace scanner_mode
{
	// These names describe player-visible scan activities rather than the native
	// class names, so PhysicalMode is exposed as the criminal scanner below.
	enum class Mode
	{
		None,
		Criminal,
		Data,
		Audio
	};

	// Classifies a native scanner object without dereferencing game memory. Both
	// inputs are absolute addresses from the same executable image.
	Mode ClassifyModeVtable(std::uintptr_t moduleBase, std::uintptr_t vtable);

	class ActiveModes
	{
	public:
		ActiveModes();

		// Returns true only when the registry's membership changes. A repeated
		// native activation for the same object is deliberately idempotent.
		bool Activate(std::uintptr_t object, Mode mode);
		bool Deactivate(std::uintptr_t object);
		bool IsActive() const;
		void Clear();

	private:
		// The game supports two local player contexts. Four slots also cover a
		// retiring and replacement scanner overlapping during each transition,
		// without allocating or taking a lock from a native scanner detour.
		static constexpr std::size_t Capacity = 4;
		std::array<std::atomic<std::uintptr_t>, Capacity> objects;
	};
}
