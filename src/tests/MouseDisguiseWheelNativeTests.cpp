// The optional test maps the game executable without starting it. Seed only
// the data used by the real wheel update and replace game-owned effects with stubs.
#include "../game/MouseDisguiseWheelHooks.cpp"

#include <array>
#include <cstdio>

namespace lcu_disguise_wheel
{
	namespace
	{
		template<class T>
		void Store(void* object, std::size_t offset, T value)
		{
			std::memcpy(static_cast<unsigned char*>(object) + offset, &value, sizeof(value));
		}

		constexpr std::uintptr_t analogAngleRva = 0x1C9D144;
		int lockedCategory = -1;
		int hoverSounds = 0;
		bool FixtureUnlocked(const int* category)
		{
			return *category >= 0 && *category < 8 && *category != lockedCategory;
		}

		void CountHoverSound() { ++hoverSounds; }
		void EntryFocus(void*, bool) {}
	}

	int TestNativeHighlight(const wchar_t* gamePath)
	{
		const HMODULE image = LoadLibraryExW(gamePath, nullptr, DONT_RESOLVE_DLL_REFERENCES);
		if (!image || MH_Initialize() != MH_OK)
		{
			std::fputs("Cannot initialize the native wheel fixture.\n", stderr);
			return 2;
		}
		InstallHooks(reinterpret_cast<std::uintptr_t>(image), lcu_config::Settings{});
		if (!IsInstalled() ||
			MH_CreateHook(Address(0x25400), reinterpret_cast<void*>(&FixtureUnlocked), nullptr) != MH_OK ||
			MH_EnableHook(Address(0x25400)) != MH_OK ||
			MH_CreateHook(Address(0x66C300), reinterpret_cast<void*>(&CountHoverSound), nullptr) != MH_OK ||
			MH_EnableHook(Address(0x66C300)) != MH_OK)
		{
			std::fputs("Cannot install the native wheel fixture hooks.\n", stderr);
			return 3;
		}

		std::array<unsigned char, 0xAC0> player{};
		std::array<unsigned char, 0x490> inputState{};
		std::array<unsigned char, 0x40> inputValues{};
		std::array<unsigned char, 0x2E70> selector{};
		std::array<unsigned char, 0x620> controller{};
		std::array<std::array<unsigned char, 16>, 8> entries{};
		void* entryVtable[3]{ nullptr, nullptr, reinterpret_cast<void*>(&EntryFocus) };

		Store(Address(playerManager), 0, 1);
		Store(Address(playerSlots), 0, player.data());
		Store(player.data(), 0x3E1, static_cast<unsigned char>(1));
		Store(player.data(), 0xAA8, inputState.data());
		Store(inputState.data(), 0x488, inputValues.data());
		Store(Address(wheelRva), 0, gameBase + wheelVtable);
		Store(Address(wheelRva), 0x18, static_cast<unsigned char>(1));
		Store(Address(wheelRva), 0x40, controller.data());
		Store(controller.data(), 4, static_cast<unsigned char>(1));
		Store(controller.data(), 5, static_cast<unsigned char>(1));
		Store(controller.data(), 8, selector.data());
		Store(controller.data(), 0x10, 8);
		constexpr float elapsed = 1.0f / 60.0f;
		Store(Address(0x11766DC), 0, elapsed);
		for (int index = 0; index < 8; ++index)
		{
			Store(entries[index].data(), 0, entryVtable);
			Store(entries[index].data(), 8, index);
			Store(controller.data(), 0x18 + index * sizeof(void*), entries[index].data());
			Store(selector.data(), 0x2E46 + index, static_cast<unsigned char>(1));
		}

		const auto update = Native<bool (*)(void*, void*, float)>(0x2075A0);
		const auto choose = Native<void (*)(void*, int)>(0x207420);
		routingState.store(1);
		focused = true;
		const auto resetHighlight = [&](int start)
		{
			choose(controller.data(), start);
			Store(Address(wheelRva), 0x48, entries[start].data());
			Store(selector.data(), 0x34, -1);
			Store(selector.data(), 0x8C, -1);
			Store(selector.data(), 0x2BC0, -1);
			Store(selector.data(), 0x2F8, 0.0f);
			Store(Address(nativeMagnitude), 0, 0.0f);
			Store(Address(analogAngleRva), 0, static_cast<std::uint16_t>(0));
			gesture.Reset();
		};
		const auto highlightsAfterUpdate = [&](int expected)
		{
			return update(controller.data(), inputValues.data(), elapsed) &&
				Read<void*>(controller.data(), 0x618) == entries[expected].data();
		};

		// Indexed by native category, with positions checked against the live wheel.
		constexpr int directions[8][2] = {
			{ 0, -100 }, { 70, -70 }, { 100, 0 }, { 70, 70 },
			{ 0, 100 }, { -70, 70 }, { -100, 0 }, { -70, -70 }
		};
		int failures = 0;
		for (int start = 0; start < 8; ++start)
		{
			for (int target = 0; target < 8; ++target)
			{
				resetHighlight(start);
				gesture.Move(directions[target][0], directions[target][1], 1.0f, 24.0f, 5.0f);
				if (!highlightsAfterUpdate(target))
				{
					++failures;
					std::fprintf(stderr, "FAIL: Mouse %d to %d missed on the first native update.\n", start, target);
				}
			}
		}
		std::printf("Native wheel first-update mouse selection: %d of 64 passed.\n", 64 - failures);
		resetHighlight(0);
		hoverSounds = 0;
		gesture.Move(-100, 0, 1.0f, 24.0f, 5.0f);
		if (!highlightsAfterUpdate(6) || !highlightsAfterUpdate(6) || hoverSounds != 1)
		{
			++failures;
			std::fputs("FAIL: Mouse movement must play the native hover sound once per highlight change.\n", stderr);
		}

		resetHighlight(0);
		Store(Address(nativeMagnitude), 0, 1.0f);
		Store(Address(analogAngleRva), 0, static_cast<std::uint16_t>(6 * 0x2000));
		if (!highlightsAfterUpdate(7))
		{
			++failures;
			std::fputs("FAIL: Native analog navigation no longer takes its normal first step.\n", stderr);
		}

		resetHighlight(0);
		lockedCategory = 6;
		gesture.Move(-100, 0, 1.0f, 24.0f, 5.0f);
		if (!highlightsAfterUpdate(0))
		{
			++failures;
			std::fputs("FAIL: The mouse highlight selected a locked category.\n", stderr);
		}

		resetHighlight(0);
		lockedCategory = -1;
		gesture.Move(100, 0, 1.0f, 24.0f, 5.0f);
		const bool selectedMiner = highlightsAfterUpdate(2);
		gesture.Move(-96, 0, 1.0f, 24.0f, 5.0f);
		if (!highlightsAfterUpdate(0) || !selectedMiner)
		{
			++failures;
			std::fputs("FAIL: Returning to center did not restore the opening highlight.\n", stderr);
		}

		if (MH_Uninitialize() != MH_OK)
		{
			return 4;
		}
		ReleaseHooks();
		FreeLibrary(image);
		return failures == 0 ? 0 : 1;
	}
}

int wmain(int argc, wchar_t** argv)
{
	return argc == 2 ? lcu_disguise_wheel::TestNativeHighlight(argv[1]) : 1;
}
