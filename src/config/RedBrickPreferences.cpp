#include "RedBrickPreferences.h"

#include <windows.h>
#include <algorithm>
#include <string_view>
#include <utility>

namespace
{
	using lcu_red_bricks::Choice;
	constexpr const wchar_t* slotSections[] = { L"slot1", L"slot2", L"slot3", L"slot4" };
	constexpr int ringtoneCount = 5;
	constexpr const wchar_t* ringtoneKey = L"ringtone";
	constexpr int firstLegacyBrick = 11;
	constexpr const wchar_t* legacyKeys[] = { L"x2", L"x4", L"x6" };

	std::wstring BrickKey(int brick)
	{
		return L"brick" + std::to_wstring(brick + 1);
	}

	Choice ReadChoice(const std::wstring& path, const wchar_t* section, const wchar_t* key)
	{
		wchar_t buffer[8] = {};
		GetPrivateProfileStringW(section, key, L"", buffer, static_cast<DWORD>(std::size(buffer)), path.c_str());
		const std::wstring_view value(buffer);
		if (value == L"on")
		{
			return Choice::On;
		}
		if (value == L"off")
		{
			return Choice::Off;
		}
		return Choice::Unspecified;
	}

	void ReadRingtone(const std::wstring& path, const wchar_t* section, lcu_red_bricks::Choices& choices)
	{
		wchar_t buffer[8] = {};
		const auto length = GetPrivateProfileStringW(section, ringtoneKey, L"", buffer,
			static_cast<DWORD>(std::size(buffer)), path.c_str());
		const int ringtone = buffer[0] - L'1';
		const bool selected = length == 1 && ringtone >= 0 && ringtone < ringtoneCount;
		if (selected || std::wstring_view(buffer) == L"off")
		{
			std::fill_n(choices.begin(), ringtoneCount, Choice::Off);
			if (selected)
			{
				choices[ringtone] = Choice::On;
			}
		}
	}
}

namespace lcu_red_bricks
{
	RedBrickPreferences::RedBrickPreferences(std::wstring path, const std::wstring& legacyPath) :
		path(std::move(path))
	{
		const bool hasPreferences = GetFileAttributesW(this->path.c_str()) != INVALID_FILE_ATTRIBUTES;
		const bool hasLegacy = GetFileAttributesW(legacyPath.c_str()) != INVALID_FILE_ATTRIBUTES;
		for (int slot = 0; slot < SlotCount; ++slot)
		{
			if (hasPreferences)
			{
				ReadRingtone(this->path, slotSections[slot], choices[slot]);
				for (int brick = ringtoneCount; brick < RedBrickCount; ++brick)
				{
					choices[slot][brick] = ReadChoice(this->path, slotSections[slot], BrickKey(brick).c_str());
				}
			}
			if (hasLegacy)
			{
				for (size_t i = 0; i < std::size(legacyKeys); ++i)
				{
					auto& choice = choices[slot][firstLegacyBrick + i];
					if (choice == Choice::Unspecified)
					{
						choice = ReadChoice(legacyPath, slotSections[slot], legacyKeys[i]);
					}
				}
			}
		}
	}

	Choices RedBrickPreferences::Read(int slot) const
	{
		if (slot < 0 || slot >= SlotCount)
		{
			return {};
		}
		const std::lock_guard lock(mutex);
		return choices[slot];
	}

	bool RedBrickPreferences::Save(int slot, int brick, bool enabled)
	{
		if (slot < 0 || slot >= SlotCount || brick < 0 || brick >= RedBrickCount)
		{
			return false;
		}
		const std::lock_guard lock(mutex);
		// Honor the player's latest choice this session even if the file is unwritable.
		if (brick < ringtoneCount)
		{
			// The native Extras event turns off the other ringtones when one is selected.
			std::fill_n(choices[slot].begin(), ringtoneCount, Choice::Off);
			if (enabled)
			{
				choices[slot][brick] = Choice::On;
			}
			const auto value = enabled ? std::to_wstring(brick + 1) : L"off";
			return WritePrivateProfileStringW(slotSections[slot], ringtoneKey, value.c_str(), path.c_str()) != FALSE;
		}
		choices[slot][brick] = enabled ? Choice::On : Choice::Off;
		return WritePrivateProfileStringW(slotSections[slot], BrickKey(brick).c_str(),
			enabled ? L"on" : L"off", path.c_str()) != FALSE;
	}

	bool NeedsRestore(Choice choice, bool available, bool enabled)
	{
		return available && choice != Choice::Unspecified && (choice == Choice::On) != enabled;
	}
}
