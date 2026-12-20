#include "lion.h"
#include "baboon.h"
#include "level.h"
#include "lion_rig.h"

#include <godot_cpp/classes/collision_shape2d.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/rectangle_shape2d.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <cmath>

using namespace godot;

static float damp_to(float v, float target, float dt) {
	return v + (target - v) * (1.0f - std::exp(-10.0f * dt));
}

static float smoothstep(float a, float b, float x) {
	float t = Math::clamp((x - a) / (b - a), 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}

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
	// Own layer (4), colliding with terrain only: no tree boughs (lions can't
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
	leaping = true;
	leap_vx = p_vx;
	jump_count++;
}

void Lion::_physics_process(double p_delta) {
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	const float dt = (float)p_delta;
	if (showcase) {
		step_showcase(dt);
	} else if (pacing || !target) {
		step_pace(dt);
	} else {
		step_hunt(dt);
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
	} else if (leaping) {
		v.x = leap_vx; // a step's face doesn't stop a leap that clears it
	}
	skidding = grounded && std::abs(v.x) > 380.0f && std::abs(target) < std::abs(v.x) - 150.0f;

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

// ---------------------------------------------------------------- hunting

static const float HALF_BODY = 105.0f; // half the collision box

int Lion::ground_row(int col) const {
	// the first solid cell at or below a little above the feet (steps up count)
	const int h = level->get_height_px() / Level::TILE;
	int r = Math::max(0, Level::cell_of(get_position().y - 1.0f) - 3);
	while (r < h && !level->is_solid_cell(col, r)) {
		r++;
	}
	return r;
}

// Home range: level ground either side of where the lion was placed, up to a
// drop of more than one tile (a pit or cliff) or a wall it can't hop. Lions
// keep to their range; it's also what makes a pit a way to escape one.
void Lion::find_territory() {
	const Vector2 p = get_position();
	pace_home = p.x;
	pace_init = true;
	terr_min = terr_max = p.x;
	if (!level) {
		return;
	}
	const int c0 = Level::cell_of(p.x);
	const int span = 24; // tiles each way at most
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
		float edge = d > 0 ? (c + 1) * (float)Level::TILE - HALF_BODY - 6.0f : c * (float)Level::TILE + HALF_BODY + 6.0f;
		(d > 0 ? terr_max : terr_min) = edge;
	}
	terr_min = Math::min(terr_min, p.x);
	terr_max = Math::max(terr_max, p.x);
	pace_range = Math::max(0.0f, Math::min(pace_range, Math::min(terr_max - p.x, p.x - terr_min)));
}

bool Lion::target_reachable() const {
	if (!target) {
		return false;
	}
	const Vector2 tp = target->get_position();
	if (tp.x < terr_min - 140.0f || tp.x > terr_max + 140.0f) {
		return false; // outside its range (across a pit)
	}
	return get_position().y - tp.y < reach_height;
}

