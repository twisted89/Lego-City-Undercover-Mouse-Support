#include "../config/RedBrickPreferences.h"

#include <filesystem>
#include <fstream>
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

int main(int argc, char** argv)
{
	using namespace lcu_red_bricks;
	if (argc != 2)
	{
		std::cerr << "Pass a new scratch INI path.\n";
		return 1;
	}
	const auto path = std::filesystem::absolute(argv[1]).wstring();
	const auto legacyPath = path + L".legacy.ini";
	{
		std::ofstream legacy{ std::filesystem::path(legacyPath) };
		legacy << "[slot1]\nx2=on\nx4=off\nx6=on\n[slot4]\nx4=on\n";
	}

	RedBrickPreferences initial(path, legacyPath);
	Check(initial.Read(0)[0] == Choice::Unspecified, "missing choices leave the extra alone");
	Check(initial.Read(0)[11] == Choice::On, "read legacy slot 1 x2 On");
	Check(initial.Read(0)[12] == Choice::Off, "read legacy slot 1 x4 Off");
	Check(initial.Read(0)[13] == Choice::On, "read legacy slot 1 x6 On");
	Check(initial.Read(3)[12] == Choice::On, "legacy choices remain separate across slots");
	for (int ringtone = 0; ringtone < 5; ++ringtone)
	{
		Check(initial.Save(0, ringtone, true), "every ringtone can be selected");
	}
	Check(initial.Save(0, 1, true), "switch to an earlier ringtone in the menu");
	for (int brick = 5; brick < RedBrickCount; ++brick)
	{
		Check(initial.Save(0, brick, brick % 2 == 0), "save a choice for every menu entry");
	}
	Check(initial.Save(3, 0, false), "save slot 4 first extra off independently");
	Check(initial.Save(3, RedBrickCount - 1, true), "save slot 4 final extra on independently");
	Check(!initial.Save(-1, 0, true), "no active save slot cannot record a choice");
	Check(!initial.Save(4, 0, true), "the game's system slot is excluded");
	Check(!initial.Save(0, -1, true), "negative indices are not extra choices");
	Check(!initial.Save(0, RedBrickCount, true), "unknown indices are not extra choices");

	RedBrickPreferences restarted(path, legacyPath);
	const auto firstSlot = restarted.Read(0);
	for (int ringtone = 0; ringtone < 5; ++ringtone)
	{
		Check(firstSlot[ringtone] == (ringtone == 1 ? Choice::On : Choice::Off),
			"only the most recently selected ringtone survives restart");
	}
	for (int brick = 5; brick < RedBrickCount; ++brick)
	{
		Check(firstSlot[brick] == (brick % 2 == 0 ? Choice::On : Choice::Off),
			"every choice survives restart and overrides any legacy value");
	}
	const auto fourthSlot = restarted.Read(3);
	Check(fourthSlot[0] == Choice::Off && fourthSlot[12] == Choice::On &&
		fourthSlot[27] == Choice::Unspecified && fourthSlot.back() == Choice::On,
		"slot 4 choices remain separate from slot 1");
	Check(restarted.Read(1) == Choices{}, "a slot with no choices keeps its defaults");
	Check(restarted.Save(0, 1, false), "explicit off clears the selected ringtone");
	RedBrickPreferences restartedAgain(path, legacyPath);
	Check(restartedAgain.Read(0)[1] == Choice::Off && restartedAgain.Read(0)[14] == Choice::On,
		"after a second restart, explicit off and unrelated choices are preserved");

	Check(NeedsRestore(Choice::On, true, false), "an unlocked remembered on restores after reset");
	Check(NeedsRestore(Choice::Off, true, true), "a remembered off also wins for a usable extra");
	Check(!NeedsRestore(Choice::On, false, false), "a locked extra never restores");
	Check(!NeedsRestore(Choice::On, true, true), "an already active extra needs no update");
	Check(!NeedsRestore(Choice::Unspecified, true, true), "an unspecified extra needs no update");

	if (!failures)
	{
		std::cout << "RedBrickPreferencesTests passed\n";
	}
	return failures ? 1 : 0;
}
