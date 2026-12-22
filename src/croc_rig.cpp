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
const Color C_OUT = hex(0x22201a);
const Color C_BACK = hex(0x5d5e3a);
const Color C_BACK_D = hex(0x45462b);
const Color C_FLANK = hex(0x8f8a4e);
const Color C_BELLY = hex(0xd6cc98);
const Color C_BAND = hex(0x37371f);
const Color C_FAR = hex(0x484a2c);
const Color C_MOUTH = hex(0xe8d2a4);
const Color C_THROAT = hex(0xa8705a);
const Color C_TOOTH = hex(0xf3efdf);
const Color C_IRIS = hex(0xc9b847);

// body + tail profile (straight): x, top, bottom (y down)
const float PX[] = { 52, 40, 25, 10, -5, -20, -35, -48, -65, -85, -105, -125, -150 };
const float PT[] = { -3, -5, -7, -8, -8, -8, -7, -6, -5, -4, -3, -1.5f, 0.5f };
const float PB[] = { 18, 22, 25, 27, 27, 26, 23, 19, 15, 11, 7, 4, 1.5f };
constexpr int PN = 13;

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

// head (straight). Upper: skull and snout, top back->front then the mouth line front->back.
const Vector2 UPPER[] = { { 38, -3 }, { 50, -6 }, { 57, -10 }, { 61, -13.5f }, { 67, -14 }, { 72, -10 }, { 78, -6.5f }, { 90, -5 },
	{ 104, -3.5f }, { 114, -3 }, { 118, -5.5f }, { 123, -6 }, { 127, -3.5f }, { 129, 0 }, { 128.5f, 3.5f }, { 124, 6 }, { 110, 7.5f },
	{ 90, 8.5f }, { 72, 9 }, { 62, 8.5f }, { 55, 6 }, { 50, 8 }, { 44, 9 }, { 38, 10 } };
constexpr int UPPER_N = sizeof(UPPER) / sizeof(UPPER[0]);
constexpr int UPPER_MOUTH0 = 14; // index where the mouth line starts (front)
// lower jaw: top edge back->front, then the underside front->back
const Vector2 LOWER[] = { { 44, 9 }, { 50, 8 }, { 55, 7 }, { 62, 9 }, { 72, 9.5f }, { 90, 9 }, { 110, 8 }, { 124, 7 }, { 127.5f, 8.5f },
	{ 126, 11.5f }, { 115, 13 }, { 95, 15 }, { 75, 18 }, { 60, 21 }, { 48, 23 }, { 38, 22 }, { 34, 16 } };
constexpr int LOWER_N = sizeof(LOWER) / sizeof(LOWER[0]);
constexpr int LOWER_TOP_N = 9;
const Vector2 HINGE(44.0f, 7.0f);

float line_y(const Vector2 *pts, int n, float x) {
	// pts ordered by x (either direction)
	for (int i = 1; i < n; i++) {
		float a = pts[i - 1].x, b = pts[i].x;
		if ((x >= Math::min(a, b)) && (x <= Math::max(a, b)) && a != b) {
			return lerpf(pts[i - 1].y, pts[i].y, (x - a) / (b - a));
		}
	}
	return pts[n - 1].y;
}

Vector2 about(Vector2 p, Vector2 c, float a) { return c + rot(p - c, a); }

// Under the surface the crocodile sinks into the murk: blended toward the
// river's colour, then faded out, by world depth. Its length is never seen.
const char *MURK_SHADER = R"(
shader_type canvas_item;
uniform float surface_y = 0.0;
uniform vec4 murk : source_color = vec4(0.17, 0.16, 0.09, 1.0);
varying float depth;
void vertex() {
	depth = (MODEL_MATRIX * vec4(VERTEX, 0.0, 1.0)).y - surface_y;
}
void fragment() {
	vec4 c = COLOR;
	c.rgb = mix(c.rgb, murk.rgb, smoothstep(0.0, 34.0, depth) * 0.9);
	c.a *= 1.0 - smoothstep(18.0, 62.0, depth);
	COLOR = c;
}
)";
} // namespace

float CrocRig::top_at(float x) { return profile(PT, x); }
float CrocRig::bot_at(float x) { return profile(PB, x); }

