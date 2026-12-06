#include <windows.h>
#include <intrin.h>

#include "RedBrickHooks.h"
#include "../config/RedBrickPreferences.h"

#include <atomic>
#include <cstring>
#include <optional>

namespace
{
	using namespace lcu_red_bricks;
	using ExtraSetter = int (*)(const void*, int, int);
	using RefreshExtras = void (*)();
	using ExtraCheck = int (*)(int);
	using GetSlot = int (*)(uintptr_t);
	using CheckPlacement = bool (*)();

	// Verified against the Steam 1.0.0.15609011 executable. See docs/red-brick-persistence.md.
	constexpr uintptr_t setExtraRva = 0x7EFD10;
	constexpr uintptr_t refreshExtrasRva = 0x7EFDD0;
	constexpr uintptr_t availableRva = 0x7EF800;
	constexpr uintptr_t unlockedRva = 0x7EF9B0;
	constexpr uintptr_t extrasManagerRva = 0x11755F8;
	constexpr uintptr_t saveManagerRva = 0x1A98068;
	constexpr uintptr_t saveManagerVtableRva = 0xDCF598;
	constexpr uintptr_t getSlotRva = 0x2EB240;
	constexpr uintptr_t pcMenuReturnRva = 0x264CAF;
	constexpr uintptr_t legacyMenuReturnRva = 0x7F1834;
	constexpr uintptr_t worldSetupReturnRva = 0x80D973;
	constexpr uintptr_t worldUpdateReturnRva = 0x8E915B;
	constexpr uintptr_t gameManagerRva = 0x1C7A830;
	constexpr uintptr_t primaryPlayerRva = 0x1C7D3E0;
	constexpr uintptr_t minifigurePlacementCheckRva = 0x34930;
	constexpr size_t cityModeOffset = 0x335D;
	constexpr size_t extraEntrySize = 0x20;
	constexpr size_t extraEnabledOffset = 0x1A;
	constexpr int nitrous = 23;
	constexpr int instantVehicles = 24;
	constexpr int unlimitedDynamite = 34;
	constexpr int superMinifigure = 39;

	// The live Extras table contains these descriptors in menu order.
	constexpr uintptr_t redBrickDescriptors[] = {
		0x11778E8, 0x1177900, 0x11778D0, 0x11778B8, 0x11778A0, // Ringtones
		0x1177930,                                            // Wonder Whistle
		0x11777E0, 0x11777F8, 0x11777C8, 0x1177810, 0x11777B0, // Scanner upgrades
		0x11772A0, 0x1177300, 0x1177348, 0x1177390, 0x11773D8, // Studs x2 through x10
		0x1177108, 0x1177708, 0x11774E0, 0x1177828, 0x1177870,
		0x1177228, 0x1177840, 0x1177918, 0x1177960, 0x1177948,
		0x1177480, 0x1177288, 0x11772E8, 0x1177720, 0x1177738,
		0x1177750, 0x1177768, 0x1177780, 0x1177798, 0x1177990,
		0x11776F0, 0x11779A8, 0x1177888, 0x1177978              // Fall Rescue through Super Minifigure
	};
	static_assert(std::size(redBrickDescriptors) == RedBrickCount);

	uintptr_t gameBase = 0;
	ExtraSetter originalSetExtra = nullptr;
	RefreshExtras originalRefreshExtras = nullptr;
	std::optional<RedBrickPreferences> preferences;
	std::atomic<bool> hooksEnabled = false;
	std::atomic<int> minifigureAttemptSlot = -1;

	template<typename T>
	T ReadGameValue(uintptr_t address)
	{
		T value;
		std::memcpy(&value, reinterpret_cast<const void*>(address), sizeof(value));
		return value;
	}

	template<size_t N>
	bool Matches(uintptr_t base, uintptr_t rva, const unsigned char (&bytes)[N])
	{
		return std::memcmp(reinterpret_cast<const void*>(base + rva), bytes, N) == 0;
	}

