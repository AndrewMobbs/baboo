#include "leopard_rig.h"
#include "rig_util.h"

#include <godot_cpp/classes/geometry2d.hpp>
#include <godot_cpp/core/math.hpp>

#include <cmath>

using namespace godot;
using namespace godot::rig;

namespace {

// Palette: a rich golden leopard, white underneath, black rosettes with
// darker tawny centres.
const Color C_OUTLINE = hex(0x2a1b0f);
const Color C_FUR = hex(0xd9a253);
const Color C_FUR_SHADE = hex(0xb27b34);
const Color C_FUR_LIGHT = hex(0xedcd8e);
const Color C_FUR_FAR = hex(0xb4823f);
const Color C_FUR_FAR_SHADE = hex(0x8f632b);
const Color C_ROSE_IN = hex(0xc58a3e);   // inside a rosette: a shade darker than the coat
const Color C_WHITE = hex(0xf4eee2);     // belly, throat, muzzle, under the tail
const Color C_PALE = hex(0xeedcb4);      // lower flanks, inside of the legs
const Color C_SPOT = hex(0x1b120a);
const Color C_NOSE = hex(0x9a5a4a);      // pinkish-brown
const Color C_IRIS = hex(0xc2b448);      // yellow-green
const Color C_PUPIL = hex(0x120b05);
const Color C_MOUTH = hex(0x4e1a1a);
const Color C_FLESH = hex(0x8c3f3c);
const Color C_TONGUE = hex(0xc8716c);
const Color C_TOOTH = hex(0xf5eedc);
const Color C_EAR_BACK = hex(0x241810);
const Color C_EAR_IN = hex(0xeadbbd);

} // namespace

