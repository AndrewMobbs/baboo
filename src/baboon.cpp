#include "baboon.h"
#include "baboon_rig.h"

#include <godot_cpp/classes/collision_shape2d.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/input.hpp>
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

void Baboon::_ready() {
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	// Collision: a box from the ground up to shoulder height.
	// Body origin sits at the feet (y = 0 is the ground contact line).
	CollisionShape2D *col = memnew(CollisionShape2D);
	Ref<RectangleShape2D> box;
	box.instantiate();
	box->set_size(Vector2(92, 80));
	col->set_shape(box);
	col->set_position(Vector2(0, -40));
	add_child(col);

	set_floor_snap_length(14.0f);
	set_safe_margin(0.5f);

	rig = memnew(BaboonRig);
	rig->set_name("Rig");
	add_child(rig);
	rig->set_body(this);

	respawn_point = get_position();
}

void Baboon::respawn() {
	set_position(respawn_point);
	set_velocity(Vector2());
	reset_physics_interpolation();
}

// Gallop is engaged by double-tapping a direction and holding the second press.
// It stays on while that direction is held (in the air too) and energy lasts.
void Baboon::update_gallop_input(float dt) {
	int d = move_input > 0.5f ? 1 : (move_input < -0.5f ? -1 : 0);
	since_release += dt;
	if (d != held_dir) {
		if (held_dir != 0) { // released (or flipped) a direction
			last_tap_dir = held_dir;
			since_release = 0.0f;
		}
		if (d != 0 && d == last_tap_dir && since_release < double_tap_window && energy > 0.05f) {
			galloping = true;
		} else if (d != held_dir) {
			galloping = false;
		}
		held_dir = d;
	}
	if (energy <= 0.0f) {
		galloping = false;
	}
	energy = galloping && grounded ? Math::max(0.0f, energy - gallop_drain * dt)
								   : Math::min(1.0f, energy + (galloping ? 0.0f : gallop_regen * dt));
}

void Baboon::_physics_process(double p_delta) {
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	const float dt = (float)p_delta;
	Input *in = Input::get_singleton();

	move_input = in->get_axis("move_left", "move_right");
	if (Math::abs(move_input) < 0.15f) {
		move_input = 0.0f;
	}
	update_gallop_input(dt);

	Vector2 v = get_velocity();
	const bool on_floor = is_on_floor();

	// --- horizontal ---
	float max_speed = galloping ? gallop_speed : trot_speed;
	float target = move_input * max_speed;
	float accel = galloping ? gallop_accel : ground_accel;
	skidding = false;
	if (on_floor) {
		if (move_input != 0.0f && Math::sign(move_input) != Math::sign(v.x) && Math::abs(v.x) > 40.0f) {
			v.x = approach(v.x, target, turn_decel * dt);
			skidding = Math::abs(v.x) > 160.0f;
		} else if (move_input != 0.0f && Math::abs(target) >= Math::abs(v.x)) {
			v.x = approach(v.x, target, accel * dt);
		} else {
			v.x = approach(v.x, target, ground_decel * dt);
		}
	} else {
		// In the air, momentum above trot speed is kept while the direction is held.
		float a = (move_input != 0.0f) ? air_accel : air_decel;
		if (move_input != 0.0f && Math::sign(move_input) == Math::sign(v.x) && Math::abs(v.x) > Math::abs(target)) {
			a = 0.0f;
		}
		v.x = approach(v.x, target, a * dt);
	}

	// Facing follows intent; while skidding we keep facing until we stop sliding.
	if (move_input != 0.0f && !skidding) {
		int want = move_input > 0 ? 1 : -1;
		if (on_floor ? (Math::sign(v.x) != -want || Math::abs(v.x) < 160.0f) : true) {
			facing = want;
		}
	}

	// --- jump timers ---
	coyote_timer = on_floor ? coyote_time : Math::max(0.0f, coyote_timer - dt);
	buffer_timer = in->is_action_just_pressed("jump") ? jump_buffer : Math::max(0.0f, buffer_timer - dt);

	if (buffer_timer > 0.0f && coyote_timer > 0.0f) {
		// A galloping jump is lower; its length comes from the extra speed.
		float k = Math::clamp((Math::abs(v.x) - trot_speed) / (gallop_speed - trot_speed), 0.0f, 1.0f);
		float h = Math::lerp(jump_height, gallop_jump_height, k);
		v.y = -std::sqrt(2.0f * gravity * h);
		jumping = true;
		gallop_jump = k > 0.5f;
		buffer_timer = 0.0f;
		coyote_timer = 0.0f;
		jump_count++;
	}

	// --- gravity (heavier on the way down, cut short if jump released) ---
	float g = gravity;
	if (v.y > 0.0f) {
		g *= fall_gravity_mult;
		jumping = false;
	} else if (jumping && !in->is_action_pressed("jump")) {
		g *= jump_cut_mult;
	}
	if (gallop_jump && !on_floor) {
		g *= gallop_air_gravity_mult;
	}
	if (!on_floor || v.y < 0.0f) {
		v.y = Math::min(v.y + g * dt, max_fall);
	}

	prev_vy = v.y;
	set_velocity(v);
	move_and_slide();

	const bool now_floor = is_on_floor();
	if (now_floor) {
		respawn_point = get_position(); // falling into a pit returns you to the last ground
	}
	if (now_floor && !grounded) {
		last_land_speed = Math::max(prev_vy, 1.0f);
		land_count++;
		jumping = false;
		gallop_jump = false;
	}
	grounded = now_floor;
}
