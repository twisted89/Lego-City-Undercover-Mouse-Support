#pragma once

#include <array>
#include <mutex>
#include <string>

namespace lcu_red_bricks
{
	inline constexpr int RedBrickCount = 40;

	enum class Choice
	{
		Unspecified,
		Off,
		On
	};

	using Choices = std::array<Choice, RedBrickCount>;

	class RedBrickPreferences
	{
	public:
		static constexpr int SlotCount = 4;

		RedBrickPreferences(std::wstring path, const std::wstring& legacyPath);

		Choices Read(int slot) const;
		bool Save(int slot, int brick, bool enabled);

	private:
		std::wstring path;
		std::array<Choices, SlotCount> choices{};
		mutable std::mutex mutex;
	};

	bool NeedsRestore(Choice choice, bool available, bool enabled);
}
