#pragma once

#include "cat_rig.h"

namespace godot {

// The lion: CatRig with a dark Serengeti mane, partly head-anchored and partly
// shoulder-anchored, that lags and streams; a long-nosed head with a yawn and
// snarl; and the black tail tuft.
class LionRig : public CatRig {
	GDCLASS(LionRig, CatRig)

public:
	LionRig();

protected:
	static void _bind_methods() {}
	void draw_tail_end(const PackedVector2Array &poly) override;
	void draw_front() override; // the mane
	void draw_head() override;

private:
	void draw_head_front(float c, float s); // turning: the head from in front, or part way round to it
};

} // namespace godot
