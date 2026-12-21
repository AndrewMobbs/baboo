#include "baboon.h"
#include "baboon_rig.h"
#include "level.h"

#include <godot_cpp/classes/collision_shape2d.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/rectangle_shape2d.hpp>
#include <godot_cpp/core/math.hpp>

#include <cmath>
#include <limits>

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

	// Own layer (8): the level is layer 1, and other bodies (the lion) collide
	// with the level only, so they pass through the baboon rather than stand on it.
	set_collision_layer(8);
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
	climb_on_trunk = false;
	set_position(respawn_point);
	set_velocity(Vector2());
	reset_physics_interpolation();
	stun_timer = 0.0f;
	display_t = -1.0f;
	sinking = false;
	sink_t = 0.0f;
	swim_block = 0.0f;
	respawn_count++;
}

void Baboon::knockback(Vector2 v, float stun) {
	if (move_state != MOVE_NORMAL) {
		move_state = MOVE_NORMAL;
		climb_on_trunk = false;
		regrab_block = Math::max(regrab_block, stun + 0.1f);
	}
	galloping = false;
	balancing = false;
	jumping = false;
	display_t = -1.0f; // a hit breaks off a display
	buffer_timer = 0.0f;
	coyote_timer = 0.0f;
	set_velocity(v);
	stun_timer = Math::max(stun_timer, stun);
}

void Baboon::knock_off_bough() {
	const Vector2 p = get_position();
	if (move_state != MOVE_NORMAL || !level || !level->tree_platform_at(p.x, p.y, 6.0f)) {
		return;
	}
	drop_y = p.y;
	regrab_block = Math::max(regrab_block, 0.5f);
	set_collision_mask(1);
	set_position(p + Vector2(0.0f, 2.0f));
}

