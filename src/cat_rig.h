#pragma once

#include "pose_table.h"
#include "rig_util.h"

#include <godot_cpp/classes/image_texture.hpp>
#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>

#include <vector>

namespace godot {

class BigCat;
class DustFx;

// A gait: how far a stride goes, how much of it each foot is on the ground, how
// high feet lift, and when each comes down (0..1 through the stride: near hind,
// far hind, near fore, far fore).
struct CatGait {
	float stride, duty, lift;
	float foot[4];
};

// What the pose table (pose_table.h) is written in.
namespace catpose {
enum When {
	Always,
	Walk, Trot, Gallop, // weighted by speed; all 0 standing still
	Lean,     // -1..1 speeding up or slowing down
	Skid,
	Squash,   // landing (+) and taking off (-)
	Tilt,     // in the air: -1 rising .. 1 falling
	Breath,   // -1..1 in and out, at rest
	Heave,    // -1..1 the same, panting
	Crouch,   // stalking
	Coil,     // gathered to spring
	Startle,
	Fear,
	Lie,
	Yawn,
	LookUp,
	WHEN_COUNT
};
enum Part {
	HipY, ShoulderY, // down
	HalfLen,         // half the length from hips to shoulders
	Arch,            // of the back, up
	HeadX, HeadY,    // forward, down, from the shoulders
	HeadAngle,       // nose down (radians)
	PART_COUNT
};
} // namespace catpose

// Body proportions, in rig units (the lion's: ~120 px per metre). A species
// sets these (and `scale`) in its constructor; the defaults are the lion.
struct CatShape {
	float scale = 1.0f; // rig units -> world px
	// standing spine: hip and shoulder heights, half the hip-shoulder distance
	float hip_y = -112.0f, sh_y = -116.0f, half_len = 88.0f;
	// walk: lateral sequence (LH, LF, RH, RF); trot: diagonal pairs; gallop:
	// rotary (LH, RH, RF, LF), as cats gallop. In the walk and trot the near and
	// far feet have to be half a stride apart (update_turn swaps them).
	CatGait walk = { 150.0f, 0.68f, 16.0f, { 0.0f, 0.5f, 0.25f, 0.75f } };
	CatGait trot = { 250.0f, 0.45f, 26.0f, { 0.0f, 0.5f, 0.5f, 1.0f } };
	CatGait gallop = { 380.0f, 0.28f, 44.0f, { 0.0f, 0.1f, 0.62f, 0.52f } };
	// legs: lengths (and the offsets that scale with them) multiplied by leg_k
	float leg_k = 1.0f;
	float fore_neutral = 82.0f, hind_neutral = -66.0f;
	float limb_w = 1.0f, paw_k = 1.0f; // thickness of the limbs, size of the paws
	// torso half-depths above (top) and below (bot) the spine: rump, waist, chest
	float top_rump = 36.0f, top_waist = 29.0f, top_chest = 37.0f, top_mid = 0.5f;
	float bot_rump = 38.0f, bot_waist = 31.0f, bot_chest = 56.0f, bot_mid = 0.42f, bot_end = 54.0f;
	float pouch = 5.0f;   // belly pouch sag
	float scap = 1.0f;    // shoulder-blade bumps
	// poses
	Vector2 lie_hip = Vector2(-82.0f, -46.0f), lie_sh = Vector2(74.0f, -70.0f);
	float leap_y = -118.0f, leap_half = 91.0f;
	// head carriage: neck base from the shoulder, head from the neck base
	Vector2 neck_off = Vector2(24.0f, -20.0f), head_off = Vector2(44.0f, 0.0f);
	// tail
	float tail_seg = 9.0f, tail_w0 = 8.5f, tail_w1 = 3.6f;
	Vector2 tail_off = Vector2(-30.0f, -14.0f);
	// turning round, as a solid body (see project_pose)
	float turn_time = 0.28f; // the head's; the body follows a little behind
	float stance_w = 17.0f;  // half the width between the left and right legs
};

struct CatLook {
	Color outline, fur, fur_shade, fur_light, fur_far, fur_far_shade, belly;
	float belly_mix = 0.35f; // belly colour blended this far toward the fur
};

// Procedural, fully code-drawn big cat (same approach as BaboonRig): the
// shared skeleton, gaits, poses and body drawing. Species subclasses set the
// shape and palette and draw what is theirs (head, mane, coat, tail end).
//
// Gaits blend by speed: a lateral-sequence walk (with the shoulder blades
// rolling up through the back line on each step), a trot, and a rotary
// double-suspension gallop with spine flex. Head on springs; a J-curved tail.
// Poses: stand, sphinx lie-down, yawn, leap, skid, crouch (stalking), coiled
// (about to spring), snarl, pant, fear, turning round
// through facing the viewer (so draw_head() and draw_front() have to as well).
// Local frame: facing +x, ground contact at y = 0, in rig units.
class CatRig : public Node2D {
	GDCLASS(CatRig, Node2D)

public:
	CatRig();
	void set_body(BigCat *p_body) { body = p_body; }
	void _ready() override;
	void _process(double p_delta) override;
	void _draw() override;

protected:
	static void _bind_methods() {}

