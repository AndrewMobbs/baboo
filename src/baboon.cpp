#include "baboon.h"
#include "baboon_rig.h"
#include "level.h"

#include <godot_cpp/classes/collision_shape2d.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/rectangle_shape2d.hpp>
#include <godot_cpp/core/math.hpp>

#include <cmath>

using namespace godot;

static constexpr float HALF_W = 46.0f; // half the collision box width
static constexpr float BODY_H = 80.0f;
static constexpr float T = (float)Level::TILE;

static float smooth01f(float x) {
	x = Math::clamp(x, 0.0f, 1.0f);
	return x * x * (3.0f - 2.0f * x);
}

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
	move_state = MOVE_NORMAL;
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

// ------------------------------------------------------------------ climbing

// Would the collision box, standing with its feet at `feet`, overlap solid ground?
bool Baboon::body_fits(Vector2 feet) const {
	if (!level) {
		return false;
	}
	int x0 = Level::cell_of(feet.x - HALF_W + 1.0f), x1 = Level::cell_of(feet.x + HALF_W - 1.0f);
	int y0 = Level::cell_of(feet.y - BODY_H + 1.0f), y1 = Level::cell_of(feet.y - 1.0f);
	for (int y = y0; y <= y1; y++) {
		for (int x = x0; x <= x1; x++) {
			if (level->is_solid_cell(x, y)) {
				return false;
			}
		}
	}
	return true;
}

// Is there ground (solid, or a one-way platform's top) right under x?
bool Baboon::ground_under(float x, float feet_y) const {
	const int col = Level::cell_of(x), row = Level::cell_of(feet_y + 2.0f);
	if (level->is_solid_cell(col, row)) {
		return true;
	}
	if (level->is_platform_cell(col, row)) {
		// platform collision is inset a little at its ends
		bool left_end = !level->is_platform_cell(col - 1, row), right_end = !level->is_platform_cell(col + 1, row);
		float lx = x - col * T;
		return !((left_end && lx < 4.0f) || (right_end && lx > T - 4.0f));
	}
	return false;
}

// Smallest horizontal shift that puts both fore and hind paws on the ground.
bool Baboon::find_balance_shift(Vector2 p, float &shift) const {
	auto ok = [&](float x) {
		return ground_under(x + facing * fore_paw_x, p.y) && ground_under(x + facing * hind_paw_x, p.y);
	};
	if (ok(p.x)) {
		return false;
	}
	for (int k = 1; k <= 40; k++) {
		for (int s = -1; s <= 1; s += 2) {
			float d = s * k * 3.0f;
			// the whole path must stay on the ground under the body centre
			if (ok(p.x + d) && ground_under(p.x + d * 0.5f, p.y)) {
				shift = d;
				return true;
			}
		}
	}
	return false;
}

// Look for a ledge within reach of the hands, in the facing direction.
bool Baboon::try_ledge_grab(Vector2 p, bool allow_solid, bool allow_platform) {
	if (!level) {
		return false;
	}
	const int f = facing;
	const int r0 = Level::cell_of(p.y - ledge_reach_max), r1 = Level::cell_of(p.y - ledge_reach_min);
	if (allow_solid) {
		// a solid step face right in front of the body, with open space on top
		const int col = Level::cell_of(p.x + f * (HALF_W + 8.0f));
		for (int r = r0; r <= r1 + 1; r++) {
			float top = r * T;
			float d = p.y - top;
			if (d < ledge_reach_min || d > ledge_reach_max) {
				continue;
			}
			if (!level->is_solid_cell(col, r) || level->is_solid_cell(col, r - 1) || level->is_solid_cell(col - f, r)) {
				continue;
			}
			float corner_x = f > 0 ? col * T : (col + 1) * T;
			float gap = (corner_x - (p.x + f * HALF_W)) * f;
			if (gap < -4.0f || gap > 14.0f) {
				continue;
			}
			Vector2 end(corner_x + f * (HALF_W + 6.0f), top - 0.5f);
			if (body_fits(end)) {
				return start_mantle(Vector2(corner_x, top), true, end);
			}
		}
	}
	if (allow_platform) {
		// a one-way platform overhead that the jump didn't quite clear
		const float hand_x = p.x + f * 30.0f;
		const int col = Level::cell_of(hand_x);
		for (int r = r0; r <= r1 + 1; r++) {
			float top = r * T;
			float d = p.y - top;
			if (d < ledge_reach_min || d > ledge_reach_max || !level->is_platform_cell(col, r)) {
				continue;
			}
			Vector2 end(hand_x + f * 12.0f, top - 0.5f);
			if (body_fits(end) && level->is_platform_cell(Level::cell_of(end.x), r)) {
				return start_mantle(Vector2(hand_x, top), false, end);
			}
		}
	}
	return false;
}

