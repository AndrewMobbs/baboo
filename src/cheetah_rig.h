#pragma once

#include "cat_rig.h"

namespace godot {

// The cheetah: CatRig with a lean, leggy build (deep chest, greyhound waist,
// long thin legs, small paws), a golden coat with solid black spots fading to
// cream underneath, a long tail ringed black toward its white tip, a slender
// neck and a small round head with the black tear marks.
class CheetahRig : public CatRig {
	GDCLASS(CheetahRig, CatRig)

public:
	CheetahRig();

protected:
	static void _bind_methods() {}
	void draw_torso_coat(const PackedVector2Array &poly, const std::vector<Vector2> &top, const std::vector<Vector2> &bot) override;
	void draw_leg_coat(const Leg &leg, const PackedVector2Array &limb) override;
	void draw_tail_end(const PackedVector2Array &poly) override;
	void draw_front() override; // the neck
	void draw_head() override;

	CatFace face_c; // the head from in front
};

} // namespace godot