Vector2 CrocRig::B(Vector2 p) const { return body->bend(p); }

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
	// death roll: spun about its long axis (belly up shows the cream underside)
	float sy = std::cos(body->roll);
	const float S = Crocodile::SCALE;
	set_scale(Vector2(sx * S, sy * S));
	set_position(Vector2(0.0f, 10.0f * S * (1.0f - sy)));
	if (mat.is_valid()) {
		mat->set_shader_parameter("surface_y", body->surface());
	}
	tuck = 1.0f; // legs folded flat along the body: nothing dangles into view
	if (rig::view_rect(this, 600.0f).has_point(body->get_global_position())) {
		queue_redraw();
	}
}

void CrocRig::draw_leg(Vector2 root, bool fore, bool far_side) {
	const float paddle = std::sin(body->tail_phase * 0.5f + (fore ? 0.0f : 1.6f) + (far_side ? PI : 0.0f)) * (1.0f - tuck);
	Vector2 knee, foot;
	if (fore) {
		Vector2 hang_k(38.0f, 30.0f), hang_f(45.0f + 3.0f * paddle, 38.0f);
		Vector2 tuck_k(24.0f, 24.0f), tuck_f(10.0f, 25.0f);
		Vector2 reach_k(54.0f, 26.0f), reach_f(66.0f, 30.0f);
		knee = lerpv(lerpv(hang_k, tuck_k, tuck), reach_k, body->rise);
		foot = lerpv(lerpv(hang_f, tuck_f, tuck), reach_f, body->rise);
	} else {
		Vector2 hang_k(-47.0f, 29.0f), hang_f(-39.0f - 3.0f * paddle, 38.0f);
		Vector2 tuck_k(-52.0f, 21.0f), tuck_f(-68.0f, 21.0f);
		knee = lerpv(hang_k, tuck_k, tuck);
		foot = lerpv(hang_f, tuck_f, tuck);
	}
	if (far_side) {
		Vector2 o(4.0f, -2.0f);
		root += o;
		knee += o;
		foot += o;
	}
	Vector2 r = B(root), k = B(knee), f = B(foot);
	const Color c = far_side ? C_FAR : C_BACK;
	PackedVector2Array upper = capsule(r, 6.5f, k, 4.6f);
	PackedVector2Array lower = capsule(k, 4.6f, f, 3.4f);
	PackedVector2Array limb = merge(upper, lower);
	safe_fill(this, limb, c);
	PackedVector2Array cl = limb;
	cl.push_back(limb[0]);
	draw_polyline(cl, C_OUT, 1.6f, true);
	// splayed toes
	Vector2 d = (f - k).normalized();
	Vector2 n(-d.y, d.x);
	for (int i = -1; i <= 1; i++) {
		Vector2 tip = f + d * 6.0f + n * (i * 3.5f);
		draw_line(f, tip, C_OUT, 2.2f, true);
	}
}

