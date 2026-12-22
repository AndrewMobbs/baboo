#include "croc_rig.h"
#include "crocodile.h"
#include "rig_util.h"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/shader.hpp>
#include <godot_cpp/classes/shader_material.hpp>
#include <godot_cpp/core/math.hpp>

#include <cmath>
#include <vector>

using namespace godot;
using namespace godot::rig;

namespace {
const Color C_OUT = hex(0x17170f);
const Color C_BACK_D = hex(0x2f3122); // top of the skull, the armour
const Color C_BACK = hex(0x4b4c35);
const Color C_SIDE = hex(0x68674a);   // cheek, side of the snout
const Color C_JAW = hex(0x7a7556);
const Color C_BELLY = hex(0x9c946d);
const Color C_WET = hex(0xb9b792);    // wet glint along the top edges
const Color C_PALATE = hex(0xc49a78);
const Color C_FLESH = hex(0x9a5c4a);
const Color C_THROAT = hex(0x4a211c);
const Color C_TOOTH = hex(0xe6dcb8);
const Color C_TOOTH_D = hex(0xa58f5c); // stained at the root
const Color C_IRIS = hex(0xb39a2e);
const Color C_WATER = hex(0xdfe0c8);

// neck + body profile (straight): x, top, bottom (y down)
const float PX[] = { 40, 20, 5, -15, -35, -60, -90, -120, -150 };
const float PT[] = { -12, -13, -12, -13, -14, -13, -10, -6, -2 };
const float PB[] = { 26, 29, 33, 37, 38, 35, 28, 20, 12 };
constexpr int PN = 9;

float profile(const float *v, float x) {
	if (x >= PX[0]) {
		return v[0];
	}
	for (int i = 1; i < PN; i++) {
		if (x >= PX[i]) {
			float u = (x - PX[i - 1]) / (PX[i] - PX[i - 1]);
			return lerpf(v[i - 1], v[i], u);
		}
	}
	return v[PN - 1];
}

// Head, straight, traced from profile photographs. The top of the skull, back
// to front: the flat skull table, the brow over the eye, the long slope of the
// snout, the raised nostrils.
const std::vector<Vector2> TOP = { { 14, -11 }, { 22, -15.5f }, { 31, -18.5f }, { 40, -18.5f }, { 47, -20.5f }, { 54, -20 }, { 60, -16.5f },
	{ 68, -12.5f }, { 78, -9.5f }, { 90, -7 }, { 101, -6.5f }, { 107, -8.5f }, { 113, -12 }, { 119, -12 }, { 125, -8.5f }, { 129, -3 } };
// The upper jaw's edge, front to back: it bulges over the biggest teeth, with a
// notch at 107 for the lower jaw's fourth tooth, and curls up behind the eye.
const std::vector<Vector2> LIP = { { 129.5f, 1.5f }, { 126, 5 }, { 119, 6.5f }, { 112, 5.5f }, { 107, 1.5f }, { 101, 3.5f }, { 94, 7.5f },
	{ 86, 9.5f }, { 78, 7.5f }, { 70, 8 }, { 60, 6 }, { 50, 2.5f }, { 40, -1.5f }, { 31, -2.5f }, { 22, 1 }, { 14, 4 } };
// The lower jaw's edge, back to front, then its underside, front to back.
const std::vector<Vector2> GUM = { { 14, 5 }, { 24, 2 }, { 33, -0.5f }, { 41, 1 }, { 50, 5 }, { 60, 8 }, { 70, 9.5f }, { 78, 9 }, { 86, 11 },
	{ 94, 9 }, { 101, 5.5f }, { 107, 4 }, { 113, 7.5f }, { 120, 8 }, { 125, 7 } };
const std::vector<Vector2> CHIN = { { 127, 9.5f }, { 122, 13 }, { 111, 15 }, { 97, 17.5f }, { 83, 20 }, { 68, 23 }, { 52, 25.5f }, { 36, 26 },
	{ 22, 23.5f }, { 12, 17 } };
const Vector2 HINGE(26.0f, 3.0f);

struct Tooth {
	float x, len, w;
};
const Tooth UPPER_TEETH[] = { { 53, 2.4f, 1.3f }, { 58, 3.2f, 1.5f }, { 63.5f, 3, 1.5f }, { 69, 4, 1.7f }, { 74, 3.2f, 1.6f }, { 79.5f, 5.4f, 2 },
	{ 86, 9.2f, 2.7f }, { 92.5f, 5.6f, 2 }, { 98, 3.6f, 1.6f }, { 112.5f, 5.6f, 1.9f }, { 118.5f, 8, 2.4f }, { 124.5f, 5, 1.8f } };
const Tooth LOWER_TEETH[] = { { 56, 3, 1.5f }, { 61, 3.6f, 1.5f }, { 66.5f, 3, 1.5f }, { 72, 4.4f, 1.7f }, { 77, 5, 1.8f }, { 82.5f, 4, 1.7f },
	{ 89.5f, 4.6f, 1.8f }, { 95.5f, 5.4f, 1.9f }, { 101, 4, 1.6f }, { 115.5f, 4.6f, 1.8f }, { 121.5f, 7, 2.2f } };
const Tooth FOURTH = { 107.0f, 11.0f, 2.7f };

float line_y(const std::vector<Vector2> &pts, float x) {
	// pts ordered by x (either direction)
	for (size_t i = 1; i < pts.size(); i++) {
		float a = pts[i - 1].x, b = pts[i].x;
		if (x >= Math::min(a, b) && x <= Math::max(a, b) && a != b) {
			return lerpf(pts[i - 1].y, pts[i].y, (x - a) / (b - a));
		}
	}
	return pts.back().y;
}

Vector2 about(Vector2 p, Vector2 c, float a) { return c + rot(p - c, a); }

// 0..1, fixed for each i: uneven scales
float jitter(int i) { return fract(std::sin(i * 12.9898f) * 43758.547f); }

// Under the surface it's a dark shape in the murk, that dissolves with depth
// and, faster, toward the tail. Its length is never seen.
const char *MURK_SHADER = R"(
shader_type canvas_item;
uniform float surface_y = 0.0;
uniform vec4 murk : source_color = vec4(0.012, 0.02, 0.01, 1.0);
varying float depth;
varying float behind;
void vertex() {
	depth = (MODEL_MATRIX * vec4(VERTEX, 0.0, 1.0)).y - surface_y;
	behind = 1.0 - smoothstep(-85.0, 20.0, VERTEX.x);
}
void fragment() {
	vec4 c = COLOR;
	c.rgb = mix(c.rgb, murk.rgb, smoothstep(-4.0, 16.0, depth) * 0.94);
	c.a *= 1.0 - smoothstep(14.0, 78.0, depth);
	c.a *= 1.0 - behind * smoothstep(0.0, 16.0, depth);
	COLOR = c;
}
)";
} // namespace