// Speed limited so it can still stop before the edge of its range.
float Lion::edge_limited(float speed) const {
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

// A low step (one or two tiles) just ahead: leap up it.
void Lion::hop_steps() {
	if (!grounded || !level || std::abs(want_speed) < 1.0f) {
		return;
	}
	const int d = want_speed > 0 ? 1 : -1;
	if (d != facing) {
		return;
	}
	const float vx = get_velocity().x;
	const int here = ground_row(Level::cell_of(get_position().x));
	const int ahead = ground_row(Level::cell_of(get_position().x + d * (HALF_BODY + 14.0f + std::abs(vx) * 0.12f)));
	const int rise = here - ahead;
	if (rise >= 1 && rise <= 2) {
		float h = rise * (float)Level::TILE + 46.0f;
		leap(std::sqrt(2.0f * gravity * h), d * Math::max(std::abs(vx), 230.0f));
	}
}

// Claws: the front of the lion against the baboon's body.
bool Lion::try_strike() {
	if (!target || target->hurt_timer > 0.0f) {
		return false;
	}
	const Vector2 me = get_position(), tp = target->get_position();
	// from under the chest to a forepaw's reach beyond the nose
	const float ahead = (tp.x - me.x) * facing;
	const bool level_ok = tp.y > me.y - 190.0f && tp.y < me.y + 90.0f; // a step below too
	if (ahead < -20.0f || ahead > HALF_BODY + 55.0f || !level_ok) {
		return false;
	}
	if (!target->hurt(hit_damage)) {
		return false;
	}
	target->knockback(Vector2(facing * 480.0f, -520.0f));
	strike_count++;
	return true;
}

void Lion::set_ai(int s) {
	if (log_ai) {
		static const char *names[] = { "idle", "notice", "stalk", "charge", "pounce", "recover", "tired", "wait", "leave" };
		UtilityFunctions::print("lion ", names[ai], " -> ", names[s], " after ", ai_t, "s  lion x ", get_position().x,
				"  baboon ", target ? target->get_position() : Vector2(), "  stamina ", stamina, "  health ", target ? target->health : 0.0f, " y ", get_position().y);
	}
	ai = s;
	ai_t = 0.0f;
	wait_events = 0;
	if (s == AI_POUNCE) {
		hit_this_pounce = false;
	}
	if (s == AI_LEAVE) {
		ignore_t = ignore_time;
	}
	if (s == AI_IDLE) {
		pace_pause = 0.0f;
	}
}

void Lion::step_hunt(float dt) {
	if (!pace_init) {
		find_territory();
		seen_respawns = target->respawn_count;
	}
	if (target->respawn_count != seen_respawns) {
		seen_respawns = target->respawn_count;
		if (ai != AI_IDLE) {
			set_ai(AI_LEAVE);
			ignore_t = 3.0f;
		}
	}
	ai_t += dt;
	ignore_t = Math::max(0.0f, ignore_t - dt);

	const Vector2 me = get_position(), tp = target->get_position();
	const float dx = tp.x - me.x;
	const int dir = dx >= 0 ? 1 : -1;
	const float dist = std::abs(dx);
	const bool reach = target_reachable();
	out_of_reach_t = reach ? 0.0f : out_of_reach_t + dt;
	if (ai != AI_CHARGE && ai != AI_POUNCE && ai != AI_RECOVER) {
		stamina = Math::min(1.0f, stamina + dt / 6.0f);
	}

	crouch = 0.0f;
	panting = false;
	want_lie = false;
	float snarl_tgt = 0.0f;

	switch (ai) {
		case AI_IDLE: {
			step_pace(dt);
			if (ignore_t <= 0.0f && reach && dist < notice_range) {
				set_ai(AI_NOTICE);
			}
		} break;
		case AI_NOTICE: {
			want_speed = dir * 2.0f; // stop, and turn to face it
			crouch = smoothstep(0.2f, 0.7f, ai_t) * 0.5f;
			if (!reach) {
				set_ai(AI_IDLE);
			} else if (ai_t > 0.7f) {
				set_ai(dist < charge_range ? AI_CHARGE : AI_STALK);
			}
		} break;
		case AI_STALK: {
			crouch = 1.0f;
			want_speed = dir * stalk_speed;
			const bool fleeing = target->get_velocity().x * dir > 380.0f;
			if (try_strike()) {
				set_ai(AI_RECOVER);
			} else if (out_of_reach_t > 0.6f) {
				set_ai(AI_WAIT);
			} else if (dist < charge_range || (fleeing && dist < notice_range)) {
				set_ai(AI_CHARGE);
			} else if (dist > notice_range * 1.4f) {
				set_ai(AI_IDLE);
			}
		} break;
		case AI_CHARGE: {
			want_speed = dir * run_speed;
			snarl_tgt = 0.35f;
			stamina -= dt / charge_time;
			const float vx = get_velocity().x;
			if (try_strike()) {
				set_ai(AI_RECOVER);
			} else if (out_of_reach_t > 0.4f) {
				set_ai(AI_WAIT);
			} else if (stamina <= 0.0f) {
				set_ai(AI_TIRED);
			} else if (grounded && facing == dir && dist < pounce_range && vx * dir > 250.0f) {
				float pvx = dir * Math::max(std::abs(vx), 520.0f);
				float land = me.x + pvx * (2.0f * 520.0f / gravity);
				if (land > terr_min && land < terr_max) { // not off the edge of its range
					leap(520.0f, pvx);
					stamina -= 0.15f;
					set_ai(AI_POUNCE);
				}
			} else if (grounded && facing == dir && dist < 170.0f && std::abs(vx) < 250.0f) {
				float land = me.x + dir * 320.0f * (2.0f * 380.0f / gravity);
				if (land > terr_min && land < terr_max) {
					leap(380.0f, dir * 320.0f); // a short spring from close range
					stamina -= 0.15f;
					set_ai(AI_POUNCE);
				}
			}
		} break;
		case AI_POUNCE: {
			snarl_tgt = 1.0f;
			want_speed = get_velocity().x; // keep the momentum, no steering
			if (!hit_this_pounce && try_strike()) {
				hit_this_pounce = true;
			}
			if (grounded && ai_t > 0.15f) {
				want_speed = 0.0f;
				set_ai(AI_RECOVER);
			}
		} break;
		case AI_RECOVER: {
			// a beat to land and snarl: the window to get away
			want_speed = 0.0f;
			snarl_tgt = 1.0f - smoothstep(0.4f, 1.1f, ai_t);
			if (ai_t > 1.1f) {
				if (stamina < 0.25f) {
					set_ai(AI_TIRED);
				} else if (!reach) {
					set_ai(AI_WAIT);
				} else {
					set_ai(dist < charge_range ? AI_CHARGE : AI_STALK);
				}
			}
		} break;
		case AI_TIRED: {
			panting = true;
			want_speed = (reach && dist > 200.0f) ? dir * walk_speed : 0.0f;
			if (try_strike()) {
				set_ai(AI_RECOVER);
			} else if (out_of_reach_t > 1.0f) {
				set_ai(AI_WAIT);
			} else if (ai_t > 3.5f && stamina >= 0.6f) {
				set_ai(AI_STALK);
			}
		} break;
		case AI_WAIT: {
			// Below the tree (or at the edge of its range): watch, pace, lie
			// down, yawn, then give up. Lions can't climb.
			panting = stamina < 0.5f && ai_t < 3.0f;
			const float wx = Math::clamp(tp.x, terr_min, terr_max);
			const float far_away = std::abs(wx - tp.x) + std::abs(me.y - tp.y);
			if (ai_t < 3.5f) {
				float d = wx - me.x;
				want_speed = std::abs(d) > 50.0f ? Math::sign(d) * (std::abs(d) > 400.0f ? trot_speed : walk_speed) : (tp.x > me.x ? 2.0f : -2.0f);
			} else if (ai_t < 6.5f) {
				float goal = wx + wait_side * 110.0f;
				if ((goal - me.x) * wait_side <= 0.0f) {
					wait_side = -wait_side;
				}
				want_speed = wait_side * walk_speed;
			} else {
				want_speed = 0.0f;
				want_lie = std::abs(get_velocity().x) < 20.0f || want_lie;
				if (wait_events == 0 && ai_t > 8.0f) {
					yawn();
					wait_events = 1;
				}
			}
			if (reach && dist < charge_range && out_of_reach_t == 0.0f) {
				// down from the tree: up and after it (from lying down it's slower)
				set_ai(ai_t > 6.5f ? AI_NOTICE : AI_CHARGE);
			} else if (ai_t > give_up_time || (far_away > 900.0f && ai_t > 3.5f)) {
				set_ai(AI_LEAVE);
			}
		} break;
		case AI_LEAVE: {
			float d = pace_home - me.x;
			want_speed = std::abs(d) > 20.0f ? Math::sign(d) * walk_speed : 0.0f;
			if (std::abs(d) <= 20.0f) {
				set_ai(AI_IDLE);
			}
		} break;
	}
	snarl = damp_to(snarl, snarl_tgt, dt);
	if (!grounded) {
		return;
	}
	want_speed = edge_limited(want_speed);
	hop_steps();
}
