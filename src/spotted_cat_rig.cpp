#include "spotted_cat_rig.h"
#include "rig_util.h"

#include <godot_cpp/classes/geometry2d.hpp>
#include <godot_cpp/core/math.hpp>

#include <cmath>

using namespace godot;
using namespace godot::rig;

std::pair<Vector2, Vector2> SpottedCatRig::tail_at(float f) const {
	const int n = (int)tail_pts.size();
	const float fi = f * (n - 1);
	const int i = Math::min((int)fi, n - 2);
	return { lerpv(tail_pts[i], tail_pts[i + 1], fi - i), (tail_pts[i + 1] - tail_pts[i]).normalized() };
}

// Spots over the whole limb, shoulder and thigh included, smaller toward the
// paw. Laid out in each bone's own frame so they move with it: rows along the
// bone, staggered across it, kept inside the limb outline.
void SpottedCatRig::draw_leg_coat(const Leg &leg, const PackedVector2Array &limb) {
	const Color c = leg.near_side ? ink : Color(ink, 0.85f);
	int k = leg.fore ? 0 : 500;
	for (int bone = 0; bone < 2; bone++) {
		const Vector2 from = bone ? leg.joint : leg.root, to = bone ? leg.ankle : leg.joint;
		const float size = bone ? leg_coat.r.y : leg_coat.r.x, step = bone ? leg_coat.step.y : leg_coat.step.x;
		const Vector2 d = to - from;
		const float len = d.length();
		if (len < 1.0f) {
			continue;
		}
		const Vector2 along = d / len;
		const Vector2 nr(-along.y, along.x);
		const int nu = Math::max(1, (int)(len * (bone ? leg_coat.reach : 1.0f) / step));
		for (int i = bone ? 0 : -2; i < nu; i++) { // the root bulges behind the bone
			for (int j = -3; j <= 3; j++, k++) {
				const float h = hash1(k * 4.1f + 0.7f);
				const float u = (i + 0.5f + ((j & 1) ? 0.5f : 0.0f) + (h - 0.5f) * 0.4f) * step;
				const Vector2 p = from + along * u + nr * ((j + (hash1(k * 9.7f) - 0.5f) * 0.5f) * step * 0.85f);
				// stay off the edge so the outline isn't nibbled
				if (inside(limb, p) && inside(limb, p + nr * leg_coat.edge) && inside(limb, p - nr * leg_coat.edge)) {
					spot(p, size * (1.0f - 0.25f * u / len) * (leg_coat.vary.x + leg_coat.vary.y * hash1(k * 1.3f)), c);
				}
			}
		}
	}
}

// The neck, from low in the chest (so it doesn't hump above the back line) to
// the head: pale at the throat, spotted over the nape and side.
void SpottedCatRig::draw_front() {
	const CatNeck &k = neck;
	// turning: the throat goes round to the front, and the neck behind the head
	const float front = smoothstep(0.55f, 0.95f, yaw_sh.s);
	const Vector2 a = shoulder + rot(Vector2(k.root.x * yaw_sh.c, k.root.y), pitch);
	const Vector2 b = head_xform().xform(Vector2(k.head.x * std::abs(yaw_head.c), k.head.y));
	const PackedVector2Array poly = seg_poly(a, k.root_r, b, k.head_r, k.swell, k.swell);
	safe_fill(this, poly, look_c.fur);
	draw_cel(this, poly, look_c.fur_shade, Vector2(-3.0f, -8.0f));
	const Vector2 d = (b - a).normalized();
	Vector2 dn(d.y, -d.x); // toward the underside
	if (dn.y < 0) {
		dn = -dn;
	}
	PackedVector2Array throat;
	throat.push_back(a + dn * k.throat[0] - d * 4.0f);
	throat.push_back(b + dn * k.throat[1] + d * 6.0f);
	throat.push_back(b + dn * k.throat[2] + d * 6.0f);
	throat.push_back(a + dn * k.throat[3] + d * 8.0f);
	fill_clipped(this, throat, poly, Color(k.pale, 1.0f - front));
	// spots (fewer as it shortens, so they don't crowd together)
	const float len = (b - a).length() / Math::max(1.0f, (side_spine.shoulder + k.root).distance_to(head_pos + Vector2(-7.0f, 3.0f)));
	for (int i = 0; i < k.cols; i++) {
		for (int j = 0; j < k.rows; j++) {
			const float h = hash1(i * 3.3f + j * 11.1f);
			const float u = k.spot_u.x + (i + ((j & 1) ? 0.5f : 0.0f) + (h - 0.5f) * 0.4f) * k.spot_u.y;
			const Vector2 p = lerpv(a, b, u) - dn * (k.spot_v.x - j * k.spot_v.y + (h - 0.5f) * 3.0f);
			if (u < 0.95f && inside(poly, p)) {
				const float hk = hash1(i * 6.1f + j * 2.9f) * 0.8f;
				spot(p, (k.spot_r.x + k.spot_r.y * h) * (front > 0.0f ? smoothstep(hk, hk + 0.15f, len) : 1.0f), ink);
			}
		}
	}
	draw_chest_front(front, poly, a);
	draw_outline_masked(this, poly, { &torso_inner }, 2.2f, look_c.outline);
}