LeopardRig::LeopardRig() {
	CatShape &s = shape;
	s.scale = 0.8f;
	// low and long: short strong legs, a level back, the head carried low
	s.hip_y = -104.0f;
	s.sh_y = -102.0f;
	s.half_len = 86.0f;
	moves.set({ catpose::Gallop, catpose::HalfLen, 8.0f, pose::beat(0.30f) });
	moves.set({ catpose::Gallop, catpose::Arch, 10.0f, pose::beat(0.80f) });
	s.walk.stride = 140.0f;
	s.trot.stride = 235.0f;
	s.gallop.stride = 390.0f;
	s.walk.lift = 14.0f;
	s.trot.lift = 24.0f;
	s.gallop.lift = 44.0f;
	s.leg_k = 0.95f;
	s.fore_neutral = 80.0f;
	s.hind_neutral = -64.0f;
	s.limb_w = 0.95f;
	s.paw_k = 1.0f; // big paws
	s.top_rump = 30.0f;
	s.top_waist = 25.0f;
	s.top_chest = 32.0f;
	s.top_mid = 0.5f;
	s.bot_rump = 33.0f;
	s.bot_waist = 26.0f;
	s.bot_chest = 46.0f;
	s.bot_mid = 0.42f;
	s.bot_end = 46.0f;
	s.pouch = 4.0f; // the loose belly skin
	s.scap = 1.3f;  // shoulder blades that roll up through the back as it stalks
	s.lie_hip = Vector2(-78.0f, -40.0f);
	s.lie_sh = Vector2(70.0f, -58.0f);
	s.leap_y = -104.0f;
	s.leap_half = 90.0f;
	s.neck_off = Vector2(22.0f, -14.0f);
	s.head_off = Vector2(44.0f, 4.0f);
	// long, thick to the end
	s.tail_seg = 11.0f;
	s.tail_w0 = 7.5f;
	s.tail_w1 = 5.2f;
	s.tail_off = Vector2(-28.0f, -12.0f);

	s.turn_time = 0.24f;
	s.stance_w = 16.0f;

	look_c.outline = C_OUTLINE;
	look_c.fur = C_FUR;
	look_c.fur_shade = C_FUR_SHADE;
	look_c.fur_light = C_FUR_LIGHT;
	look_c.fur_far = C_FUR_FAR;
	look_c.fur_far_shade = C_FUR_FAR_SHADE;
	look_c.belly = C_WHITE;
	look_c.belly_mix = 0.06f;

	CatFace &f = face;
	f.skull_w = 22.5f;
	f.skull_top = -25.0f;
	f.skull_bot = 12.0f;
	f.nose_x = 41.0f;
	f.nose_y = -5.5f;
	f.nose_w = 5.4f;
	f.lip_y = 10.0f;
	f.muzzle_w = 11.0f;
	f.muzzle_base_w = 14.0f;
	f.eye = Vector2(14.0f, -11.5f);
	f.eye_w = 10.5f;
	f.ear = Vector2(-11.0f, -21.0f);
	f.ear_w = 18.5f;
	f.ear_r = 8.0f;
	f.chin = 7.5f;
	f.jaw_gape = 18.0f;
	f.lid = 0.25f;
	f.pale = C_PALE;
	f.spots = { { 8, -21, 0 }, { 10, -17.5f, 3.5f }, { 6, -20.5f, 7 }, { 8, -17.5f, 10 }, { 2, -18, 14 }, { 2, -12.5f, 18.5f }, { 0, -6, 19.5f }, { 4, -3, 16 }, { 2, 1, 19 }, { 5, 4.5f, 16 } };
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
	f.snarl_gape = 0.55f;

	CatProfile &p = f.side;
	p.ear = Vector2(-11, -22);
	p.ear_r = Vector2(8.0f, 8.5f);
	p.ear_in_r = Vector2(5, 6);
	p.hinge = Vector2(6, 9);
	p.palate = { { 9, 9 }, { 18, 9.5f }, { 28, 9.5f }, { 38, 7 } };
	p.gum = { { 9, 13 }, { 17, 13 }, { 25, 13 }, { 34, 13 } };
	p.tongue = { { 10, 13 }, { 16, 8.5f }, { 22, 7.5f }, { 28, 9 }, { 31, 12.5f }, { 24, 16 }, { 13, 16 } };
	p.tongue_root = Vector2(13, 11);
	p.tongue_tip = Vector2(26, 11);
	p.low_tooth = Vector2(30, 14);
	p.low_tooth_w = 1.9f;
	p.low_tooth_len = 6.0f;
	p.chin = { { 3, 10 }, { 17, 12 }, { 31, 11 }, { 34, 14 }, { 27, 19 }, { 13, 19 }, { 2, 14 } };
	// broad and domed, the muzzle deep and square-ish
	p.skull = { { -21, -2 }, { -18, -17 }, { -5, -25 }, { 10, -24 }, { 22, -18 }, { 31, -12 }, { 38, -8 }, { 41, -2 }, { 39, 5 }, { 32, 10 }, { 20, 12 },
		{ 6, 12 }, { -9, 12 }, { -19, 6 } };
	p.muzzle = { { 22, -4 }, { 33, -5 }, { 40, 0 }, { 37, 7 }, { 28, 10 }, { 18, 9 }, { 15, 3 } };
	p.under_eye = { { 5, -10 }, { 14, -12 }, { 20, -10 }, { 14, -7 }, { 6, -7 } };
	// small and close on the forehead, a line down the cheek
	p.spots = { { -3, -18 }, { 3, -21 }, { 9, -19 }, { -9, -13 }, { -2, -12 }, { 4, -15 }, { -14, -6 }, { -7, -5 }, { -15, 3 }, { -8, 4 }, { -1, 3 }, { 15, -18 } };
	p.spot_r = Vector2(1.4f, 0.6f);
	p.whisker_dots = { { 24, 0.5f }, { 27.5f, 0.8f }, { 31, 1.1f }, { 34.5f, 1.4f }, { 24, 3.5f }, { 27.5f, 3.8f }, { 31, 4.1f }, { 34.5f, 4.4f } };
	p.whisker_dot_r = 0.8f;
	p.whisker_dot = C_SPOT;
	p.nose = { { 33, -9 }, { 39, -8 }, { 42, -4 }, { 39, -1 }, { 34, -4 } };
	p.nose_line = 1.5f;
	p.philtrum = { { 40, -1 }, { 39, 4 }, { 36, 8 } };
	p.mouth = { { 37, 8 }, { 29, 10.5f }, { 17, 11 } };
	p.mouth_line = 1.8f;
	p.top_tooth = Vector2(31, 9.5f);
	p.top_tooth_w = 2.0f;
	p.top_tooth_len = 7.0f;
	p.whisker = Vector2(31, 2.5f);
	p.whisker_step = Vector2(1.5f, 1.8f);
	p.whisker_len = 20.0f;
	p.whisker_lift = 0.08f;
	p.whisker_alpha = 0.65f;
	p.eye = Vector2(14, -13);
	p.eye_shape = { { -5, 0 }, { -0.5f, -3.4f }, { 5, -0.6f }, { 0.5f, 2.6f } };
	p.pupil_r = 1.8f;
	p.lid = Vector2(3.4f, 6.0f);
	p.drowse = 0.15f;
	p.brow = { { -6, -4.5f }, { 1, -6 }, { 7, -3.5f } };
	p.brow_snarl = Vector2(1.5f, 2.0f);
	p.brow_line = 1.8f;
	p.nose_wrinkles = true;

	// thick and muscular
	neck = { Vector2(10, 4), Vector2(-8, 4), 27.0f, 19.0f, 2.0f, { 32, 24, 3, 6 }, C_WHITE, 7, 4, Vector2(0.04f, 0.13f), Vector2(21, 8), Vector2(2.0f, 0.8f),
		Vector2(13, 27), 2.8f };
	leg_coat = { Vector2(2.6f, 2.0f), Vector2(0.8f, 0.4f), Vector2(7.5f, 8.5f), 0.85f, 3.5f };
	ink = C_SPOT;
}