bool Baboon::hurt(float amount) {
	if (hurt_timer > 0.0f || amount <= 0.0f) {
		return false;
	}
	health = Math::max(0.0f, health - amount);
	hurt_timer = hurt_invuln;
	hurt_count++;
	if (health <= 1e-4f) { // repeated fractional hits leave float dust
		health = 0.0f;
		// back to the level start: the last ground is where the attacker is
		if (level) {
			respawn_point = level->get_spawn();
		}
		respawn();
		health = 1.0f;
	}
	return true;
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
	// the run button (pad RB): gallop while it and a direction are held
	if (Input::get_singleton()->is_action_pressed("run")) {
		if (d != 0 && !run_spent && energy > 0.05f) {
			galloping = true;
			run_gallop = true;
		} else if (d == 0 && run_gallop) {
			galloping = false;
			run_gallop = false;
		}
	} else {
		if (run_gallop) {
			galloping = false;
			run_gallop = false;
		}
		run_spent = false;
	}
	if (energy <= 0.0f || move_state == MOVE_SWIM) {
		if (run_gallop && energy <= 0.0f) {
			run_spent = true;
		}
		galloping = false;
		run_gallop = false;
	}
	if (move_state == MOVE_SWIM) { // treading water is hard work; no rest in it
		energy = Math::max(0.0f, energy - swim_drain * dt);
		return;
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
	if (level->is_solid_cell(col, row) || level->tree_platform_at(x, feet_y)) {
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
		// a one-way platform or tree bough overhead that the jump didn't quite clear
		const float hand_x = p.x + f * 30.0f;
		float top;
		if (level->find_platform_top(hand_x, p.y - ledge_reach_max, p.y - ledge_reach_min, top)) {
			Vector2 end(hand_x + f * 12.0f, top - 0.5f);
			if (!ground_under(end.x, top)) {
				end.x = hand_x;
			}
			if (body_fits(end) && ground_under(end.x, top)) {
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
	const bool down = in->is_action_pressed("move_down");
	// climbing out of a river: pushing into the bank climbs too
	const bool up = in->is_action_pressed("move_up") || (climb_from_water && !down && move_input * f > 0.3f);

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
	} else if (down && swim_block <= 0.0f && level) {
		const float surf = level->water_surface(p.x);
		if (std::isfinite(surf) && p.y >= surf + swim_float_depth) {
			check_enter_water(0.0f); // climbed down into the river: swim
		}
	}
}

// ------------------------------------------------------------------ trees

void Baboon::begin_trunk_climb(const TreeTrunk &t, int side) {
	move_state = MOVE_CLIMB;
	climb_on_trunk = true;
	climb_tr = t;
	climb_side = side;
	facing = side;
	climb_face_x = side > 0 ? t.x0 : t.x1;
	Vector2 p = get_position();
	p.x = climb_face_x - side * (HALF_W + 0.6f);
	p.y = Math::min(p.y, t.y_bottom);
	set_position(p);
	set_velocity(Vector2());
	galloping = false;
	jumping = false;
	gallop_jump = false;
	buffer_timer = 0.0f;
}

// Grab a trunk: in the air when leaping at it, or (on the ground / a bough) by
// pressing up or down beside it. Walking past at ground level does nothing.
bool Baboon::find_trunk_grab(Vector2 p, bool airborne) {
	if (!level) {
		return false;
	}
	if (airborne) {
		const float front = p.x + facing * HALF_W;
		// window from 50 px behind the body's front edge to 12 px ahead of it
		const float a = front - facing * 50.0f, b = front + facing * 12.0f;
		const TreeTrunk *t = level->find_trunk(Math::min(a, b), Math::max(a, b), p.y - BODY_H * 0.5f);
		if (!t) {
			return false;
		}
		float face = facing > 0 ? t->x0 : t->x1;
		float gap = (face - front) * facing;
		if (gap < -50.0f || gap > 12.0f || p.y - BODY_H * 0.5f < t->y_top) {
			return false;
		}
		begin_trunk_climb(*t, facing);
		return true;
	}
	const TreeTrunk *t = level->find_trunk(p.x - HALF_W - 40.0f, p.x + HALF_W + 40.0f, p.y);
	if (!t) {
		return false;
	}
	float cx = (t->x0 + t->x1) * 0.5f;
	begin_trunk_climb(*t, p.x < cx ? 1 : -1);
	return true;
}

void Baboon::step_climb_trunk(float dt) {
	(void)dt;
	Input *in = Input::get_singleton();
	const int f = climb_side;
	const bool up = in->is_action_pressed("move_up");
	const bool down = in->is_action_pressed("move_down");
	Vector2 p = get_position();

	if (in->is_action_just_pressed("jump") && !up) { // leap off
		move_state = MOVE_NORMAL;
		climb_on_trunk = false;
		facing = -f;
		set_velocity(Vector2(-f * wall_jump_push, -std::sqrt(2.0f * gravity * wall_jump_height)));
		jumping = true;
		jump_count++;
		regrab_block = 0.3f;
		grounded = false;
		return;
	}
	if (move_input * f < -0.5f) {
		// step out onto a bough on this side, if there's one at the feet; else let go
		const TreePlatform *b = level->bough_beside(climb_tr, -f, p.y, 30.0f);
		move_state = MOVE_NORMAL;
		climb_on_trunk = false;
		facing = -f;
		regrab_block = 0.3f;
		if (b) {
			set_position(Vector2(p.x, b->y - 0.5f));
			set_velocity(Vector2());
			grounded = true;
		} else {
			set_velocity(Vector2(-f * 90.0f, 0.0f));
			grounded = false;
		}
		return;
	}

	float vy = 0.0f;
	if (up && !down) {
		vy = -climb_up_speed;
	} else if (down && !up) {
		vy = climb_down_speed;
	}
	// hands at the fork: pull up into it
	if (vy < 0.0f && p.y - climb_hand_height < climb_tr.y_top) {
		climb_on_trunk = false;
		start_mantle(Vector2(climb_face_x, climb_tr.y_top), true, Vector2((climb_tr.x0 + climb_tr.x1) * 0.5f, climb_tr.y_top - 0.5f));
		return;
	}
	set_velocity(Vector2(0.0f, vy));
	move_and_slide(); // terrain only (boughs are on another layer while on the trunk)
	p = get_position();
	p.x = climb_face_x - f * (HALF_W + 0.6f);
	set_position(p);
	grounded = true;
	if (down && is_on_floor()) {
		move_state = MOVE_NORMAL;
		climb_on_trunk = false;
	}
}

// ------------------------------------------------------------------ water

void Baboon::seize() {
	move_state = MOVE_SEIZED;
	climb_on_trunk = false;
	sinking = true; // the rig's struggling pose
	sink_t = 0.0f;
	galloping = false;
	balancing = false;
	jumping = false;
	gallop_jump = false;
	display_t = -1.0f;
	grounded = false;
	set_velocity(Vector2());
}

// Deep enough in the water to swim? Called after moving in the normal state.
bool Baboon::check_enter_water(float vy) {
	if (!level || swim_block > 0.0f) {
		return false;
	}
	const Vector2 p = get_position();
	const float surf = level->water_surface(p.x);
	if (!std::isfinite(surf) || p.y < surf + 30.0f) {
		return false;
	}
	move_state = MOVE_SWIM;
	sinking = false;
	sink_t = 0.0f;
	swim_t = 0.0f;
	galloping = false;
	balancing = false;
	jumping = false;
	gallop_jump = false;
	display_t = -1.0f;
	grounded = false;
	Vector2 v = get_velocity();
	v.x *= 0.5f;
	v.y *= 0.25f; // the water takes the fall
	set_velocity(v);
	splash_count++;
	level->splash(Vector2(p.x, surf), Math::clamp(Math::abs(vy) / 900.0f, 0.25f, 1.3f));
	return true;
}

void Baboon::step_swim(float dt) {
	Input *in = Input::get_singleton();
	Vector2 p = get_position();
	Vector2 v = get_velocity();
	const float surf = level ? level->water_surface(p.x) : std::numeric_limits<float>::infinity();
	swim_t += dt;
	if (!std::isfinite(surf)) {
		move_state = MOVE_NORMAL; // drifted out of the water (shouldn't happen: pits have walls)
		return;
	}

	if (!sinking && energy <= 0.0f) {
		sinking = true;
		sink_t = 0.0f;
		level->splash(Vector2(p.x, surf), 0.3f);
	}
	if (sinking) {
		sink_t += dt;
		v.x = approach(v.x, 0.0f, 300.0f * dt);
		v.y = approach(v.y, 75.0f, 220.0f * dt);
		set_velocity(v);
		move_and_slide();
		if (sink_t >= sink_time) {
			energy = Math::max(energy, 0.25f); // enough to get going again
			respawn();
		}
		return;
	}

	// no jumping out: swim into the side and climb out. A low bank is hauled
	// over (the water's lift lets the arms reach a little higher than on land);
	// a high one is climbed like any wall.
	(void)in;
	if (move_input != 0.0f && stun_timer <= 0.0f) {
		const int f = move_input > 0.0f ? 1 : -1;
		facing = f;
		if (try_ledge_grab(p - Vector2(0.0f, swim_reach_bonus), true, false)) {
			swim_block = 0.35f;
			climb_out_count++;
			level->splash(Vector2(p.x, surf), 0.4f);
			return;
		}
		float fx;
		if (find_climb_face(p, f, fx)) {
			climb_on_trunk = false;
			move_state = MOVE_CLIMB;
			climb_side = f;
			climb_face_x = fx;
			climb_from_water = true;
			swim_block = 0.35f;
			climb_out_count++;
			set_velocity(Vector2());
			level->splash(Vector2(p.x, surf), 0.3f);
			return;
		}
	}

	// float at depth with a gentle bob; the stroke pushes the head up a little
	const float stroke = std::abs(move_input) > 0.0f ? 1.0f : 0.0f;
	const float target_y = surf + swim_float_depth + 3.0f * std::sin(swim_t * 3.2f) - stroke * 4.0f;
	v.y += (40.0f * (target_y - p.y) - 12.0f * v.y) * dt;
	v.x = approach(v.x, move_input * swim_speed, swim_accel * dt);
	if (move_input != 0.0f) {
		facing = move_input > 0.0f ? 1 : -1;
	}
	set_velocity(v);
	move_and_slide();
	if (is_on_floor()) {
		move_state = MOVE_NORMAL; // found the bottom: wading
		grounded = true;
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
	swim_block = Math::max(0.0f, swim_block - dt);
	hurt_timer = Math::max(0.0f, hurt_timer - dt);
	alarm_hold = Math::max(0.0f, alarm_hold - dt);
	stun_timer = Math::max(0.0f, stun_timer - dt);
	display_cool = Math::max(0.0f, display_cool - dt);
	float display_prev = display_t;
	if (display_t >= 0.0f) {
		display_t += dt;
		if (display_t >= display_time || move_state != MOVE_NORMAL) {
			display_t = -1.0f;
			display_cool = display_cooldown;
		}
	}
	// Fierce display: standing (ground or a bough), not mid-action.
	if (in->is_action_just_pressed("display") && display_t < 0.0f && display_cool <= 0.0f && stun_timer <= 0.0f
			&& move_state == MOVE_NORMAL && is_on_floor()) {
		if (energy + 1e-4f >= display_cost) {
			energy = Math::max(0.0f, energy - display_cost);
			display_t = 0.0f;
			display_prev = -1.0f;
			display_count++;
		} else {
			display_fail_count++;
		}
	}
	// stunned by a hit, or committed to a display: input ignored
	const bool stunned = stun_timer > 0.0f || display_t >= 0.0f;
	if (stunned) {
		move_input = 0.0f;
		galloping = false;
	}
	// the display's short lunge into the ground slap
	const float lunge_at = 0.12f;
	const bool lunge_now = display_t >= lunge_at && display_prev < lunge_at;

	if (move_state == MOVE_MANTLE) {
		step_mantle(dt);
		return;
	}
	if (move_state == MOVE_SWIM) {
		set_collision_mask(1);
		step_swim(dt);
		return;
	}
	if (move_state == MOVE_SEIZED) {
		set_velocity(Vector2());
		swim_t += dt;
		return;
	}
	if (move_state != MOVE_CLIMB) {
		climb_from_water = false;
	}
	// tree boughs (layer 2) are walkable except while climbing a trunk through them,
	// or dropping through one (until the feet are clear below it)
	if (drop_y >= 0.0f && (move_state != MOVE_NORMAL || get_position().y > drop_y + 24.0f)) {
		drop_y = -1.0f;
	}
	set_collision_mask((move_state == MOVE_CLIMB && climb_on_trunk) || drop_y >= 0.0f ? 1 : 3);
	if (move_state == MOVE_CLIMB) {
		if (climb_on_trunk) {
			step_climb_trunk(dt);
		} else {
			step_climb(dt);
		}
		return;
	}

	Vector2 v = get_velocity();
	const bool on_floor = is_on_floor();
	if (lunge_now) {
		v.x = facing * 300.0f;
	}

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

	// --- trees: press up beside a trunk (or down, standing on a bough or the fork) ---
	if (on_floor && !stunned && (in->is_action_just_pressed("move_up") || in->is_action_just_pressed("move_down"))) {
		Vector2 p = get_position();
		bool on_tree = level && level->tree_platform_at(p.x, p.y, 4.0f);
		bool want = in->is_action_just_pressed("move_up") ? !on_tree : on_tree;
		if (want && find_trunk_grab(p, false)) {
			if (on_tree) {
				set_position(get_position() + Vector2(0.0f, 2.0f)); // off the bough, onto the trunk
			}
			return;
		}
		if (on_tree && in->is_action_just_pressed("move_down") && !level->is_solid_cell((int)Math::floor(p.x / Level::TILE), (int)Math::floor((p.y + 2.0f) / Level::TILE))) {
			// out on a bough: let go and drop through it
			drop_y = p.y;
			regrab_block = Math::max(regrab_block, 0.35f);
			set_collision_mask(1);
			set_position(p + Vector2(0.0f, 2.0f));
			drop_count++;
		}
	}

	// --- climb from the ground: walk into a climbable face and press up ---
	if (on_floor && !stunned && in->is_action_just_pressed("move_up") && move_input * facing > 0.3f) {
		float fx;
		if (find_climb_face(get_position(), facing, fx)) {
			climb_on_trunk = false;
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
	buffer_timer = (in->is_action_just_pressed("jump") && !stunned) ? jump_buffer : Math::max(0.0f, buffer_timer - dt);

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
	if (!now_floor && check_enter_water(prev_vy)) {
		return;
	}

	// --- airborne: grab a ledge within reach, or cling to a climbable face ---
	if (!now_floor && regrab_block <= 0.0f && level) {
		const Vector2 p = get_position();
		// in the water, only a ledge within reach will do (no clinging to the bank)
		const bool toward = move_input * facing > 0.3f;
		const bool cling = toward && !level->in_water(p);
		if (v.y > -250.0f && try_ledge_grab(p, toward, toward || in->is_action_pressed("jump"))) {
			return;
		}
		if (cling && find_trunk_grab(p, true)) {
			return;
		}
		float fx;
		if (cling && find_climb_face(p, facing, fx)) {
			climb_on_trunk = false;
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
