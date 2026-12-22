#include "python_rig.h"
#include "fruit_tree.h"
#include "rig_util.h"
#include "rock_python.h"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/core/math.hpp>

#include <algorithm>
#include <cmath>

using namespace godot;
using namespace godot::rig;

namespace {
const Color C_OUTLINE = hex(0x261a10);
const Color C_BASE = hex(0x76603c);    // olive-brown ground colour
const Color C_SHADE = hex(0x5f4c30);   // lower flank, turned from the light
const Color C_RIM = hex(0xbf9f5e);     // pale gold rims of the blotches
const Color C_BLOTCH = hex(0x35271a);  // dark brown saddles and spots
const Color C_BELLY = hex(0xd3c59c);
const Color C_PALE = hex(0xc4ad78);    // the line over the eye
const Color C_CROWN = hex(0x4f3b25);   // the spearhead on top of the head
const Color C_BAND = hex(0x3d2c1c);    // through the eye
const Color C_LIP = hex(0xd2c39a);
const Color C_MOUTH = hex(0xb9646e);
const Color C_TONGUE = hex(0x4a2232);
const Color C_IRIS = hex(0x8c6c3c);

// Sutherland-Hodgman: keep the part of a polygon (in (s, v)) with s on the
// `keep_above` side of `edge`.
std::vector<Vector2> clip_s(const std::vector<Vector2> &in, float edge, bool keep_above) {
	std::vector<Vector2> out;
	const int n = (int)in.size();
	for (int i = 0; i < n; i++) {
		const Vector2 a = in[i], b = in[(i + 1) % n];
		const bool ia = keep_above ? a.x >= edge : a.x <= edge;
		const bool ib = keep_above ? b.x >= edge : b.x <= edge;
		if (ia) {
			out.push_back(a);
		}
		if (ia != ib) {
			const float w = (edge - a.x) / (b.x - a.x);
			out.push_back(a.lerp(b, w));
		}
	}
	return out;
}

// An irregular blob in (s, v): `w` long, spanning v_c +- hv, wobbled by seed;
// grown by `grow` (s px, v units) for its rim.
std::vector<Vector2> blob(float s_c, float w, float v_c, float hv, float seed, float grow_s = 0.0f, float grow_v = 0.0f) {
	std::vector<Vector2> out;
	const int n = 18;
	for (int i = 0; i < n; i++) {
		const float a = TAU * i / n;
		const float rs = (w * 0.5f) * (1.0f + 0.2f * std::sin(3.0f * a + seed)) + grow_s;
		const float rv = hv * (1.0f + 0.16f * std::cos(2.0f * a + seed * 1.7f)) + grow_v;
		float s = s_c + rs * std::cos(a) + 2.5f * std::sin(a * 2.0f + seed); // a little skew
		float v = Math::clamp(v_c + rv * std::sin(a), -1.0f, 1.0f);
		out.push_back(Vector2(s, v));
	}
	return out;
}
} // namespace

void PythonRig::_ready() {
	set_process(true);
}

void PythonRig::_process(double p_delta) {
	if (!body) {
		return;
	}
	t += (float)p_delta;
	set_scale(Vector2((float)body->facing, 1.0f));
	if (rig::view_rect(this, 600.0f).has_point(body->get_global_position())) {
		queue_redraw();
	}
}

// ---------------------------------------------------------------- the tube

void PythonRig::build() {
	P = body->spine;
	const int n = (int)P.size();
	S.assign(n, 0.0f);
	for (int i = 1; i < n; i++) {
		S[i] = S[i - 1] + P[i].distance_to(P[i - 1]);
	}
	len = n > 0 ? S[n - 1] : 0.0f;
	N.assign(n, Vector2(0.0f, -1.0f));
	R.assign(n, RockPython::BODY_R);
	const float back = body->back_len;
	const float breath = 1.0f + 0.025f * std::sin(t * 1.25f);
	for (int i = 0; i < n; i++) {
		Vector2 tg = (P[Math::min(i + 1, n - 1)] - P[Math::max(i - 1, 0)]);
		tg = tg.length() > 1e-4f ? tg.normalized() : Vector2(1.0f, 0.0f);
		N[i] = Vector2(tg.y, -tg.x); // the back: on the outside of the loop, up along the bough
		const float s = S[i];
		float r = lerpf(2.4f, RockPython::BODY_R, smoothstep(0.0f, 150.0f, s)); // the short tail
		r = lerpf(r, RockPython::NECK_R, smoothstep(back - 30.0f, back + 110.0f, s));          // the neck
		R[i] = r * (s < back ? breath : 1.0f);
	}
}