// A rosette: a broken ring of black blotches round a darker tawny centre.
void LeopardRig::rosette(Vector2 c, float r, float seed, const Color &ink, float squeeze) {
	spot(c, r * 0.72f * squeeze, C_ROSE_IN);
	const int n = 4 + (hash1(seed * 3.7f) > 0.5f ? 1 : 0);
	const float a0 = hash1(seed * 1.9f) * TAU;
	const int gap = (int)(hash1(seed * 5.3f) * n); // one blotch missing: the ring is open
	for (int i = 0; i < n; i++) {
		if (i == gap && n == 5) {
			continue;
		}
		float a = a0 + TAU * i / n + (hash1(seed + i * 2.1f) - 0.5f) * 0.5f;
		Vector2 p = c + Vector2(std::cos(a) * squeeze, std::sin(a)) * r;
		float len = r * (0.55f + 0.25f * hash1(seed * 7.0f + i));
		safe_fill(this, ellipse(p, len * 0.8f, r * 0.24f, a + PI * 0.5f, 10), ink);
	}
}

// Rosettes over the back and upper flanks, laid out along the spine so they
// move with the body; solid spots lower down, sparser on the white belly.
void LeopardRig::draw_torso_coat(const PackedVector2Array &poly, const std::vector<Vector2> &top, const std::vector<Vector2> &bot) {
	const int N = (int)top.size() - 1;
	auto at = [&](float s, float v) { return between(bot, top, s, v); };
	// pale lower flanks, blending to the white belly
	{
		PackedVector2Array pale;
		for (int i = 0; i <= N; i++) {
			pale.push_back(at((float)i / N, 0.28f));
		}
		for (int i = N; i >= 0; i--) {
			pale.push_back(at((float)i / N, -0.2f));
		}
		fill_clipped(this, pale, poly, Color(C_PALE, 0.7f));
	}
	const int cols = 8, rows = 4;
	for (int a = 0; a < cols; a++) {
		for (int b = 0; b < rows; b++) {
			float h = hash1(a * 31.7f + b * 7.3f);
			float s = (a + 0.5f + (b % 2) * 0.5f + (h - 0.5f) * 0.35f) / (cols + 0.5f);
			float v = 0.14f + b * 0.25f + (hash1(a * 3.1f + b * 17.9f) - 0.5f) * 0.06f;
			if (s < 0.03f || s > 0.97f || v > 0.95f) {
				continue;
			}
			Vector2 p = at(s, v);
			const float keep = coat_keep(hash1(a * 2.7f + b * 41.3f));
			if (keep < 0.15f || !inside(poly, p)) {
				continue;
			}
			if (v < 0.3f) {
				// lower flank and belly: solid spots
				if (h < 0.55f) {
					spot(p, (2.3f + 1.0f * h) * keep, C_SPOT);
				}
			} else if (s < 0.1f || s > 0.92f) {
				spot(p, (2.6f + 0.8f * h) * keep, C_SPOT); // rump and shoulder: smaller, solid
			} else {
				rosette(p, (6.2f + 1.4f * h) * keep, a * 13.0f + b * 3.0f, C_SPOT, lerpf(0.5f, 1.0f, body_len()));
			}
		}
	}
	// a line of small spots along the spine
	for (int i = 1; i < 12; i++) {
		float s = (i + 0.3f * hash1(i * 4.3f)) / 12.0f;
		Vector2 p = at(s, 0.93f);
		if (inside(poly, p)) {
			spot(p, 1.9f * coat_keep(hash1(i * 8.3f)), C_SPOT);
		}
	}
}

