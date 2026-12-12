#pragma once

namespace lcu_disguise_wheel
{
	enum class Category
	{
		None = -1,
		Police,
		Criminal,
		Miner,
		Astronaut,
		Farmer,
		Firefighter,
		Construction,
		Civilian
	};

	class Gesture
	{
	public:
		void Move(int dx, int dy, float sensitivity, float deadZone, float hysteresisDegrees);
		void Reset();
		void Freeze() { frozen = true; }
		bool IsFrozen() const { return frozen; }
		bool OwnsSelection() const { return ownsSelection; }
		Category Selection() const;

	private:
		float x = 0.0f;
		float y = 0.0f;
		int sector = -1;
		bool ownsSelection = false;
		bool frozen = false;
	};

	bool CanConfirm(bool released, bool canceled, bool mouseOwnsSelection,
		Category requested, Category highlighted, bool unlocked);
	bool HasNativeMouseBinding(const unsigned char* actionBindings, unsigned char button);
}