void CrocRig::draw_head(PackedVector2Array &r_head_mask) {
	const float g = body->gape;
	const float up_a = -0.22f * g, lo_a = 0.48f * g;
	auto U = [&](Vector2 p) { return B(about(p, HINGE, up_a)); };
	auto L = [&](Vector2 p) { return B(about(p, HINGE, lo_a)); };

	PackedVector2Array upper, lower;
	for (int i = 0; i < UPPER_N; i++) {
		upper.push_back(U(UPPER[i]));
	}
	for (int i = 0; i < LOWER_N; i++) {
		lower.push_back(L(LOWER[i]));
	}
	// lower jaw (cream underside)
	safe_fill(this, lower, C_BACK);
	{
		PackedVector2Array under;
		for (int i = LOWER_TOP_N - 1; i < LOWER_N - 1; i++) {
			under.push_back(L(LOWER[i]));
		}
		for (int i = LOWER_N - 3; i >= LOWER_TOP_N; i--) {
			under.push_back(L(LOWER[i] + Vector2(0.0f, -4.0f)));
		}
		safe_fill(this, under, C_BELLY);
	}
	PackedVector2Array lc = lower;
	lc.push_back(lower[0]);
	draw_polyline(lc, C_OUT, 1.8f, true);

	// the inside of the mouth
	if (g > 0.02f) {
		PackedVector2Array mouth;
		for (int i = UPPER_MOUTH0; i < UPPER_N - 2; i++) {
			mouth.push_back(U(UPPER[i]));
		}
		for (int i = 1; i < LOWER_TOP_N; i++) {
			mouth.push_back(L(LOWER[i]));
		}
		safe_fill(this, mouth, C_MOUTH);
		// darker throat by the hinge
		PackedVector2Array throat;
		throat.push_back(U(Vector2(48.0f, 8.0f)));
		throat.push_back(U(Vector2(64.0f, 8.5f)));
		throat.push_back(L(Vector2(64.0f, 9.0f)));
		throat.push_back(L(Vector2(48.0f, 8.0f)));
		safe_fill(this, throat, Color(C_THROAT, 0.45f));
		// tongue: a low pad on the floor of the mouth
		PackedVector2Array tongue;
		for (float x = 50.0f; x <= 96.0f; x += 6.0f) {
			tongue.push_back(L(Vector2(x, line_y(LOWER, LOWER_TOP_N, x) - 0.5f)));
		}
		for (float x = 96.0f; x >= 50.0f; x -= 6.0f) {
			float h = 3.5f * std::sin(PI * (x - 50.0f) / 46.0f);
			tongue.push_back(L(Vector2(x, line_y(LOWER, LOWER_TOP_N, x) - 0.5f - h)));
		}
		safe_fill(this, tongue, Color(C_THROAT, 0.7f));
	}

	// skull and snout
	safe_fill(this, upper, C_BACK);
	// a lighter lip line along the upper jaw
	{
		PackedVector2Array lip;
		for (int i = UPPER_MOUTH0 + 1; i < UPPER_N - 4; i++) {
			lip.push_back(U(UPPER[i]));
		}
		for (int i = UPPER_N - 5; i > UPPER_MOUTH0; i--) {
			lip.push_back(U(UPPER[i] + Vector2(0.0f, -3.0f)));
		}
		safe_fill(this, lip, C_FLANK);
	}
	draw_outline_masked(this, upper, { &r_head_mask }, 1.9f, C_OUT);

	// teeth: interlocking, showing even with the jaws shut (the big fourth
	// lower tooth sits up outside the upper jaw)
	const Vector2 *mouth_u = UPPER + UPPER_MOUTH0;
	const int mouth_un = UPPER_N - UPPER_MOUTH0;
	for (float x = 60.0f; x <= 124.0f; x += 6.5f) {
		float y = line_y(mouth_u, mouth_un, x);
		float len = 3.2f + 1.4f * std::sin(x * 0.7f);
		PackedVector2Array tooth;
		tooth.push_back(U(Vector2(x - 1.6f, y - 0.5f)));
		tooth.push_back(U(Vector2(x + 1.6f, y - 0.5f)));
		tooth.push_back(U(Vector2(x, y + len)));
		safe_fill(this, tooth, C_TOOTH);
	}
	for (float x = 63.0f; x <= 122.0f; x += 6.5f) {
		float y = line_y(LOWER, LOWER_TOP_N, x);
		bool fourth = std::abs(x - 115.0f) < 3.3f;
		float len = fourth ? 7.0f : 3.0f + 1.2f * std::cos(x * 0.9f);
		PackedVector2Array tooth;
		tooth.push_back(L(Vector2(x - 1.6f, y + 0.5f)));
		tooth.push_back(L(Vector2(x + 1.6f, y + 0.5f)));
		tooth.push_back(L(Vector2(x, y - len)));
		safe_fill(this, tooth, C_TOOTH);
		if (fourth) {
			PackedVector2Array c = tooth;
			c.push_back(tooth[0]);
			draw_polyline(c, Color(C_OUT, 0.6f), 1.0f, true);
		}
	}

	// raised eye: heavy lid above, yellow iris, slit pupil
	{
		Vector2 e = U(Vector2(64.0f, -11.5f));
		float a = std::atan2(U(Vector2(74.0f, -11.5f)).y - e.y, U(Vector2(74.0f, -11.5f)).x - e.x);
		safe_fill(this, ellipse(e, 5.0f, 3.8f, a, 18), C_OUT);
		safe_fill(this, ellipse(e + rot(Vector2(0.3f, 0.3f), a), 4.0f, 2.9f, a, 18), C_IRIS);
		safe_fill(this, ellipse(e + rot(Vector2(0.6f, 0.3f), a), 0.9f, 2.7f, a, 10), C_OUT);
		draw_circle(e + rot(Vector2(-1.4f, -0.9f), a), 0.8f, Color(1, 1, 1, 0.8f));
		// lid / brow ridge
		PackedVector2Array lid;
		lid.push_back(U(Vector2(58.5f, -12.0f)));
		lid.push_back(U(Vector2(62.0f, -16.0f)));
		lid.push_back(U(Vector2(67.0f, -16.5f)));
		lid.push_back(U(Vector2(70.5f, -12.5f)));
		lid.push_back(U(Vector2(64.0f, -13.6f)));
		safe_fill(this, lid, C_BACK_D);
	}
	// nostril bump
	safe_fill(this, ellipse(U(Vector2(122.5f, -5.6f)), 2.0f, 1.2f, 0.0f, 10), C_OUT);
	// a few scales on the snout and the back of the skull
	for (int i = 0; i < 4; i++) {
		Vector2 p = U(Vector2(80.0f + i * 9.0f, -2.0f + 0.3f * i));
		draw_circle(p, 1.1f, Color(C_BACK_D, 0.9f));
	}
}

