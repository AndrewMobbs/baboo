#include "big_cat.h"
#include "baboon.h"
#include "cat_rig.h"
#include "level.h"

#include <godot_cpp/classes/collision_shape2d.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/rectangle_shape2d.hpp>
#include <godot_cpp/core/math.hpp>

#include <cmath>

using namespace godot;

float cat::damp_to(float v, float target, float dt, float rate) {
	return v + (target - v) * (1.0f - std::exp(-rate * dt));
}

float cat::smoothstep(float a, float b, float x) {
	float t = Math::clamp((x - a) / (b - a), 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}

float cat::approach(float v, float target, float step) {
	if (v < target) {
		return Math::min(v + step, target);
	}
	return Math::max(v - step, target);
}

void BigCat::_ready() {
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	// Body box from the ground to the top of the back. Origin at the feet.
	CollisionShape2D *col = memnew(CollisionShape2D);
	Ref<RectangleShape2D> box;
	box.instantiate();
	box->set_size(box_size);
	col->set_shape(box);
	col->set_position(Vector2(0, -box_size.y * 0.5f - 1.0f));
	add_child(col);
	// Own layer (4), colliding with terrain only: no tree boughs (the big cats
	// here can't climb), and the baboon passes through.
	set_collision_layer(4);
	set_collision_mask(1);
	set_floor_snap_length(16.0f);
	set_safe_margin(0.5f);

	rig = make_rig();
	if (rig) {
		rig->set_name("Rig");
		add_child(rig);
		rig->set_body(this);
	}
}

void BigCat::leap(float p_vy, float p_vx) {
	if (!grounded) {
		return;
	}
	set_velocity(Vector2(p_vx, -p_vy));
	grounded = false;
	leaping = true;
	leap_vx = p_vx;
	jump_count++;
}

void BigCat::step_turning(float dt) {
	turning_t += dt;
	// on the spot, then from a walk, snarling
	const bool walk = std::fmod(turning_t, 4.8f) >= 2.4f;
	want_speed = (std::fmod(turning_t, 2.4f) < 1.2f ? 1.0f : -1.0f) * (walk ? walk_speed : 2.0f);
	snarl = walk ? 1.0f : 0.0f;
}

void BigCat::_physics_process(double p_delta) {
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	const float dt = (float)p_delta;
	if (turning) {
		step_turning(dt);
	} else {
		think(dt);
	}
	if (kinematic) {
		grounded = true;
		leaping = false;
		return;
	}
	Vector2 v = get_velocity();
	const bool was_grounded = grounded;

	// Turns round only once it has (nearly) stopped.
	float tgt = want_lie ? 0.0f : want_speed;
	if (std::abs(tgt) > 1.0f && (tgt > 0 ? 1 : -1) != facing) {
		if (std::abs(v.x) < turn_speed) {
			facing = tgt > 0 ? 1 : -1;
		} else {
			tgt = 0.0f;
		}
	}
	if (grounded) {
		bool speeding_up = std::abs(tgt) > std::abs(v.x) && tgt * v.x >= 0.0f;
		float a = speeding_up ? (std::abs(tgt) > trot_speed + 1.0f ? run_accel : accel) : decel;
		v.x = cat::approach(v.x, tgt, a * dt);
	} else if (leaping) {
		v.x = leap_vx; // a step's face doesn't stop a leap that clears it
	}
	skidding = grounded && std::abs(v.x) > skid_speed && std::abs(tgt) < std::abs(v.x) - 150.0f;

	v.y = Math::min(v.y + gravity * dt, max_fall);
	prev_vy = v.y;
	set_velocity(v);
	move_and_slide();
	grounded = is_on_floor();
	if (grounded) {
		leaping = false;
	}
	if (grounded && !was_grounded) {
		land_count++;
		last_land_speed = prev_vy;
	}
}

int BigCat::ground_row(int col) const {
	// the first solid cell at or below a little above the feet (steps up count)
	const int h = level->get_height_px() / Level::TILE;
	int r = Math::max(0, Level::cell_of(get_position().y - 1.0f) - 3);
	while (r < h && !level->is_solid_cell(col, r)) {
		r++;
	}
	return r;
}

// Home range: level ground either side of where the cat was placed, up to a
// drop of more than one tile (a pit or cliff) or a wall it can't hop. The cats
// keep to their ranges; it's also what makes a pit a way to escape one.
void BigCat::set_home() {
	const Vector2 p = get_position();
	home_x = p.x;
	home_set = true;
	terr_min = terr_max = p.x;
	if (!level) {
		return;
	}
	const int c0 = Level::cell_of(p.x);
	const int span = 48; // tiles each way at most
	for (int d = -1; d <= 1; d += 2) {
		int prev = ground_row(c0);
		int c = c0;
		for (int i = 0; i < span; i++) {
			int g = ground_row(c + d);
			if (g > prev + 1 || g < prev - 2 || c + d < 0) {
				break;
			}
			prev = g;
			c += d;
		}
		float edge = d > 0 ? (c + 1) * (float)Level::TILE - half_body - 6.0f : c * (float)Level::TILE + half_body + 6.0f;
		(d > 0 ? terr_max : terr_min) = edge;
	}
	terr_min = Math::min(terr_min, p.x);
	terr_max = Math::max(terr_max, p.x);
}

float BigCat::edge_limited(float speed) const {
	if (std::abs(speed) < 1.0f) {
		return speed;
	}
	const float x = get_position().x;
	float room = speed > 0 ? terr_max - x : x - terr_min;
	if (room <= 0.0f) {
		return 0.0f;
	}
	float vmax = std::sqrt(2.0f * decel * room);
	return Math::sign(speed) * Math::min(std::abs(speed), Math::max(vmax, 2.0f));
}

void BigCat::hop_steps() {
	if (!grounded || !level || std::abs(want_speed) < 1.0f) {
		return;
	}
	const int d = want_speed > 0 ? 1 : -1;
	if (d != facing) {
		return;
	}
	const float vx = get_velocity().x;
	const int here = ground_row(Level::cell_of(get_position().x));
	const int ahead = ground_row(Level::cell_of(get_position().x + d * (half_body + 14.0f + std::abs(vx) * 0.12f)));
	const int rise = here - ahead;
	if (rise >= 1 && rise <= 2) {
		float h = rise * (float)Level::TILE + 46.0f;
		leap(std::sqrt(2.0f * gravity * h), d * Math::max(std::abs(vx), 230.0f));
	}
}

bool BigCat::try_strike(float damage, Vector2 knock, float reach, float height) {
	if (!target || target->hurt_timer > 0.0f || target->is_swimming()) {
		return false;
	}
	const Vector2 me = get_position(), tp = target->get_position();
	const float ahead = (tp.x - me.x) * facing;
	const bool level_ok = tp.y > me.y - height && tp.y < me.y + 90.0f; // a step below too
	if (ahead < -20.0f || ahead > reach || !level_ok) {
		return false;
	}
	if (!target->hurt(damage)) {
		return false;
	}
	target->knockback(Vector2(facing * knock.x, knock.y));
	strike_count++;
	return true;
}