Vector2 PythonRig::at(float s, float v, float extra) const {
	const int n = (int)P.size();
	if (n == 0) {
		return Vector2();
	}
	s = Math::clamp(s, 0.0f, len);
	int i = (int)(std::upper_bound(S.begin(), S.end(), s) - S.begin()) - 1;
	i = Math::clamp(i, 0, n - 2);
	const float w = S[i + 1] > S[i] ? (s - S[i]) / (S[i + 1] - S[i]) : 0.0f;
	const Vector2 p = P[i].lerp(P[i + 1], w);
	Vector2 nn = N[i].lerp(N[i + 1], w);
	nn = nn.length() > 1e-4f ? nn.normalized() : Vector2(0.0f, -1.0f);
	const float r = lerpf(R[i], R[i + 1], w);
	const float off = v * r + (v < 0.0f ? -extra : (v > 0.0f ? extra : 0.0f));
	return p - nn * off;
}

PackedVector2Array PythonRig::band(float s0, float s1, float v0, float v1, float extra) const {
	PackedVector2Array out;
	const int steps = Math::max(1, (int)std::ceil((s1 - s0) / 4.0f));
	for (int k = 0; k <= steps; k++) {
		out.push_back(at(lerpf(s0, s1, (float)k / steps), v0, extra));
	}
	for (int k = steps; k >= 0; k--) {
		out.push_back(at(lerpf(s0, s1, (float)k / steps), v1, extra));
	}
	return out;
}

PackedVector2Array PythonRig::patch(const std::vector<Vector2> &sv, float s0, float s1) const {
	std::vector<Vector2> c = clip_s(clip_s(sv, s0, true), s1, false);
	PackedVector2Array out;
	for (const Vector2 &q : c) {
		out.push_back(at(q.x, q.y));
	}
	return out;
}

// ---------------------------------------------------------------- drawing

void PythonRig::_draw() {
	if (!body || body->spine.size() < 3) {
		return;
	}
	build();
	const float head_s = len;

	// the markings, fixed along the body: dark saddles over the back with
	// pale gold rims, smaller dark spots low on the flank between them
	struct Mark {
		std::vector<Vector2> rim, dark;
	};
	std::vector<Mark> marks;
	const float period = 31.0f;
	for (int k = 0;; k++) {
		const float sc = 34.0f + k * period;
		if (sc > head_s - 26.0f) {
			break;
		}
		const float seed = k * 2.37f;
		const float taper = smoothstep(20.0f, 90.0f, sc) * (1.0f - 0.35f * smoothstep(head_s - 120.0f, head_s, sc));
		const float w = (16.0f + 5.0f * std::sin(seed * 1.3f)) * (0.6f + 0.4f * taper);
		const float hv = 0.5f + 0.12f * std::sin(seed);
		const float vc = -0.5f + 0.1f * std::cos(seed * 0.7f);
		marks.push_back({ blob(sc, w, vc, hv, seed, 2.4f, 0.13f), blob(sc, w, vc, hv, seed) });
		const float fs = sc + period * 0.5f;
		if (fs < head_s - 30.0f) {
			const float fw = 8.0f + 3.0f * std::sin(seed * 2.1f);
			marks.push_back({ blob(fs, fw, 0.38f, 0.17f, seed + 1.0f, 1.8f, 0.1f), blob(fs, fw, 0.38f, 0.17f, seed + 1.0f) });
		}
	}

	// tail tip cap
	draw_circle(P[0], R[0] + 1.6f, C_OUTLINE);
	draw_circle(P[0], R[0], C_BASE);

	// in short lengths, tail first, so a part looping over another is drawn over it
	const float chunk = 36.0f;
	for (float sa = 0.0f; sa < head_s - 0.01f; sa += chunk) {
		const float sb = Math::min(sa + chunk, head_s);
		safe_fill(this, band(sa, sb, -1.0f, 1.0f, 1.8f), C_OUTLINE);
		safe_fill(this, band(sa, sb, -1.0f, 1.0f), C_BASE);
		safe_fill(this, band(sa, sb, 0.2f, 1.0f), C_SHADE);
		safe_fill(this, band(sa, sb, 0.66f, 1.0f), C_BELLY);
		for (const Mark &m : marks) {
			PackedVector2Array rim = patch(m.rim, sa, sb);
			if (rim.size() >= 3) {
				safe_fill(this, rim, C_RIM);
				safe_fill(this, patch(m.dark, sa, sb), C_BLOTCH);
			}
		}
		// glossy scales: a soft sheen along the back
		safe_fill(this, band(sa, sb, -0.74f, -0.56f), Color(1.0f, 0.95f, 0.8f, 0.13f));
	}

	draw_head();
	draw_leaves();
}

