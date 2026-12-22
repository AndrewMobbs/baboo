#include "cheetah_rig.h"
#include "rig_util.h"

#include <godot_cpp/classes/geometry2d.hpp>
#include <godot_cpp/core/math.hpp>

#include <cmath>

using namespace godot;
using namespace godot::rig;

namespace {

// Palette: golden cheetah, cream underneath, solid black spots.
const Color C_OUTLINE = hex(0x2b1c10);
const Color C_FUR = hex(0xd6a75c);
const Color C_FUR_SHADE = hex(0xb0823d);
const Color C_FUR_LIGHT = hex(0xecd29a);
const Color C_FUR_FAR = hex(0xb78a45);
const Color C_FUR_FAR_SHADE = hex(0x93692f);
const Color C_CREAM = hex(0xf3ead6);  // belly, throat, inside of the legs
const Color C_WHITE = hex(0xf8f4ea);  // muzzle, chin, tail tip
const Color C_SPOT = hex(0x1d140b);
const Color C_NOSE = hex(0x2a1d18);
const Color C_IRIS = hex(0xd39a2c);
const Color C_PUPIL = hex(0x140c06);
const Color C_MOUTH = hex(0x4e1a1a);
const Color C_FLESH = hex(0x8c3f3c);
const Color C_TONGUE = hex(0xc8716c);
const Color C_TOOTH = hex(0xf5eedc);
const Color C_EAR_BACK = hex(0x2a1c12);
const Color C_EAR_IN = hex(0xeadbbd);

} // namespace