void SpottedCatRig::draw_head() {
	const float jaw = Math::max(Math::max(yawn * 0.9f, snarl * (face.snarl_gape + 0.35f * startle)), pant * (0.2f + 0.07f * std::sin(t * 20.0f)));
	if (std::abs(yaw_head.c) < 0.86f) {
		draw_face_front(jaw, std::abs(yaw_head.c), yaw_head.s);
	} else {
		draw_face_side(jaw);
	}
}

void SpottedCatRig::draw_face_side(float jaw) {
	const CatProfile &f = face.side;
	const Color &out = look_c.outline;
	typedef std::vector<Vector2> Line;
	draw_set_transform_matrix(head_xform());
	const float side_on = std::abs(yaw_head.c);
	// P: a point on the skull (starting to turn, the muzzle shortens and the
	// skull keeps its width). J: a point on the lower jaw.
	auto P = [side_on](Vector2 p) { return Vector2(p.x > 0.0f ? p.x * side_on : p.x, p.y); };
	const Vector2 hinge = P(f.hinge);
	auto J = [&](Vector2 p) { return hinge + rot(P(p) - hinge, jaw); };
	auto each = [](const Line &pts, auto fn) {
		Line r;
		for (const Vector2 &p : pts) {
			r.push_back(fn(p));
		}
		return r;
	};
	auto line = [&](const Line &pts, const Color &c, float w) {
		PackedVector2Array p;
		for (const Vector2 &v : pts) {
			p.push_back(v);
		}
		draw_polyline(p, c, w, true);
	};

	// ear: small, round and black-backed; flat when afraid or snarling
	{
		const float ef = ear_flick * std::sin(ear_flick * 18.0f) * 0.35f - yawn * 0.4f - snarl * 0.6f - fear * 0.7f - startle * 0.4f - crouch * 0.2f;
		const Vector2 ec = P(f.ear);
		draw_shape(ellipse(ec, f.ear_r.x, f.ear_r.y, -0.4f + ef, 16), face.ear_back, 1.8f);
		safe_fill(this, ellipse(ec + rot(P(Vector2(2.0f, 1.5f)), ef), f.ear_in_r.x, f.ear_in_r.y, -0.4f + ef, 12), face.ear_in);
	}

	// mouth and lower jaw
	if (jaw > 0.02f) {
		draw_gape(this, each(f.palate, P), each(f.gum, J), face.mouth, face.flesh, 0.7f, 1.12f);
		fill_graded(this, catmull_closed(each(f.tongue, J), 3), J(f.tongue_root), face.mouth, J(f.tongue_tip), face.tongue);
		const Vector2 b = J(f.low_tooth), u = rot(P(Vector2(0, -1)), jaw), r = rot(P(Vector2(1, 0)), jaw);
		draw_shape(tri(b - r * f.low_tooth_w, b + u * f.low_tooth_len, b + r * f.low_tooth_w), face.tooth, 1.0f);
	}
	draw_shape(catmull_closed(each(f.chin, J), 3), face.white, 1.8f);

	// skull and face
	const PackedVector2Array skull = catmull_closed(each(f.skull, P), 4);
	safe_fill(this, skull, look_c.fur);
	draw_cel(this, skull, look_c.fur_shade, Vector2(-2.0f, -6.0f));
	safe_fill(this, catmull_closed(each(f.muzzle, P), 3), face.white);
	safe_fill(this, catmull_closed(each(f.under_eye, P), 3), face.pale);
	for (size_t i = 0; i < f.spots.size(); i++) {
		spot(P(f.spots[i]), f.spot_r.x + f.spot_r.y * hash1(i * 7.1f), face.spot);
	}
	for (const Vector2 &p : f.whisker_dots) {
		spot(P(p), f.whisker_dot_r, f.whisker_dot);
	}
	draw_outline_masked(this, skull, {}, 2.0f, out);
	draw_shape(catmull_closed(each(f.nose, P), 3), face.nose, f.nose_line);
	line(each(f.philtrum, P), out, 1.4f);
	if (jaw <= 0.02f) {
		line(each(f.mouth, P), out, f.mouth_line);
	} else {
		const Vector2 b = f.top_tooth, w(f.top_tooth_w, 0.0f);
		draw_shape(tri(P(b - w), P(b + Vector2(0.0f, f.top_tooth_len * Math::min(1.0f, jaw * 2.5f))), P(b + w)), face.tooth, 1.0f);
	}
	for (int i = 0; i < 3; i++) {
		const Vector2 b = P(f.whisker + f.whisker_step * i);
		line({ b, b + rot(P(Vector2(f.whisker_len, 0)), f.whisker_lift - 0.16f * i) + Vector2(0, 2.0f + i) }, Color(1, 1, 1, f.whisker_alpha), 0.9f);
	}

	// eye
	const Vector2 ec = P(f.eye);
	auto by = [&](Vector2 p) { return ec + P(p); };
	const PackedVector2Array eye = catmull_closed(each(f.eye_shape, by), 5);
	safe_fill(this, eye, face.iris);
	const Vector2 ic = ec + eye_look * 0.5f + P(Vector2(1.6f, 0.4f));
	spot(ic, f.pupil_r, face.pupil);
	spot(ic + P(Vector2(0.8f, -0.8f)), 0.65f, Color(1, 1, 1, 0.9f));
	const float lid = Math::clamp(face.lid + (blink > 0 ? std::sin(blink * PI) : 0.0f) * 0.9f + yawn * 0.9f + lie * f.drowse + snarl * 0.25f
					- look_up * 0.15f + fear * 0.1f,
			0.0f, 1.0f);
	PackedVector2Array shut;
	for (int i = 0; i < eye.size(); i++) {
		shut.push_back(Vector2(eye[i].x, Math::min(eye[i].y, ec.y - f.lid.x + lid * f.lid.y + (eye[i].x - ec.x) * 0.15f)));
	}
	safe_fill(this, shut, look_c.fur);
	draw_closed(this, eye, out, 1.9f);
	if (!f.tear.empty()) {
		line(each(f.tear, by), face.spot, 2.8f);
	}
	Line brow = f.brow;
	brow[0].y += snarl * f.brow_snarl.x;
	brow[1].y += snarl * f.brow_snarl.y;
	line(each(brow, by), out, f.brow_line);
	if (f.nose_wrinkles && snarl > 0.3f) {
		line({ P(Vector2(26, -10)), P(Vector2(30, -12)) }, Color(out, snarl), 1.2f);
		line({ P(Vector2(27, -7)), P(Vector2(31, -9)) }, Color(out, snarl), 1.2f);
	}
	draw_set_transform_matrix(Transform2D());
}

