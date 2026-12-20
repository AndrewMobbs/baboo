#include "lion.h"
#include "baboon.h"
#include "level.h"
#include "lion_rig.h"

#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <cmath>

using namespace godot;
using cat::damp_to;
using cat::smoothstep;

CatRig *Lion::make_rig() {
	return memnew(LionRig);
}

void Lion::think(float dt) {
	if (showcase) {
		step_showcase(dt);
	} else if (pacing || !target) {
		step_pace(dt);
	} else {
		step_hunt(dt);
	}
}

void Lion::step_pace(float dt) {
	const float x = get_position().x;
	if (!home_set) {
		set_home();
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
	if ((x - home_x) * pace_dir >= pace_range) {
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

bool Lion::target_reachable() const {
	if (!target || target->is_swimming()) {
		return false; // cats don't swim: the river is an escape
	}
	const Vector2 tp = target->get_position();
	if (!in_range(tp.x, 140.0f)) {
		return false; // outside its range (across a pit)
	}
	return get_position().y - tp.y < reach_height;
}

bool Lion::strike() {
	return try_strike(hit_damage, Vector2(480.0f, -520.0f), half_body + 55.0f);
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
	if (!home_set) {
		set_home();
		pace_range = Math::max(0.0f, Math::min(pace_range, Math::min(terr_max - home_x, home_x - terr_min)));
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
			if (strike()) {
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
			if (strike()) {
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
			if (!hit_this_pounce && strike()) {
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
			if (strike()) {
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
			float d = home_x - me.x;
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
