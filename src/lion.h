#pragma once

#include <godot_cpp/classes/character_body2d.hpp>

namespace godot {

class LionRig;
class Level;

// A mature male lion: ground physics plus a small command interface
// (desired speed, lie down, yawn, leap, look at). Behaviour (AI, or the
// showcase script) drives the commands; all visuals live in the LionRig child,
// which reads this node's state.
//
// Scale: ~1.2 m at the shoulder, ~2.2 m head and body (about 120 px per metre),
// so he stands roughly twice the baboon's height and three times its length.
class Lion : public CharacterBody2D {
	GDCLASS(Lion, CharacterBody2D)

public:
	// --- tuning (pixels, seconds) ---
	float walk_speed = 115.0f;
	float trot_speed = 290.0f;
	float run_speed = 600.0f; // the baboon's gallop speed (design: can't be outpaced)
	float accel = 700.0f;
	float run_accel = 1300.0f;
	float decel = 1400.0f;
	float gravity = 2300.0f;
	float max_fall = 1400.0f;

	// --- commands ---
	float want_speed = 0.0f; // signed px/s along x
	bool want_lie = false;   // lie down (sphinx) once stopped
	bool has_look = false;   // turn the head / eyes toward look_at (world)
	Vector2 look_at;
	void yawn() { yawn_count++; }
	void leap(float p_vy, float p_vx);

	// --- state read by the rig ---
	int facing = 1;
	bool grounded = true;
	bool skidding = false;
	int yawn_count = 0;
	int jump_count = 0;
	int land_count = 0;
	float last_land_speed = 0.0f;

	// Showcase: a scripted loop of every gait and pose, for capture and review.
	bool showcase = false;
	// Pacing: walk back and forth over `pace_range` px either side of where it
	// was placed, pausing at each end (sometimes yawning). Ignores the baboon.
	bool pacing = false;
	float pace_range = 360.0f;

	void set_level(Level *p_level) { level = p_level; }
	void _ready() override;
	void _physics_process(double p_delta) override;

protected:
	static void _bind_methods() {}

private:
	LionRig *rig = nullptr;
	Level *level = nullptr;
	float prev_vy = 0.0f;
	float showcase_t = 0.0f;
	int showcase_step = -1;
	float pace_home = 0.0f;
	bool pace_init = false;
	int pace_dir = 1;
	float pace_pause = 0.0f;
	int pace_count = 0;

	void step_showcase(float dt);
	void step_pace(float dt);
};

} // namespace godot
