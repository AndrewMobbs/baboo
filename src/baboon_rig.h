#pragma once

#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>

#include <vector>

namespace godot {

class Baboon;

// Short-lived dust puffs, drawn in world space.
class DustFx : public Node2D {
	GDCLASS(DustFx, Node2D)
public:
	struct Puff {
		Vector2 pos, vel;
		float life, max_life, size;
	};
	Color color = Color(0.83f, 0.68f, 0.47f, 0.55f);
	void emit(Vector2 pos, Vector2 vel, float size, float life);
	void _process(double p_delta) override;
	void _draw() override;

protected:
	static void _bind_methods() {}

private:
	std::vector<Puff> puffs;
};

// Procedural, fully code-drawn cartoon olive baboon.
//
// Everything is computed per rendered frame from the body's physical state:
// a distance-driven gait cycle (trot -> gallop blend, no foot sliding),
// two-bone IK limbs, a spring-simulated tail, spring head with stabilisation,
// squash/stretch, sitting idle, blinking and simple expressions.
// Local frame: facing +x, ground contact at y = 0.
class BaboonRig : public Node2D {
	GDCLASS(BaboonRig, Node2D)

public:
	void set_body(Baboon *p_body) { body = p_body; }
	// the mouth in world space, following the drawn head (for eating fruit)
	Vector2 mouth_global() const;
	void _ready() override;
	void _process(double p_delta) override;
	void _draw() override;

protected:
	static void _bind_methods() {}

private:
	struct Leg {
		bool fore = false;
		bool near_side = true;
		float off_trot = 0.0f, off_gallop = 0.0f;
		// solved each frame
		Vector2 root, joint, wrist, contact, tip;
		float lift = 0.0f;
	};

	Baboon *body = nullptr;
	DustFx *dust = nullptr;

	// locomotion
	float t = 0.0f;
	float phase = 0.0f;
	float gait = 0.0f;   // 0 trot .. 1 gallop
	float trot_k = 0.0f; // 0 slow trot .. 1 full trot
	float stride_cur = 90.0f, duty_cur = 0.65f, lift_cur = 10.0f;
	float amp = 0.0f;    // locomotion amplitude
	float air = 0.0f;    // 0 grounded .. 1 airborne pose
	float vy_n = 0.0f;   // smoothed normalised vertical velocity (-1 rising .. 1 falling)
	float sit = 0.0f;
	float skid = 0.0f;
	float idle_time = 0.0f;
	// climbing: wallk blends the whole rig into a frame rotated onto the wall
	// (the wall becomes the "ground" the gait runs along)
	float wallk = 0.0f;
	int wall_side = 1;
	// ledge pull-up: pose anchored to the grabbed corner in world space
	float mantle_w = 0.0f;
	// swimming: body flat with the head out, dog-paddle legs
	float swimk = 0.0f, sinkk = 0.0f;
	float paddle = 0.0f; // paddle cycle 0..1
	float mk_up = 0.0f, mk_fwd = 0.0f; // progress up beside the edge, then over it
	Transform2D mantle_inv;            // world -> rig-local this frame
	float lean = 0.0f;
	Vector2 prev_vel;
	Vector2 accel_s;     // smoothed local acceleration

	// springs
	float facing_vis = 1.0f, facing_v = 0.0f;
	float squash = 0.0f, squash_v = 0.0f;
	float head_ang = 0.0f, head_ang_v = 0.0f;
	Vector2 head_pos, head_pos_v;
	bool head_init = false;

	// tail
	static const int TAIL_N = 13;
	float tail_a[TAIL_N];
	float tail_w[TAIL_N];
	bool tail_init = false;

	// face
	float blink_timer = 2.0f;
	float blink = 0.0f;
	float look_timer = 3.0f;
	float look_target = 0.0f, look = 0.0f;
	float mouth = 0.0f;
	float brow = 0.0f;
	float effort = 0.0f;
	float ear_twitch = 0.0f;
	// fierce display: hold envelope, paw raised / forward for the slap,
	// eyebrow flash, canine yawn, the gather before the lunge
	float dsp = 0.0f, slap_lift = 0.0f, slap_fwd = 0.0f, d_flash = 0.0f, d_yawn = 0.0f, d_gather = 0.0f;
	float disp_prev = -1.0f;

	// hit reaction: time since the last hit, the pain grimace, the cower after
	// the flinch, and a brief shudder
	float hurt_t = 10.0f, grim = 0.0f, cower = 0.0f, shudder = 0.0f;

	// alarm (a python spotted): how alert, time since it began, the brow flash
	// of each bark, and the head turned toward it
	float alert = 0.0f, alarm_t = 0.0f, bark_flash = 0.0f, alarm_pitch = 0.0f;
	int seen_jumps = 0, seen_lands = 0, seen_hurts = 0;
	float step_dust_phase = 0.0f;

	Leg legs[4];

	// computed pose for drawing
	Vector2 hip, shoulder, spine_ctrl, neck, tail_base;
	float pitch = 0.0f;
	float breathe = 0.0f;
	std::vector<Vector2> tail_pts;
	PackedVector2Array torso_inner; // torso shrunk a little; near-limb outlines are clipped by it
	PackedVector2Array neck_inner;  // likewise for the neck
	PackedVector2Array mane_inner;  // mane shrunk; the hood's back outline is clipped by it

	void update_pose(float dt);
	void solve_leg(Leg &leg, float dt);
	void update_tail(float dt);

	// drawing helpers
	void draw_shape(const PackedVector2Array &poly, const Color &fill, float outline = 2.0f);
	void draw_leg(const Leg &leg);
	void draw_torso();
	void draw_mane();
	void draw_tail();
	void draw_head();
	void draw_neck();
	void draw_cel(const PackedVector2Array &poly, const Color &shade, Vector2 light);
	// Outline of a closed polygon, omitting the parts inside any of the masks.
	void draw_outline_masked(const PackedVector2Array &poly, std::initializer_list<const PackedVector2Array *> masks, float width);
	Transform2D head_xform() const;
	Vector2 spine_at(float s) const;
	Vector2 spine_normal(float s) const;
};

} // namespace godot