CheetahRig::CheetahRig() {
	CatShape &s = shape;
	s.scale = 0.7f;
	// a level back, high on long legs; deep narrow chest, greyhound waist
	s.hip_y = -122.0f;
	s.sh_y = -126.0f;
	s.half_len = 76.0f;
	// the famous flexible spine: more flex than the lion, still little stretch
	moves.set({ catpose::Gallop, catpose::HalfLen, 9.0f, pose::beat(0.30f) });
	moves.set({ catpose::Gallop, catpose::Arch, 15.0f, pose::beat(0.80f) });
	s.walk.stride = 150.0f;
	s.trot.stride = 250.0f;
	s.gallop.stride = 470.0f;
	s.walk.lift = 16.0f;
	s.trot.lift = 26.0f;
	s.gallop.lift = 52.0f;
	s.leg_k = 1.15f;
	s.fore_neutral = 74.0f;
	s.hind_neutral = -60.0f;
	s.limb_w = 0.6f;
	s.paw_k = 0.7f;
	s.top_rump = 22.0f;
	s.top_waist = 17.0f;
	s.top_chest = 24.0f;
	s.top_mid = 0.48f;
	s.bot_rump = 26.0f;
	s.bot_waist = 13.0f;
	s.bot_chest = 46.0f;
	s.bot_mid = 0.4f;
	s.bot_end = 42.0f;
	s.pouch = 1.5f;
	s.scap = 1.4f;
	s.lie_hip = Vector2(-70.0f, -40.0f);
	s.lie_sh = Vector2(62.0f, -62.0f);
	s.leap_y = -124.0f;
	s.leap_half = 82.0f;
	// small head on a slender neck, carried about level with the back
	s.neck_off = Vector2(20.0f, -12.0f);
	s.head_off = Vector2(40.0f, 6.0f);
	s.tail_seg = 10.0f;
	s.tail_w0 = 6.5f;
	s.tail_w1 = 3.8f;
	s.tail_off = Vector2(-22.0f, -10.0f);

	s.turn_time = 0.2f;
	s.stance_w = 11.0f;

	look_c.outline = C_OUTLINE;
	look_c.fur = C_FUR;
	look_c.fur_shade = C_FUR_SHADE;
	look_c.fur_light = C_FUR_LIGHT;
	look_c.fur_far = C_FUR_FAR;
	look_c.fur_far_shade = C_FUR_FAR_SHADE;
	look_c.belly = C_CREAM;
	look_c.belly_mix = 0.1f;

	CatFace &f = face;
	f.skull_w = 19.0f;
	f.skull_top = -22.0f;
	f.skull_bot = 10.0f;
	f.nose_x = 36.0f;
	f.nose_y = -5.0f;
	f.nose_w = 4.2f;
	f.lip_y = 8.0f;
	f.muzzle_w = 8.5f;
	f.muzzle_base_w = 11.0f;
	f.eye = Vector2(12.0f, -10.5f);
	f.eye_w = 9.0f;
	f.ear = Vector2(-8.0f, -18.0f);
	f.ear_w = 16.0f;
	f.ear_r = 7.5f;
	f.chin = 6.0f;
	f.jaw_gape = 15.0f;
	f.lid = 0.18f;
	f.tear_mark = true;
	f.pale = C_CREAM;
	f.spots = { { 6, -19, 0 }, { 8, -16, 4 }, { 4, -18.5f, 7.5f }, { 2, -15, 12 }, { 0, -9, 16 }, { 0, -3, 16.5f }, { 2, 3, 15 }, { 6, -1, 13 } };
	f.white = C_WHITE;
	f.spot = C_SPOT;
	f.nose = C_NOSE;
	f.iris = C_IRIS;
	f.ear_back = C_EAR_BACK;
	f.ear_in = C_EAR_IN;
	f.mouth = C_MOUTH;
	f.tongue = C_TONGUE;
	f.tooth = C_TOOTH;
	f.flesh = C_FLESH;
	f.pupil = C_PUPIL;
	f.snarl_gape = 0.5f;

	CatProfile &p = f.side;
	p.ear = Vector2(-8, -19);
	p.ear_r = Vector2(7.5f, 8.0f);
	p.ear_in_r = Vector2(4.5f, 5.5f);
	p.hinge = Vector2(6, 7);
	p.palate = { { 9, 7 }, { 17, 7.5f }, { 25, 7.5f }, { 33, 5 } };
	p.gum = { { 9, 11 }, { 16, 11 }, { 23, 11 }, { 30, 11 } };
	p.tongue = { { 9, 11 }, { 15, 7 }, { 20, 6 }, { 25, 7.5f }, { 27, 10.5f }, { 21, 13 }, { 12, 13 } };
	p.tongue_root = Vector2(12, 9);
	p.tongue_tip = Vector2(23, 9);
	p.low_tooth = Vector2(26, 12);
	p.low_tooth_w = 1.6f;
	p.low_tooth_len = 5.0f;
	p.chin = { { 4, 8 }, { 16, 10 }, { 27, 9 }, { 30, 12 }, { 24, 16 }, { 12, 16 }, { 3, 12 } };
	// round, with a short, slightly domed muzzle
	p.skull = { { -18, -3 }, { -15, -15 }, { -3, -22 }, { 11, -21 }, { 21, -16 }, { 28, -11 }, { 34, -7 }, { 36, -2 }, { 34, 4 }, { 28, 8 }, { 18, 10 },
		{ 6, 10 }, { -7, 10 }, { -16, 5 } };
	p.muzzle = { { 19, -4 }, { 29, -5 }, { 35, 0 }, { 32, 6 }, { 24, 9 }, { 15, 8 }, { 12, 3 } };
	p.under_eye = { { 4, -9 }, { 12, -11 }, { 18, -9 }, { 12, -6 }, { 5, -6 } };
	p.spots = { { -2, -15 }, { 4, -18 }, { -8, -10 }, { 0, -9 }, { -12, -2 }, { -5, -3 }, { 7, -16 }, { -10, 4 }, { -3, 3 } };
	p.spot_r = Vector2(1.5f, 0.5f);
	p.whisker_dots = { { 25, 1 }, { 28, 1.6f }, { 31, 2.2f } };
	p.whisker_dot_r = 0.7f;
	p.whisker_dot = C_FUR_SHADE;
	p.nose = { { 30, -8 }, { 35, -7 }, { 37, -3 }, { 34, -1 }, { 30, -4 } };
	p.nose_line = 1.4f;
	p.philtrum = { { 35, -1 }, { 34, 3 }, { 31, 6 } };
	p.mouth = { { 32, 6 }, { 26, 8.5f }, { 16, 9 } };
	p.mouth_line = 1.7f;
	p.top_tooth = Vector2(27.5f, 7.5f);
	p.top_tooth_w = 1.5f;
	p.top_tooth_len = 6.0f;
	p.whisker = Vector2(28, 2);
	p.whisker_step = Vector2(1.5f, 1.6f);
	p.whisker_len = 16.0f;
	p.whisker_lift = 0.1f;
	p.whisker_alpha = 0.6f;
	p.eye = Vector2(12, -12);
	p.eye_shape = { { -5, 0 }, { -0.5f, -3.6f }, { 5, -0.5f }, { 0.5f, 2.8f } };
	p.pupil_r = 1.9f;
	p.lid = Vector2(3.6f, 6.4f);
	p.drowse = 0.1f;
	// from the inner corner of the eye down the muzzle to the corner of the mouth
	p.tear = { { 4.5f, 0.5f }, { 7.5f, 6 }, { 9, 12 }, { 8.5f, 19.5f } };
	p.brow = { { -5, -4.5f }, { 1, -5.5f }, { 6, -3.5f } };
	p.brow_snarl = Vector2(1.2f, 1.5f);
	p.brow_line = 1.5f;

	// slender
	neck = { Vector2(12, 6), Vector2(-6, 3), 19.0f, 12.5f, 1.5f, { 26, 18, 3, 9 }, C_CREAM, 5, 3, Vector2(0.08f, 0.17f), Vector2(13, 7), Vector2(1.9f, 0.6f),
		Vector2(9, 24), 2.3f };
	leg_coat = { Vector2(2.4f, 1.7f), Vector2(0.85f, 0.3f), Vector2(7.5f, 7.5f), 0.8f, 3.0f };
	ink = C_SPOT;
}

