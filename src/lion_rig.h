#pragma once

#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>

#include <vector>

namespace godot {

class DustFx;
class Lion;

// Procedural, fully code-drawn cartoon male lion (same approach as BaboonRig).
//
// Gaits blend by speed: a lateral-sequence walk (with the shoulder blades
// rolling up through the back line on each step), a trot, and a rotary
// double-suspension gallop with strong spine flex. Head on springs; a dark
// Serengeti mane, partly head-anchored and partly shoulder-anchored, that lags
// and streams; a J-curved tail with a black tuft; a swinging belly pouch.
// Poses: stand, sphinx lie-down, yawn, leap, skid, cartoon turnaround.
// Local frame: facing +x, ground contact at y = 0, 1 px = 1 world px.
class LionRig : public Node2D {
	GDCLASS(LionRig, Node2D)

public:
	void set_body(Lion *p_body) { body = p_body; }
	void _ready() override;
	void _process(double p_delta) override;
	void _draw() override;

protected:
	static void _bind_methods() {}

private:
	struct Leg {
		bool fore = false;
		bool near_side = true;
		float off_walk = 0.0f, off_trot = 0.0f, off_gallop = 0.0f;
		// solved each frame
		Vector2 root, joint, ankle, contact, tip;
		float stance = 0.0f; // 1 at mid-stance (weight on it) .. 0 in swing
	};

	Lion *body = nullptr;
	DustFx *dust = nullptr;

	float t = 0.0f;
	float phase = 0.0f;
	float walk_trot = 0.0f; // 0 walk .. 1 trot
	float gallop = 0.0f;    // 0 .. 1 gallop
	float stride_cur = 150.0f, duty_cur = 0.68f, lift_cur = 16.0f;
	float amp = 0.0f;
	float air = 0.0f;
	float vy_n = 0.0f;
	float skid = 0.0f;
	float lie = 0.0f;       // 0 standing .. 1 lying (sphinx)
	float yawn_t = 10.0f;   // time since the yawn started
	float yawn = 0.0f;      // 0 .. 1 yawn envelope
	float lean = 0.0f;
	float crouch = 0.0f;    // stalking: low body, head low and level
	float snarl = 0.0f;     // lips back, ears flat
	float pant = 0.0f;      // tired: mouth open, flanks heaving
	float look_up = 0.0f;   // 0..1 head raised toward prey above (in a tree)
	float idle_time = 0.0f;
	Vector2 prev_vel;
	Vector2 accel_s;

	// springs
	float facing_vis = 1.0f;
	float squash = 0.0f, squash_v = 0.0f;
	float head_ang = 0.0f, head_ang_v = 0.0f;
	Vector2 head_pos, head_pos_v;
	bool head_init = false;
	Vector2 mane_lag, mane_lag_v; // the mane trails the head's motion
	float pouch = 0.0f, pouch_v = 0.0f;

	// tail
	static const int TAIL_N = 15;
	float tail_a[TAIL_N];
	float tail_w[TAIL_N];
	bool tail_init = false;
	float flick_timer = 2.0f, flick = 0.0f;

	// face
	float blink_timer = 3.0f, blink = 0.0f;
	float ear_timer = 2.5f, ear_flick = 0.0f;
	float look = 0.0f; // head turn toward the look target (-up .. +down)
	Vector2 eye_look;

	int seen_jumps = 0, seen_lands = 0, seen_yawns = 0;
	float step_dust_phase = 0.0f;

	Leg legs[4];

	// computed pose
	Vector2 hip, shoulder, spine_ctrl;
	float pitch = 0.0f;
	float breathe = 0.0f;
	float scap_near = 0.0f, scap_far = 0.0f; // shoulder-blade lift
	std::vector<Vector2> tail_pts;
	Vector2 tail_base;
	PackedVector2Array torso_poly, torso_inner;

	void update_pose(float dt);
	void solve_leg(Leg &leg);
	void update_tail(float dt);

	Vector2 spine_at(float s) const;
	Vector2 spine_normal(float s) const;
	Transform2D head_xform() const;

	void draw_shape(const PackedVector2Array &poly, const Color &fill, float outline = 2.2f);
	void draw_leg(const Leg &leg);
	void draw_torso();
	void draw_tail();
	void draw_mane();
	void draw_head();
};

} // namespace godot
