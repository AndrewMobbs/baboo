#pragma once

#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/packed_color_array.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>

namespace godot {

// Collects flat-coloured shapes into one mesh, painted in the order added.
// Art that never changes shape goes in one of these and is drawn with a single
// draw_mesh(): as separate draw_circle() / draw_polygon() calls, a tree is
// hundreds of draw calls every frame. The edges of circles and lines are
// feathered, like Godot's antialiased ones.
class CanvasMesh {
public:
	void circle(Vector2 p_c, float p_r, const Color &p_color, bool p_soft = true);
	void polygon(const PackedVector2Array &p_pts, const Color &p_color); // simple; nothing if it can't be filled
	void line(const PackedVector2Array &p_pts, const Color &p_color, float p_width, bool p_closed = false);
	Ref<ArrayMesh> build() const; // null if empty

private:
	PackedVector2Array verts;
	PackedColorArray colors;
	PackedInt32Array indices;

	int add(Vector2 p_v, const Color &p_color);
	void quad(int a, int b, int c, int d);
};

} // namespace godot