void PythonRig::draw_head() {
	const Vector2 o = body->head_pos();
	Vector2 x = body->head_dir;
	Vector2 y(-x.y, x.x); // down, when facing forward
	if (x.x < 0.0f) {
		y = -y; // twisted at the neck: the crown stays up
	}
	draw_set_transform_matrix(Transform2D(x * RockPython::HEAD_SCALE, y * RockPython::HEAD_SCALE, o));

	const float g = body->gape;
	const Vector2 hinge(4.0f, 2.4f);
	auto J = [&](Vector2 p) { return hinge + rot(p - hinge, g * 0.95f); };

	// lower jaw
	PackedVector2Array jaw;
	for (Vector2 p : { Vector2(-7.0f, 2.0f), Vector2(8.0f, 2.6f), Vector2(20.0f, 2.8f), Vector2(29.0f, 2.4f), Vector2(29.5f, 4.6f),
				 Vector2(21.0f, 6.8f), Vector2(9.0f, 7.8f), Vector2(-7.0f, 7.0f) }) {
		jaw.push_back(J(p));
	}
	// the open mouth: from the upper jaw's edge down to the lower's
	if (g > 0.03f) {
		PackedVector2Array m;
		for (Vector2 p : { Vector2(-1.0f, 2.6f), Vector2(10.0f, 3.0f), Vector2(20.0f, 2.9f), Vector2(29.5f, 2.2f) }) {
			m.push_back(p);
		}
		for (Vector2 p : { Vector2(28.5f, 2.6f), Vector2(20.0f, 3.0f), Vector2(10.0f, 3.0f), Vector2(-1.0f, 2.8f) }) {
			m.push_back(J(p));
		}
		safe_fill(this, m, C_MOUTH);
		// rows of small backward-curved teeth
		for (int i = 0; i < 6; i++) {
			const float xx = 9.0f + i * 3.4f;
			draw_colored_polygon(PackedVector2Array({ Vector2(xx, 2.8f), Vector2(xx + 1.6f, 2.8f), Vector2(xx - 0.4f, 5.0f) }), C_LIP);
			draw_colored_polygon(PackedVector2Array({ J(Vector2(xx, 2.9f)), J(Vector2(xx + 1.6f, 2.9f)), J(Vector2(xx - 0.4f, 0.8f)) }), C_LIP);
		}
	}
	safe_fill(this, jaw, C_LIP);
	for (Vector2 p : { Vector2(12.0f, 6.4f), Vector2(17.0f, 5.6f), Vector2(7.0f, 7.0f) }) { // dark freckles
		draw_circle(J(p), 0.8f, C_BLOTCH);
	}
	draw_polyline(jaw, C_OUTLINE, 1.5f, true); // open at the back: it runs on into the neck

	// upper head: brown above, pale lips below, a little wider than the neck
	// and running back over the end of it
	PackedVector2Array head;
	for (Vector2 p : { Vector2(-7.0f, -6.9f), Vector2(2.0f, -8.9f), Vector2(12.0f, -9.4f), Vector2(22.0f, -8.0f), Vector2(29.0f, -5.4f),
				 Vector2(32.6f, -2.0f), Vector2(32.2f, 0.8f), Vector2(29.0f, 2.4f), Vector2(18.0f, 3.0f), Vector2(6.0f, 3.0f), Vector2(-7.0f, 2.4f) }) {
		head.push_back(p);
	}
	safe_fill(this, head, C_LIP);
	// the brown crown and temples, down to the pale line over the eye
	safe_fill(this, PackedVector2Array({ Vector2(-7.0f, -6.9f), Vector2(2.0f, -8.9f), Vector2(12.0f, -9.4f), Vector2(22.0f, -8.0f), Vector2(29.0f, -5.4f),
							Vector2(31.6f, -3.4f), Vector2(24.0f, -4.6f), Vector2(16.0f, -5.0f), Vector2(8.0f, -4.8f), Vector2(-7.0f, -4.4f) }),
			C_BASE);
	// dark spearhead on the crown, pointing forward
	safe_fill(this, PackedVector2Array({ Vector2(-7.0f, -6.7f), Vector2(2.0f, -8.6f), Vector2(12.0f, -8.6f), Vector2(23.0f, -7.0f), Vector2(13.0f, -6.6f),
							Vector2(4.0f, -6.2f), Vector2(-7.0f, -5.8f) }),
			C_CROWN);
	// the thin pale line from the snout over the eye
	safe_fill(this, PackedVector2Array({ Vector2(31.6f, -3.4f), Vector2(24.0f, -4.6f), Vector2(16.0f, -5.0f), Vector2(8.0f, -4.8f), Vector2(-7.0f, -4.4f),
							Vector2(-7.0f, -3.4f), Vector2(8.0f, -3.6f), Vector2(16.0f, -3.9f), Vector2(24.0f, -3.5f), Vector2(32.2f, -2.4f) }),
			C_PALE);
	// dark band from the eye back to the angle of the jaw, widening as it goes
	safe_fill(this, PackedVector2Array({ Vector2(20.0f, -3.7f), Vector2(8.0f, -3.6f), Vector2(-7.0f, -3.4f), Vector2(-7.0f, 2.2f), Vector2(1.0f, 2.6f),
							Vector2(9.0f, 0.6f), Vector2(19.0f, -1.6f) }),
			C_BAND);
	// dark wedge under the eye
	safe_fill(this, PackedVector2Array({ Vector2(20.0f, -1.4f), Vector2(24.0f, -1.2f), Vector2(23.2f, 2.8f), Vector2(21.0f, 2.9f) }), C_BAND);
	// heat pits along the lip
	for (int i = 0; i < 4; i++) {
		draw_circle(Vector2(27.5f - i * 2.6f, 2.0f), 0.55f, C_OUTLINE);
	}
	// nostril
	draw_circle(Vector2(30.6f, -3.0f), 0.85f, C_OUTLINE);
	// eye: brown iris, slit pupil
	draw_circle(Vector2(21.6f, -2.6f), 3.0f, C_OUTLINE);
	draw_circle(Vector2(21.6f, -2.6f), 2.35f, C_IRIS);
	draw_colored_polygon(ellipse(Vector2(21.6f, -2.6f), 0.6f, 2.1f, 0.0f, 10), hex(0x120a06));
	draw_circle(Vector2(22.4f, -3.5f), 0.55f, Color(1, 1, 1, 0.8f));
	draw_polyline(head, C_OUTLINE, 1.6f, true); // open at the back

	// tongue flick: out, the fork flickering up and down, back in
	const float tg = body->tongue;
	if (tg >= 0.0f) {
		const float u = tg / 0.6f;
		const float l = 20.0f * std::sin(PI * Math::min(u, 1.0f));
		if (l > 1.0f) {
			const Vector2 root(32.0f, 0.4f);
			const float wag = std::sin(tg * 55.0f) * 0.35f;
			const Vector2 d = dir(0.12f + wag * 0.3f);
			const Vector2 fork = root + d * l;
			draw_line(root, fork, C_TONGUE, 1.6f, true);
			const float f = Math::min(l * 0.3f, 6.0f);
			draw_line(fork, fork + rot(d, -0.45f + wag) * f, C_TONGUE, 1.2f, true);
			draw_line(fork, fork + rot(d, 0.45f + wag) * f, C_TONGUE, 1.2f, true);
		}
	}
	draw_set_transform_matrix(Transform2D());
}

