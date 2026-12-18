#pragma once

#include <godot_cpp/classes/character_body2d.hpp>

namespace godot {

class BaboonRig;

// Player-controlled olive baboon: platformer physics and input.
// All visuals live in the BaboonRig child, which reads this node's state.
class Baboon : public CharacterBody2D {
	GDCLASS(Baboon, CharacterBody2D)

public:
	// --- tuning (pixels, seconds) ---
	float trot_speed = 320.0f;   // normal pace (baboons trot: diagonal pairs)
	float gallop_speed = 600.0f; // double-tap + hold a direction
	float ground_accel = 1250.0f;
	float gallop_accel = 1500.0f;
	float ground_decel = 1700.0f;
	float turn_decel = 2600.0f;
	float air_accel = 1100.0f;
	float air_decel = 500.0f;
	float gravity = 2300.0f;
	float fall_gravity_mult = 1.35f;
	float jump_cut_mult = 2.6f;
	float jump_height = 225.0f;        // from a trot
	float gallop_jump_height = 200.0f; // lower but (with the speed) much longer
	float gallop_air_gravity_mult = 0.92f; // slightly floatier arc while galloping
	float double_tap_window = 0.25f;
	// Gallop stamina (0..1). Drain is 0 until the energy bar is added.
	float gallop_drain = 0.0f;   // per second while galloping
	float gallop_regen = 0.35f;  // per second otherwise
	float max_fall = 1400.0f;
	float coyote_time = 0.10f;
	float jump_buffer = 0.13f;

	// --- state read by the rig ---
	int facing = 1;         // +1 right, -1 left
	float move_input = 0.0f; // -1..1
	bool galloping = false;  // gallop engaged (double-tap, held)
	float energy = 1.0f;
	bool skidding = false;
	bool grounded = true;
	// Event counters (the rig runs at render rate, so events are latched).
	int jump_count = 0;
	int land_count = 0;
	float last_land_speed = 0.0f;
	Vector2 respawn_point;

	BaboonRig *get_rig() const { return rig; }
	void respawn();

	void _ready() override;
	void _physics_process(double p_delta) override;

protected:
	static void _bind_methods() {}

private:
	BaboonRig *rig = nullptr;
	float coyote_timer = 0.0f;
	float buffer_timer = 0.0f;
	bool jumping = false; // rising from a jump (for variable height)
	bool gallop_jump = false;
	float prev_vy = 0.0f;
	// double-tap detection
	int held_dir = 0;       // direction currently held (-1, 0, 1)
	int last_tap_dir = 0;   // direction of the last released tap
	float since_release = 1.0f;
	void update_gallop_input(float dt);
};

} // namespace godot
