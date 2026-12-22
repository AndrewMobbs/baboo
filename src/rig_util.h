#pragma once

// Shared helpers for the procedural, code-drawn creature rigs (baboon, lion, ...):
// easing, springs, two-bone IK, polygon building and cel-style drawing.

#include <godot_cpp/classes/canvas_item.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <vector>

namespace godot {
namespace rig {

constexpr float PI = 3.14159265358979f;
constexpr float TAU = 6.28318530717959f;

inline Color hex(uint32_t c, float a = 1.0f) {
	return Color(((c >> 16) & 0xff) / 255.0f, ((c >> 8) & 0xff) / 255.0f, (c & 0xff) / 255.0f, a);
}
inline float clamp01(float x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }
inline float smooth01(float x) {
	x = clamp01(x);
	return x * x * (3 - 2 * x);
}
inline float smoothstep(float a, float b, float x) { return smooth01((x - a) / (b - a)); }
inline float lerpf(float a, float b, float w) { return a + (b - a) * w; }
inline Vector2 lerpv(Vector2 a, Vector2 b, float w) { return a + (b - a) * w; }
// Frame-rate independent exponential approach.
inline float damp(float cur, float target, float rate, float dt) { return lerpf(cur, target, 1.0f - std::exp(-rate * dt)); }
inline float fract(float x) { return x - std::floor(x); }
// 0..1, fixed for each x: scatter that stays put from frame to frame.
inline float hash1(float x) { return fract(std::sin(x * 12.9898f) * 43758.5453f); }
// The part of the world on screen, and `margin` around it. Art that's redrawn
// every frame skips what's outside: building it is most of a frame's time.
Rect2 view_rect(const CanvasItem *ci, float margin);
inline Vector2 dir(float a) { return Vector2(std::cos(a), std::sin(a)); }
inline Vector2 rot(Vector2 v, float a) {
	float c = std::cos(a), s = std::sin(a);
	return Vector2(v.x * c - v.y * s, v.x * s + v.y * c);
}

// Semi-implicit damped spring. freq in Hz, zeta = damping ratio.
inline void spring(float &x, float &v, float target, float freq, float zeta, float dt) {
	float w = TAU * freq;
	v += (w * w * (target - x) - 2.0f * zeta * w * v) * dt;
	x += v * dt;
}
inline void spring2(Vector2 &x, Vector2 &v, Vector2 target, float freq, float zeta, float dt) {
	float w = TAU * freq;
	v += ((target - x) * (w * w) - v * (2.0f * zeta * w)) * dt;
	x += v * dt;
}

// Two-bone IK. bend = -1 puts the joint forward (+x) for a downward limb.
void ik(Vector2 root, Vector2 target, float l1, float l2, float bend, Vector2 &joint, Vector2 &end);
// Keep an IK target at least `min_down` below its root, easing in smoothly
// (C1) over `soft` pixels. A target near the root makes the limb direction
// swing wildly and the limb appear to spin.
Vector2 keep_below(Vector2 root, Vector2 target, float min_down, float soft = 10.0f);

PackedVector2Array ellipse(Vector2 c, float rx, float ry, float rotation = 0.0f, int n = 28);
// Convex hull of two circles.
PackedVector2Array capsule(Vector2 a, float ra, Vector2 b, float rb, int n = 16);
// Convex hull of a few points.
PackedVector2Array hull(std::initializer_list<Vector2> pts);
PackedVector2Array tri(Vector2 a, Vector2 b, Vector2 c);
bool inside(const PackedVector2Array &poly, Vector2 p);
// Between two lines of as many points each (a body's belly and back): `s` along
// them, `v` across from the first to the second. Markings placed this way move
// with the body.
Vector2 between(const std::vector<Vector2> &from, const std::vector<Vector2> &to, float s, float v);
float poly_area(const PackedVector2Array &p);
// Union of two polygons (the largest piece, if they don't overlap).
PackedVector2Array merge(const PackedVector2Array &a, const PackedVector2Array &b);
// Polygon offset inwards by `by` pixels (empty if it vanishes).
PackedVector2Array shrink(const PackedVector2Array &poly, float by);
// Closed Catmull-Rom curve through the given points.
PackedVector2Array catmull_closed(const std::vector<Vector2> &pts, int sub = 4);
inline PackedVector2Array catmull_closed(std::initializer_list<Vector2> pts, int sub = 4) {
	return catmull_closed(std::vector<Vector2>(pts), sub);
}
// A tapered limb segment with muscle swell on each side (left = +normal side).
PackedVector2Array seg_poly(Vector2 a, float ra, Vector2 b, float rb, float swell_l, float swell_r, float skew = 1.0f);

// Fill, skipping degenerate polygons Godot can't triangulate.
void safe_fill(CanvasItem *ci, const PackedVector2Array &poly, const Color &c);
// Fill the part of `poly` that's within `clip`.
void fill_clipped(CanvasItem *ci, const PackedVector2Array &poly, const PackedVector2Array &clip, const Color &c);
// A line through a few points; and one round a polygon.
void stroke(CanvasItem *ci, std::initializer_list<Vector2> pts, const Color &c, float width);
void draw_closed(CanvasItem *ci, const PackedVector2Array &poly, const Color &c, float width);
// Fill shaded along the line from `a` (colour `ca`) to `b` (colour `cb`).
void fill_graded(CanvasItem *ci, const PackedVector2Array &poly, Vector2 a, const Color &ca, Vector2 b, const Color &cb);
// The inside of an open mouth seen from the side, between the edges of the two
// jaws (as many points each, back to front). Dark in the throat, fleshier
// toward the jaws and the front, and fading out to the open air between them:
// solid as far as `solid` of the way along, gone by `clear` (0..1), sooner in
// the middle of the gap than along the jaws.
void draw_gape(CanvasItem *ci, const std::vector<Vector2> &upper, const std::vector<Vector2> &lower, const Color &throat, const Color &flesh,
		float solid, float clear);
// Cel shade: the part of `poly` not covered by a copy shifted toward the light.
void draw_cel(CanvasItem *ci, const PackedVector2Array &poly, const Color &shade, Vector2 light);
// Outline of a closed polygon, omitting the parts inside any of the masks.
void draw_outline_masked(CanvasItem *ci, const PackedVector2Array &poly, std::initializer_list<const PackedVector2Array *> masks,
		float width, const Color &color);

// The line of the back, from the hips to the shoulders, bent toward `mid`.
struct Spine {
	Vector2 hip, mid, shoulder;
	Vector2 at(float s) const {
		const float u = 1.0f - s;
		return hip * (u * u) + mid * (2.0f * u * s) + shoulder * (s * s);
	}
	Vector2 normal(float s) const { // upward
		const float u = 1.0f - s;
		const Vector2 tg = ((mid - hip) * (2.0f * u) + (shoulder - mid) * (2.0f * s)).normalized();
		return Vector2(tg.y, -tg.x);
	}
};

// A tail: a chain of N springy joints, each following the one before it, that
// lags and whips with the body's acceleration and sways a little at rest.
template <int N>
struct TailSim {
	float k = 700.0f, taper = 0.5f; // stiffness, and how much of it is lost by the tip
	float zeta = 0.3f;              // damping ratio
	float whip = 0.010f;            // response to acceleration
	float sway = 4.0f, sway_rate = 1.3f, sway_lag = 0.4f;
	float a[N] = {}, w[N] = {}; // joint angles (absolute), and their rates
	bool ready = false;

	// rest: the pose it springs toward; lean: turns the root with the body
	void update(const float (&rest)[N], float lean, Vector2 acc, float calm, float t, float dt) {
		for (int i = 0; i < N; i++) {
			const float target = i == 0 ? rest[0] + lean : a[i - 1] + (rest[i] - rest[i - 1]);
			const float ki = k * (1.0f - taper * i / N);
			const float c = 2.0f * std::sqrt(ki) * zeta;
			const Vector2 d = dir(a[i]);
			const float torque = (acc.x * d.y - acc.y * d.x) * whip * (0.4f + (float)i / N);
			w[i] += (ki * (target - a[i]) - c * w[i] + torque + std::sin(t * sway_rate - i * sway_lag) * sway * calm) * dt;
		}
		for (int i = 0; i < N; i++) {
			a[i] += w[i] * dt;
		}
	}
	// start at rest, turned by `lean`
	void start(const float (&rest)[N], float lean) {
		for (int i = 0; i < N && !ready; i++) {
			a[i] = rest[i] + lean;
			w[i] = 0.0f;
		}
		ready = true;
	}
};

} // namespace rig
} // namespace godot