bool Baboon::start_mantle(Vector2 corner, bool wall, Vector2 end) {
	Vector2 p = get_position();
	move_state = MOVE_MANTLE;
	mantle_corner = corner;
	mantle_wall = wall;
	mantle_dir = facing;
	mantle_t = 0.0f;
	mantle_start = wall ? Vector2(corner.x - facing * (HALF_W + 1.0f), p.y) : p;
	mantle_end = end;
	float depth = Math::clamp((mantle_start.y - corner.y) / ledge_reach_max, 0.0f, 1.0f);
	mantle_duration = 0.42f + 0.28f * depth;
	set_velocity(Vector2());
	galloping = false;
	jumping = false;
	gallop_jump = false;
	return true;
}

void Baboon::step_mantle(float dt) {
	mantle_t = Math::min(1.0f, mantle_t + dt / mantle_duration);
	const float u = mantle_t;
	const float RISE = 0.62f; // first rise beside the edge, then over it
	Vector2 pos;
	if (u < RISE) {
		float k = u / RISE;
		// a little sag as the arms take the weight, then the pull
		float sag = 5.0f * std::sin((float)Math::PI * Math::min(k / 0.3f, 1.0f)) * (1.0f - k);
		float e = smooth01f(k);
		e = e * e * (3.0f - 2.0f * e) * 0.5f + e * 0.5f; // slow start, strong finish
		pos = Vector2(mantle_start.x, Math::lerp(mantle_start.y, mantle_end.y, e) + sag);
	} else {
		float k = (u - RISE) / (1.0f - RISE);
		pos = Vector2(Math::lerp(mantle_start.x, mantle_end.x, smooth01f(k)), mantle_end.y);
	}
	set_position(pos);
	set_velocity(Vector2());
	if (u >= 1.0f) {
		move_state = MOVE_NORMAL;
		grounded = true; // no landing squash: he stepped up
		coyote_timer = coyote_time;
		if (move_input * facing > 0.0f) {
			set_velocity(Vector2(facing * trot_speed * 0.45f, 0.0f));
		}
	}
}

bool Baboon::find_climb_face(Vector2 p, int dir, float &face_x) const {
	if (!level) {
		return false;
	}
	const int col = Level::cell_of(p.x + dir * (HALF_W + 6.0f));
	const int row = Level::cell_of(p.y - BODY_H * 0.5f);
	if (!level->is_climbable_face(col, row, -dir)) {
		return false;
	}
	face_x = dir > 0 ? col * T : (col + 1) * T;
	float gap = (face_x - (p.x + dir * HALF_W)) * dir;
	return gap > -2.0f && gap < 10.0f;
}