// The neck (`poly`, round `at`) and chest from in front: a pale bib down the middle,
// spotted either side.
void SpottedCatRig::draw_chest_front(float front, const PackedVector2Array &poly, Vector2 at) {
	if (front <= 0.0f || torso_poly.size() < 3) {
		return;
	}
	Geometry2D *geo = Geometry2D::get_singleton();
	// on the front of the chest, coming round into view with it
	const Vector2 c = shoulder + Vector2(neck.bib.y * yaw_sh.c, neck.bib.y * 0.75f);
	fill_clipped(this, ellipse(c, neck.bib.x * lerpf(0.6f, 1.0f, yaw_sh.s), neck.bib.y), merge(torso_inner, poly), Color(neck.pale, front));
	for (int i = 0; i < 7; i++) {
		for (float d : { -1.0f, 1.0f }) {
			for (int k = 0; k < 2; k++) {
				const float h = hash1(i * 5.1f + k * 13.7f + d);
				const Vector2 p = c + Vector2(d * (neck.bib.x + 4.5f + k * 7.5f + 2.0f * h), (i - 3.2f + 0.5f * k + 0.4f * h) * 7.5f);
				if (geo->is_point_in_polygon(p, torso_inner) && !geo->is_point_in_polygon(p, poly)) {
					spot(p, neck.bib_spot_r * (0.8f + 0.4f * h) * front, ink);
				}
			}
		}
	}
	for (int i = 0; i < 6; i++) { // round the neck, clear of the throat
		for (float d : { -1.0f, 1.0f }) {
			const float h = hash1(i * 9.1f + d);
			const float a = (-75.0f + 22.0f * i) * PI / 180.0f;
			const Vector2 p = at + Vector2(d * std::cos(a), std::sin(a)) * neck.root_r * ((i % 2) ? 0.55f : 0.82f);
			if (std::abs(p.x - c.x) > neck.bib.x || p.y < c.y - neck.bib.y) {
				spot(p, neck.bib_spot_r * (0.75f + 0.4f * h) * front, ink);
			}
		}
	}
}