	bool MatchesVerifiedLayout(uintptr_t base)
	{
		const auto dos = ReadGameValue<IMAGE_DOS_HEADER>(base);
		if (dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew <= 0)
		{
			return false;
		}
		const auto nt = ReadGameValue<IMAGE_NT_HEADERS64>(base + dos.e_lfanew);
		if (nt.Signature != IMAGE_NT_SIGNATURE || nt.FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
			nt.OptionalHeader.SizeOfImage < primaryPlayerRva + sizeof(uintptr_t))
		{
			return false;
		}
		return Matches(base, setExtraRva, { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x50, 0x48, 0xC7 }) &&
			Matches(base, refreshExtrasRva, { 0xE9, 0x0B, 0x00, 0x00, 0x00 }) &&
			Matches(base, 0x7EFDE0, { 0x48, 0x8B, 0x05, 0x11, 0x58, 0x98, 0x00 }) &&
			Matches(base, availableRva, { 0x48, 0x83, 0xEC, 0x08, 0x48, 0x8B, 0x05, 0xED, 0x5D, 0x98, 0x00 }) &&
			Matches(base, unlockedRva, { 0x4C, 0x8B, 0x0D, 0x99, 0xEE, 0x48, 0x01 }) &&
			Matches(base, 0x7E43C0, { 0x48, 0x8B, 0x05, 0x19, 0x90, 0x49, 0x01, 0xC3 }) &&
			Matches(base, 0x3A129, { 0x48, 0x8B, 0x05, 0x00, 0x07, 0xC4, 0x01, 0x80, 0xB8, 0x5D, 0x33, 0x00, 0x00, 0x00 }) &&
			Matches(base, minifigurePlacementCheckRva, { 0x48, 0x8B, 0xC4, 0x55, 0x48, 0x8D, 0xA8, 0x58, 0xFF, 0xFF, 0xFF }) &&
			Matches(base, getSlotRva, { 0x8B, 0x81, 0xF8, 0x00, 0x00, 0x00, 0xC3 }) &&
			Matches(base, pcMenuReturnRva - 5, { 0xE8, 0x61, 0xB0, 0x58, 0x00 }) &&
			Matches(base, legacyMenuReturnRva - 5, { 0xE8, 0xDC, 0xE4, 0xFF, 0xFF }) &&
			Matches(base, worldSetupReturnRva - 5, { 0xE8, 0x5D, 0x24, 0xFE, 0xFF }) &&
			Matches(base, worldUpdateReturnRva - 5, { 0xE8, 0x75, 0x6C, 0xF0, 0xFF });
	}

	int CurrentSlot()
	{
		const auto manager = ReadGameValue<uintptr_t>(gameBase + saveManagerRva);
		if (!manager || ReadGameValue<uintptr_t>(manager) != gameBase + saveManagerVtableRva)
		{
			return -1;
		}
		const int slot = reinterpret_cast<GetSlot>(gameBase + getSlotRva)(manager);
		return slot >= 0 && slot < RedBrickPreferences::SlotCount ? slot : -1;
	}

	int SetExtraDetour(const void* descriptor, int enabled, int flag)
	{
		const auto caller = reinterpret_cast<uintptr_t>(_ReturnAddress()) - gameBase;
		const bool playerToggle = hooksEnabled && (caller == pcMenuReturnRva || caller == legacyMenuReturnRva);
		const int slot = playerToggle ? CurrentSlot() : -1;
		const int result = originalSetExtra(descriptor, enabled, flag);
		if (slot >= 0 && result >= 0 && result < RedBrickCount &&
			descriptor == reinterpret_cast<const void*>(gameBase + redBrickDescriptors[result]))
		{
			if (!preferences->Save(slot, result, enabled != 0))
			{
				OutputDebugStringW(L"LCUP: Could not save the Red Brick choice to lcu-red-bricks.ini.\n");
			}
		}
		return result;
	}

