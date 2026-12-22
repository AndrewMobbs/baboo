#include "leopard_rig.h"
#include "rig_util.h"

#include <godot_cpp/classes/geometry2d.hpp>
#include <godot_cpp/core/math.hpp>

#include <cmath>

using namespace godot;
using namespace godot::rig;
using catrig::hash1;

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
const Color C_SPOT_FAR = hex(0x1b120a, 0.85f);
const Color C_NOSE = hex(0x9a5a4a);      // pinkish-brown
const Color C_IRIS = hex(0xc2b448);      // yellow-green
const Color C_PUPIL = hex(0x120b05);
const Color C_MOUTH = hex(0x4e1a1a);
const Color C_FLESH = hex(0x8c3f3c);
const Color C_TONGUE = hex(0xc8716c);
const Color C_TOOTH = hex(0xf5eedc);
const Color C_EAR_BACK = hex(0x241810);
const Color C_EAR_IN = hex(0xeadbbd);

bool inside(const PackedVector2Array &poly, Vector2 p) {
	return poly.size() > 2 && Geometry2D::get_singleton()->is_point_in_polygon(p, poly);
}

} // namespace

LeopardRig::LeopardRig() {
	CatShape &s = shape;
	s.scale = 0.8f;
	// low and long: short strong legs, a level back, the head carried low
	s.hip_y = -104.0f;
	s.sh_y = -102.0f;
	s.half_len = 86.0f;
	s.gallop_stretch = 8.0f;
	s.gallop_arch = 10.0f;
	s.stride_walk = 140.0f;
	s.stride_trot = 235.0f;
	s.stride_gallop = 390.0f;
	s.lift_walk = 14.0f;
	s.lift_trot = 24.0f;
	s.lift_gallop = 44.0f;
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

	CatFace &f = face_c;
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
	auto at = [&](float s, float v) {
		float fi = Math::clamp(s, 0.0f, 1.0f) * N;
		int i0 = Math::min((int)fi, N - 1);
		float w = fi - i0;
		Vector2 tp = lerpv(top[i0], top[i0 + 1], w), bp = lerpv(bot[i0], bot[i0 + 1], w);
		return lerpv(bp, tp, v);
	};
	// pale lower flanks, blending to the white belly
	{
		PackedVector2Array pale;
		for (int i = 0; i <= N; i++) {
			pale.push_back(at((float)i / N, 0.28f));
		}
		for (int i = N; i >= 0; i--) {
			pale.push_back(at((float)i / N, -0.2f));
		}
		TypedArray<PackedVector2Array> r = Geometry2D::get_singleton()->intersect_polygons(pale, poly);
		for (int i = 0; i < r.size(); i++) {
			safe_fill(this, (PackedVector2Array)r[i], Color(C_PALE, 0.7f));
		}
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

// Solid spots down the legs, bigger on the thigh and shoulder, small at the paw.
void LeopardRig::draw_leg_coat(const Leg &leg, const PackedVector2Array &limb) {
	const Color c = leg.near_side ? C_SPOT : C_SPOT_FAR;
	struct Seg {
		Vector2 a, b;
		float r, u1;
	};
	const Seg segs[2] = { { leg.root, leg.joint, 2.6f, 1.0f }, { leg.joint, leg.ankle, 2.0f, 0.85f } };
	int k = leg.fore ? 0 : 500;
	for (const Seg &sg : segs) {
		Vector2 d = sg.b - sg.a;
		const float len = d.length();
		if (len < 1.0f) {
			continue;
		}
		Vector2 dir = d / len;
		Vector2 nr(-dir.y, dir.x);
		const float step = (&sg == &segs[0]) ? 7.5f : 8.5f; // denser over the shoulder and thigh
		int nu = Math::max(1, (int)(len * sg.u1 / step));
		for (int i = (&sg == &segs[0]) ? -2 : 0; i < nu; i++) {
			for (int j = -3; j <= 3; j++, k++) {
				float h = hash1(k * 4.1f + 0.7f);
				float u = (i + 0.5f + ((j & 1) ? 0.5f : 0.0f) + (h - 0.5f) * 0.4f) * step;
				Vector2 p = sg.a + dir * u + nr * ((j + (hash1(k * 9.7f) - 0.5f) * 0.5f) * step * 0.85f);
				if (inside(limb, p) && inside(limb, p + nr * 3.5f) && inside(limb, p - nr * 3.5f)) {
					float r = sg.r * (1.0f - 0.25f * u / len) * (0.8f + 0.4f * hash1(k * 1.3f));
					spot(p, r, c);
				}
			}
		}
	}
}

// Long, thick tail: spotted along its length, white underneath toward the
// end, the curled tip black above and white below.
void LeopardRig::draw_tail_end(const PackedVector2Array &poly) {
	const int n = (int)tail_pts.size();
	auto width = [&](float f) { return lerpf(shape.tail_w0, shape.tail_w1, f); };
	auto at = [&](float f) {
		float fi = f * (n - 1);
		int i0 = Math::min((int)fi, n - 2);
		float w = fi - i0;
		Vector2 p = lerpv(tail_pts[i0], tail_pts[i0 + 1], w);
		Vector2 tg = (tail_pts[i0 + 1] - tail_pts[i0]).normalized();
		return std::make_pair(p, tg);
	};
	Geometry2D *geo = Geometry2D::get_singleton();
	auto clip_fill = [&](const PackedVector2Array &q, const Color &col) {
		TypedArray<PackedVector2Array> r = geo->intersect_polygons(q, poly);
		for (int i = 0; i < r.size(); i++) {
			safe_fill(this, (PackedVector2Array)r[i], col);
		}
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
	PackedVector2Array closed = poly;
	closed.push_back(poly[0]);
	draw_polyline(closed, C_OUTLINE, 2.2f, true);
}

// A thick, muscular neck, white at the throat, spotted.
void LeopardRig::draw_front() {
	const Transform2D H = head_xform();
	// turning: the throat goes round to the front, and the neck behind the head
	const float face = smoothstep(0.55f, 0.95f, yaw_sh.s);
	Vector2 a = shoulder + rot(Vector2(10.0f * yaw_sh.c, 4.0f), pitch);
	Vector2 b = H.xform(Vector2(-8.0f * std::abs(yaw_head.c), 4.0f));
	PackedVector2Array neck = seg_poly(a, 27.0f, b, 19.0f, 2.0f, 2.0f);
	safe_fill(this, neck, C_FUR);
	draw_cel(this, neck, C_FUR_SHADE, Vector2(-3.0f, -8.0f));
	Vector2 d = (b - a).normalized();
	Vector2 dn(d.y, -d.x);
	if (dn.y < 0) {
		dn = -dn;
	}
	{
		PackedVector2Array th;
		th.push_back(a + dn * 32.0f - d * 4.0f);
		th.push_back(b + dn * 24.0f + d * 6.0f);
		th.push_back(b + dn * 3.0f + d * 6.0f);
		th.push_back(a + dn * 6.0f + d * 8.0f);
		TypedArray<PackedVector2Array> r = Geometry2D::get_singleton()->intersect_polygons(th, neck);
		for (int i = 0; i < r.size(); i++) {
			safe_fill(this, (PackedVector2Array)r[i], Color(C_WHITE, 1.0f - face));
		}
	}
	// (fewer as it shortens, so they don't crowd together)
	const float len = (b - a).length() / Math::max(1.0f, (shoulder0 + Vector2(10.0f, 4.0f)).distance_to(head_pos + Vector2(-7.0f, 3.0f)));
	for (int i = 0; i < 7; i++) {
		for (int j = 0; j < 4; j++) {
			float h = hash1(i * 3.3f + j * 11.1f);
			float u = 0.04f + (i + ((j & 1) ? 0.5f : 0.0f) + (h - 0.5f) * 0.4f) * 0.13f;
			Vector2 p = lerpv(a, b, u) - dn * (21.0f - j * 8.0f + (h - 0.5f) * 3.0f);
			if (u < 0.95f && inside(neck, p)) {
				const float hk = hash1(i * 6.1f + j * 2.9f) * 0.8f;
				spot(p, (2.0f + 0.8f * h) * (face > 0.0f ? smoothstep(hk, hk + 0.15f, len) : 1.0f), C_SPOT);
			}
		}
	}
	draw_chest_front(face, neck, a, 27.0f, Vector2(13.0f, 27.0f), C_WHITE, C_SPOT, 2.8f);
	draw_outline_masked(this, neck, { &torso_inner }, 2.2f, C_OUTLINE);
}

void LeopardRig::draw_head() {
	if (std::abs(yaw_head.c) < 0.86f) {
		draw_face_front(face_c, Math::max(Math::max(yawn * 0.9f, snarl * 0.55f), pant * (0.2f + 0.07f * std::sin(t * 20.0f))), std::abs(yaw_head.c), yaw_head.s);
		return;
	}
	draw_set_transform_matrix(head_xform());
	const float side_on = std::abs(yaw_head.c);
	// starting to turn: the muzzle shortens, the skull keeps its width
	auto P = [side_on](float x, float y) { return Vector2(x > 0.0f ? x * side_on : x, y); };
	auto line = [&](std::initializer_list<Vector2> pts, const Color &c, float w) {
		PackedVector2Array p;
		for (const Vector2 &v : pts) {
			p.push_back(v);
		}
		draw_polyline(p, c, w, true);
	};
	const Vector2 LIGHT(-2.0f, -6.0f);

	// Head-local: +x forward, origin mid-cranium. Broad and strong: a domed
	// skull, a deep muzzle to the nose at x ~ 40, a heavy jaw; small round
	// ears set back, black-backed.

	// ear: small, round, black at the back with a pale inside; flat when afraid
	// or snarling
	{
		float ef = ear_flick * std::sin(ear_flick * 18.0f) * 0.35f - yawn * 0.4f - snarl * 0.6f - fear * 0.7f - crouch * 0.2f;
		Vector2 ec = P(-11, -22);
		draw_shape(ellipse(ec, 8.0f, 8.5f, -0.4f + ef, 16), C_EAR_BACK, 1.8f);
		safe_fill(this, ellipse(ec + rot(P(2.0f, 1.5f), ef), 5.0f, 6.0f, -0.4f + ef, 12), C_EAR_IN);
	}

	// jaw: hinge behind the mouth corner; opens to snarl, pant or yawn
	const float jaw = Math::max(Math::max(yawn * 0.9f, snarl * 0.55f), pant * (0.2f + 0.07f * std::sin(t * 20.0f)));
	const Vector2 hinge = P(6, 9);
	auto J = [&](float x, float y) { return hinge + rot(P(x, y) - hinge, jaw); };
	if (jaw > 0.02f) {
		draw_gape(this, { P(9, 9), P(18, 9.5f), P(28, 9.5f), P(38, 7) }, { J(9, 13), J(17, 13), J(25, 13), J(34, 13) }, C_MOUTH, C_FLESH, 0.7f, 1.12f);
		fill_graded(this, catmull_closed({ J(10, 13), J(16, 8.5f), J(22, 7.5f), J(28, 9), J(31, 12.5f), J(24, 16), J(13, 16) }, 3), J(13, 11), C_MOUTH, J(26, 11), C_TONGUE);
		Vector2 b = J(30.0f, 14.0f);
		Vector2 u = rot(P(0, -1), jaw), r = rot(P(1, 0), jaw);
		PackedVector2Array tooth;
		tooth.push_back(b - r * 1.9f);
		tooth.push_back(b + u * 6.0f);
		tooth.push_back(b + r * 1.9f);
		draw_shape(tooth, C_TOOTH, 1.0f);
	}
	// chin and lower jaw: white, heavy
	PackedVector2Array chin = catmull_closed({ J(3, 10), J(17, 12), J(31, 11), J(34, 14), J(27, 19), J(13, 19), J(2, 14) }, 3);
	draw_shape(chin, C_WHITE, 1.8f);

	// skull and face: broad and domed, the muzzle deep and square-ish
	PackedVector2Array face = catmull_closed({ P(-21, -2), P(-18, -17), P(-5, -25), P(10, -24), P(22, -18), P(31, -12),
			P(38, -8), P(41, -2), P(39, 5), P(32, 10), P(20, 12), P(6, 12), P(-9, 12), P(-19, 6) }, 4);
	safe_fill(this, face, C_FUR);
	draw_cel(this, face, C_FUR_SHADE, LIGHT);
	// white whisker pad and the pale patch under the eye
	safe_fill(this, catmull_closed({ P(22, -4), P(33, -5), P(40, 0), P(37, 7), P(28, 10), P(18, 9), P(15, 3) }, 3), C_WHITE);
	safe_fill(this, catmull_closed({ P(5, -10), P(14, -12), P(20, -10), P(14, -7), P(6, -7) }, 3), C_PALE);
	// solid spots: small and close on the forehead, a line down the cheek
	const Vector2 fs[] = { P(-3, -18), P(3, -21), P(9, -19), P(-9, -13), P(-2, -12), P(4, -15), P(-14, -6), P(-7, -5), P(-15, 3),
		P(-8, 4), P(-1, 3), P(15, -18) };
	for (int i = 0; i < 12; i++) {
		spot(fs[i], 1.4f + 0.6f * hash1(i * 7.1f), C_SPOT);
	}
	// whisker-pad dots
	for (int r = 0; r < 2; r++) {
		for (int c = 0; c < 4; c++) {
			spot(P(24.0f + c * 3.5f, 0.5f + r * 3.0f + c * 0.3f), 0.8f, C_SPOT);
		}
	}
	draw_outline_masked(this, face, {}, 2.0f, C_OUTLINE);
	// nose: broad, pinkish-brown, dark-rimmed
	PackedVector2Array nose = catmull_closed({ P(33, -9), P(39, -8), P(42, -4), P(39, -1), P(34, -4) }, 3);
	draw_shape(nose, C_NOSE, 1.5f);
	line({ P(40, -1), P(39, 4), P(36, 8) }, C_OUTLINE, 1.4f);
	if (jaw <= 0.02f) {
		line({ P(37, 8), P(29, 10.5f), P(17, 11) }, C_OUTLINE, 1.8f);
	} else {
		PackedVector2Array tooth;
		tooth.push_back(P(29, 9.5f));
		tooth.push_back(P(31.0f, 9.5f + 7.0f * Math::min(1.0f, jaw * 2.5f)));
		tooth.push_back(P(33, 9.5f));
		draw_shape(tooth, C_TOOTH, 1.0f);
	}
	// whiskers: long and white
	for (int i = 0; i < 3; i++) {
		Vector2 b = P(31.0f + i * 1.5f, 2.5f + i * 1.8f);
		line({ b, b + rot(P(20, 0), 0.08f - 0.16f * i) + P(0, 2.0f + i) }, Color(1, 1, 1, 0.65f), 0.9f);
	}

	// eye: yellow-green, set forward, with a heavy brow
	{
		Vector2 ec = P(14, -13);
		PackedVector2Array eye = catmull_closed({ ec + P(-5.0f, 0.0f), ec + P(-0.5f, -3.4f), ec + P(5.0f, -0.6f), ec + P(0.5f, 2.6f) }, 5);
		safe_fill(this, eye, C_IRIS);
		Vector2 ic = ec + eye_look * 0.5f + P(1.6f, 0.4f);
		spot(ic, 1.8f, C_PUPIL);
		spot(ic + P(0.8f, -0.8f), 0.65f, Color(1, 1, 1, 0.9f));
		float lid = Math::clamp(0.25f + (blink > 0 ? std::sin(blink * PI) : 0.0f) * 0.9f + yawn * 0.9f + lie * 0.15f + snarl * 0.25f
						- look_up * 0.15f + fear * 0.1f,
				0.0f, 1.0f);
		float l0 = ec.y - 3.4f + lid * 6.0f;
		auto lid_y = [&](float x) { return l0 + (x - ec.x) * 0.15f; };
		PackedVector2Array lp;
		for (int i = 0; i < eye.size(); i++) {
			lp.push_back(Vector2(eye[i].x, Math::min(eye[i].y, lid_y(eye[i].x))));
		}
		safe_fill(this, lp, C_FUR);
		PackedVector2Array ol = eye;
		ol.push_back(eye[0]);
		draw_polyline(ol, C_OUTLINE, 1.9f, true);
		line({ ec + P(-6, -4.5f + snarl * 1.5f), ec + P(1, -6.0f + snarl * 2.0f), ec + P(7, -3.5f) }, C_OUTLINE, 1.8f);
		// snarl: the nose wrinkles
		if (snarl > 0.3f) {
			line({ P(26, -10), P(30, -12) }, Color(C_OUTLINE, snarl), 1.2f);
			line({ P(27, -7), P(31, -9) }, Color(C_OUTLINE, snarl), 1.2f);
		}
	}
	draw_set_transform_matrix(Transform2D());
}
