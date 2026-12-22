#pragma once

#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/shader_material.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>

namespace godot {

class Crocodile;

// Procedural, code-drawn Nile crocodile (same approach as the other rigs).
// Side view, facing +x, in the Crocodile's local frame (y = 0 the surface line),
// drawn at Crocodile::SCALE. It's a head: a long, deep wedge of a skull, the eye
// small and hooded under a bony brow, the jaw line wavy with a few big uneven
// teeth outside it. Behind it only an armoured neck and back are drawn, and a
// shader turns everything under the surface into a dark shape that dissolves
// with depth and distance, so its length is never seen. The pose comes from the
// Crocodile (bend(), gape, tense, roll).
class CrocRig : public Node2D {
	GDCLASS(CrocRig, Node2D)

public:
	void set_body(Crocodile *p_body) { body = p_body; }
	void _ready() override;
	void _process(double p_delta) override;
	void _draw() override;

protected:
	static void _bind_methods() {}

private:
	Crocodile *body = nullptr;
	Ref<ShaderMaterial> mat;
	float t = 0.0f;
	float facing_vis = 1.0f;
	float lid = 0.35f; // how far the upper lid is down over the eye
	float wet = 0.0f;  // water still running off the jaws after it bursts out

	// profile of the neck + body (straight), interpolated at x
	static float top_at(float x);
	static float bot_at(float x);
	Vector2 B(Vector2 p) const; // bend
	PackedVector2Array band(float xa, float xb, float fa, float fb, float step = 6.0f) const;
	// death roll: the body as a tube and the head as two solid jaws, turned
	// about its long axis
	Vector2 R(float x, float y, float n) const; // n: toward the viewer, before the roll
	void roll_band(float xa, float xb, float f, const Color &c);
	void draw_body_rolled();
	void draw_head_rolled();
	void draw_body();
	void draw_head();
	void draw_eye(float up_a);
	void draw_drips(float lo_a);
};

} // namespace godot