// A head from in front (c = 0, s = 1) or part way round to it. Points are
// placed in depth (n: toward the viewer's side when seen side on) on the same
// skull as the profile, so the features slide round it as it turns.
void SpottedCatRig::draw_face_front(float jaw, float c, float s) {
	const CatFace &f = face;
	draw_set_transform_matrix(head_xform());
	auto F = [c, s](float x, float y, float n) { return Vector2(x * c - n * s, y); };
	auto line = [this](std::initializer_list<Vector2> pts, const Color &col, float w) { stroke(this, pts, col, w); };
	// how far a feature on side d of the face is turned to the viewer
	auto seen = [c, s](float d) { return clamp01(s * 0.9f + d * c * 0.6f); };
	const Color &out = look_c.outline, &fur = look_c.fur;
	const float W = f.skull_w, T = f.skull_top, B = f.skull_bot;
	const float nx = f.nose_x, ny = f.nose_y, ly = f.lip_y, mw = f.muzzle_w, bw = f.muzzle_base_w;

	// ears: the far one first
	for (float d : { -1.0f, 1.0f }) {
		const float flat = Math::min(1.0f, yawn * 0.4f + snarl * 0.6f + fear * 0.7f + startle * 0.4f + crouch * 0.2f);
		const Vector2 ec = F(f.ear.x, f.ear.y + 5.0f * flat, d * (f.ear_w + 2.0f * flat));
		const float tilt = -d * (0.45f + 0.7f * flat) * s - 0.4f * c;
		draw_shape(ellipse(ec, f.ear_r, f.ear_r * 1.08f, tilt, 16), f.ear_back, 1.8f);
		safe_fill(this, ellipse(ec + Vector2(d * s + 1.5f * c, 1.5f), f.ear_r * 0.62f, f.ear_r * 0.72f, tilt, 12), f.ear_in);
	}

	// mouth and lower jaw
	const float drop = f.jaw_gape * std::sin(jaw);
	const float jx = nx - 10.0f, jw = mw * 0.8f;
	if (jaw > 0.02f) {
		draw_shape(hull({ F(jx, ly - 3, mw * 0.9f), F(jx, ly - 3, -mw * 0.9f), F(9, ly - 1, bw * 0.85f), F(9, ly - 1, -bw * 0.85f), F(jx - 2, ly + 2 + drop, jw * 0.8f),
						F(jx - 2, ly + 2 + drop, -jw * 0.8f) }), f.mouth, 1.5f);
		safe_fill(this, ellipse(F(jx - 6, ly + 1.0f + drop * 0.8f, 0), mw * 0.5f, 1.5f + drop * 0.28f, 0.0f, 14), f.tongue);
		for (float d : { -1.0f, 1.0f }) {
			const Vector2 b = F(jx, ly + 2.0f + drop, d * jw * 0.6f);
			draw_shape(tri(b + Vector2(-1.6f, 0.0f), b + Vector2(0.0f, -5.0f * Math::min(1.0f, jaw * 2.5f)), b + Vector2(1.6f, 0.0f)), f.tooth, 1.0f);
		}
	}
	draw_shape(catmull_closed({ F(jx - 6, ly - 2 + drop, -jw), F(jx - 3, ly + f.chin * 0.55f + drop, -jw * 0.85f), F(jx, ly + f.chin + drop, -jw * 0.35f),
					   F(jx, ly + f.chin + drop, jw * 0.35f), F(jx - 3, ly + f.chin * 0.55f + drop, jw * 0.85f), F(jx - 6, ly - 2 + drop, jw) }, 3),
			f.white, 1.8f);

	// skull and muzzle
	std::vector<Vector2> sk;
	const Vector2 half[] = { { 0.4f, T }, { 0.82f, T * 0.76f }, { 1.0f, T * 0.3f }, { 0.95f, B * 0.25f }, { 0.68f, B * 0.8f }, { 0.28f, B } };
	for (int i = 0; i < 6; i++) {
		sk.push_back(Vector2(half[i].x * W, half[i].y));
	}
	for (int i = 5; i >= 0; i--) {
		sk.push_back(Vector2(-half[i].x * W, half[i].y));
	}
	const PackedVector2Array skull = catmull_closed(sk, 4);
	const PackedVector2Array snout = hull({ F(12, T * 0.75f, 5), F(12, T * 0.75f, -5), F(nx - 5, ny - 4, f.nose_w), F(nx - 5, ny - 4, -f.nose_w), F(nx, ny, f.nose_w), F(nx, ny, -f.nose_w),
			F(nx - 1, ly - 5, mw), F(nx - 1, ly - 5, -mw), F(nx - 6, ly, mw * 0.85f), F(nx - 6, ly, -mw * 0.85f), F(12, ly, bw), F(12, ly, -bw), F(13, ny + 3, bw), F(13, ny + 3, -bw) });
	const PackedVector2Array head = merge(skull, snout);
	safe_fill(this, head, fur);
	draw_cel(this, head, look_c.fur_shade, Vector2(-2.0f * c, -6.0f));
	safe_fill(this, hull({ F(11, T * 0.7f, 3), F(11, T * 0.7f, -3), F(nx - 4, ny - 3, f.nose_w * 0.8f), F(nx - 4, ny - 3, -f.nose_w * 0.8f) }), look_c.fur_light.lerp(fur, 0.4f));

	// face spots
	for (size_t i = 0; i < f.spots.size(); i++) {
		const Vector3 &v = f.spots[i];
		for (float d : { -1.0f, 1.0f }) {
			if (v.z == 0.0f && d > 0.0f) {
				continue; // on the middle line
			}
			const Vector2 p = F(v.x, v.y, d * v.z);
			const float w = v.z == 0.0f ? 1.0f : seen(d);
			if (w > 0.2f && Geometry2D::get_singleton()->is_point_in_polygon(p, head)) {
				spot(p, (1.4f + 0.5f * hash1(i * 7.1f)) * Math::min(1.0f, 0.4f + w), f.spot);
			}
		}
	}

	// white muzzle, whiskers
	for (float d : { -1.0f, 1.0f }) {
		const float w = seen(d);
		if (w < 0.1f) {
			continue;
		}
		const Vector2 pc = F(nx - 5.0f, ly - 4.6f, d * mw * 0.5f);
		safe_fill(this, ellipse(pc, mw * (0.3f + 0.38f * w), 5.4f, 0.0f, 18), f.white);
		for (int i = 0; i < 4; i++) {
			spot(pc + Vector2(-d * (1.0f + (i % 2) * 2.4f) * w, -1.2f + (i / 2) * 2.4f), 0.65f, look_c.fur_shade);
		}
		for (int i = 0; i < 3; i++) {
			const Vector2 b = pc + Vector2(-d * 3.0f * w, i * 1.5f - 0.5f);
			line({ b, b + Vector2(-d * 17.0f * w, -2.0f + i * 3.2f) }, Color(1, 1, 1, 0.6f), 0.9f);
		}
	}
	{
		draw_closed(this, head, out, 2.0f);
	}

	// eyes
	for (float d : { -1.0f, 1.0f }) {
		const float w = seen(d);
		if (w < 0.4f) {
			continue; // round the far side of the nose
		}
		const Vector2 ec = F(f.eye.x, f.eye.y, d * f.eye_w);
		// x: toward the nose
		auto E = [&](float x, float y) { return ec + Vector2(x * d * w, y); };
		safe_fill(this, catmull_closed({ E(-5, 2), E(0, 3.5f), E(5, 3), E(3, 6), E(-3, 5.5f) }, 3), f.pale);
		const PackedVector2Array eye = catmull_closed({ E(-5.0f, -1.3f), E(-0.5f, -3.8f), E(4.8f, 1.0f), E(0.5f, 2.9f) }, 5);
		safe_fill(this, eye, f.iris);
		const Vector2 ic = ec + Vector2((eye_look.x * 0.5f + 1.6f) * c, eye_look.y * 0.4f);
		spot(ic, 1.9f, f.pupil);
		spot(ic + Vector2(0.8f, -0.8f), 0.65f, Color(1, 1, 1, 0.9f));
		const float lid = Math::clamp(f.lid + (blink > 0 ? std::sin(blink * PI) : 0.0f) * 0.9f + yawn * 0.9f + snarl * 0.25f, 0.0f, 1.0f);
		auto lid_y = [&](float x) { return ec.y - 3.8f + lid * 6.6f + (x - ec.x) * d * 0.25f; };
		PackedVector2Array lp;
		for (int i = 0; i < eye.size(); i++) {
			lp.push_back(Vector2(eye[i].x, Math::min(eye[i].y, lid_y(eye[i].x))));
		}
		safe_fill(this, lp, fur);
		draw_closed(this, eye, out, 1.8f);
		if (f.tear_mark) {
			line({ E(4.4f, 1.2f), F(20, -4, d * bw * 0.6f), F(23, 1, d * mw * 0.98f), F(19, ly - 1, d * bw * 0.92f) }, f.spot, 2.6f);
		} else {
			line({ E(4.4f, 1.2f), F(20, -5, d * bw * 0.52f) }, out, 1.4f);
		}
		const float bl = snarl * 1.6f;
		line({ E(-5.5f, -4.2f), E(0, -5.8f + bl), E(6, -2.6f + bl) }, out, 1.6f);
	}

	// nose, and the lip below it
	const float nw = f.nose_w;
	draw_shape(catmull_closed({ F(nx - 4, ny - 3, nw), F(nx - 4, ny - 3, -nw), F(nx, ny, -nw * 0.8f), F(nx + 1, ny + 3.5f, -1), F(nx + 1, ny + 3.5f, 1), F(nx, ny, nw * 0.8f) }, 3), f.nose, 1.4f);
	line({ F(nx, ny + 3.5f, 0), F(nx - 1, ly - 3.5f, 0) }, out, 1.4f);
	for (float d : { -1.0f, 1.0f }) {
		if (seen(d) > 0.3f) {
			line({ F(nx - 1, ly - 3.5f, 0), F(nx - 3, ly - 0.3f, d * mw * 0.4f), F(nx - 8, ly, d * mw * 0.85f), F(14, ly - 1.0f, d * bw * 0.9f) }, out, 1.6f);
			if (jaw > 0.02f) {
				const Vector2 b = F(nx - 7, ly - 0.5f, d * mw * 0.6f);
				draw_shape(tri(b + Vector2(-1.7f, 0.0f), b + Vector2(0.0f, 6.5f * Math::min(1.0f, jaw * 2.5f)), b + Vector2(1.7f, 0.0f)), f.tooth, 1.0f);
			}
		}
	}
	draw_set_transform_matrix(Transform2D());
}
