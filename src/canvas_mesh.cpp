#include "canvas_mesh.h"

#include <godot_cpp/classes/geometry2d.hpp>
#include <godot_cpp/classes/mesh.hpp>
#include <godot_cpp/core/math.hpp>

#include <cmath>

using namespace godot;

namespace {
constexpr float FEATHER = 0.6f; // half the width of a soft edge
}

int CanvasMesh::add(Vector2 p_v, const Color &p_color) {
	verts.push_back(p_v);
	colors.push_back(p_color);
	return verts.size() - 1;
}

void CanvasMesh::quad(int a, int b, int c, int d) {
	for (int i : { a, b, c, a, c, d }) {
		indices.push_back(i);
	}
}

void CanvasMesh::circle(Vector2 p_c, float p_r, const Color &p_color, bool p_soft) {
	const int n = Math::clamp((int)(p_r * 1.4f) + 6, 8, 64);
	const float f = p_soft ? Math::min(FEATHER, p_r * 0.5f) : 0.0f;
	const Color clear(p_color, 0.0f);
	const int centre = add(p_c, p_color), ring = verts.size();
	for (int i = 0; i < n; i++) {
		const float a = i * (float)Math::TAU / n;
		const Vector2 d(std::cos(a), std::sin(a));
		add(p_c + d * (p_r - f), p_color);
		if (p_soft) {
			add(p_c + d * (p_r + f), clear);
		}
	}
	const int k = p_soft ? 2 : 1;
	for (int i = 0; i < n; i++) {
		const int a = ring + i * k, b = ring + ((i + 1) % n) * k;
		indices.push_back(centre);
		indices.push_back(a);
		indices.push_back(b);
		if (p_soft) {
			quad(a, a + 1, b + 1, b);
		}
	}
}

void CanvasMesh::polygon(const PackedVector2Array &p_pts, const Color &p_color) {
	if (p_pts.size() < 3) {
		return;
	}
	const PackedInt32Array tri = Geometry2D::get_singleton()->triangulate_polygon(p_pts);
	const int first = verts.size();
	if (tri.is_empty()) {
		return;
	}
	for (int i = 0; i < p_pts.size(); i++) {
		add(p_pts[i], p_color);
	}
	for (int i = 0; i < tri.size(); i++) {
		indices.push_back(first + tri[i]);
	}
}

void CanvasMesh::line(const PackedVector2Array &p_pts, const Color &p_color, float p_width, bool p_closed) {
	PackedVector2Array p;
	for (int i = 0; i < p_pts.size(); i++) { // no doubled points: they have no direction
		if (p.is_empty() || p[p.size() - 1].distance_squared_to(p_pts[i]) > 1e-4f) {
			p.push_back(p_pts[i]);
		}
	}
	if (p_closed && p.size() > 2 && p[0].distance_squared_to(p[p.size() - 1]) < 1e-4f) {
		p.remove_at(p.size() - 1);
	}
	const int n = p.size();
	if (n < 2) {
		return;
	}
	const float half = p_width * 0.5f, f = Math::min(FEATHER, half * 0.8f);
	const Color clear(p_color, 0.0f);
	const int first = verts.size();
	for (int i = 0; i < n; i++) {
		const bool start = i == 0 && !p_closed, end = i == n - 1 && !p_closed;
		const Vector2 in = start ? Vector2() : (p[i] - p[(i + n - 1) % n]).normalized();
		const Vector2 out = end ? in : (p[(i + 1) % n] - p[i]).normalized();
		const Vector2 a = start ? out : in;
		Vector2 t = (a + out).normalized();
		if (t.length_squared() < 0.5f) {
			t = out; // doubles straight back
		}
		const Vector2 nrm(-t.y, t.x);
		const float miter = Math::min(1.0f / Math::max(nrm.dot(Vector2(-out.y, out.x)), 0.01f), 1.6f);
		add(p[i] + nrm * (half + f) * miter, clear);
		add(p[i] + nrm * (half - f) * miter, p_color);
		add(p[i] - nrm * (half - f) * miter, p_color);
		add(p[i] - nrm * (half + f) * miter, clear);
	}
	for (int i = 0; i < (p_closed ? n : n - 1); i++) {
		const int a = first + i * 4, b = first + ((i + 1) % n) * 4;
		for (int k = 0; k < 3; k++) {
			quad(a + k, a + k + 1, b + k + 1, b + k);
		}
	}
}

Ref<ArrayMesh> CanvasMesh::build() const {
	if (indices.is_empty()) {
		return Ref<ArrayMesh>();
	}
	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = verts;
	arrays[Mesh::ARRAY_COLOR] = colors;
	arrays[Mesh::ARRAY_INDEX] = indices;
	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);
	return mesh;
}