// Solid round spots, evenly spread (not rosettes), sparser on the pale belly.
// They are laid out in body coordinates (along the spine, belly to back), so
// they move with the body.
void CheetahRig::draw_torso_coat(const PackedVector2Array &poly, const std::vector<Vector2> &top, const std::vector<Vector2> &bot) {
	// Spots about their own width apart, so the gold shows between them.
	const int cols = 16, rows = 6;
	for (int a = 0; a < cols; a++) {
		for (int b = 0; b < rows; b++) {
			float h = hash1(a * 31.7f + b * 7.3f);
			float s = (a + 0.5f + (b % 2) * 0.5f + (h - 0.5f) * 0.45f) / (cols + 0.5f);
			float v = 0.08f + b * 0.165f + (hash1(a * 3.1f + b * 17.9f) - 0.5f) * 0.08f;
			if (s < 0.02f || s > 0.98f || v > 0.95f) {
				continue;
			}
			if (v < 0.2f && h > 0.5f) {
				continue; // the belly is sparser
			}
			Vector2 p = between(bot, top, s, v);
			float r = (v < 0.25f ? 2.0f : 2.4f) + 0.8f * hash1(a * 5.9f + b * 2.3f);
			r *= coat_keep(hash1(a * 2.7f + b * 41.3f));
			if (r > 0.3f && inside(poly, p)) {
				spot(p, r, C_SPOT);
			}
		}
	}
}

// Long tail: spotted near the root, then black rings, then a white tip.
void CheetahRig::draw_tail_end(const PackedVector2Array &poly) {
	const int n = (int)tail_pts.size();
	auto width = [&](float i) { return lerpf(shape.tail_w0, shape.tail_w1, i / (n - 1)); };
	auto at = [this](float f) { return tail_at(f); };
	Geometry2D *geo = Geometry2D::get_singleton();
	auto band = [&](float f0, float f1, const Color &col) {
		auto [p0, t0] = at(f0);
		auto [p1, t1] = at(f1);
		Vector2 n0(-t0.y, t0.x), n1(-t1.y, t1.x);
		float w0 = width(f0 * (n - 1)) + 4.0f, w1 = width(f1 * (n - 1)) + 4.0f;
		PackedVector2Array q;
		q.push_back(p0 + n0 * w0);
		q.push_back(p1 + n1 * w1);
		q.push_back(p1 - n1 * w1);
		q.push_back(p0 - n0 * w0);
		fill_clipped(this, q, poly, col);
	};
	// spots along the first half, alternating sides
	for (int i = 0; i < 9; i++) {
		float f = 0.06f + i * 0.055f;
		auto [p, tg] = at(f);
		Vector2 nn(-tg.y, tg.x);
		spot(p + nn * ((i % 2) ? 2.0f : -2.0f), 2.4f, C_SPOT);
	}
	// rings, closer together toward the end
	const float rings[][2] = { { 0.58f, 0.63f }, { 0.69f, 0.74f }, { 0.78f, 0.83f }, { 0.86f, 0.905f } };
	for (const auto &rg : rings) {
		band(rg[0], rg[1], C_SPOT);
	}
	// white tip, a little bushy
	band(0.93f, 1.0f, C_WHITE);
	{
		Vector2 tip = tail_pts[n - 1];
		Vector2 tg = (tail_pts[n - 1] - tail_pts[n - 2]).normalized();
		Vector2 nn(-tg.y, tg.x);
		PackedVector2Array tuft = catmull_closed({ tip - tg * 6.0f + nn * 4.5f, tip + tg * 5.0f + nn * 3.5f, tip + tg * 8.0f,
				tip + tg * 5.0f - nn * 3.5f, tip - tg * 6.0f - nn * 4.5f }, 3);
		draw_shape(tuft, C_WHITE, 1.6f);
	}
	draw_closed(this, poly, C_OUTLINE, 2.2f);
}
