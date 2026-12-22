#include "lion_rig.h"
#include "rig_util.h"

#include <godot_cpp/classes/geometry2d.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/packed_color_array.hpp>

#include <cmath>

using namespace godot;
using namespace godot::rig;
using catrig::hash1;

namespace {

// Palette: tawny male lion with a dark Serengeti mane, cartoon-cel style.
const Color C_OUTLINE = hex(0x2b1c10);
const Color C_FUR = hex(0xc99a5a);
const Color C_FUR_SHADE = hex(0xa2763f);
const Color C_FUR_LIGHT = hex(0xe3c08a);
const Color C_FUR_FAR = hex(0xa67b44);
const Color C_FUR_FAR_SHADE = hex(0x85602f);
const Color C_BELLY = hex(0xe8cf9f);
const Color C_MANE_IN = hex(0xb57c3a);  // golden near the face
const Color C_MANE_MID = hex(0x7d4b22); // rich brown
const Color C_MANE_OUT = hex(0x3a2313); // near-black tips (darker manes: older, fitter males)
const Color C_RUFF = hex(0xd5a45e);     // lighter fringe framing the face
const Color C_MUZZLE = hex(0xf1e5c8);   // whisker pads, chin, under the eyes
const Color C_NOSE = hex(0x9a5446);
const Color C_NOSE_DARK = hex(0x3d2320);
const Color C_IRIS = hex(0xc8902a);
const Color C_PUPIL = hex(0x140c06);
const Color C_TEAR = hex(0x3c2717);     // dark line from the inner eye down the nose
const Color C_MOUTH = hex(0x4e1a1a);
const Color C_FLESH = hex(0x8c3f3c);  // lining of the mouth, in the light
const Color C_TONGUE = hex(0xc26b68);
const Color C_TOOTH = hex(0xf5eedc);
const Color C_TUFT = hex(0x2c1b0f);     // tail tuft, ear backs
const Color C_EAR_IN = hex(0xe2cba0);

} // namespace

LionRig::LionRig() {
	// CatShape defaults are the lion's proportions
	look_c.outline = C_OUTLINE;
	look_c.fur = C_FUR;
	look_c.fur_shade = C_FUR_SHADE;
	look_c.fur_light = C_FUR_LIGHT;
	look_c.fur_far = C_FUR_FAR;
	look_c.fur_far_shade = C_FUR_FAR_SHADE;
	look_c.belly = C_BELLY;
	look_c.belly_mix = 0.35f;
}

void LionRig::draw_tail_end(const PackedVector2Array &poly) {
	const int n = (int)tail_pts.size();
	// black tuft (hides the "spur" of fused end vertebrae)
	Vector2 tip = tail_pts[n - 1];
	Vector2 tg = (tail_pts[n - 1] - tail_pts[n - 3]).normalized();
	Vector2 nn(-tg.y, tg.x);
	PackedVector2Array tuft = catmull_closed({ tail_pts[n - 3] + nn * 4.5f, tip + nn * 9.0f, tip + tg * 16.0f + nn * 3.0f,
			tip + tg * 20.0f, tip + tg * 14.0f - nn * 6.0f, tip - nn * 8.0f, tail_pts[n - 3] - nn * 4.5f }, 3);
	draw_shape(tuft, C_TUFT, 1.8f);
	PackedVector2Array hl;
	hl.push_back(tip + nn * 4.0f);
	hl.push_back(tip + tg * 12.0f + nn * 2.0f);
	draw_polyline(hl, C_MANE_MID, 1.6f, true);
}