// A few sprigs of the tree's leaves hang over the python: they stir when it moves.
void PythonRig::draw_leaves() {
	Color leaf, shade, light;
	tree_leaf_colors(body->species, leaf, shade, light);
	struct Sprig {
		Vector2 at;
		float ang;
	};
	const float st = body->stir;
	const Sprig sprigs[] = {
		{ Vector2(-18.0f, -30.0f), 0.9f },
		{ Vector2(40.0f, -34.0f), 2.2f },
		{ body->spine.empty() ? Vector2() : body->spine[(size_t)(body->spine.size() * 0.18f)] + Vector2(-6.0f, -6.0f), 1.6f },
	};
	int k = 0;
	for (const Sprig &s : sprigs) {
		const float sway = 0.05f * std::sin(t * 1.1f + k) + st * 0.35f * std::sin(t * 13.0f + k * 1.7f);
		for (int i = 0; i < 5; i++) {
			const float a = s.ang + (i - 2) * 0.55f + sway;
			const float l = 15.0f + 3.0f * ((i * 7 + k * 3) % 3);
			const Vector2 b = s.at + dir(a) * 2.0f;
			PackedVector2Array p;
			const Vector2 dd = dir(a), nn(-dd.y, dd.x);
			for (int j = 0; j <= 5; j++) {
				const float u = j / 5.0f;
				p.push_back(b + dd * (l * u) + nn * (4.2f * std::sin(PI * u)));
			}
			for (int j = 4; j > 0; j--) {
				const float u = j / 5.0f;
				p.push_back(b + dd * (l * u) - nn * (4.2f * std::sin(PI * u)));
			}
			safe_fill(this, p, (i + k) % 3 == 0 ? light : ((i + k) % 3 == 1 ? leaf : shade));
			PackedVector2Array po = p;
			po.push_back(p[0]);
			draw_polyline(po, hex(0x22301a), 1.2f, true);
		}
		k++;
	}
}
