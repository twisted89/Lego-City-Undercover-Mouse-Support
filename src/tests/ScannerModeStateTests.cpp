#include "../camera/ScannerModeState.h"

#include <cstdint>
#include <iostream>

namespace
{
	int failures = 0;

	void Check(bool condition, const char* message)
	{
		if (!condition)
		{
			std::cerr << "FAIL: " << message << '\n';
			++failures;
		}
	}
}

int main()
{
	using namespace scanner_mode;

	constexpr std::uintptr_t ModuleBase = 0x140000000;
	Check(ClassifyModeVtable(ModuleBase, ModuleBase + 0xC8A0C8) == Mode::Criminal,
		"physical scanner vtable identifies criminal scanning");
	Check(ClassifyModeVtable(ModuleBase, ModuleBase + 0xC8A548) == Mode::Data,
		"data scanner vtable identifies data scanning");
	Check(ClassifyModeVtable(ModuleBase, ModuleBase + 0xC8B118) == Mode::Audio,
		"audio scanner vtable identifies audio scanning");

	// Camera mode is another native scanner subclass, but it is not one of the three
	// modal scanner screens whose controls conflict with the mouse-camera detour.
	Check(ClassifyModeVtable(ModuleBase, ModuleBase + 0xC8AA18) == Mode::None,
		"camera scanner vtable remains outside modal scanning");
	Check(ClassifyModeVtable(ModuleBase, 0) == Mode::None,
		"null vtable does not activate scanning");
	Check(ClassifyModeVtable(ModuleBase, ModuleBase - sizeof(std::uintptr_t)) == Mode::None,
		"vtable below the module base is rejected without unsigned wraparound");
	Check(ClassifyModeVtable(ModuleBase, ModuleBase + 0x123456) == Mode::None,
		"unknown vtable does not activate scanning");

	// Synthetic addresses keep the registry test independent of Win32 and make
	// object identity—the value the hooks actually publish—explicit.
	constexpr std::uintptr_t FirstObject = 0x1000;
	constexpr std::uintptr_t SecondObject = 0x2000;
	ActiveModes activeModes;
	Check(!activeModes.IsActive(), "scanner registry starts inactive");

	Check(activeModes.Activate(FirstObject, Mode::Criminal),
		"criminal scanner adds its native object");
	Check(activeModes.IsActive(), "criminal scanner makes registry active");
	Check(activeModes.Deactivate(FirstObject), "criminal scanner removes its native object");
	Check(!activeModes.IsActive(), "criminal scanner teardown clears registry");

	Check(activeModes.Activate(FirstObject, Mode::Data),
		"data scanner adds its native object");
	Check(activeModes.IsActive(), "data scanner makes registry active");
	Check(activeModes.Deactivate(FirstObject), "data scanner removes its native object");
	Check(activeModes.Activate(FirstObject, Mode::Audio),
		"audio scanner adds its native object");
	Check(activeModes.IsActive(), "audio scanner makes registry active");
	Check(activeModes.Deactivate(FirstObject), "audio scanner removes its native object");

	Check(activeModes.Activate(FirstObject, Mode::Criminal),
		"first activation occupies one registry slot");
	Check(!activeModes.Activate(FirstObject, Mode::Criminal),
		"duplicate activation does not occupy another slot");
	Check(activeModes.Deactivate(FirstObject),
		"one deactivation removes a duplicate activation");
	Check(!activeModes.IsActive(),
		"duplicate activation does not require duplicate teardown");
	Check(!activeModes.Deactivate(FirstObject),
		"duplicate deactivation leaves the empty registry unchanged");

	Check(activeModes.Activate(FirstObject, Mode::Data),
		"first player context enters scanning");
	Check(activeModes.Activate(SecondObject, Mode::Audio),
		"second player context enters scanning");
	Check(activeModes.Deactivate(FirstObject),
		"first player context leaves scanning");
	Check(activeModes.IsActive(),
		"second player context keeps mouse suspension active");
	Check(activeModes.Deactivate(SecondObject),
		"second player context leaves scanning");
	Check(!activeModes.IsActive(), "last player context resumes mouse eligibility");

	Check(!activeModes.Activate(0, Mode::Criminal),
		"null object cannot occupy the registry");
	Check(!activeModes.Activate(FirstObject, Mode::None),
		"non-modal mode cannot occupy the registry");
	Check(!activeModes.IsActive(), "invalid activations leave registry inactive");
	Check(activeModes.Activate(FirstObject, Mode::Criminal),
		"valid object remains available after invalid activations");
	Check(!activeModes.Deactivate(SecondObject),
		"unknown deactivation reports no registry change");
	Check(activeModes.IsActive(), "unknown deactivation preserves the active object");

	Check(activeModes.Activate(SecondObject, Mode::Data),
		"clear test occupies a second registry slot");
	activeModes.Clear();
	Check(!activeModes.IsActive(), "clear removes every active scanner object");

	if (failures != 0)
	{
		std::cerr << failures << " test(s) failed\n";
		return 1;
	}

	std::cout << "ScannerModeStateTests passed\n";
	return 0;
}