void LionRig::draw_front() {
	const Transform2D H = head_xform();
	// Blob control points: head-anchored around the crown and throat, shoulder-
	// anchored over the withers and chest; head-anchored ones carry the lag.
	auto Hp = [&](float x, float y, float lag) { return H.xform(Vector2(x, y)) + mane_lag * lag; };
	const float sw = 0.88f;
	Vector2 bn = spine_normal(sw);
	std::vector<Vector2> ctrl = {
		Hp(22, -30, 0.2f),                                           // forehead
		Hp(2, -46, 0.6f),                                            // crown
		Hp(-28, -46, 1.0f),                                          // behind the ears
		Hp(-50, -24, 1.2f),                                          // back of the head
		spine_at(sw - 0.06f) + bn * 32.0f + mane_lag * 0.8f,         // over the withers
		spine_at(sw - 0.08f) - bn * 8.0f + mane_lag * 0.5f,          // down the side of the shoulder
		shoulder + rot(Vector2(-8.0f, 42.0f), pitch) + mane_lag * 0.4f, // behind the top of the foreleg
		shoulder + rot(Vector2(34.0f, 58.0f), pitch) + mane_lag * 0.5f, // brisket fringe
		Hp(8, 54, 0.8f),                                             // throat
		Hp(32, 32, 0.4f),                                            // under the jaw
		Hp(34, 6, 0.0f),                                             // (behind the face)
		Hp(30, -14, 0.0f),
	};
	// Turning: from in front, a full ring round the face and down over the chest.
	const float ring = smoothstep(0.35f, 0.85f, yaw_head.s);
	const float side_on = std::abs(yaw_head.c);
	if (ring > 0.0f) {
		for (int i = 0; i < 12; i++) {
			const float a = (-75.0f - 30.0f * i) * PI / 180.0f; // the same way round as ctrl
			const Vector2 q(std::cos(a) * 51.0f, 4.0f + std::sin(a) * (std::sin(a) > 0.0f ? 72.0f : 52.0f));
			ctrl[i] = lerpv(ctrl[i], H.xform(q) + Vector2(mane_lag.x * side_on, mane_lag.y) * 0.6f, ring);
		}
	}
	PackedVector2Array base = catmull_closed(ctrl, 4);
	Vector2 centroid;
	for (int i = 0; i < base.size(); i++) {
		centroid += base[i];
	}
	centroid /= (float)base.size();
	const Transform2D Hinv = H.affine_inverse();
	const float run = gallop * amp;

	PackedVector2Array mane = base;
	std::vector<Vector2> tips;
	const int nb = base.size();
	for (int i = 0; i < nb; i++) {
		Vector2 p = base[i];
		Vector2 hl = Hinv.xform(p);
		const bool face_front = hl.x > 18.0f && hl.y < 36.0f;
		if (face_front && ring < 0.3f) {
			continue; // the face front: no tufts
		}
		Vector2 tg = (base[(i + 1) % nb] - base[(i - 1 + nb) % nb]).normalized();
		Vector2 nr(tg.y, -tg.x);
		if (nr.dot(p - centroid) < 0) {
			nr = -nr;
		}
		// locks hang back and down (and stream back at speed) rather than bristling out
		Vector2 fall = Vector2((-0.55f - run * 0.6f) * side_on, 0.65f).normalized();
		Vector2 dn = (nr + fall * 0.9f).normalized();
		Vector2 side(-dn.y, dn.x);
		float len = 12.0f + 7.0f * hash1((float)i + 0.5f);
		len *= 0.8f + 0.5f * smoothstep(-10.0f, 40.0f, (p - H.get_origin()).y); // longer lower down
		const float grow = face_front ? ring : 1.0f; // these come in as it turns
		len *= grow;
		Vector2 flow = mane_lag * 0.8f * (1.0f - ring) + Vector2(-run * 9.0f, 2.0f) + side * std::sin(t * 2.2f + i * 0.7f) * 1.2f;
		Vector2 tip = p + dn * len + flow + side * 2.5f * grow; // a slight curl
		PackedVector2Array tf;
		tf.push_back(p - side * 6.0f * grow - dn * 4.0f);
		tf.push_back(p - side * 6.5f * grow + dn * (len * 0.5f));
		tf.push_back(tip);
		tf.push_back(p + side * 5.0f * grow + dn * (len * 0.62f));
		tf.push_back(p + side * 6.0f * grow - dn * 4.0f);
		PackedVector2Array m = merge(mane, tf);
		if (m.size() > 2) {
			mane = m;
			tips.push_back(tip);
		}
	}
	// fill: golden near the face, rich brown, near-black at the outer tips
	const Vector2 face_c = H.xform(Vector2(20.0f * side_on, 2.0f));
	if (mane.size() > 2 && !Geometry2D::get_singleton()->triangulate_polygon(mane).is_empty()) {
		PackedColorArray cols;
		cols.resize(mane.size());
		for (int i = 0; i < mane.size(); i++) {
			float dd = mane[i].distance_to(face_c) * lerpf(1.0f, 1.25f, ring);
			Color c = C_MANE_IN.lerp(C_MANE_MID, smoothstep(30.0f, 75.0f, dd));
			c = c.lerp(C_MANE_OUT, smoothstep(65.0f, 115.0f, dd) * 0.85f);
			cols.set(i, c);
		}
		draw_polygon(mane, cols);
	}
	draw_cel(this, mane, Color(0.12f, 0.06f, 0.02f, 0.30f), Vector2(-4.0f, -10.0f));
	// strands following the flow
	for (size_t i = 0; i < tips.size(); i += 2) {
		Vector2 tp = tips[i];
		Vector2 d = (tp - centroid).normalized();
		PackedVector2Array l;
		l.push_back(tp - d * 26.0f);
		l.push_back(tp - d * 8.0f + Vector2(-run * 3.0f, 0));
		draw_polyline(l, Color(C_MANE_OUT, 0.55f), 1.8f, true);
	}
	PackedVector2Array closed = mane;
	if (closed.size() > 2) {
		closed.push_back(mane[0]);
		draw_polyline(closed, C_OUTLINE, 2.4f, true);
	}
}