float CrocRig::top_at(float x) { return profile(PT, x); }
float CrocRig::bot_at(float x) { return profile(PB, x); }

// Death roll: spun about its own long axis (belly up shows the pale underside)
// before the body is hung down into the depths, so its far end never comes up.
Vector2 CrocRig::B(Vector2 p) const {
	const float axis = 8.0f;
	p.y = axis + (p.y - axis) * std::cos(body->roll);
	return body->bend(p);
}

// Strip of the body between depth fractions (0 top .. 1 belly), from xa back to xb.
PackedVector2Array CrocRig::band(float xa, float xb, float fa, float fb, float step) const {
	PackedVector2Array out;
	int n = Math::max(1, (int)std::ceil((xa - xb) / step));
	for (int i = 0; i <= n; i++) {
		float x = lerpf(xa, xb, (float)i / n);
		out.push_back(B(Vector2(x, lerpf(top_at(x), bot_at(x), fa))));
	}
	for (int i = n; i >= 0; i--) {
		float x = lerpf(xa, xb, (float)i / n);
		out.push_back(B(Vector2(x, lerpf(top_at(x), bot_at(x), fb))));
	}
	return out;
}

void CrocRig::_ready() {
	Ref<Shader> sh;
	sh.instantiate();
	sh->set_code(MURK_SHADER);
	mat.instantiate();
	mat->set_shader(sh);
	set_material(mat);
}

