#pragma once

#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>

#include <vector>

namespace godot {

class RockPython;

// Procedural, code-drawn African rock python (same approach as the other
// rigs), checked against photographs: a heavy body, olive-brown with dark
// saddle blotches rimmed in pale gold and smaller dark flank spots, a pale
// belly; the head barely wider than the neck, with a dark spearhead crown, a
// pale stripe from the snout over the eye, a dark band from the eye back to
// the jaw, a dark wedge under the eye and pale, pitted lips. The body is a
// tube along the RockPython's spine (local frame, facing +x), drawn tail first
// in short lengths so that where it loops over itself the later part reads as
// in front. A few leaves of its tree hang over it.
class PythonRig : public Node2D {
	GDCLASS(PythonRig, Node2D)

public:
	void set_body(RockPython *p_body) { body = p_body; }
	void _ready() override;
	void _process(double p_delta) override;
	void _draw() override;

protected:
	static void _bind_methods() {}

private:
	RockPython *body = nullptr;
	float t = 0.0f;
	// the spine, by arc length: points, dorsal normals, half-girth
	std::vector<Vector2> P, N;
	std::vector<float> S, R;
	float len = 0.0f;

	void build();
	// the point at arc length s, across the body at v (-1 the back's edge,
	// +1 the belly's), pushed `extra` px further out
	Vector2 at(float s, float v, float extra = 0.0f) const;
	PackedVector2Array band(float s0, float s1, float v0, float v1, float extra = 0.0f) const;
	// a closed shape given in (s, v), cut to s0..s1 and laid on the body
	PackedVector2Array patch(const std::vector<Vector2> &sv, float s0, float s1) const;
	void draw_head();
	void draw_leaves();
};

} // namespace godot