void LionRig::draw_head() {
	const float side_on = std::abs(yaw_head.c);
	if (side_on < 0.86f) {
		draw_head_front(side_on, yaw_head.s);
		return;
	}
	draw_set_transform_matrix(head_xform());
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

	// Head-local: +x forward, origin mid-cranium. Long straight nose bridge to a
	// broad nose at x ~ 60; deep, square muzzle; small round ears in the mane.

	// face ruff: lighter fringe framing the face
	{
		std::vector<Vector2> rp = { P(28, -33), P(14, -40), P(-6, -38), P(-20, -24), P(-24, -2), P(-18, 22),
			P(-4, 38), P(14, 46), P(32, 40), P(40, 22), P(42, 0) };
		PackedVector2Array ruff = catmull_closed(rp, 4);
		PackedVector2Array tufted = ruff;
		for (int i = 0; i < ruff.size(); i += 3) {
			Vector2 p = ruff[i];
			if (p.x > 30.0f) {
				continue;
			}
			Vector2 nr = (p - P(10, 2)).normalized();
			Vector2 tg(-nr.y, nr.x);
			PackedVector2Array tf;
			tf.push_back(p - tg * 6.0f - nr * 3.0f);
			tf.push_back(p - tg * 3.0f + nr * 4.0f);
			tf.push_back(p + nr * (5.0f + 3.0f * hash1((float)i)) + Vector2(-2.5f, 1.5f));
			tf.push_back(p + tg * 6.0f - nr * 3.0f);
			PackedVector2Array m = merge(tufted, tf);
			if (m.size() > 2) {
				tufted = m;
			}
		}
		safe_fill(this, tufted, C_RUFF);
		draw_cel(this, tufted, C_MANE_IN, LIGHT);
		PackedVector2Array c = tufted;
		c.push_back(tufted[0]);
		draw_polyline(c, Color(C_OUTLINE, 0.7f), 1.6f, true);
	}

	// ears: small and round, dark-backed, half buried in the mane
	{
		float ef = ear_flick * std::sin(ear_flick * 18.0f) * 0.35f - yawn * 0.4f - snarl * 0.55f - crouch * 0.2f;
		Vector2 ec = P(-6, -36);
		draw_shape(ellipse(ec, 9.5f, 11.5f, -0.35f + ef, 18), C_TUFT, 2.0f);
		safe_fill(this, ellipse(ec + rot(P(2.5f, 1.5f), ef), 6.0f, 8.0f, -0.35f + ef, 14), C_EAR_IN);
	}

	// jaw: hinge behind the mouth corner; opens for the yawn
	const float jaw = Math::max(Math::max(yawn * 0.95f, snarl * 0.45f), pant * (0.17f + 0.06f * std::sin(t * 18.0f)));
	const Vector2 hinge = P(10, 12);
	auto J = [&](float x, float y) { return hinge + rot(P(x, y) - hinge, jaw); };
	const Color chin_col = C_MUZZLE.lerp(C_FUR, 0.35f);
	if (jaw > 0.02f) {
		// mouth interior, open to the air in front; tongue, lower canines
		draw_gape(this, { P(18, 12), P(32, 12), P(46, 12), P(60, 10) }, { J(18, 18), J(32, 18), J(44, 18), J(56, 18) }, C_MOUTH, C_FLESH, 0.8f, 1.15f);
		fill_graded(this, catmull_closed({ J(16, 18), J(27, 11), J(37, 9.5f), J(46, 12), J(50, 17), J(40, 22), J(24, 22) }, 3), J(24, 14), C_MOUTH, J(44, 14), C_TONGUE);
		for (int i = 0; i < 2; i++) {
			Vector2 b = J(52.0f - i * 6.0f, 18.5f);
			Vector2 u = rot(P(0, -1), jaw);
			PackedVector2Array tooth;
			tooth.push_back(b - rot(P(1, 0), jaw) * 2.6f);
			tooth.push_back(b + u * (9.0f - i * 3.0f) + rot(P(1, 0), jaw) * 0.6f);
			tooth.push_back(b + rot(P(1, 0), jaw) * 2.6f);
			draw_shape(tooth, C_TOOTH, 1.2f);
		}
	}
	// chin: a rounded, slightly paler lower jaw
	PackedVector2Array chin = catmull_closed({ J(8, 13), J(32, 16), J(52, 16), J(57, 20), J(51, 27), J(34, 29), J(14, 24) }, 3);
	draw_shape(chin, chin_col, 2.0f);

	// skull and face, in profile: crown, slight stop between the eyes, then a long
	// straight bridge to a broad nose; deep, square muzzle; heavy jowls
	PackedVector2Array face = catmull_closed({ P(-20, -18), P(-4, -31), P(14, -31), P(24, -27), P(36, -23), P(50, -19),
			P(60, -16), P(66, -10), P(66, -2), P(63, 6), P(57, 13), P(44, 16), P(30, 16), P(18, 18), P(2, 21), P(-14, 14), P(-23, 0) }, 4);
	safe_fill(this, face, C_FUR);
	draw_cel(this, face, C_FUR_SHADE, LIGHT);
	// whisker pad and the pale patch under the eye
	const Color pad_col = C_MUZZLE.lerp(C_FUR, 0.25f);
	PackedVector2Array pad = catmull_closed({ P(42, -6), P(56, -6), P(64, 0), P(61, 9), P(54, 14), P(42, 15), P(35, 8) }, 3);
	safe_fill(this, pad, pad_col);
	safe_fill(this, catmull_closed({ P(9, -14), P(19, -14), P(28, -11), P(21, -8), P(11, -9) }, 3), C_MUZZLE);
	// whisker spots and whiskers
	for (int r = 0; r < 3; r++) {
		for (int c = 0; c < 4; c++) {
			spot(P(44.0f + c * 4.2f + r * 1.5f, 1.0f + r * 3.4f), 0.95f, C_FUR_SHADE);
		}
	}
	for (int i = 0; i < 4; i++) {
		float a = 0.15f - 0.18f * i;
		Vector2 b = P(53.0f + i * 2.0f, 3.0f + i * 2.2f);
		line({ b, b + rot(P(28, 0), -a) + P(0, 4.0f + i * 2.0f) }, Color(1, 1, 1, 0.55f), 1.0f);
	}
	draw_outline_masked(this, face, {}, 2.2f, C_OUTLINE);
	// the long nose bridge
	line({ P(24, -26), P(38, -21.5f), P(52, -17.5f) }, C_FUR_LIGHT, 2.8f);
	// nose: broad pad with a darker leather edge
	PackedVector2Array nose = catmull_closed({ P(55, -17), P(63, -15), P(68, -9), P(66, -3), P(60, -4), P(56, -10) }, 3);
	draw_shape(nose, C_NOSE, 1.8f);
	line({ P(61, -4), P(66, -6) }, C_NOSE_DARK, 2.2f);
	line({ P(65, -2), P(64, 5), P(60, 10) }, C_OUTLINE, 1.6f); // philtrum to the lip
	if (jaw <= 0.02f) {
		line({ P(62, 8), P(56, 14), P(44, 16.5f), P(32, 15.5f) }, C_OUTLINE, 1.8f); // closed mouth
	} else {
		// upper canines, hanging from the lip
		for (int i = 0; i < 2; i++) {
			Vector2 b = P(54.0f - i * 6.0f, 13.5f);
			PackedVector2Array tooth;
			tooth.push_back(b + P(-2.6f, 0));
			tooth.push_back(b + P(0.4f, 10.0f - i * 3.0f) * Math::min(1.0f, jaw * 2.5f));
			tooth.push_back(b + P(2.6f, 0));
			draw_shape(tooth, C_TOOTH, 1.2f);
		}
	}

	// eye: almond, slanting down toward the nose; amber with a round pupil;
	// hooded by the brow; squeezed shut in a yawn
	{
		Vector2 ec = P(16, -19);
		PackedVector2Array eye = catmull_closed({ ec + P(-6.5f, -1.5f), ec + P(-1.5f, -4.8f), ec + P(6.5f, 1.0f), ec + P(1.0f, 3.6f) }, 5);
		safe_fill(this, eye, C_IRIS);
		// pupil forward and clear of the lid: looking ahead, not up
		Vector2 ic = ec + eye_look * 0.6f + P(2.4f, 1.3f);
		spot(ic, 2.5f, C_PUPIL);
		spot(ic + P(1.1f, -1.0f), 0.85f, Color(1, 1, 1, 0.9f));
		float lid = Math::clamp(0.32f + (blink > 0 ? std::sin(blink * PI) : 0.0f) * 0.9f + yawn * 0.9f + lie * 0.12f + snarl * 0.2f - look_up * 0.2f, 0.0f, 1.0f);
		// the lid line follows the eye's slant
		float l0 = ec.y - 4.8f + lid * 8.4f;
		auto lid_y = [&](float x) { return l0 + (x - ec.x) * 0.22f; };
		PackedVector2Array lp;
		for (int i = 0; i < eye.size(); i++) {
			lp.push_back(Vector2(eye[i].x, Math::min(eye[i].y, lid_y(eye[i].x))));
		}
		safe_fill(this, lp, C_FUR);
		line({ Vector2(ec.x - 6.5f, lid_y(ec.x - 6.5f)), Vector2(ec.x + 6.5f, lid_y(ec.x + 6.5f)) }, C_OUTLINE, 1.7f);
		PackedVector2Array ol = eye;
		ol.push_back(eye[0]);
		draw_polyline(ol, C_OUTLINE, 2.0f, true);
		// tear line from the inner corner down the side of the nose
		line({ ec + P(6.0f, 1.5f), ec + P(11.0f, 7.0f), ec + P(17.0f, 14.0f) }, C_TEAR, 1.8f);
		// heavy brow
		const float bl = snarl * 1.8f; // frown: the brow comes down
		PackedVector2Array brow = catmull_closed({ ec + P(-9, -6), ec + P(-2, -10.0f - yawn * 2.0f + bl), ec + P(8, -7.5f + bl),
				ec + P(10, -3.5f), ec + P(2, -5.5f), ec + P(-7, -3.5f) }, 3);
		safe_fill(this, brow, C_FUR_SHADE);
		line({ ec + P(-8, -4.0f), ec + P(2, -5.8f), ec + P(10, -3.0f) }, C_OUTLINE, 1.8f);
	}
	draw_set_transform_matrix(Transform2D());
}

