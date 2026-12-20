#include "lion.h"
#include "level.h"
#include "lion_rig.h"

#include <godot_cpp/classes/collision_shape2d.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/rectangle_shape2d.hpp>
#include <godot_cpp/core/math.hpp>

#include <cmath>

using namespace godot;

static float approach(float v, float target, float step) {
	if (v < target) {
		return Math::min(v + step, target);
	}
	return Math::max(v - step, target);
}

void Lion::_ready() {
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	// Body box from the ground to the top of the back. Origin at the feet.
	CollisionShape2D *col = memnew(CollisionShape2D);
	Ref<RectangleShape2D> box;
	box.instantiate();
	box->set_size(Vector2(210, 118));
	col->set_shape(box);
	col->set_position(Vector2(0, -60));
	add_child(col);
	// Own layer (3), colliding with terrain only: no tree boughs (lions can't
	// climb), and the baboon passes through it.
	set_collision_layer(4);
	set_collision_mask(1);
	set_floor_snap_length(16.0f);
	set_safe_margin(0.5f);

	rig = memnew(LionRig);
	rig->set_name("Rig");
	add_child(rig);
	rig->set_body(this);
}

void Lion::leap(float p_vy, float p_vx) {
	if (!grounded) {
		return;
	}
	set_velocity(Vector2(p_vx, -p_vy));
	grounded = false;
	jump_count++;
}

void Lion::_physics_process(double p_delta) {
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	const float dt = (float)p_delta;
	if (showcase) {
		step_showcase(dt);
	} else if (pacing) {
		step_pace(dt);
	}
	Vector2 v = get_velocity();
	const bool was_grounded = grounded;

	// A lion turns round only once it has (nearly) stopped.
	float target = want_lie ? 0.0f : want_speed;
	if (std::abs(target) > 1.0f && (target > 0 ? 1 : -1) != facing) {
		if (std::abs(v.x) < 40.0f) {
			facing = target > 0 ? 1 : -1;
		} else {
			target = 0.0f;
		}
	}
	if (grounded) {
		bool speeding_up = std::abs(target) > std::abs(v.x) && target * v.x >= 0.0f;
		float a = speeding_up ? (std::abs(target) > trot_speed + 1.0f ? run_accel : accel) : decel;
		v.x = approach(v.x, target, a * dt);
	}
	skidding = grounded && std::abs(v.x) > 380.0f && std::abs(target) < std::abs(v.x) - 150.0f;

	v.y = Math::min(v.y + gravity * dt, max_fall);
	prev_vy = v.y;
	set_velocity(v);
	move_and_slide();
	grounded = is_on_floor();
	if (grounded && !was_grounded) {
		land_count++;
		last_land_speed = prev_vy;
	}
}

void Lion::step_pace(float dt) {
	const float x = get_position().x;
	if (!pace_init) {
		pace_home = x;
		pace_init = true;
	}
	if (pace_pause > 0.0f) {
		want_speed = 0.0f;
		float before = pace_pause;
		pace_pause -= dt;
		if (pace_count % 3 == 2 && before > 1.6f && pace_pause <= 1.6f) {
			yawn(); // every third pause
		}
		if (pace_pause <= 0.0f) {
			pace_dir = -pace_dir;
		}
		return;
	}
	want_speed = walk_speed * pace_dir;
	if ((x - pace_home) * pace_dir >= pace_range) {
		pace_pause = 2.8f;
		pace_count++;
	}
}

// Every gait and pose in turn, on flat ground: stand, walk, trot, gallop,
// skid to a stop, turn, lie down and yawn, get up, gallop and leap.
void Lion::step_showcase(float dt) {
	struct Step {
		float dur;
		float speed; // in units of facing-independent px/s
		bool lie;
	};
	static const Step steps[] = {
		{ 2.0f, 0.0f, false },    // 0 stand, looking at the baboon
		{ 3.0f, 115.0f, false },  // 1 walk
		{ 2.0f, 290.0f, false },  // 2 trot
		{ 1.6f, 600.0f, false },  // 3 gallop
		{ 1.4f, 0.0f, false },    // 4 skid to a stop
		{ 1.0f, 0.0f, false },    // 5 stand
		{ 2.5f, -115.0f, false }, // 6 turn, walk back
		{ 0.8f, 0.0f, false },    // 7 stop
		{ 7.0f, 0.0f, true },     // 8 lie down, yawn
		{ 1.2f, 0.0f, false },    // 9 get up
		{ 2.4f, -600.0f, false }, // 10 gallop (leap part-way)
		{ 1.6f, 0.0f, false },    // 11 stop
		{ 2.0f, 115.0f, false },  // 12 walk
	};
	const int n = (int)(sizeof(steps) / sizeof(steps[0]));
	float t0 = showcase_t;
	showcase_t += dt;
	float acc = 0.0f;
	int i = 0;
	float total = 0.0f;
	for (const Step &s : steps) {
		total += s.dur;
	}
	float tt = std::fmod(showcase_t, total), tp = std::fmod(t0, total);
	for (i = 0; i < n; i++) {
		if (tt < acc + steps[i].dur) {
			break;
		}
		acc += steps[i].dur;
	}
	float local = tt - acc, local_prev = tp - acc;
	want_speed = steps[i].speed;
	want_lie = steps[i].lie;
	if (i == 8 && local >= 2.4f && local_prev < 2.4f) {
		yawn();
	}
	if (i == 10 && local >= 1.3f && local_prev < 1.3f) {
		leap(620.0f, get_velocity().x);
	}
	showcase_step = i;
}
