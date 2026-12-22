#include "rig_util.h"

#include <godot_cpp/classes/geometry2d.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/typed_array.hpp>

namespace godot {
namespace rig {

Rect2 view_rect(const CanvasItem *ci, float margin) {
	// the canvas transform (the camera) only: get_viewport_transform() also has
	// the window's stretch, which get_viewport_rect() doesn't, so on a screen
	// larger than the design size it gives just the top left of the view
	return ci->get_canvas_transform().affine_inverse().xform(ci->get_viewport_rect()).grow(margin);
}

void ik(Vector2 root, Vector2 target, float l1, float l2, float bend, Vector2 &joint, Vector2 &end) {
	Vector2 d = target - root;
	float dist = d.length();
	float lo = std::abs(l1 - l2) + 0.01f, hi = l1 + l2 - 0.01f;
	float dc = Math::clamp(dist, lo, hi);
	float a = std::atan2(d.y, d.x);
	float c = Math::clamp((l1 * l1 + dc * dc - l2 * l2) / (2.0f * l1 * dc), -1.0f, 1.0f);
	float alpha = std::acos(c);
	joint = root + dir(a + bend * alpha) * l1;
	Vector2 jd = target - joint;
	float jl = jd.length();
	end = jl > 0.001f ? joint + jd / jl * l2 : joint + Vector2(0, l2);
}

Vector2 keep_below(Vector2 root, Vector2 target, float min_down, float soft) {
	float ry = target.y - root.y;
	if (ry < min_down + soft) {
		ry = min_down + soft * std::exp((ry - min_down - soft) / soft);
		target.y = root.y + ry;
	}
	return target;
}

PackedVector2Array ellipse(Vector2 c, float rx, float ry, float rotation, int n) {
	PackedVector2Array p;
	p.resize(n);
	for (int i = 0; i < n; i++) {
		float a = TAU * i / n;
		p.set(i, c + rot(Vector2(std::cos(a) * rx, std::sin(a) * ry), rotation));
	}
	return p;
}

PackedVector2Array capsule(Vector2 a, float ra, Vector2 b, float rb, int n) {
	PackedVector2Array pts;
	for (int i = 0; i < n; i++) {
		float an = TAU * i / n;
		pts.push_back(a + dir(an) * ra);
		pts.push_back(b + dir(an) * rb);
	}
	PackedVector2Array hull = Geometry2D::get_singleton()->convex_hull(pts);
	if (hull.size() > 1) {
		hull.remove_at(hull.size() - 1); // convex_hull repeats the first point
	}
	return hull;
}

PackedVector2Array hull(std::initializer_list<Vector2> pts) {
	PackedVector2Array p;
	for (const Vector2 &v : pts) {
		p.push_back(v);
	}
	p = Geometry2D::get_singleton()->convex_hull(p);
	if (p.size() > 1) {
		p.remove_at(p.size() - 1); // convex_hull repeats the first point
	}
	return p;
}

PackedVector2Array tri(Vector2 a, Vector2 b, Vector2 c) {
	PackedVector2Array p;
	p.push_back(a);
	p.push_back(b);
	p.push_back(c);
	return p;
}

bool inside(const PackedVector2Array &poly, Vector2 p) {
	return poly.size() > 2 && Geometry2D::get_singleton()->is_point_in_polygon(p, poly);
}

Vector2 between(const std::vector<Vector2> &from, const std::vector<Vector2> &to, float s, float v) {
	const int n = (int)from.size() - 1;
	const float fi = Math::clamp(s, 0.0f, 1.0f) * n;
	const int i = Math::min((int)fi, n - 1);
	return lerpv(lerpv(from[i], from[i + 1], fi - i), lerpv(to[i], to[i + 1], fi - i), v);
}

void fill_clipped(CanvasItem *ci, const PackedVector2Array &poly, const PackedVector2Array &clip, const Color &c) {
	const TypedArray<PackedVector2Array> r = Geometry2D::get_singleton()->intersect_polygons(poly, clip);
	for (int i = 0; i < r.size(); i++) {
		safe_fill(ci, (PackedVector2Array)r[i], c);
	}
}

void stroke(CanvasItem *ci, std::initializer_list<Vector2> pts, const Color &c, float width) {
	PackedVector2Array p;
	for (const Vector2 &v : pts) {
		p.push_back(v);
	}
	ci->draw_polyline(p, c, width, true);
}

void draw_closed(CanvasItem *ci, const PackedVector2Array &poly, const Color &c, float width) {
	if (poly.size() < 3) {
		return;
	}
	PackedVector2Array p = poly;
	p.push_back(poly[0]);
	ci->draw_polyline(p, c, width, true);
}

float poly_area(const PackedVector2Array &p) {
	float a = 0;
	int n = p.size();
	for (int i = 0; i < n; i++) {
		const Vector2 &u = p[i];
		const Vector2 &v = p[(i + 1) % n];
		a += u.x * v.y - v.x * u.y;
	}
	return std::abs(a) * 0.5f;
}

PackedVector2Array merge(const PackedVector2Array &a, const PackedVector2Array &b) {
	TypedArray<PackedVector2Array> r = Geometry2D::get_singleton()->merge_polygons(a, b);
	PackedVector2Array best;
	float best_area = -1;
	for (int i = 0; i < r.size(); i++) {
		PackedVector2Array p = r[i];
		float ar = poly_area(p);
		if (ar > best_area) {
			best_area = ar;
			best = p;
		}
	}
	return best;
}

PackedVector2Array shrink(const PackedVector2Array &poly, float by) {
	if (poly.size() < 3) {
		return PackedVector2Array();
	}
	TypedArray<PackedVector2Array> r = Geometry2D::get_singleton()->offset_polygon(poly, -by);
	return r.size() > 0 ? (PackedVector2Array)r[0] : PackedVector2Array();
}

PackedVector2Array catmull_closed(const std::vector<Vector2> &v, int sub) {
	PackedVector2Array p;
	int n = (int)v.size();
	for (int i = 0; i < n; i++) {
		Vector2 p0 = v[(i - 1 + n) % n], p1 = v[i], p2 = v[(i + 1) % n], p3 = v[(i + 2) % n];
		for (int k = 0; k < sub; k++) {
			float u = (float)k / sub, u2 = u * u, u3 = u2 * u;
			p.push_back((p1 * 2.0f + (p2 - p0) * u + (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * u2 + (p1 * 3.0f - p0 - p2 * 3.0f + p3) * u3) * 0.5f);
		}
	}
	return p;
}

PackedVector2Array seg_poly(Vector2 a, float ra, Vector2 b, float rb, float swell_l, float swell_r, float skew) {
	PackedVector2Array p;
	Vector2 d = b - a;
	float len = d.length();
	if (len < 0.01f) {
		d = Vector2(0, 1);
		len = 0.01f;
	} else {
		d /= len;
	}
	Vector2 nrm(-d.y, d.x);
	const int M = 8;
	for (int i = 0; i <= M; i++) {
		float t = (float)i / M;
		float w = lerpf(ra, rb, t) + swell_l * std::sin(PI * std::pow(t, skew));
		p.push_back(a + d * (len * t) + nrm * w);
	}
	for (int k = 1; k < 7; k++) { // cap at b
		p.push_back(b + rot(nrm, -PI * k / 7.0f) * rb);
	}
	for (int i = M; i >= 0; i--) {
		float t = (float)i / M;
		float w = lerpf(ra, rb, t) + swell_r * std::sin(PI * std::pow(t, skew));
		p.push_back(a + d * (len * t) - nrm * w);
	}
	for (int k = 1; k < 7; k++) { // cap at a
		p.push_back(a + rot(-nrm, -PI * k / 7.0f) * ra);
	}
	return p;
}

void safe_fill(CanvasItem *ci, const PackedVector2Array &poly, const Color &c) {
	if (poly.size() < 3 || poly_area(poly) < 0.5f) {
		return;
	}
	if (Geometry2D::get_singleton()->triangulate_polygon(poly).is_empty()) {
		return;
	}
	ci->draw_colored_polygon(poly, c);
}

void fill_graded(CanvasItem *ci, const PackedVector2Array &poly, Vector2 a, const Color &ca, Vector2 b, const Color &cb) {
	if (poly.size() < 3 || poly_area(poly) < 0.5f || Geometry2D::get_singleton()->triangulate_polygon(poly).is_empty()) {
		return;
	}
	const Vector2 ab = b - a;
	const float len2 = Math::max((float)ab.length_squared(), 0.001f);
	PackedColorArray cols;
	for (int i = 0; i < poly.size(); i++) {
		cols.push_back(ca.lerp(cb, clamp01((poly[i] - a).dot(ab) / len2)));
	}
	ci->draw_polygon(poly, cols);
}

void draw_gape(CanvasItem *ci, const std::vector<Vector2> &upper, const std::vector<Vector2> &lower, const Color &throat, const Color &flesh,
		float solid, float clear) {
	const int n = (int)Math::min(upper.size(), lower.size());
	if (n < 2) {
		return;
	}
	constexpr int COLS = 14, ROWS = 6;
	Vector2 p[COLS + 1][ROWS + 1];
	Color c[COLS + 1][ROWS + 1];
	for (int i = 0; i <= COLS; i++) {
		const float u = i / (float)COLS;
		const float f = u * (n - 1);
		const int k = Math::min((int)f, n - 2);
		const Vector2 a = upper[k].lerp(upper[k + 1], f - k), b = lower[k].lerp(lower[k + 1], f - k);
		for (int j = 0; j <= ROWS; j++) {
			const float v = j / (float)ROWS;
			const float mid = 4.0f * v * (1.0f - v); // 1 half way between the jaws
			p[i][j] = a.lerp(b, v);
			c[i][j] = throat.lerp(flesh, clamp01(smoothstep(0.1f, clear, u) * 0.8f + (1.0f - mid) * 0.35f));
			c[i][j].a *= 1.0f - smoothstep(solid, clear, u + 0.18f * mid);
		}
	}
	for (int i = 0; i < COLS; i++) {
		for (int j = 0; j < ROWS; j++) {
			ci->draw_primitive(PackedVector2Array({ p[i][j], p[i + 1][j], p[i + 1][j + 1], p[i][j + 1] }),
					PackedColorArray({ c[i][j], c[i + 1][j], c[i + 1][j + 1], c[i][j + 1] }), PackedVector2Array());
		}
	}
}

void draw_cel(CanvasItem *ci, const PackedVector2Array &poly, const Color &shade, Vector2 light) {
	if (poly.size() < 3) {
		return;
	}
	PackedVector2Array moved = poly;
	for (int i = 0; i < moved.size(); i++) {
		moved.set(i, moved[i] + light);
	}
	TypedArray<PackedVector2Array> r = Geometry2D::get_singleton()->clip_polygons(poly, moved);
	for (int i = 0; i < r.size(); i++) {
		PackedVector2Array p = r[i];
		safe_fill(ci, p, shade);
	}
}

void draw_outline_masked(CanvasItem *ci, const PackedVector2Array &poly, std::initializer_list<const PackedVector2Array *> masks,
		float width, const Color &color) {
	if (poly.size() < 3) {
		return;
	}
	std::vector<PackedVector2Array> parts;
	PackedVector2Array closed = poly;
	closed.push_back(poly[0]);
	parts.push_back(closed);
	for (const PackedVector2Array *m : masks) {
		if (!m || m->size() < 3) {
			continue;
		}
		std::vector<PackedVector2Array> next;
		for (const PackedVector2Array &pl : parts) {
			TypedArray<PackedVector2Array> r = Geometry2D::get_singleton()->clip_polyline_with_polygon(pl, *m);
			for (int i = 0; i < r.size(); i++) {
				PackedVector2Array seg = r[i];
				if (seg.size() > 1) {
					next.push_back(seg);
				}
			}
		}
		parts.swap(next);
	}
	for (const PackedVector2Array &pl : parts) {
		ci->draw_polyline(pl, color, width, true);
	}
}

} // namespace rig
} // namespace godot