void CrocRig::_process(double p_delta) {
	if (!body || Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	const float dt = (float)p_delta;
	t += dt;
	// cartoon turnaround: width collapses through zero
	float tgt = (float)body->facing;
	float step = dt / 0.18f * 2.0f;
	facing_vis = tgt > facing_vis ? Math::min(facing_vis + step, tgt) : Math::max(facing_vis - step, tgt);
	float sx = (facing_vis < 0 ? -1.0f : 1.0f) * (0.35f + 0.65f * std::abs(facing_vis));
	const float S = Crocodile::SCALE;
	set_scale(Vector2(sx * S, S));
	if (mat.is_valid()) {
		mat->set_shader_parameter("surface_y", body->surface());
	}
	// it hardly ever blinks; the eye narrows as it makes up its mind
	const bool blink = body->ai <= Crocodile::AI_WATCH && fract(t / 5.3f) < 0.045f;
	lid = damp(lid, blink ? 1.0f : 0.32f + 0.26f * body->tense, blink ? 25.0f : 12.0f, dt);
	wet = body->rise > 0.8f ? 1.0f : Math::max(0.0f, wet - dt * 1.6f);
	if (rig::view_rect(this, 600.0f).has_point(body->get_global_position())) {
		queue_redraw();
	}
}

void CrocRig::draw_body() {
	PackedVector2Array whole = band(40.0f, -150.0f, 0.0f, 1.0f, 5.0f);
	safe_fill(this, whole, C_BACK);
	safe_fill(this, band(40.0f, -140.0f, 0.42f, 1.0f, 6.0f), C_SIDE);
	safe_fill(this, band(40.0f, -130.0f, 0.74f, 1.0f, 6.0f), C_JAW);
	safe_fill(this, band(40.0f, -130.0f, 0.9f, 1.0f, 6.0f), C_BELLY);
	// staggered rows of pebbly scales on the neck and flank, bigger lower down
	int id = 0;
	for (int row = 0; row < 7; row++) {
		const float f = 0.2f + row * 0.105f;
		const float gap = 6.2f + 0.3f * row;
		const Color &face = row < 2 ? C_SIDE : (row < 5 ? C_JAW : C_BELLY);
		for (float x = 22.0f - (row % 2) * gap * 0.5f; x > -80.0f; x -= gap) {
			id++;
			const float y = lerpf(top_at(x), bot_at(x), f);
			const Vector2 c = B(Vector2(x, y));
			const Vector2 d = B(Vector2(x + 1.0f, y)) - c;
			const float a = std::atan2(d.y, d.x);
			const float r = 2.3f + 0.5f * jitter(id);
			safe_fill(this, ellipse(c + Vector2(0.0f, 0.5f), r + 0.5f, r * 0.78f + 0.4f, a, 8), Color(C_BACK_D, 0.8f));
			safe_fill(this, ellipse(c, r, r * 0.72f, a, 8), Color(face, 0.55f + 0.3f * jitter(id + 99)));
		}
	}
	PackedVector2Array whole_c = whole;
	whole_c.push_back(whole[0]);
	draw_polyline(whole_c, C_OUT, 2.0f, true);

	// armour: big keeled plates on the nape, then rows along the back; the far
	// row shows dark behind the near one
	for (int layer = 0; layer < 2; layer++) {
		int i = 0;
		for (float x = 16.0f; x > -120.0f; i++) {
			const float w = i < 3 ? 9.0f : 7.6f;
			const float h = (i < 3 ? 6.5f : 5.2f) * (0.85f + 0.3f * jitter(i + 7));
			const float xo = x + (layer ? 0.0f : w * 0.45f);
			const float y = top_at(xo);
			PackedVector2Array s;
			s.push_back(B(Vector2(xo + w * 0.5f, y + 2.2f)));
			s.push_back(B(Vector2(xo + w * 0.1f, y - h * 0.55f)));
			s.push_back(B(Vector2(xo - w * 0.38f, y - h))); // the keel rakes back
			s.push_back(B(Vector2(xo - w * 0.5f, y + 2.2f)));
			safe_fill(this, s, layer ? C_BACK : C_BACK_D);
			draw_polyline(s, C_OUT, 1.4f, true);
			if (layer) {
				draw_line(s[1], s[2], Color(C_WET, 0.45f), 1.0f, true);
			}
			x -= w;
		}
	}
}

void CrocRig::draw_eye(float up_a) {
	auto U = [&](float x, float y) { return B(about(Vector2(x, y), HINGE, up_a)); };
	const Vector2 eu = U(54.0f, -13.6f);
	const Vector2 d = U(64.0f, -13.6f) - eu;
	const float a = std::atan2(d.y, d.x);
	// deep socket, running back into a crease
	safe_fill(this, catmull_closed({ U(41.5f, -11.6f), U(48, -15.4f), U(54, -17), U(59.5f, -14.6f), U(60.5f, -12), U(55, -10.2f), U(48, -11) }), C_OUT);
	safe_fill(this, ellipse(eu, 3.7f, 2.9f, a, 18), C_IRIS);
	safe_fill(this, ellipse(eu + rot(Vector2(0.0f, 1.4f), a), 2.7f, 1.2f, a, 12), Color(hex(0xe0cf62), 0.55f));
	safe_fill(this, ellipse(eu + rot(Vector2(0.5f, 0.0f), a), 0.6f, 2.7f, a, 10), C_OUT);
	// the upper lid, straight across the eye and lower toward the snout
	const float drop = 5.6f * lid;
	PackedVector2Array l;
	l.push_back(U(47.0f, -17.5f));
	l.push_back(U(54.0f, -18.6f));
	l.push_back(U(60.5f, -16.0f));
	l.push_back(U(60.0f, -15.6f + drop * 1.15f));
	l.push_back(U(54.0f, -16.6f + drop));
	l.push_back(U(47.5f, -16.2f + drop * 0.7f));
	safe_fill(this, l, C_BACK_D);
	draw_line(l[3], l[4], C_OUT, 1.3f, true);
	draw_line(l[4], l[5], C_OUT, 1.3f, true);
	if (lid < 0.7f) {
		draw_circle(eu + rot(Vector2(1.7f, -0.1f), a), 0.45f, Color(1.0f, 1.0f, 0.92f, 0.8f));
	}
	// bony brow, a shelf over it all
	safe_fill(this, catmull_closed({ U(40, -16.5f), U(46, -20.8f), U(54, -20.6f), U(61, -16.6f), U(62.5f, -14.2f), U(57, -16.8f), U(48, -17) }), C_BACK);
	draw_line(U(47, -17), U(57, -16.7f), C_OUT, 1.2f, true);
	draw_line(U(57, -16.7f), U(62.5f, -14), C_OUT, 1.2f, true);
	draw_line(U(46, -19.6f), U(54, -19.4f), Color(C_WET, 0.6f), 1.1f, true);
	// lower lid
	draw_line(U(50, -10.5f), U(59.5f, -11.2f), Color(C_JAW, 0.8f), 1.0f, true);
}

// Water running off the jaws as it bursts out.
void CrocRig::draw_drips(float lo_a) {
	if (wet <= 0.02f || body->rise < 0.15f || body->roll != 0.0f) {
		return;
	}
	for (int i = 0; i < 11; i++) {
		const float x = 28.0f + i * 9.3f + 3.0f * jitter(i);
		const Vector2 p = B(about(Vector2(x, line_y(CHIN, Math::min(x, 126.0f))), HINGE, lo_a));
		const float u = fract(t * (1.7f + jitter(i + 31)) + jitter(i + 5));
		const float y = p.y + 70.0f * u * u;
		draw_line(Vector2(p.x, y), Vector2(p.x, y + 3.0f + 9.0f * u), Color(C_WATER, 0.75f * wet * (1.0f - u)), 1.5f, true);
	}
}

void CrocRig::draw_head() {
	const float g = body->gape;
	const float up_a = -0.36f * g, lo_a = 0.46f * g;
	auto U = [&](Vector2 p) { return B(about(p, HINGE, up_a)); };
	auto L = [&](Vector2 p) { return B(about(p, HINGE, lo_a)); };
	// a conical, slightly recurved tooth, its root at the jaw's edge
	auto tooth = [&](const Tooth &k, bool upper, Vector2 off, float scale, float shade) {
		const float dn = upper ? 1.0f : -1.0f;
		const float y = line_y(upper ? LIP : GUM, k.x) - dn * 1.2f;
		const float len = (k.len + 1.2f) * scale;
		const Vector2 pts[] = { { k.x - k.w, y }, { k.x + k.w, y }, { k.x + k.w * 0.55f, y + dn * len * 0.55f }, { k.x - k.w * 0.35f, y + dn * len },
			{ k.x - k.w * 0.75f, y + dn * len * 0.5f } };
		PackedVector2Array p;
		for (const Vector2 &v : pts) {
			p.push_back(upper ? U(v + off) : L(v + off));
		}
		safe_fill(this, p, C_TOOTH.lerp(C_OUT, shade));
		if (shade <= 0.0f) {
			PackedVector2Array root;
			root.push_back(p[0]);
			root.push_back(p[1]);
			root.push_back(p[1].lerp(p[2], 0.6f));
			root.push_back(p[0].lerp(p[4], 0.6f));
			safe_fill(this, root, Color(C_TOOTH_D, 0.7f));
			p.push_back(p[0]);
			draw_polyline(p, Color(C_OUT, 0.75f), 0.9f, true);
		}
	};

	if (g > 0.03f) {
		// inside the mouth: the far edges of both jaws, the cheek skin
		// stretched between them at the back, and the dark of the throat
		const float in = 5.5f * Math::min(1.0f, g * 2.0f);
		PackedVector2Array palate, tongue;
		for (float x = 122.0f; x >= 30.0f; x -= 4.0f) {
			palate.push_back(U(Vector2(x, line_y(LIP, x) - 2.0f)));
			tongue.push_back(L(Vector2(x, line_y(GUM, x) + 2.0f)));
		}
		for (float x = 30.0f; x <= 122.0f; x += 4.0f) {
			const float k = in * (1.0f - smoothstep(104.0f, 126.0f, x));
			palate.push_back(U(Vector2(x, line_y(LIP, x) + k)));
			tongue.push_back(L(Vector2(x, line_y(GUM, x) - k * 0.8f)));
		}
		for (const Tooth &k : UPPER_TEETH) {
			if (k.x < 115.0f) { // the far row, short of the tip
				tooth(k, true, Vector2(3.0f, in * 0.8f), 0.7f, 0.5f);
			}
		}
		for (const Tooth &k : LOWER_TEETH) {
			if (k.x < 115.0f) { // the far row, short of the tip
				tooth(k, false, Vector2(3.0f, -in * 0.6f), 0.7f, 0.5f);
			}
		}
		auto web = [&](float reach, float sag, const Color &c) {
			const Vector2 a = U(Vector2(reach, line_y(LIP, reach))), b = L(Vector2(reach, line_y(GUM, reach)));
			const Vector2 m = B(Vector2(reach - sag, 4.0f));
			PackedVector2Array w;
			w.push_back(U(Vector2(28.0f, 0.0f)));
			for (float x = 36.0f; x < reach; x += 6.0f) {
				w.push_back(U(Vector2(x, line_y(LIP, x))));
			}
			for (int i = 0; i <= 8; i++) {
				const float u = i / 8.0f;
				w.push_back(a.lerp(m, u).lerp(m.lerp(b, u), u));
			}
			for (float x = reach - 4.0f; x > 32.0f; x -= 6.0f) {
				w.push_back(L(Vector2(x, line_y(GUM, x))));
			}
			safe_fill(this, w, c);
		};
		web(76.0f, 22.0f, C_THROAT);
		safe_fill(this, palate, C_PALATE);
		safe_fill(this, tongue, C_FLESH);
		web(58.0f, 16.0f, C_FLESH);
		web(48.0f, 10.0f, C_PALATE);
	}

	// lower jaw: teeth first (shut, the upper jaw covers all but their tips)
	for (const Tooth &k : LOWER_TEETH) {
		tooth(k, false, Vector2(), 1.0f, 0.0f);
	}
	std::vector<Vector2> lo = GUM;
	lo.insert(lo.end(), CHIN.begin(), CHIN.end());
	for (Vector2 &p : lo) {
		p = L(p);
	}
	const PackedVector2Array lower = catmull_closed(lo, 3);
	safe_fill(this, lower, C_JAW);
	{
		// paler underneath
		PackedVector2Array under;
		for (const Vector2 &p : CHIN) {
			under.push_back(L(p));
		}
		for (int i = (int)CHIN.size() - 2; i > 0; i--) {
			under.push_back(L(CHIN[i] + Vector2(0.0f, -4.5f)));
		}
		safe_fill(this, under, C_BELLY);
		// shadow under the upper jaw
		PackedVector2Array sh;
		for (size_t i = 3; i < GUM.size(); i++) {
			sh.push_back(L(GUM[i]));
		}
		for (int i = (int)GUM.size() - 2; i >= 3; i--) {
			sh.push_back(L(GUM[i] + Vector2(0.0f, 3.2f)));
		}
		safe_fill(this, sh, Color(C_BACK, 0.75f));
	}
	// pores along the jaw
	for (int i = 0; i < 26; i++) {
		const float x = 24.0f + 92.0f * jitter(i + 200);
		const float y0 = line_y(GUM, x) + 5.0f, y1 = line_y(CHIN, x) - 2.5f;
		draw_circle(L(Vector2(x, lerpf(y0, y1, jitter(i + 300)))), 0.55f + 0.4f * jitter(i), Color(C_BACK_D, 0.6f));
	}
	// plates of the cheek and jaw: a net of short cracks, coarser toward the back
	for (int i = 0; i < 30; i++) {
		const float x = 20.0f + 58.0f * std::pow(jitter(i + 600), 1.3f);
		const float y0 = line_y(GUM, x) + 5.0f, y1 = line_y(CHIN, x) - 2.0f;
		const Vector2 c(x, lerpf(y0, y1, jitter(i + 700)));
		const float a = 0.5f + (i % 3) * 2.09f + 0.6f * jitter(i + 800);
		const float len = 2.0f + 2.4f * jitter(i + 900);
		draw_line(L(c), L(c + dir(a) * len), Color(C_BACK_D, 0.34f), 0.9f, true);
		draw_line(L(c), L(c + dir(a + 2.2f) * len), Color(C_BACK_D, 0.34f), 0.9f, true);
	}
	// the back of the jaw runs into the neck: only a crease there
	const PackedVector2Array nape_lo({ L(Vector2(4, 2)), L(Vector2(23, 2)), L(Vector2(27, 22)), L(Vector2(27, 32)), L(Vector2(4, 32)) });
	const PackedVector2Array nape_up({ U(Vector2(4, -9)), U(Vector2(18, -9)), U(Vector2(20, 9)), U(Vector2(4, 9)) });
	draw_outline_masked(this, lower, { &nape_lo }, 1.9f, C_OUT);
	draw_polyline(lower, Color(C_OUT, 0.55f), 1.0f, true);

	// skull and upper jaw
	for (const Tooth &k : UPPER_TEETH) {
		tooth(k, true, Vector2(), 1.0f, 0.0f);
	}
	std::vector<Vector2> up = TOP;
	up.insert(up.end(), LIP.begin(), LIP.end());
	for (Vector2 &p : up) {
		p = U(p);
	}
	const PackedVector2Array upper = catmull_closed(up, 3);
	safe_fill(this, upper, C_SIDE);
	{
		// dark along the top, ragged where it meets the paler side
		PackedVector2Array dark;
		for (const Vector2 &p : TOP) {
			dark.push_back(U(p));
		}
		for (int i = (int)TOP.size() - 2; i > 0; i--) {
			const float dep = (TOP[i].x < 64.0f ? 8.5f : 5.0f) + (i % 2 ? 1.8f : -0.6f);
			dark.push_back(U(TOP[i] + Vector2(-1.0f, dep)));
		}
		safe_fill(this, dark, C_BACK);
		// a paler lip
		PackedVector2Array lip;
		for (size_t i = 1; i < LIP.size() - 4; i++) {
			lip.push_back(U(LIP[i]));
		}
		for (int i = (int)LIP.size() - 5; i > 1; i--) {
			lip.push_back(U(LIP[i] + Vector2(0.0f, -2.6f)));
		}
		safe_fill(this, lip, Color(C_JAW, 0.8f));
	}
	// lumps and pores
	for (int i = 0; i < 44; i++) {
		const float x = 24.0f + 98.0f * jitter(i + 400);
		const float v = jitter(i + 500);
		if (x > 40.0f && x < 63.0f && v < 0.6f) {
			continue; // the eye
		}
		const float y0 = line_y(TOP, x) + 3.0f, y1 = line_y(LIP, x) - 2.0f;
		draw_circle(U(Vector2(x, lerpf(y0, y1, v))), 0.6f + 0.6f * jitter(i + 1), Color(C_BACK_D, 0.7f));
	}
	auto stroke = [&](std::initializer_list<Vector2> pts, float w, const Color &c) {
		PackedVector2Array l;
		for (const Vector2 &p : pts) {
			l.push_back(U(p));
		}
		draw_polyline(l, c, w, true);
	};
	stroke({ { 66, -8 }, { 74, -5 }, { 84, -3 }, { 94, -2 } }, 1.0f, Color(C_OUT, 0.45f)); // along the snout
	stroke({ { 63, -6 }, { 56, -5 }, { 48, -6 }, { 40, -8 } }, 1.0f, Color(C_OUT, 0.5f));  // under the eye
	stroke({ { 104, -6 }, { 105.5f, -2 }, { 107, 1 } }, 1.1f, Color(C_OUT, 0.6f));         // the pinch behind the nostrils
	stroke({ { 24, -12 }, { 29, -11 }, { 37, -11.5f } }, 1.6f, Color(C_OUT, 0.7f));        // ear slit
	draw_outline_masked(this, upper, { &nape_up }, 2.0f, C_OUT);
	draw_polyline(upper, Color(C_OUT, 0.55f), 1.0f, true);
	// wet light along the snout and the nostrils
	stroke({ { 66, -11.6f }, { 78, -7.8f }, { 90, -5.4f }, { 100, -5 } }, 1.1f, Color(C_WET, 0.5f));
	stroke({ { 111, -9.6f }, { 114, -10.6f }, { 118, -10.6f } }, 1.1f, Color(C_WET, 0.6f));
	safe_fill(this, ellipse(U(Vector2(120, -9)), 2.2f, 1.1f, 0.5f, 10), C_OUT);

	// the lower jaw's fourth tooth, up outside the upper jaw in its notch
	tooth(FOURTH, false, Vector2(), 1.0f, 0.0f);
	draw_eye(up_a);
	draw_drips(lo_a);
}

void CrocRig::_draw() {
	if (!body) {
		return;
	}
	draw_body();
	draw_head();
}