	struct Leg {
		bool fore = false;
		bool near_side = true;
		int foot = 0; // in CatGait::foot
		// solved each frame
		Vector2 root, joint, ankle, contact, tip;
		float stance = 0.0f; // 1 at mid-stance (weight on it) .. 0 in swing
	};

	CatShape shape;
	CatLook look_c;
	pose::Table moves; // how the body moves in each gait and pose; a cat can change rows

	BigCat *body = nullptr;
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
	float coil = 0.0f;      // gathered to spring
	float snarl = 0.0f;     // mouth open, lips back, ears flat
	float pant = 0.0f;      // tired: mouth open, flanks heaving
	float fear = 0.0f;      // ears flat, tail low, head down
	float look_up = 0.0f;   // 0..1 head raised toward prey above (in a tree)
	float climb = 0.0f;     // 0..1 turned up against a trunk
	float hang = 0.0f;      // 0..1 tail hanging straight down (lying up in a tree)
	float idle_time = 0.0f;
	Vector2 prev_vel;
	Vector2 accel_s;

	// springs
	float facing_vis = 1.0f;
	float squash = 0.0f, squash_v = 0.0f;
	float head_ang = 0.0f, head_ang_v = 0.0f;
	Vector2 head_pos, head_pos_v;

	// Turning: how far round each part is, -1 (left) .. 1 (right), 0 facing
	// the viewer. The head leads, then the shoulders, the hips and the tail.
	struct Yaw {
		float a = 1.0f;
		float c = 1.0f; // length left along x, in the local frame (< 0: ahead of the body, past the middle)
		float s = 0.0f; // 0 side on .. 1 facing the viewer
	};
	Yaw yaw_head, yaw_sh, yaw_hip, yaw_tail;
	float turn_face = 0.0f; // the body's 0 side on .. 1 facing the viewer
	Vector2 head_at;        // head_pos, as drawn
	rig::Spine side_spine;  // the spine side on
	bool head_init = false;
	Vector2 mane_lag, mane_lag_v; // fur that trails the head's motion
	float pouch = 0.0f, pouch_v = 0.0f;

	// tail
	static const int TAIL_N = 15;
	rig::TailSim<TAIL_N> tail;
	float flick_timer = 2.0f, flick = 0.0f;

	// face
	float blink_timer = 3.0f, blink = 0.0f;
	float ear_timer = 2.5f, ear_flick = 0.0f;
	float look = 0.0f; // head turn toward the look target (-up .. +down)
	Vector2 eye_look;

	int seen_jumps = 0, seen_lands = 0, seen_yawns = 0;
	int seen_stomps = 0;
	float startle = 0.0f;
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
	void update_turn(float dt);
	void project_pose();

	Vector2 spine_at(float s) const;
	Vector2 spine_normal(float s) const;
	Transform2D head_xform() const;

	void spot(Vector2 p_c, float p_r, const Color &p_color);
	Ref<ImageTexture> dot; // (spot)
	void draw_shape(const PackedVector2Array &poly, const Color &fill, float outline = 2.2f);
	void draw_leg(const Leg &leg);
	void draw_torso();
	void draw_tail();
	// A coat's markings run along the spine, so they'd crowd together as it
	// shortens: how much of the marking with hash h is left (1 side on).
	float body_len() const;
	float coat_keep(float h) const;

	// --- species hooks ---
	// coat markings over the filled torso (top/bot: the back and belly lines)
	virtual void draw_torso_coat(const PackedVector2Array &poly, const std::vector<Vector2> &top, const std::vector<Vector2> &bot) {}
	virtual void draw_leg_coat(const Leg &leg, const PackedVector2Array &limb) {}
	// after the tail body (its points are tail_pts): tuft, rings ...
	virtual void draw_tail_end(const PackedVector2Array &poly) {}
	// between the near legs and the head: the mane, or a neck
	virtual void draw_front() {}
	virtual void draw_head() {}
};

namespace catrig {
// smooth rump(a) -> waist(b) -> chest(c), with the waist at `mid`
float profile3(float s, float a, float b, float c, float mid);
} // namespace catrig

} // namespace godot
