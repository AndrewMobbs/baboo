#include "follow_camera.h"
#include "baboon.h"

#include <godot_cpp/core/math.hpp>

#include <cmath>

using namespace godot;

static float damp(float cur, float target, float rate, float dt) {
	return cur + (target - cur) * (1.0f - std::exp(-rate * dt));
}

void FollowCamera::set_target(Baboon *p_target) {
	target = p_target;
	set_process_callback(CAMERA2D_PROCESS_PHYSICS);
	snap();
}

void FollowCamera::snap() {
	if (!target) {
		return;
	}
	Vector2 p = target->get_global_position();
	focus_y = p.y;
	lookahead = target->facing * 160.0f;
	set_global_position(Vector2(p.x + lookahead, focus_y - 110.0f));
	reset_smoothing();
}

void FollowCamera::_physics_process(double p_delta) {
	if (!target) {
		return;
	}
	float dt = (float)p_delta;
	if (watch) {
		Vector2 w = watch->get_global_position();
		Vector2 cur = get_global_position();
		set_global_position(Vector2(damp(cur.x, w.x, 12.0f, dt), damp(cur.y, w.y - 130.0f, 6.0f, dt)));
		return;
	}
	Vector2 p = target->get_global_position();
	Vector2 v = target->get_velocity();

	// look ahead more when running
	float la_target = target->facing * (110.0f + 90.0f * Math::min(std::abs(v.x) / 600.0f, 1.0f));
	lookahead = damp(lookahead, la_target, 1.6f, dt);

	// vertical: follow when grounded, or when falling well below the last focus
	if (target->grounded) {
		focus_y = damp(focus_y, p.y, 4.0f, dt);
	} else if (p.y > focus_y + 60.0f) {
		focus_y = damp(focus_y, p.y - 60.0f, 8.0f, dt);
	} else if (p.y < focus_y - 260.0f) {
		focus_y = damp(focus_y, p.y + 260.0f, 6.0f, dt);
	}

	// climbing up: look further up so the boughs above come into view
	float lu_target = (target->grounded && v.y < -10.0f) ? 200.0f : 0.0f;
	lookup = damp(lookup, lu_target, 1.5f, dt);

	Vector2 cur = get_global_position();
	Vector2 want(p.x + lookahead, focus_y - 110.0f - lookup);
	if (closeup) {
		set_global_position(Vector2(p.x, p.y - 50.0f));
		return;
	}
	cur.x = damp(cur.x, want.x, 9.0f, dt);
	cur.y = damp(cur.y, want.y, 6.0f, dt);
	set_global_position(cur);
}
