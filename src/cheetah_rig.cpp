#include "cheetah_rig.h"
#include "rig_util.h"

#include <godot_cpp/classes/geometry2d.hpp>
#include <godot_cpp/core/math.hpp>

#include <cmath>

using namespace godot;
using namespace godot::rig;
using catrig::hash1;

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
const Color C_SPOT_FAR = hex(0x1d140b, 0.85f);
const Color C_NOSE = hex(0x2a1d18);
const Color C_IRIS = hex(0xd39a2c);
const Color C_PUPIL = hex(0x140c06);
const Color C_MOUTH = hex(0x4e1a1a);
const Color C_FLESH = hex(0x8c3f3c);
const Color C_TONGUE = hex(0xc8716c);
const Color C_TOOTH = hex(0xf5eedc);
const Color C_EAR_BACK = hex(0x2a1c12);
const Color C_EAR_IN = hex(0xeadbbd);

// point in polygon, for keeping spots inside a shape
bool inside(const PackedVector2Array &poly, Vector2 p) {
	return poly.size() > 2 && Geometry2D::get_singleton()->is_point_in_polygon(p, poly);
}

} // namespace

CheetahRig::CheetahRig() {
	CatShape &s = shape;
	s.scale = 0.7f;
	// a level back, high on long legs; deep narrow chest, greyhound waist
	s.hip_y = -122.0f;
	s.sh_y = -126.0f;
	s.half_len = 76.0f;
	// the famous flexible spine: more flex than the lion, still little stretch
	s.gallop_stretch = 9.0f;
	s.gallop_arch = 15.0f;
	s.stride_walk = 150.0f;
	s.stride_trot = 250.0f;
	s.stride_gallop = 470.0f;
	s.lift_walk = 16.0f;
	s.lift_trot = 26.0f;
	s.lift_gallop = 52.0f;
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

	CatFace &f = face_c;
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
}

// Solid round spots, evenly spread (not rosettes), sparser on the pale belly.
// They are laid out in body coordinates (along the spine, belly to back), so
// they move with the body.
void CheetahRig::draw_torso_coat(const PackedVector2Array &poly, const std::vector<Vector2> &top, const std::vector<Vector2> &bot) {
	const int N = (int)top.size() - 1;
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
			float fi = s * N;
			int i0 = Math::min((int)fi, N - 1);
			float w = fi - i0;
			Vector2 tp = lerpv(top[i0], top[i0 + 1], w), bp = lerpv(bot[i0], bot[i0 + 1], w);
			Vector2 p = lerpv(bp, tp, v);
			float r = (v < 0.25f ? 2.0f : 2.4f) + 0.8f * hash1(a * 5.9f + b * 2.3f);
			r *= coat_keep(hash1(a * 2.7f + b * 41.3f));
			if (r > 0.3f && inside(poly, p)) {
				spot(p, r, C_SPOT);
			}
		}
	}
}

void CheetahRig::draw_leg_coat(const Leg &leg, const PackedVector2Array &limb) {
	const Color c = leg.near_side ? C_SPOT : C_SPOT_FAR;
	// Spots over the whole limb, shoulder and thigh included, smaller toward
	// the paw. Laid out in each bone's own frame so they move with it: rows
	// along the bone, staggered across it, kept inside the limb outline.
	struct Seg {
		Vector2 a, b;
		float r, u1;
	};
	const Seg segs[2] = { { leg.root, leg.joint, 2.4f, 1.0f }, { leg.joint, leg.ankle, 1.7f, 0.8f } };
	const float step = 7.5f;
	int k = leg.fore ? 0 : 500;
	for (const Seg &sg : segs) {
		Vector2 d = sg.b - sg.a;
		const float len = d.length();
		if (len < 1.0f) {
			continue;
		}
		Vector2 dir = d / len;
		Vector2 nr(-dir.y, dir.x);
		int nu = Math::max(1, (int)(len * sg.u1 / step));
		for (int i = (&sg == &segs[0]) ? -2 : 0; i < nu; i++) { // the root bulges behind the bone
			for (int j = -3; j <= 3; j++, k++) {
				float h = hash1(k * 4.1f + 0.7f);
				float u = (i + 0.5f + ((j & 1) ? 0.5f : 0.0f) + (h - 0.5f) * 0.4f) * step;
				Vector2 p = sg.a + dir * u + nr * ((j + (hash1(k * 9.7f) - 0.5f) * 0.5f) * step * 0.85f);
				// stay off the edge so the outline isn't nibbled
				if (inside(limb, p) && inside(limb, p + nr * 3.0f) && inside(limb, p - nr * 3.0f)) {
					float r = sg.r * (1.0f - 0.25f * u / len) * (0.85f + 0.3f * hash1(k * 1.3f));
					spot(p, r, c);
				}
			}
		}
	}
}

