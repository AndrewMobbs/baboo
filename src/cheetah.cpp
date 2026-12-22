#include "cheetah.h"
#include "baboon.h"
#include "cheetah_rig.h"
#include "level.h"
#include "rig_util.h"

#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <cmath>

using namespace godot;
using cat::damp_to;
using cat::smoothstep;

Cheetah::Cheetah() {
	walk_speed = 100.0f;
	trot_speed = 260.0f;
	run_speed = 1300.0f; // well over the baboon's 600 px/s gallop: on open ground, running fails
	accel = 800.0f;
	run_accel = 2600.0f; // the explosive start
	decel = 3500.0f; // brakes hard: it can sprint almost to the edge of its ground
	turn_speed = 130.0f; // turns tight, the tail as a rudder
	skid_speed = 450.0f;
	box_size = Vector2(150, 84);
	half_body = 75.0f;
}

CatRig *Cheetah::make_rig() {
	return memnew(CheetahRig);
}

void Cheetah::think(float dt) {
	if (gone) {
		step_gone(dt);
		return;
	}
	if (showcase) {
		step_showcase(dt);
	} else if (target) {
		step_hunt(dt);
	} else {
		want_lie = true;
	}
}

bool Cheetah::reachable() const {
	if (!target || target->is_swimming() || !in_range(target->get_position().x, 100.0f)) {
		return false;
	}
	return get_position().y - target->get_position().y < reach_height;
}

bool Cheetah::scare_landed(float dist) const {
	if (!target || target->display_threat() <= 0.0f || dist > scare_range) {
		return false;
	}
	// it has to be facing the baboon: a display behind its back does nothing
	return (target->get_position().x - get_position().x) * facing > 0.0f;
}

void Cheetah::set_ai(int s) {
	if (log_ai) {
		static const char *names[] = { "idle", "notice", "stalk", "set", "sprint", "recover", "tired", "back-off",
			"hesitate", "flee", "wait", "home" };
		UtilityFunctions::print("cheetah ", names[ai], " -> ", names[s], " after ", ai_t, "s  x ", get_position().x,
				"  baboon ", target ? target->get_position() : Vector2(), "  stamina ", stamina, "  health ",
				target ? target->health : 0.0f, "  display ", target ? target->display_t : -1.0f);
	}
	ai = s;
	ai_t = 0.0f;
	waver_t = 0.0f;
}

void Cheetah::leave() {
	gone = true;
	gone_t = 0.0f;
	kinematic = true; // no physics while it's away
	want_speed = 0.0f;
	set_velocity(Vector2());
	set_visible(false);
	set_collision_layer(0);
	set_collision_mask(0);
	if (log_ai) {
		UtilityFunctions::print("cheetah gone");
	}
}

// Back at its lying-up spot, rested.
void Cheetah::come_back(const char *p_why) {
	if (log_ai) {
		UtilityFunctions::print("cheetah back (", p_why, ") after ", gone_t, "s  x ", home_pos.x, "  baboon ", target->get_position());
	}
	gone = false;
	kinematic = false;
	fade = 1.0f;
	stamina = 1.0f;
	unreach_t = 0.0f;
	ignore_t = 3.0f;
	want_speed = 0.0f;
	set_modulate(Color(1, 1, 1, 1));
	set_position(home_pos);
	set_velocity(Vector2());
	reset_physics_interpolation();
	set_collision_layer(4); // as in BigCat::_ready
	set_collision_mask(1);
	set_visible(true);
	set_ai(AI_IDLE);
}

void Cheetah::reset() {
	if (home_set) {
		come_back("reset");
		ignore_t = 0.0f;
	}
}

void Cheetah::step_gone(float dt) {
	want_speed = 0.0f;
	if (!target) {
		return;
	}
	if (target->respawn_count != seen_respawns) {
		seen_respawns = target->respawn_count;
		come_back("respawn");
		return;
	}
	gone_t += dt;
	const float clear = Math::max(return_min, return_slack * (terr_max - terr_min) / target->trot_speed);
	// out of sight, and too far off to pounce the moment it's back
	if (gone_t > clear && std::abs(target->get_position().x - home_pos.x) > notice_range
			&& !rig::view_rect(this, 200.0f).has_point(home_pos)) {
		come_back("timeout");
	}
}