void CrocRig::_draw() {
	if (!body) {
		return;
	}
	// far legs
	draw_leg(Vector2(34.0f, 16.0f), true, true);
	draw_leg(Vector2(-36.0f, 15.0f), false, true);

	// tail crest, back row (darker, behind the body)
	for (float x = -50.0f; x >= -108.0f; x -= 5.5f) {
		float h = lerpf(5.5f, 3.5f, (-50.0f - x) / 58.0f);
		float y = top_at(x);
		PackedVector2Array tri;
		tri.push_back(B(Vector2(x + 2.4f, y + 1.0f)));
		tri.push_back(B(Vector2(x - 0.5f, y - h - 1.0f)));
		tri.push_back(B(Vector2(x - 3.0f, y + 1.0f)));
		safe_fill(this, tri, C_BACK_D);
	}

	// body and tail
	PackedVector2Array whole = band(52.0f, -150.0f, 0.0f, 1.0f, 5.0f);
	safe_fill(this, whole, C_BACK);
	safe_fill(this, band(52.0f, -140.0f, 0.5f, 1.0f, 6.0f), C_FLANK);
	safe_fill(this, band(50.0f, -120.0f, 0.78f, 1.0f, 6.0f), C_BELLY);
	// dark cross-bands on the tail, blotches along the back
	for (float x : { -58.0f, -76.0f, -94.0f, -112.0f, -130.0f }) {
		safe_fill(this, band(x + 3.5f, x - 3.5f, 0.0f, 0.82f, 3.5f), C_BAND);
	}
	for (float x : { 34.0f, 16.0f, -2.0f, -20.0f, -38.0f }) {
		Vector2 c = B(Vector2(x, lerpf(top_at(x), bot_at(x), 0.32f)));
		safe_fill(this, ellipse(c, 5.5f, 2.8f, 0.0f, 14), Color(C_BAND, 0.55f));
	}
	// rows of keeled scales on the flank
	for (float x = 44.0f; x >= -44.0f; x -= 6.5f) {
		Vector2 c = B(Vector2(x, lerpf(top_at(x), bot_at(x), 0.16f)));
		safe_fill(this, ellipse(c, 2.2f, 1.3f, 0.0f, 8), Color(C_BACK_D, 0.9f));
	}
	PackedVector2Array whole_c = whole;
	whole_c.push_back(whole[0]);
	draw_polyline(whole_c, C_OUT, 2.0f, true);

	// dorsal scutes along the back, then the tail crest (double, then single)
	for (float x = 46.0f; x >= -46.0f; x -= 6.5f) {
		float y = top_at(x);
		PackedVector2Array s;
		s.push_back(B(Vector2(x + 2.8f, y + 0.8f)));
		s.push_back(B(Vector2(x + 1.0f, y - 3.0f)));
		s.push_back(B(Vector2(x - 1.4f, y - 3.2f)));
		s.push_back(B(Vector2(x - 2.8f, y + 0.8f)));
		safe_fill(this, s, C_BACK);
		draw_polyline(s, C_OUT, 1.3f, true);
	}
	for (float x = -48.0f; x >= -146.0f; x -= 5.5f) {
		float k = (-48.0f - x) / 98.0f;
		float h = lerpf(6.5f, 2.0f, k);
		float y = top_at(x);
		PackedVector2Array tri;
		tri.push_back(B(Vector2(x + 2.6f, y + 0.8f)));
		tri.push_back(B(Vector2(x - 0.2f, y - h)));
		tri.push_back(B(Vector2(x - 2.8f, y + 0.8f)));
		safe_fill(this, tri, C_BACK);
		draw_polyline(tri, C_OUT, 1.3f, true);
	}

	// near legs
	draw_leg(Vector2(-36.0f, 15.0f), false, false);
	draw_leg(Vector2(34.0f, 16.0f), true, false);

	// head
	PackedVector2Array neck_mask = shrink(band(52.0f, 20.0f, 0.0f, 1.0f, 4.0f), 1.5f);
	draw_head(neck_mask);
}