// Long tail: spotted near the root, then black rings, then a white tip.
void CheetahRig::draw_tail_end(const PackedVector2Array &poly) {
	const int n = (int)tail_pts.size();
	auto width = [&](float i) { return lerpf(shape.tail_w0, shape.tail_w1, i / (n - 1)); };
	auto at = [&](float f) { // point and tangent at a fraction along the tail
		float fi = f * (n - 1);
		int i0 = Math::min((int)fi, n - 2);
		float w = fi - i0;
		Vector2 p = lerpv(tail_pts[i0], tail_pts[i0 + 1], w);
		Vector2 tg = (tail_pts[i0 + 1] - tail_pts[i0]).normalized();
		return std::make_pair(p, tg);
	};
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
		TypedArray<PackedVector2Array> r = geo->intersect_polygons(q, poly);
		for (int i = 0; i < r.size(); i++) {
			safe_fill(this, (PackedVector2Array)r[i], col);
		}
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
	PackedVector2Array closed = poly;
	closed.push_back(poly[0]);
	draw_polyline(closed, C_OUTLINE, 2.2f, true);
}

// A slender neck from the shoulders to the small head, pale at the throat.
void CheetahRig::draw_front() {
	const Transform2D H = head_xform();
	// rooted low in the chest so it doesn't hump above the back line
	// turning: the throat goes round to the front, and the neck behind the head
	const float face = smoothstep(0.55f, 0.95f, yaw_sh.s);
	Vector2 a = shoulder + rot(Vector2(12.0f * yaw_sh.c, 6.0f), pitch);
	Vector2 b = H.xform(Vector2(-6.0f * std::abs(yaw_head.c), 3.0f));
	PackedVector2Array neck = seg_poly(a, 19.0f, b, 12.5f, 1.5f, 1.5f);
	safe_fill(this, neck, C_FUR);
	draw_cel(this, neck, C_FUR_SHADE, Vector2(-3.0f, -8.0f));
	Vector2 d = (b - a).normalized();
	Vector2 dn(d.y, -d.x); // toward the underside
	if (dn.y < 0) {
		dn = -dn;
	}
	// throat: white under the chin, cream down to the chest, on the lower
	// edge of the neck
	{
		PackedVector2Array th;
		th.push_back(a + dn * 26.0f - d * 4.0f);
		th.push_back(b + dn * 18.0f + d * 6.0f);
		th.push_back(b + dn * 3.0f + d * 6.0f);
		th.push_back(a + dn * 9.0f + d * 8.0f);
		TypedArray<PackedVector2Array> r = Geometry2D::get_singleton()->intersect_polygons(th, neck);
		for (int i = 0; i < r.size(); i++) {
			safe_fill(this, (PackedVector2Array)r[i], Color(C_CREAM, 1.0f - face));
		}
	}
	// (fewer as it shortens, so they don't crowd together)
	const float len = (b - a).length() / Math::max(1.0f, (shoulder0 + Vector2(12.0f, 6.0f)).distance_to(head_pos + Vector2(-7.0f, 3.0f)));
	// spots over the nape and the side of the neck, none on the throat
	for (int i = 0; i < 5; i++) {
		for (int j = 0; j < 3; j++) {
			float h = hash1(i * 3.3f + j * 11.1f);
			float u = 0.08f + (i + ((j & 1) ? 0.5f : 0.0f) + (h - 0.5f) * 0.4f) * 0.17f;
			Vector2 p = lerpv(a, b, u) - dn * (13.0f - j * 7.0f + (h - 0.5f) * 3.0f);
			if (u < 0.95f && inside(neck, p)) {
				const float hk = hash1(i * 6.1f + j * 2.9f) * 0.8f;
				spot(p, (1.9f + 0.6f * h) * (face > 0.0f ? smoothstep(hk, hk + 0.15f, len) : 1.0f), C_SPOT);
			}
		}
	}
	draw_chest_front(face, neck, a, 19.0f, Vector2(9.0f, 24.0f), C_CREAM, C_SPOT, 2.3f);
	draw_outline_masked(this, neck, { &torso_inner }, 2.2f, C_OUTLINE);
}

