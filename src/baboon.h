#pragma once

#include <godot_cpp/classes/character_body2d.hpp>

#include "fruit_tree.h"

namespace godot {

class BaboonRig;
class Level;

// Player-controlled olive baboon: platformer physics and input.
// All visuals live in the BaboonRig child, which reads this node's state.
class Baboon : public CharacterBody2D {
	GDCLASS(Baboon, CharacterBody2D)

public:
	enum MoveState {
		MOVE_NORMAL = 0, // running / jumping
		MOVE_CLIMB = 1,  // on a vertical climbable face
		MOVE_MANTLE = 2, // pulling up over a ledge (scripted motion)
		MOVE_SWIM = 3,   // dog-paddling in deep water
		MOVE_SEIZED = 4, // in a crocodile's jaws: it moves the baboon, input ignored
	};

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
	float max_fall = 1400.0f;
	float coyote_time = 0.10f;
	float jump_buffer = 0.13f;
	float double_tap_window = 0.25f;
	// Gallop stamina (0..1): drains while galloping, refilled mostly by fruit
	// (FruitSet::energy_per_fruit) and slowly by resting, so you're never stuck.
	float gallop_drain = 0.12f;  // per second while galloping (~8 s from full)
	float gallop_regen = 0.03f;  // per second otherwise
	// Health (0..1): each attack takes a chunk; not shown on the baboon, HUD only.
	float hurt_invuln = 1.2f; // seconds of immunity after a hit
	// Fierce display (threat): canine yawn, eyebrow flash, ground slap. Costs
	// energy, holds the baboon in place while it plays, then a short cool-off.
	float display_cost = 0.25f;     // of the energy bar
	float display_time = 1.1f;     // how long it plays
	float display_cooldown = 1.0f;  // after it ends, before the next
	float display_threat_from = 0.22f, display_threat_to = 1.0f; // the part that scares
	// climbing
	float climb_up_speed = 170.0f;
	float climb_down_speed = 240.0f;
	float wall_jump_height = 150.0f;
	float wall_jump_push = 330.0f;
	float ledge_reach_min = 12.0f;  // ledge top this far above the feet ..
	float ledge_reach_max = 100.0f; // .. up to this far can be grabbed
	float climb_hand_height = 100.0f; // hands above the feet while climbing
	// balance: paws (relative to the body centre, along facing) that must be on ground when stopped
	float fore_paw_x = 40.0f;
	float hind_paw_x = -32.0f;
	float balance_speed = 130.0f;

	// swimming: slow, and costly (no regen while in the water); out of energy
	// and the baboon sinks and drowns
	float swim_speed = 110.0f;
	float swim_accel = 500.0f;
	float swim_drain = 0.2f;       // energy per second in the water (~5 s from full)
	float swim_float_depth = 76.0f; // feet this far below the surface: head just out
	float swim_reach_bonus = 30.0f; // from the water the arms reach this much higher for a bank's top
	float sink_time = 1.6f;         // going under, before it has drowned

	// --- state read by the rig ---
	int facing = 1;         // +1 right, -1 left
	float move_input = 0.0f; // -1..1
	bool galloping = false;  // gallop engaged (double-tap, held)
	float energy = 1.0f;
	float health = 1.0f;
	float hurt_timer = 0.0f; // > 0 while immune after a hit
	int hurt_count = 0;      // latched event counter, like jump_count
	float stun_timer = 0.0f; // > 0 while knocked back: input ignored
	int respawn_count = 0;   // so pursuers can tell the baboon was reset
	float display_t = -1.0f; // time into the display, < 0 when not displaying
	float display_cool = 0.0f;
	int display_count = 0;      // latched: displays started
	int display_fail_count = 0; // latched: tried without enough energy (HUD flash)
	bool skidding = false;
	bool balancing = false;  // shuffling back from an edge to stand on all fours
	bool grounded = true;
	int move_state = MOVE_NORMAL;
	int climb_side = 1;      // wall direction while climbing (+1 = wall on the right)
	// mantle: world corner grabbed, progress 0..1, whether there is a wall face below it
	Vector2 mantle_corner;
	float mantle_t = 0.0f;
	bool mantle_wall = true;
	int mantle_dir = 1;
	// Event counters (the rig runs at render rate, so events are latched).
	int jump_count = 0;
	int land_count = 0;
	int climb_out_count = 0; // climbs out of the water
	bool climb_from_water = false; // this climb began in a river (pushing into the bank climbs)
	int drop_count = 0; // drops through a bough (down, out on a bough)
	float last_land_speed = 0.0f;
	Vector2 respawn_point;
	bool sinking = false;  // out of energy in the water
	float sink_t = 0.0f;
	bool dead = false;     // drowned, or out of health: the Game restarts the level
	float swim_t = 0.0f;   // time in the water (paddle phase, bob)
	int splash_count = 0;  // latched: entered the water
	// A danger it has spotted (a python in the leaves): while alarm_hold > 0
	// the rig stops to stare at alarm_at and gives the alarm bark.
	Vector2 alarm_at;
	float alarm_hold = 0.0f;
	void alarm(Vector2 p_at) {
		alarm_at = p_at;
		alarm_hold = 0.25f;
	}