void Baboon::step_climb(float dt) {
	(void)dt;
	Input *in = Input::get_singleton();
	const int f = climb_side;
	const bool up = in->is_action_pressed("move_up");
	const bool down = in->is_action_pressed("move_down");

	// jump away from the wall (Space / pad A; Up/W only climbs)
	if (in->is_action_just_pressed("jump") && !up) {
		move_state = MOVE_NORMAL;
		facing = -f;
		set_velocity(Vector2(-f * wall_jump_push, -std::sqrt(2.0f * gravity * wall_jump_height)));
		jumping = true;
		jump_count++;
		regrab_block = 0.3f;
		grounded = false;
		return;
	}
	// push away to let go
	if (move_input * f < -0.5f) {
		move_state = MOVE_NORMAL;
		facing = -f;
		set_velocity(Vector2(-f * 90.0f, 0.0f));
		regrab_block = 0.3f;
		grounded = false;
		return;
	}

	Vector2 p = get_position();
	const int col = Level::cell_of(climb_face_x + f * 1.0f);
	float vy = 0.0f;
	if (up && !down) {
		vy = -climb_up_speed;
	} else if (down && !up) {
		vy = climb_down_speed;
	}

	// top of the face: pull up over it if there is room, otherwise stop
	const float hand_y = p.y - climb_hand_height;
	if (vy < 0.0f && !level->is_solid_cell(col, Level::cell_of(hand_y - 2.0f))) {
		int r = Level::cell_of(hand_y - 2.0f);
		while (r < Level::cell_of(p.y) && !level->is_solid_cell(col, r)) {
			r++;
		}
		Vector2 corner(climb_face_x, r * T);
		Vector2 end(climb_face_x + f * (HALF_W + 6.0f), corner.y - 0.5f);
		if (body_fits(end)) {
			start_mantle(corner, true, end);
			return;
		}
		if (hand_y < corner.y) {
			vy = 0.0f; // hands at the top: can't go higher
		}
	}
	// bottom of the face: drop off if there's no wall left under the body
	if (vy > 0.0f && !level->is_solid_cell(col, Level::cell_of(p.y - 20.0f))) {
		move_state = MOVE_NORMAL;
		regrab_block = 0.3f;
		set_velocity(Vector2(0.0f, 60.0f));
		grounded = false;
		return;
	}

	set_velocity(Vector2(0.0f, vy));
	move_and_slide();
	p = get_position();
	p.x = climb_face_x - f * (HALF_W + 0.6f);
	set_position(p);
	grounded = true;
	if (down && is_on_floor()) {
		move_state = MOVE_NORMAL; // climbed down to the ground
	}
}

// ------------------------------------------------------------------ physics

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
	regrab_block = Math::max(0.0f, regrab_block - dt);

	if (move_state == MOVE_MANTLE) {
		step_mantle(dt);
		return;
	}
	if (move_state == MOVE_CLIMB) {
		step_climb(dt);
		return;
	}

	Vector2 v = get_velocity();
	const bool on_floor = is_on_floor();

	// --- balance: stopped with paws over the edge? shuffle onto the ground ---
	if (on_floor && move_input == 0.0f && level) {
		if (!balancing && Math::abs(v.x) < 30.0f) {
			float shift;
			if (find_balance_shift(get_position(), shift)) {
				balancing = true;
				balance_target_x = get_position().x + shift;
			}
		}
	} else {
		balancing = false;
	}
	if (balancing) {
		float dx = balance_target_x - get_position().x;
		if (Math::abs(dx) < 1.5f) {
			balancing = false;
			v.x = 0.0f;
		} else {
			float spd = Math::clamp(Math::abs(dx) * 5.0f, 40.0f, balance_speed);
			v.x = approach(v.x, Math::sign(dx) * spd, ground_accel * dt);
		}
	}

	// --- horizontal ---
	float max_speed = galloping ? gallop_speed : trot_speed;
	float target = move_input * max_speed;
	float accel = galloping ? gallop_accel : ground_accel;
	skidding = false;
	if (balancing) {
		// velocity set above
	} else if (on_floor) {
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

	// --- climb from the ground: walk into a climbable face and press up ---
	if (on_floor && in->is_action_just_pressed("move_up") && move_input * facing > 0.3f) {
		float fx;
		if (find_climb_face(get_position(), facing, fx)) {
			move_state = MOVE_CLIMB;
			climb_side = facing;
			climb_face_x = fx;
			set_velocity(Vector2());
			galloping = false;
			buffer_timer = 0.0f;
			return;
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

	// --- airborne: grab a ledge within reach, or cling to a climbable face ---
	if (!now_floor && regrab_block <= 0.0f && level) {
		const Vector2 p = get_position();
		const bool toward = move_input * facing > 0.3f;
		if (v.y > -250.0f && try_ledge_grab(p, toward, toward || in->is_action_pressed("jump"))) {
			return;
		}
		float fx;
		if (toward && find_climb_face(p, facing, fx)) {
			move_state = MOVE_CLIMB;
			climb_side = facing;
			climb_face_x = fx;
			set_velocity(Vector2());
			galloping = false;
			jumping = false;
			gallop_jump = false;
		}
	}
}