void CheetahRig::draw_head() {
	if (std::abs(yaw_head.c) < 0.86f) {
		draw_face_front(face_c, Math::max(Math::max(yawn * 0.9f, snarl * (0.5f + 0.35f * startle)), pant * (0.2f + 0.07f * std::sin(t * 20.0f))), std::abs(yaw_head.c), yaw_head.s);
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

	// Head-local: +x forward, origin mid-cranium. Small and round: a short
	// muzzle to the nose at x ~ 35, high-set eyes, small round ears set wide.

	// ear: small and rounded, black-backed with a tawny rim; flat when afraid
	// or snarling
	{
		float ef = ear_flick * std::sin(ear_flick * 18.0f) * 0.35f - yawn * 0.4f - snarl * 0.6f - fear * 0.7f - startle * 0.4f - crouch * 0.2f;
		Vector2 ec = P(-8, -19);
		draw_shape(ellipse(ec, 7.5f, 8.0f, -0.4f + ef, 16), C_EAR_BACK, 1.8f);
		safe_fill(this, ellipse(ec + rot(P(2.0f, 1.5f), ef), 4.5f, 5.5f, -0.4f + ef, 12), C_EAR_IN);
	}

	// jaw: hinge behind the mouth corner; opens to hiss, pant or yawn
	const float jaw = Math::max(Math::max(yawn * 0.9f, snarl * (0.5f + 0.35f * startle)), pant * (0.2f + 0.07f * std::sin(t * 20.0f)));
	const Vector2 hinge = P(6, 7);
	auto J = [&](float x, float y) { return hinge + rot(P(x, y) - hinge, jaw); };
	if (jaw > 0.02f) {
		draw_gape(this, { P(9, 7), P(17, 7.5f), P(25, 7.5f), P(33, 5) }, { J(9, 11), J(16, 11), J(23, 11), J(30, 11) }, C_MOUTH, C_FLESH, 0.7f, 1.12f);
		fill_graded(this, catmull_closed({ J(9, 11), J(15, 7), J(20, 6), J(25, 7.5f), J(27, 10.5f), J(21, 13), J(12, 13) }, 3), J(12, 9), C_MOUTH, J(23, 9), C_TONGUE);
		Vector2 b = J(26.0f, 12.0f);
		Vector2 u = rot(P(0, -1), jaw), r = rot(P(1, 0), jaw);
		PackedVector2Array tooth;
		tooth.push_back(b - r * 1.6f);
		tooth.push_back(b + u * 5.0f);
		tooth.push_back(b + r * 1.6f);
		draw_shape(tooth, C_TOOTH, 1.0f);
	}
	// chin and lower jaw: white
	PackedVector2Array chin = catmull_closed({ J(4, 8), J(16, 10), J(27, 9), J(30, 12), J(24, 16), J(12, 16), J(3, 12) }, 3);
	draw_shape(chin, C_WHITE, 1.8f);

	// skull and face: round, with a short, slightly domed muzzle
	PackedVector2Array face = catmull_closed({ P(-18, -3), P(-15, -15), P(-3, -22), P(11, -21), P(21, -16), P(28, -11),
			P(34, -7), P(36, -2), P(34, 4), P(28, 8), P(18, 10), P(6, 10), P(-7, 10), P(-16, 5) }, 4);
	safe_fill(this, face, C_FUR);
	draw_cel(this, face, C_FUR_SHADE, LIGHT);
	// white muzzle and cheek, and the pale patch under the eye
	safe_fill(this, catmull_closed({ P(19, -4), P(29, -5), P(35, 0), P(32, 6), P(24, 9), P(15, 8), P(12, 3) }, 3), C_WHITE);
	safe_fill(this, catmull_closed({ P(4, -9), P(12, -11), P(18, -9), P(12, -6), P(5, -6) }, 3), C_CREAM);
	// forehead spots: small, closely set
	const Vector2 fs[] = { P(-2, -15), P(4, -18), P(-8, -10), P(0, -9), P(-12, -2), P(-5, -3), P(7, -16), P(-10, 4), P(-3, 3) };
	for (int i = 0; i < 9; i++) {
		spot(fs[i], 1.5f + 0.5f * hash1(i * 7.1f), C_SPOT);
	}
	// whisker spots
	for (int c = 0; c < 3; c++) {
		spot(P(25.0f + c * 3.0f, 1.0f + c * 0.6f), 0.7f, C_FUR_SHADE);
	}
	draw_outline_masked(this, face, {}, 2.0f, C_OUTLINE);
	// nose: small and dark at the tip of the muzzle
	PackedVector2Array nose = catmull_closed({ P(30, -8), P(35, -7), P(37, -3), P(34, -1), P(30, -4) }, 3);
	draw_shape(nose, C_NOSE, 1.4f);
	line({ P(35, -1), P(34, 3), P(31, 6) }, C_OUTLINE, 1.4f); // philtrum to the lip
	if (jaw <= 0.02f) {
		line({ P(32, 6), P(26, 8.5f), P(16, 9) }, C_OUTLINE, 1.7f); // closed mouth, black-lipped
	} else {
		// upper canine
		PackedVector2Array tooth;
		tooth.push_back(P(26, 7.5f));
		tooth.push_back(P(27.5f, 7.5f + 6.0f * Math::min(1.0f, jaw * 2.5f)));
		tooth.push_back(P(29, 7.5f));
		draw_shape(tooth, C_TOOTH, 1.0f);
	}
	// whiskers: short and white
	for (int i = 0; i < 3; i++) {
		Vector2 b = P(28.0f + i * 1.5f, 2.0f + i * 1.6f);
		line({ b, b + rot(P(16, 0), 0.1f - 0.16f * i) + P(0, 2.0f + i) }, Color(1, 1, 1, 0.6f), 0.9f);
	}

	// eye: high-set, amber, ringed dark
	{
		Vector2 ec = P(12, -12);
		PackedVector2Array eye = catmull_closed({ ec + P(-5.0f, 0.0f), ec + P(-0.5f, -3.6f), ec + P(5.0f, -0.5f), ec + P(0.5f, 2.8f) }, 5);
		safe_fill(this, eye, C_IRIS);
		Vector2 ic = ec + eye_look * 0.5f + P(1.6f, 0.4f);
		spot(ic, 1.9f, C_PUPIL);
		spot(ic + P(0.8f, -0.8f), 0.65f, Color(1, 1, 1, 0.9f));
		float lid = Math::clamp(0.18f + (blink > 0 ? std::sin(blink * PI) : 0.0f) * 0.9f + yawn * 0.9f + lie * 0.1f + snarl * 0.25f
						- look_up * 0.15f + fear * 0.1f,
				0.0f, 1.0f);
		float l0 = ec.y - 3.6f + lid * 6.4f;
		auto lid_y = [&](float x) { return l0 + (x - ec.x) * 0.15f; };
		PackedVector2Array lp;
		for (int i = 0; i < eye.size(); i++) {
			lp.push_back(Vector2(eye[i].x, Math::min(eye[i].y, lid_y(eye[i].x))));
		}
		safe_fill(this, lp, C_FUR);
		PackedVector2Array ol = eye;
		ol.push_back(eye[0]);
		draw_polyline(ol, C_OUTLINE, 1.9f, true);
		// the tear mark: black, from the inner corner of the eye down the side
		// of the muzzle to the corner of the mouth
		line({ ec + P(4.5f, 0.5f), ec + P(7.5f, 6.0f), ec + P(9.0f, 12.0f), ec + P(8.5f, 19.5f) }, C_SPOT, 2.8f);
		// brow
		line({ ec + P(-5, -4.5f + snarl * 1.2f), ec + P(1, -5.5f + snarl * 1.5f), ec + P(6, -3.5f) }, C_OUTLINE, 1.5f);
	}
	draw_set_transform_matrix(Transform2D());
}