	void RefreshExtrasDetour()
	{
		const auto caller = reinterpret_cast<uintptr_t>(_ReturnAddress()) - gameBase;
		originalRefreshExtras();
		if (!hooksEnabled)
		{
			return;
		}
		if (caller == worldSetupReturnRva)
		{
			minifigureAttemptSlot = -1;
		}
		if (caller != worldUpdateReturnRva)
		{
			return;
		}
		const auto gameManager = ReadGameValue<uintptr_t>(gameBase + gameManagerRva);
		const auto player = ReadGameValue<uintptr_t>(gameBase + primaryPlayerRva);
		const int slot = CurrentSlot();
		if (!gameManager || !player || slot < 0)
		{
			minifigureAttemptSlot = -1;
			return;
		}
		const bool inCity = ReadGameValue<unsigned char>(gameManager + cityModeOffset) != 0;
		if (!inCity)
		{
			minifigureAttemptSlot = -1;
		}
		const auto choices = preferences->Read(slot);
		if (choices == Choices{})
		{
			return;
		}
		const auto manager = ReadGameValue<uintptr_t>(gameBase + extrasManagerRva);
		if (!manager)
		{
			return;
		}
		const auto entries = ReadGameValue<uintptr_t>(manager);
		const int count = ReadGameValue<int>(manager + sizeof(uintptr_t));
		if (!entries || count != RedBrickCount)
		{
			return;
		}
		const auto isUnlocked = reinterpret_cast<ExtraCheck>(gameBase + unlockedRva);
		const auto isAvailable = reinterpret_cast<ExtraCheck>(gameBase + availableRva);
		for (int brick = 0; brick < RedBrickCount; ++brick)
		{
			const auto choice = choices[brick];
			const auto descriptor = gameBase + redBrickDescriptors[brick];
			const auto entry = entries + brick * extraEntrySize;
			if (choice == Choice::Unspecified || ReadGameValue<uintptr_t>(entry) != descriptor)
			{
				continue;
			}
			const bool enabled = ReadGameValue<unsigned char>(entry + extraEnabledOffset) != 0;
			const bool cityOnly = brick == nitrous || brick == instantVehicles ||
				brick == unlimitedDynamite || brick == superMinifigure;
			const bool turnOn = choice == Choice::On;
			if (!NeedsRestore(choice, !turnOn || !cityOnly || inCity, enabled) || !isUnlocked(brick) || !isAvailable(brick))
			{
				continue;
			}
			if (turnOn && brick == superMinifigure)
			{
				// The placement check can display a message on failure. A new world or
				// returning to the city allows another automatic attempt.
				const auto canGrow = reinterpret_cast<CheckPlacement>(gameBase + minifigurePlacementCheckRva);
				if (minifigureAttemptSlot.exchange(slot) == slot || !canGrow())
				{
					continue;
				}
			}
			// Rebuilds cached flags and emits the native Extras event.
			originalSetExtra(reinterpret_cast<const void*>(descriptor), turnOn, 1);
		}
	}
}

namespace lcu_red_bricks
{
	MH_STATUS PrepareHooks(uintptr_t moduleBase, const std::wstring& modDirectory)
	{
		if (!MatchesVerifiedLayout(moduleBase))
		{
			OutputDebugStringW(L"LCUP: Red Brick hooks disabled for this executable layout.\n");
			return MH_OK;
		}
		gameBase = moduleBase;
		preferences.emplace(modDirectory + L"\\lcu-red-bricks.ini", modDirectory + L"\\lcu-studs.ini");
		const auto status = MH_CreateHook(reinterpret_cast<void*>(gameBase + setExtraRva), &SetExtraDetour,
			reinterpret_cast<void**>(&originalSetExtra));
		if (status != MH_OK)
		{
			return status;
		}
		return MH_CreateHook(reinterpret_cast<void*>(gameBase + refreshExtrasRva), &RefreshExtrasDetour,
			reinterpret_cast<void**>(&originalRefreshExtras));
	}

	MH_STATUS EnableHooks()
	{
		if (!preferences)
		{
			return MH_OK;
		}
		auto status = MH_EnableHook(reinterpret_cast<void*>(gameBase + setExtraRva));
		if (status == MH_OK)
		{
			status = MH_EnableHook(reinterpret_cast<void*>(gameBase + refreshExtrasRva));
		}
		hooksEnabled = status == MH_OK;
		return status;
	}

	void ReleaseHooks() noexcept
	{
		hooksEnabled = false;
		minifigureAttemptSlot = -1;
		preferences.reset();
	}
}