// Long, thick tail: spotted along its length, white underneath toward the
// end, the curled tip black above and white below.
void LeopardRig::draw_tail_end(const PackedVector2Array &poly) {
	const int n = (int)tail_pts.size();
	auto width = [&](float f) { return lerpf(shape.tail_w0, shape.tail_w1, f); };
	auto at = [this](float f) { return tail_at(f); };
	Geometry2D *geo = Geometry2D::get_singleton();
	auto clip_fill = [&](const PackedVector2Array &q, const Color &col) {
		fill_clipped(this, q, poly, col);
	};
	// the white underside from half way: on the side facing down
	{
		PackedVector2Array under;
		std::vector<Vector2> outer;
		const int m = 12;
		for (int i = 0; i <= m; i++) {
			float f = 0.5f + 0.5f * i / m;
			auto [p, tg] = at(Math::min(f, 0.999f));
			Vector2 nn(-tg.y, tg.x);
			if (nn.y < 0.0f) {
				nn = -nn;
			}
			under.push_back(p + nn * 0.5f);
			outer.push_back(p + nn * (width(f) + 4.0f));
		}
		for (int i = (int)outer.size() - 1; i >= 0; i--) {
			under.push_back(outer[i]);
		}
		clip_fill(under, C_WHITE);
	}
	// spots, alternating sides, larger near the root
	for (int i = 0; i < 13; i++) {
		float f = 0.05f + i * 0.062f;
		auto [p, tg] = at(f);
		Vector2 nn(-tg.y, tg.x);
		float side = (i % 2) ? 1.0f : -1.0f;
		Vector2 q = p + nn * side * width(f) * 0.35f;
		if (inside(poly, q)) {
			spot(q, 2.9f - 0.08f * i, C_SPOT);
		}
	}
	// black over the top of the tip
	{
		auto [p0, t0] = at(0.88f);
		auto [p1, t1] = at(0.999f);
		Vector2 n0(-t0.y, t0.x), n1(-t1.y, t1.x);
		if (n0.y > 0.0f) {
			n0 = -n0;
		}
		if (n1.y > 0.0f) {
			n1 = -n1;
		}
		PackedVector2Array q;
		q.push_back(p0 - n0 * 0.5f);
		q.push_back(p0 + n0 * (width(0.88f) + 4.0f));
		q.push_back(p1 + n1 * (width(1.0f) + 6.0f) + t1 * 6.0f);
		q.push_back(p1 - n1 * 1.0f + t1 * 6.0f);
		clip_fill(q, C_SPOT);
	}
	draw_closed(this, poly, C_OUTLINE, 2.2f);
}