	// in the water (swimming, or held there by a crocodile)
	bool is_swimming() const { return move_state == MOVE_SWIM || move_state == MOVE_SEIZED; }
	bool is_seized() const { return move_state == MOVE_SEIZED; }
	// Taken by a crocodile: held still (the crocodile places the baboon each
	// frame) until it drowns, or respawn() releases it.
	void seize();

	void set_level(Level *p_level) { level = p_level; }
	BaboonRig *get_rig() const { return rig; }
	void respawn();
	// Apply an attack. Returns false (no effect) while immune after the last hit.
	// At zero health the baboon is dead, and the level restarts.
	bool hurt(float amount);
	// Throw the baboon (off a wall or trunk too) and ignore input briefly.
	void knockback(Vector2 v, float stun = 0.35f);
	// Out on a tree bough: fall through it (a python's bite tears it loose).
	void knock_off_bough();
	bool is_displaying() const { return display_t >= 0.0f; }
	// 1 while the display is at its fiercest (slap through the canine yawn):
	// the window enemies that can be scared react to. 0 otherwise.
	float display_threat() const { return display_t >= display_threat_from && display_t <= display_threat_to ? 1.0f : 0.0f; }

	void _ready() override;
	void _physics_process(double p_delta) override;

protected:
	static void _bind_methods() {}

private:
	BaboonRig *rig = nullptr;
	Level *level = nullptr;
	float coyote_timer = 0.0f;
	float buffer_timer = 0.0f;
	bool jumping = false; // rising from a jump (for variable height)
	bool gallop_jump = false;
	float prev_vy = 0.0f;
	// double-tap detection
	int held_dir = 0;       // direction currently held (-1, 0, 1)
	int last_tap_dir = 0;   // direction of the last released tap
	float since_release = 1.0f;
	bool run_gallop = false; // galloping because the run button (pad RB) is held
	bool run_spent = false;  // ran out of energy on the run button: release it to gallop again
	float drop_y = -1.0f;    // dropping through the bough at this height (until clear of it)
	// mantle path
	Vector2 mantle_start, mantle_end;
	float mantle_duration = 0.6f;
	float regrab_block = 0.0f; // after letting go of a wall, don't re-grab at once
	float climb_face_x = 0.0f;
	bool climb_on_trunk = false; // climbing a tree trunk (not a terrain face)
	TreeTrunk climb_tr{};
	float balance_target_x = 0.0f;
	float swim_block = 0.0f; // after hopping out, don't fall straight back into swimming

	bool check_enter_water(float vy);
	void step_swim(float dt);

	void update_gallop_input(float dt);
	bool try_ledge_grab(Vector2 p, bool allow_solid, bool allow_platform);
	bool start_mantle(Vector2 corner, bool wall, Vector2 end);
	bool find_climb_face(Vector2 p, int dir, float &face_x) const;
	bool body_fits(Vector2 feet) const;
	bool ground_under(float x, float feet_y) const;
	bool find_balance_shift(Vector2 p, float &shift) const;
	void step_mantle(float dt);
	void step_climb(float dt);
	void step_climb_trunk(float dt);
	bool find_trunk_grab(Vector2 p, bool airborne);
	void begin_trunk_climb(const TreeTrunk &t, int side);
};

} // namespace godot
