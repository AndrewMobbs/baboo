#pragma once

#include <godot_cpp/classes/node2d.hpp>

namespace godot {

class Baboon;
class CrocRig;
class Level;

// Nile crocodile: lives in one river (a run of '~' columns) and never leaves
// it. Lurks with only its eyes and nostrils up, shadows the baboon along the
// bank, lunges at a baboon at the edge of a low bank (after a short, readable
// tell), and hunts a swimming baboon: faster than the baboon can swim, and a
// bite in the water is a death roll. A quick hop back out beats it.
//
// Only the head and neck are ever seen, at a big crocodile's scale: the
// body hangs down behind them into the murk (and under the banks), its length
// left to the imagination. So it fits any river, and turns round by sinking
// out of sight and coming back up facing the other way.
//
// The node sits at the river's surface under the crocodile's shoulders (lower
// when it submerges). Its body geometry lives here (bend()) so the AI's bite
// point and the rig's drawing agree.
class Crocodile : public Node2D {
	GDCLASS(Crocodile, Node2D)

public:
	enum AI {
		AI_LURK = 0,   // patrolling slowly, eyes up
		AI_WATCH,      // a baboon is near: shadow it to the nearer bank (or get under it on a log)
		AI_TENSE,      // the tell: the eyes sink and narrow, it draws back
		AI_LUNGE,      // bursts up at the bank, jaws open, snaps
		AI_HOLD,       // jaws shut, still reared
		AI_RETURN,     // slides back into the water
		AI_CHASE,      // a baboon in its river: after it
		AI_BITE_TENSE, // closing on a swimmer: the short tell
		AI_BITE,       // lurch and snap in the water
		AI_ROLL,       // death roll with the baboon in its jaws
		AI_DIVE,       // under, surfacing slowly afterwards
	};

	// --- body (rig units, facing +x, y down, 0 = the surface line) ---
	static constexpr float SCALE = 1.5f;    // rig units -> world px
	static constexpr float SNOUT = 128.0f;  // snout tip ahead of the node
	static constexpr float BITE_X = 104.0f; // where the jaws close on things
	static constexpr float NECK_X = 10.0f;  // the skull is rigid ahead of this, the body bends behind it

	// --- tuning ---
	float patrol_speed = 24.0f;
	float watch_speed = 75.0f;
	float log_speed = 120.0f;   // getting under a baboon out on a log
	float chase_speed = 175.0f; // the baboon swims at 110
	float notice_dist = 520.0f; // from the river's banks
	float lunge_reach_up = 128.0f; // a bank this far above the surface is too high
	float tense_time = 0.42f;   // the bank lunge's tell
	float bite_tense_time = 0.30f;
	float bite_lead = 0.6f;     // aims a snap at where a swimmer is going: 0 not at all .. 1 fully
	float miss_time = 0.7f;     // after a missed snap, before the next
	float bank_damage = 0.35f;
	float nip_damage = 0.35f;   // snapped at while hauling itself out: hurt, but not held
	float react_lurk = 0.8f, react_watch = 0.4f; // to a baboon falling in
	float roll_time = 1.5f;

	// --- state read by the rig ---
	int facing = 1;
	int ai = AI_LURK;
	float ai_t = 0.0f;
	float vx = 0.0f;
	float sub = 0.0f;   // 0 lurking (eyes up) .. 1 fully under
	float rise = 0.0f;  // lunge: forebody reared up out of the water
	float fwd = 0.0f;   // lunge / bite: forward lurch
	float gape = 0.0f;  // 0 shut .. 1 wide
	float tense = 0.0f; // the tell: drawn back, eyes narrowed
	float shake = 0.0f; // the head wrenching after a snap (radians)
	float roll = 0.0f;  // death roll angle (radians)
	float tail_phase = 0.0f, tail_amp = 0.0f;
	bool showcase = false; // loop through its behaviours, ignoring the baboon
	bool rolling = false;  // held up out of the water, rolling slowly, to look at it (--croc-roll)
	bool log_ai = false;

	void set_level(Level *p_level) { level = p_level; }
	void set_target(Baboon *p_target) { target = p_target; }
	// Straight body point (local, facing +x) -> posed (hang, sway, lunge, shake).
	Vector2 bend(Vector2 p) const;
	Vector2 local_to_world(Vector2 p) const {
		Vector2 b = bend(p) * SCALE;
		return get_position() + Vector2(b.x * facing, b.y);
	}
	float surface() const { return surf; }
	float river_left() const { return x0; }
	float river_right() const { return x1; }
	// Back to lurking, `along` (0..1) its river (for the bot's trials).
	void reset(float along, int p_facing);

	void _ready() override;
	void _physics_process(double p_delta) override;

protected:
	static void _bind_methods() {}

private:
	Level *level = nullptr;
	Baboon *target = nullptr;
	CrocRig *rig = nullptr;
	float x0 = 0.0f, x1 = 0.0f, surf = 0.0f; // the river
	float cooldown = 0.0f;
	float react = 0.0f;
	float pause_t = 0.0f;
	float far_t = 0.0f;
	float turn_cool = 0.0f;
	int turn_to = 0; // turning round: sinking out of sight to come up facing this way
	float wake_t = 0.0f;
	float splash_t = 0.0f;
	bool struck = false;
	int show_side = 1;

	void set_ai(int s);
	bool log_target() const;
	float lo(int f) const; // node x range keeping the body inside the river
	float hi(int f) const;
	bool head_at_wall() const;
	void want_face(int f);
	void move_to(float x, float speed, float dt);
	bool baboon_in_river() const;
	bool baboon_near() const;
	bool bank_target() const;
	bool jaws_on_baboon(float slack) const;
	void finish_roll();
};

} // namespace godot
