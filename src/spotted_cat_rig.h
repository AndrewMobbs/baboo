#pragma once

#include "cat_rig.h"

#include <godot_cpp/variant/vector3.hpp>

#include <utility>

namespace godot {

// The head side on, head-local: +x forward, y down, origin mid-cranium.
struct CatProfile {
	typedef std::vector<Vector2> Line;
	Vector2 ear, ear_r, ear_in_r;
	Vector2 hinge;                    // of the jaw, behind the corner of the mouth
	Line palate, gum;                 // edges of the open mouth, back to front
	Line tongue;
	Vector2 tongue_root, tongue_tip;  // (its shading)
	Line chin, skull, muzzle, under_eye, nose;
	Line philtrum, mouth;             // nose to lip; the closed mouth
	Vector2 low_tooth;                // on the lower jaw ..
	float low_tooth_w, low_tooth_len; // .. its half width and length
	Vector2 top_tooth;
	float top_tooth_w, top_tooth_len;
	Line spots;
	Vector2 spot_r;                   // their size, and how much it varies
	Line whisker_dots;
	float whisker_dot_r;
	Color whisker_dot;
	Vector2 whisker, whisker_step;    // root of the first, and from each to the next
	float whisker_len, whisker_lift, whisker_alpha;
	Vector2 eye;
	Line eye_shape;                   // round `eye`, as are tear and brow
	float pupil_r;
	Vector2 lid;                      // height of the open lid, and how far it comes down
	float drowse;                     // lid lowered lying down
	Line tear;                        // the cheetah's tear mark
	Line brow;
	Vector2 brow_snarl;               // how far a snarl brings its first two points down
	bool nose_wrinkles = false;       // in a snarl
	float nose_line, mouth_line, brow_line; // outline widths
};

// The head of a cat without a mane, side on and from in front. The front is
// head-local like the profile, x forward; w: half widths across the face.
struct CatFace {
	CatProfile side;
	float skull_w, skull_top, skull_bot;
	float nose_x, nose_y, nose_w;           // tip of the nose
	float lip_y, muzzle_w, muzzle_base_w;   // bottom of the muzzle; its width at the front and at the face
	Vector2 eye;
	float eye_w;
	Vector2 ear;
	float ear_w, ear_r;
	float chin;                             // depth of the lower jaw below the lip
	float jaw_gape;                         // how far it drops
	float snarl_gape;                       // how wide a snarl opens it
	float lid;                              // of the eye covered at rest
	bool tear_mark = false;
	Color white, pale, spot, nose, iris, ear_back, ear_in, mouth, flesh, tongue, tooth, pupil;
	std::vector<Vector3> spots;             // x, y, distance from the middle (both sides)
};

// The neck, and the chest it runs into.
struct CatNeck {
	Vector2 root, head;           // from the shoulder; from the head's origin
	float root_r, head_r, swell;
	float throat[4];              // the pale throat, out from the middle of the neck: lower edge, then upper
	Color pale;                   // throat and bib
	int cols, rows;               // spots: along it, and down from the nape
	Vector2 spot_u, spot_v;       // the first, and the step to the next (u: 0..1 along, v: px from the middle)
	Vector2 spot_r;               // size, and how much it varies
	Vector2 bib;                  // from in front: half size ..
	float bib_spot_r;             // .. and the spots beside it
};

// Spots down the legs.
struct CatLegCoat {
	Vector2 r;     // size on the upper and lower leg ..
	Vector2 vary;  // .. times this much, plus up to this much more
	Vector2 step;  // spacing on the upper and lower leg
	float reach;   // how far down the lower leg they go (0..1)
	float edge;    // kept this far inside the outline
};

// A big cat with a spotted coat and no mane: the neck, head and legs, side on
// and turning through facing the viewer. Each cat gives their measurements,
// and draws its own flanks and tail.
class SpottedCatRig : public CatRig {
	GDCLASS(SpottedCatRig, CatRig)

protected:
	static void _bind_methods() {}

	CatFace face;
	CatNeck neck;
	CatLegCoat leg_coat;
	Color ink; // the spots

	void draw_leg_coat(const Leg &leg, const PackedVector2Array &limb) override;
	void draw_front() override;
	void draw_head() override;
	// a point a fraction of the way along the tail, and the direction there
	std::pair<Vector2, Vector2> tail_at(float f) const;

private:
	void draw_face_side(float jaw);
	void draw_face_front(float jaw, float c, float s); // c, s: the head's yaw, as in Yaw
	void draw_chest_front(float front, const PackedVector2Array &poly, Vector2 at);
};

} // namespace godot
