#pragma once

#include "cat_rig.h"

namespace godot {

// The leopard: CatRig with a stocky, low, long-bodied build (short strong
// legs, big paws, a heavy chest), a golden coat with black rosettes (solid
// spots on the head, legs and belly) fading to white underneath, a long thick
// tail with a white underside and a curled tip, a thick neck and a broad head.
class LeopardRig : public CatRig {
	GDCLASS(LeopardRig, CatRig)

public:
	LeopardRig();

protected:
	static void _bind_methods() {}
	void draw_torso_coat(const PackedVector2Array &poly, const std::vector<Vector2> &top, const std::vector<Vector2> &bot) override;
	void draw_leg_coat(const Leg &leg, const PackedVector2Array &limb) override;
	void draw_tail_end(const PackedVector2Array &poly) override;
	void draw_front() override; // the neck
	void draw_head() override;

	CatFace face_c; // the head from in front

private:
	void rosette(Vector2 c, float r, float seed, const Color &ink, float squeeze); // squeeze: narrowed, on a body turning away
};

} // namespace godot
