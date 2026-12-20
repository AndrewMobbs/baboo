#pragma once

#include <godot_cpp/classes/node2d.hpp>

#include <vector>

#include "fruit_tree.h"

namespace godot {

class Baboon;

// All the fruit prizes in a level: drawn oversized with a glow and a gentle bob
// so they stand out against foliage, collected when the baboon touches them.
// Each prize is a small cluster (figs, jackalberries) or a pair of tamarind pods.
class FruitSet : public Node2D {
	GDCLASS(FruitSet, Node2D)

public:
	float pickup_radius = 58.0f;
	float energy_per_fruit = 0.25f; // gallop energy restored per prize

	void setup(const std::vector<FruitSpot> &p_spots, Baboon *p_player);
	int get_collected() const { return collected; }
	int get_total() const { return (int)items.size(); }

	// Draw one prize of `kind` centred at c (also used for the HUD icon).
	static void draw_prize(CanvasItem *ci, Vector2 c, int kind, float scale, float glow);

	void _process(double p_delta) override;
	void _draw() override;

protected:
	static void _bind_methods() {}

private:
	struct Item {
		Vector2 pos;
		int kind;
		float phase;
		bool taken = false;
		float taken_t = 0.0f; // time since taken (pop animation)
	};
	struct Spark {
		Vector2 p, v;
		float life, max_life, size;
		Color c;
	};
	std::vector<Item> items;
	std::vector<Spark> sparks;
	Baboon *player = nullptr;
	int collected = 0;
	float t = 0.0f;
};

// Heads-up display: fruit count, health and the gallop energy bar.
class Hud : public Node2D {
	GDCLASS(Hud, Node2D)

public:
	void setup(FruitSet *p_fruit, Baboon *p_player) {
		fruit = p_fruit;
		player = p_player;
	}
	void _process(double p_delta) override;
	void _draw() override;

protected:
	static void _bind_methods() {}

private:
	FruitSet *fruit = nullptr;
	Baboon *player = nullptr;
	int shown = -1;
	float bump = 0.0f; // count "pops" when it changes
	float t = 0.0f;
	// health: the bar's trailing "recent damage" segment drains after a short hold
	float health_lag = 1.0f;
	float lag_hold = 0.0f;
	float hit_flash = 0.0f;
	int seen_hurts = 0;
	float energy_flash = 0.0f; // tried to display without enough energy
	int seen_display_fails = 0;

	void draw_bar(Vector2 pos, float value, float lag, const Color &fill, const String &label, float flash);
};

} // namespace godot
