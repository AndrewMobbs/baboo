#pragma once

#include <godot_cpp/classes/character_body2d.hpp>

namespace godot {

class Baboon;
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
	float crouch = 0.0f;     // 0..1 stalking crouch (the rig eases toward it)
	float snarl = 0.0f;      // 0..1 lips back, ears flat
	bool panting = false;    // tired after a charge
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

	// Hunting (design: docs/design/enemies.md). Fast, can't climb, can't be
	// scared; a burst of speed then tires; waits under a tree, then gives up.
	enum AiState {
		AI_IDLE = 0,   // pacing or resting in its home range, not interested
		AI_NOTICE = 1, // stops and stares
		AI_STALK = 2,  // low and slow, closing in
		AI_CHARGE = 3, // full speed, limited by stamina
		AI_POUNCE = 4, // in the air (or just landed) with claws out
		AI_RECOVER = 5, // after a strike or a missed pounce
		AI_TIRED = 6,  // panting, walks
		AI_WAIT = 7,   // prey out of reach: watches, paces, lies down, yawns
		AI_LEAVE = 8,  // gives up: walks home and ignores the baboon for a while
	};
	float notice_range = 820.0f;
	float charge_range = 520.0f; // stalking switches to a charge this close
	float pounce_range = 240.0f;
	float stalk_speed = 95.0f;
	float charge_time = 3.6f;    // seconds of full speed before tiring
	float reach_height = 150.0f; // a baboon higher than this above its feet is out of reach
	float hit_damage = 0.3f;
	float give_up_time = 10.0f;  // waiting below an unreachable baboon
	float ignore_time = 22.0f;   // after giving up
	int ai = AI_IDLE;
	int strike_count = 0;        // latched, for the rig
	bool log_ai = false;         // print state changes (--lion-log)
	void set_target(Baboon *p_target) { target = p_target; }

	void set_level(Level *p_level) { level = p_level; }
	void _ready() override;
	void _physics_process(double p_delta) override;

protected:
	static void _bind_methods() {}

private:
	LionRig *rig = nullptr;
	Level *level = nullptr;
	float prev_vy = 0.0f;
	bool leaping = false; // in the air from leap(): keeps its run-up speed against a wall it is rising past
	float leap_vx = 0.0f;
	float showcase_t = 0.0f;
	int showcase_step = -1;
	float pace_home = 0.0f;
	bool pace_init = false;
	int pace_dir = 1;
	float pace_pause = 0.0f;
	int pace_count = 0;

	// hunting
	Baboon *target = nullptr;
	float ai_t = 0.0f;       // time in the current state
	float stamina = 1.0f;    // 0..1, drained by charging
	float ignore_t = 0.0f;   // > 0: not interested
	float out_of_reach_t = 0.0f;
	float terr_min = 0.0f, terr_max = 0.0f; // home range (feet x), found at start
	bool hit_this_pounce = false;
	int seen_respawns = 0;
	int wait_side = 1;
	int wait_events = 0;

	void step_showcase(float dt);
	void step_pace(float dt);
	void step_hunt(float dt);
	void set_ai(int s);
	void find_territory();
	int ground_row(int col) const;
	bool target_reachable() const;
	float edge_limited(float speed) const;
	void hop_steps(); // leap up a low step in the way
	bool try_strike();
};

} // namespace godot