// The head from in front (c = 0, s = 1) or part way round to it. Points are
// placed in depth (n: toward the viewer's side when seen side on) on the same
// skull as the profile, so the features slide round it as it turns.
void LionRig::draw_head_front(float c, float s) {
	draw_set_transform_matrix(head_xform());
	auto F = [c, s](float x, float y, float n) { return Vector2(x * c - n * s, y); };
	auto hull = [](std::initializer_list<Vector2> pts) {
		PackedVector2Array p;
		for (const Vector2 &v : pts) {
			p.push_back(v);
		}
		p = Geometry2D::get_singleton()->convex_hull(p);
		if (p.size() > 1) {
			p.remove_at(p.size() - 1); // convex_hull repeats the first point
		}
		return p;
	};
	auto line = [&](std::initializer_list<Vector2> pts, const Color &col, float w) {
		PackedVector2Array p;
		for (const Vector2 &v : pts) {
			p.push_back(v);
		}
		draw_polyline(p, col, w, true);
	};
	const Vector2 LIGHT(-2.0f * c, -6.0f);
	const float jaw = Math::max(Math::max(yawn * 0.95f, snarl * 0.45f), pant * (0.17f + 0.06f * std::sin(t * 18.0f)));

	// face ruff
	{
		const Vector2 rc(9.0f * c, 3.0f);
		PackedVector2Array ruff = ellipse(rc, 37.0f, 43.0f, 0.0f, 36);
		PackedVector2Array tufted = ruff;
		for (int i = 0; i < ruff.size(); i += 2) {
			const Vector2 p = ruff[i];
			const Vector2 nr = (p - rc).normalized();
			const Vector2 tg(-nr.y, nr.x);
			PackedVector2Array tf;
			tf.push_back(p - tg * 5.0f - nr * 3.0f);
			tf.push_back(p + nr * (6.0f + 3.0f * hash1((float)i)) + Vector2(-2.5f * c, 1.5f));
			tf.push_back(p + tg * 5.0f - nr * 3.0f);
			PackedVector2Array m = merge(tufted, tf);
			if (m.size() > 2) {
				tufted = m;
			}
		}
		draw_shape(tufted, C_RUFF, 0.0f);
		draw_cel(this, tufted, C_MANE_IN, LIGHT);
		PackedVector2Array closed = tufted;
		closed.push_back(tufted[0]);
		draw_polyline(closed, Color(C_OUTLINE, 0.7f), 1.6f, true);
	}

	// ears: the far one first
	for (float d : { -1.0f, 1.0f }) {
		const float flat = yawn * 0.4f + snarl * 0.55f + crouch * 0.2f;
		const Vector2 ec = F(-6.0f, -34.0f + 5.0f * flat, d * 26.0f);
		const float tilt = -d * (0.45f + flat) * s - 0.35f * c;
		draw_shape(ellipse(ec, 10.5f, 11.5f, tilt, 18), C_TUFT, 2.0f);
		safe_fill(this, ellipse(ec + Vector2(d * 1.5f * s + 2.0f * c, 2.0f), 6.8f, 8.0f, tilt, 14), C_EAR_IN);
	}

	// lower jaw, dropping open below the muzzle
	const float drop = 24.0f * std::sin(jaw);
	if (jaw > 0.02f) {
		const PackedVector2Array mouth = hull({ F(52, 8, 11), F(52, 8, -11), F(20, 12, 14), F(20, 12, -14), F(46, 17 + drop, 9), F(46, 17 + drop, -9) });
		draw_shape(mouth, C_MOUTH, 1.8f);
		safe_fill(this, ellipse(F(38, 17.0f + drop * 0.8f, 0), 7.0f, 2.0f + drop * 0.3f, 0.0f, 16), C_TONGUE);
	}
	const PackedVector2Array chin = catmull_closed({ F(40, 13 + drop, -14), F(43, 19 + drop, -12), F(46, 23.5f + drop, -5), F(46, 23.5f + drop, 5),
			F(43, 19 + drop, 12), F(40, 13 + drop, 14) }, 3);
	if (jaw > 0.02f) {
		for (float d : { -1.0f, 1.0f }) {
			PackedVector2Array tooth;
			const Vector2 b = F(52, 19.0f + drop, d * 6.5f);
			tooth.push_back(b + Vector2(-2.4f, 0.0f));
			tooth.push_back(b + Vector2(0.0f, -8.0f * Math::min(1.0f, jaw * 2.5f)));
			tooth.push_back(b + Vector2(2.4f, 0.0f));
			draw_shape(tooth, C_TOOTH, 1.1f);
		}
	}

	// skull, and the long muzzle standing out from it
	const float X = 1.5f * c;
	const PackedVector2Array skull = catmull_closed({ Vector2(X - 11, -31), Vector2(X + 11, -31), Vector2(X + 22, -25), Vector2(X + 26.5f, -11), Vector2(X + 25, 4),
			Vector2(X + 17, 16), Vector2(X + 7, 21), Vector2(X - 7, 21), Vector2(X - 17, 16), Vector2(X - 25, 4), Vector2(X - 26.5f, -11), Vector2(X - 22, -25) }, 4);
	const PackedVector2Array snout = hull({ F(18, -27, 7), F(18, -27, -7), F(56, -18, 8), F(56, -18, -8), F(65, -11, 7), F(65, -11, -7), F(62, 4, 13), F(62, 4, -13),
			F(56, 12, 13), F(56, 12, -13), F(30, 16, 16), F(30, 16, -16), F(28, 2, 16), F(28, 2, -16) });
	PackedVector2Array face = merge(skull, snout);
	draw_shape(chin, C_MUZZLE.lerp(C_FUR, 0.35f), 2.0f);
	safe_fill(this, face, C_FUR);
	draw_cel(this, face, C_FUR_SHADE, LIGHT);

	// the bridge of the nose, lit, between darker sides
	safe_fill(this, hull({ F(14, -28, 5), F(14, -28, -5), F(58, -14, 7.5f), F(58, -14, -7.5f) }), C_FUR_LIGHT.lerp(C_FUR, 0.35f));
	// how far a feature on side d of the face is turned to the viewer
	auto seen = [c, s](float d) { return clamp01(s * 0.9f + d * c * 0.6f); };

	// whisker pads
	const Color pad_col = C_MUZZLE.lerp(C_FUR, 0.25f);
	for (float d : { -1.0f, 1.0f }) {
		const float w = seen(d);
		if (w < 0.1f) {
			continue;
		}
		const Vector2 pc = F(57.0f, 4.5f, d * 7.0f);
		safe_fill(this, ellipse(pc, 4.0f + 5.0f * w, 8.6f, 0.0f, 20), pad_col);
		for (int r = 0; r < 3; r++) {
			for (int k = 0; k < 3; k++) {
				spot(pc + Vector2(-d * (k * 3.0f - 1.0f) * w, -1.5f + r * 3.0f), 0.85f, C_FUR_SHADE);
			}
		}
		for (int i = 0; i < 3; i++) {
			const Vector2 b = pc + Vector2(-d * 4.0f * w, i * 2.4f);
			line({ b, b + Vector2(-d * 27.0f * w, -3.0f + i * 5.0f) }, Color(1, 1, 1, 0.5f), 1.0f);
		}
	}
	{
		PackedVector2Array closed = face;
		closed.push_back(face[0]);
		draw_polyline(closed, C_OUTLINE, 2.2f, true);
	}

	// eyes
	for (float d : { -1.0f, 1.0f }) {
		const float w = seen(d);
		if (w < 0.4f) {
			continue; // round the far side of the bridge
		}
		const Vector2 ec = F(18.0f, -16.5f, d * 13.0f);
		// x: toward the nose
		auto E = [&](float x, float y) { return ec + Vector2(x * d * w, y); };
		safe_fill(this, catmull_closed({ E(-7, 3), E(0, 5), E(7, 5), E(5, 8.5f), E(-3, 8) }, 3), C_MUZZLE); // pale patch under it
		const PackedVector2Array eye = catmull_closed({ E(-6.8f, -2.0f), E(-1.0f, -5.0f), E(6.5f, 1.8f), E(0.5f, 3.6f) }, 5);
		safe_fill(this, eye, C_IRIS);
		const Vector2 ic = ec + Vector2(eye_look.x * 0.6f * c + 2.4f * c, 0.2f + eye_look.y * 0.5f);
		spot(ic, 2.5f, C_PUPIL);
		spot(ic + Vector2(1.0f, -1.1f), 0.85f, Color(1, 1, 1, 0.9f));
		const float lid = Math::clamp(0.3f + (blink > 0 ? std::sin(blink * PI) : 0.0f) * 0.9f + yawn * 0.9f + snarl * 0.2f, 0.0f, 1.0f);
		auto lid_y = [&](float x) { return ec.y - 5.0f + lid * 8.6f + (x - ec.x) * d * 0.3f; };
		PackedVector2Array lp;
		for (int i = 0; i < eye.size(); i++) {
			lp.push_back(Vector2(eye[i].x, Math::min(eye[i].y, lid_y(eye[i].x))));
		}
		safe_fill(this, lp, C_FUR);
		const Vector2 l0 = E(-6.8f, 0.0f), l1 = E(6.5f, 0.0f);
		line({ Vector2(l0.x, lid_y(l0.x)), Vector2(l1.x, lid_y(l1.x)) }, C_OUTLINE, 1.7f);
		PackedVector2Array ol = eye;
		ol.push_back(eye[0]);
		draw_polyline(ol, C_OUTLINE, 1.9f, true);
		line({ E(6.0f, 2.0f), F(34, -7, d * 9.0f), F(46, -1, d * 10.0f) }, C_TEAR, 1.7f); // tear line
		const float bl = snarl * 1.8f;
		safe_fill(this, catmull_closed({ E(-9, -5), E(-3, -9.5f + bl), E(6, -7.0f + bl), E(8, -2.5f), E(1, -5), E(-7, -3) }, 3), C_FUR_SHADE);
		line({ E(-8, -3.5f), E(0, -5.6f), E(8, -1.8f) }, C_OUTLINE, 1.8f);
	}

	// nose, and the lip below it
	draw_shape(catmull_closed({ F(60, -15, 8), F(60, -15, -8), F(66, -10, -8), F(67, -4, -2), F(67, -4, 2), F(66, -10, 8) }, 3), C_NOSE, 1.8f);
	for (float d : { -1.0f, 1.0f }) {
		if (seen(d) > 0.3f) {
			line({ F(66, -8.5f, d * 6.0f), F(67, -6.5f, d * 3.0f) }, C_NOSE_DARK, 2.0f);
		}
	}
	line({ F(67, -3, 0), F(65, 7, 0) }, C_OUTLINE, 1.6f);
	for (float d : { -1.0f, 1.0f }) {
		if (seen(d) > 0.3f) {
			line({ F(65, 7, 0), F(61, 12.5f, d * 5.0f), F(52, 13.5f, d * 11.0f), F(40, 11.5f, d * 15.0f) }, C_OUTLINE, 1.8f);
			if (jaw > 0.02f) {
				PackedVector2Array tooth;
				const Vector2 b = F(56, 12.5f, d * 7.5f);
				tooth.push_back(b + Vector2(-2.5f, 0.0f));
				tooth.push_back(b + Vector2(0.0f, 10.0f * Math::min(1.0f, jaw * 2.5f)));
				tooth.push_back(b + Vector2(2.5f, 0.0f));
				draw_shape(tooth, C_TOOTH, 1.2f);
			}
		}
	}
	draw_set_transform_matrix(Transform2D());
}