void Cheetah::step_hunt(float dt) {
	if (!home_set) {
		set_home();
		home_pos = get_position();
		seen_respawns = target->respawn_count;
	}
	if (target->respawn_count != seen_respawns) {
		seen_respawns = target->respawn_count;
		if (ai == AI_FLEE) {
			come_back("respawn");
		} else if (ai != AI_IDLE) {
			set_ai(AI_HOME);
			ignore_t = 3.0f;
		}
	}
	ai_t += dt;
	ignore_t = Math::max(0.0f, ignore_t - dt);

	const Vector2 me = get_position(), tp = target->get_position();
	const float dx = tp.x - me.x;
	const int dir = dx >= 0 ? 1 : -1;
	const float dist = std::abs(dx);
	// out of reach only once it has stayed out of reach a moment: a hop
	// doesn't make the baboon safe
	if (reachable()) {
		unreach_t = 0.0f;
	} else {
		unreach_t += dt;
	}
	const bool reach = unreach_t < 0.5f;
	if (ai != AI_SPRINT) {
		stamina = Math::min(1.0f, stamina + dt / 8.0f); // slow to recover
	}

	crouch = 0.0f;
	coil = 0.0f;
	fear = 0.0f;
	startle = 0.0f;
	panting = false;
	wavering = false;
	want_lie = false;
	float snarl_tgt = 0.0f;
	bool limit = true; // keep to its range

	switch (ai) {
		case AI_IDLE: {
			want_speed = 0.0f;
			want_lie = true; // lying up, head up, watching
			if (ignore_t <= 0.0f && reach && dist < notice_range) {
				set_ai(AI_NOTICE);
			}
		} break;
		case AI_NOTICE: {
			want_speed = dir * 2.0f; // up, and turn to face it
			if (!reach) {
				set_ai(AI_HOME);
			} else if (ai_t > 0.6f) {
				set_ai(dist < set_range ? AI_SET : AI_STALK);
				set_len = set_time;
			}
		} break;
		case AI_STALK: {
			crouch = 1.0f;
			want_speed = dir * stalk_speed;
			const bool fleeing = target->get_velocity().x * dir > 380.0f;
			if (!reach) {
				set_ai(AI_WAIT);
			} else if (target->display_threat() > 0.0f && dist < notice_range) {
				set_ai(AI_HESITATE); // too early: it isn't committed yet
			} else if (dist < set_range || fleeing) {
				set_len = fleeing ? set_time_fleeing : set_time;
				set_ai(AI_SET);
			}
		} break;
		case AI_SET: {
			// still, low, haunches gathered, tail tip twitching: about to go
			want_speed = dir * 2.0f;
			crouch = 1.0f;
			coil = 1.0f;
			// near enough to scare: its nerve goes. It bluffs as cheetahs do, with
			// a spit and a stomp: up out of the crouch, hissing, ears flat, dust off
			// its forepaws. That's the cue to display, so it has to be plain.
			wavering = reach && dist < scare_range;
			if (wavering && waver_t <= 0.0f) {
				stomp();
			}
			waver_t += wavering ? dt : 0.0f;
			if (wavering) {
				crouch = 0.0f;
				coil = 0.3f;
				fear = 0.0f;
				startle = 1.0f;
				snarl_tgt = 1.0f;
				snarl = 1.0f; // all at once
			}
			if (target->get_velocity().x * dir > 380.0f) {
				set_len = Math::min(set_len, set_time_fleeing); // prey that bolts sets it off
			}
			if (scare_landed(dist)) {
				set_ai(AI_FLEE);
			} else if (!reach) {
				set_ai(AI_WAIT);
			} else if (wavering && set_len > set_time_fleeing ? waver_t >= waver_time : ai_t >= set_len) {
				set_ai(AI_SPRINT);
			}
		} break;
		case AI_SPRINT: {
			want_speed = dir * run_speed;
			stamina -= dt / sprint_time;
			if (ai_t < scare_grace && dist > 200.0f && scare_landed(dist)) {
				set_ai(AI_FLEE); // still just about the set
			} else if (try_strike(hit_damage, Vector2(420.0f, -450.0f), half_body + 45.0f, reach_height + 40.0f)) {
				set_ai(AI_RECOVER); // the swipe that trips the prey
			} else if (!reach && ai_t > 0.3f) {
				set_ai(AI_WAIT);
			} else if (stamina <= 0.0f) {
				set_ai(AI_TIRED);
			}
		} break;
		case AI_RECOVER: {
			want_speed = 0.0f;
			snarl_tgt = 0.6f * (1.0f - smoothstep(0.3f, 0.9f, ai_t));
			if (ai_t > 0.9f) {
				if (stamina < 0.3f) {
					set_ai(AI_TIRED);
				} else if (reach && dist < set_range) {
					set_len = reset_time;
					set_ai(AI_SET); // gathers itself again (another chance to scare it)
				} else {
					set_ai(AI_BACK_OFF);
				}
			}
		} break;
		case AI_TIRED: {
			// a sprint leaves it spent: it lies down and pants
			panting = true;
			want_speed = 0.0f;
			want_lie = std::abs(get_velocity().x) < 20.0f || want_lie;
			if (ai_t > 6.0f && stamina > 0.7f) {
				set_ai(AI_BACK_OFF);
			}
		} break;
		case AI_BACK_OFF: {
			// walk away to stalk again from a distance
			want_speed = -dir * walk_speed;
			if (!reach) {
				set_ai(AI_HOME);
			} else if (dist > set_range + 80.0f || ai_t > 6.0f) {
				set_ai(AI_STALK);
			}
		} break;
		case AI_HESITATE: {
			// stops short, ears back, then carries on stalking
			want_speed = dir * 2.0f;
			crouch = 0.6f;
			fear = 0.5f * (1.0f - smoothstep(0.6f * hesitate_time, hesitate_time, ai_t));
			if (ai_t > hesitate_time) {
				set_ai(reach ? AI_STALK : AI_HOME);
			}
		} break;
		case AI_FLEE: {
			// a startled hiss, then away for good: over the pit at the end of
			// its range and off
			limit = false;
			if (ai_t < 0.3f) {
				want_speed = 0.0f;
				snarl_tgt = 1.0f;
				fear = 1.0f;
				flee_dir = -dir;
				break;
			}
			fear = 1.0f;
			want_speed = flee_dir * run_speed * 0.9f;
			const float edge = flee_dir > 0 ? terr_max : terr_min;
			if (grounded && facing == flee_dir && (edge - me.x) * flee_dir < 60.0f && in_range(me.x, 10.0f)) {
				leap(560.0f, flee_dir * Math::max(std::abs(get_velocity().x), 700.0f));
			}
			if (!in_range(me.x, 250.0f) || ai_t > 7.0f) {
				fade = Math::max(0.0f, fade - dt / 0.6f);
				set_modulate(Color(1, 1, 1, fade));
				if (fade <= 0.0f) {
					leave();
					return;
				}
			}
		} break;
		case AI_WAIT: {
			// the baboon is out of its range: watch the edge a moment
			want_speed = dir * 2.0f;
			if (reach && dist < notice_range) {
				set_ai(AI_STALK);
			} else if (ai_t > 2.5f) {
				set_ai(AI_HOME);
			}
		} break;
		case AI_HOME: {
			float d = home_x - me.x;
			want_speed = std::abs(d) > 20.0f ? Math::sign(d) * walk_speed : 0.0f;
			if (std::abs(d) <= 20.0f) {
				set_ai(AI_IDLE);
			} else if (ignore_t <= 0.0f && reach && dist < set_range) {
				set_ai(AI_STALK);
			}
		} break;
	}
	snarl = damp_to(snarl, snarl_tgt, dt);
	if (!grounded) {
		return;
	}
	if (limit) {
		want_speed = edge_limited(want_speed);
	}
	hop_steps();
}

