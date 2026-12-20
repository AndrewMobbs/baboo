#pragma once

#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/shader_material.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>

namespace godot {

class Crocodile;

// Procedural, code-drawn Nile crocodile (same approach as the other rigs).
// Side view, facing +x, in the Crocodile's local frame (y = 0 the surface line),
// drawn at Crocodile::SCALE. A shader sinks everything below the surface into
// the murk, so only the head and shoulders read; the body hangs out of sight.
// Long low body with rows of dorsal scutes, a tail with a double then single
// crest and dark cross-bands, olive-grey back, yellowish flanks and cream
// belly; raised eyes and nostrils; long snout with interlocking teeth showing
// even when shut, and the jaw line kinking up behind the eye. The pose comes
// from the Crocodile (bend(), gape, tense, roll); the legs fold back along the
// body when it swims and hang when it drifts.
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
	float tuck = 0.0f; // legs folded back (swimming) .. hanging

	// profile of the body + tail (straight), interpolated at x
	static float top_at(float x);
	static float bot_at(float x);
	Vector2 B(Vector2 p) const; // bend
	PackedVector2Array band(float xa, float xb, float fa, float fb, float step = 6.0f) const;
	void draw_leg(Vector2 root, bool fore, bool far_side);
	void draw_head(PackedVector2Array &r_head_mask);
};

} // namespace godot