// Its gaits and poses in turn, for capture and review: stand, walk, trot,
// sprint, skid, stalk, gather, spring, lie panting, hiss, bolt.
void Cheetah::step_showcase(float dt) {
	struct Step {
		float dur, speed;
		bool lie;
		float crouch, coil, fear, snarl;
		bool pant;
	};
	static const Step steps[] = {
		{ 2.0f, 0.0f, false, 0, 0, 0, 0, false },     // 0 stand
		{ 2.5f, 100.0f, false, 0, 0, 0, 0, false },   // 1 walk
		{ 2.0f, 260.0f, false, 0, 0, 0, 0, false },   // 2 trot
		{ 1.8f, 1300.0f, false, 0, 0, 0, 0, false },   // 3 sprint
		{ 1.2f, 0.0f, false, 0, 0, 0, 0, false },     // 4 skid to a stop
		{ 0.8f, 0.0f, false, 0, 0, 0, 0, false },     // 5 stand
		{ 3.0f, -80.0f, false, 1, 0, 0, 0, false },   // 6 turn, stalk
		{ 1.2f, 0.0f, false, 1, 1, 0, 0, false },     // 7 gathered (the set)
		{ 1.4f, -1300.0f, false, 0, 0, 0, 0, false },  // 8 spring into a sprint
		{ 1.2f, 0.0f, false, 0, 0, 0, 0, false },     // 9 stop
		{ 4.0f, 0.0f, true, 0, 0, 0, 0, true },       // 10 lie, panting
		{ 1.0f, 0.0f, false, 0, 0, 0, 0, false },     // 11 up
		{ 1.0f, 0.0f, false, 0, 0, 1, 1, false },     // 12 hiss, startled
		{ 2.0f, 600.0f, false, 0, 0, 1, 0, false },   // 13 bolt
		{ 1.2f, 0.0f, false, 0, 0, 0, 0, false },     // 14 stop
	};
	const int n = (int)(sizeof(steps) / sizeof(steps[0]));
	float total = 0.0f;
	for (const Step &s : steps) {
		total += s.dur;
	}
	showcase_t += dt;
	float tt = std::fmod(showcase_t, total), acc = 0.0f;
	int i = 0;
	for (i = 0; i < n - 1; i++) {
		if (tt < acc + steps[i].dur) {
			break;
		}
		acc += steps[i].dur;
	}
	const Step &s = steps[i];
	want_speed = s.speed;
	want_lie = s.lie;
	crouch = s.crouch;
	coil = s.coil;
	fear = s.fear;
	snarl = damp_to(snarl, s.snarl, dt);
	panting = s.pant;
}
