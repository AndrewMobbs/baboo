#include "crocodile.h"
#include "baboon.h"
#include "croc_rig.h"
#include "level.h"
#include "rig_util.h"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <cmath>

using namespace godot;
using namespace godot::rig;

namespace {
constexpr float SUB_DEPTH = 34.0f; // node depth below the surface per unit of `sub`
constexpr float TURN_DEPTH = 2.4f;  // `sub` while turning round, out of sight
constexpr float LUNGE_TIME = 0.26f, LUNGE_SNAP = 0.19f;
constexpr float HOLD_TIME = 0.3f, RETURN_TIME = 0.7f;
constexpr float BITE_TIME = 0.22f, BITE_SNAP = 0.14f;
constexpr float BITE_LURCH = 24.0f; // rig units
constexpr float DIVE_TIME = 2.0f;
// where the jaws are at the top of a lunge (bend() with rise 1, fwd 45, at
// BITE_X), ahead of the node: lined up under a baboon on a log
constexpr float LUNGE_AHEAD = 190.0f;

float approach(float v, float target, float step) {
	return v < target ? Math::min(v + step, target) : Math::max(v - step, target);
}
} // namespace

void Crocodile::_ready() {
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	// find the river under the spawn point (the marker sits just above it)
	Vector2 p = get_position();
	if (!level || !level->water_span(p.x, x0, x1, surf)) {
		UtilityFunctions::push_warning("Crocodile: no water under x ", p.x);
		x0 = p.x - 200.0f;
		x1 = p.x + 200.0f;
		surf = p.y;
	}
	p.x = Math::clamp(p.x, lo(facing), hi(facing));
	p.y = surf;
	set_position(p);
	rig = memnew(CrocRig);
	rig->set_name("Rig");
	add_child(rig);
	rig->set_body(this);
}

void Crocodile::reset(float along, int p_facing) {
	facing = p_facing;
	ai = AI_LURK;
	ai_t = vx = rise = fwd = gape = tense = shake = roll = 0.0f;
	sub = 0.26f;
	cooldown = react = pause_t = far_t = turn_cool = 0.0f;
	turn_to = 0;
	struck = false;
	set_position(Vector2(Math::lerp(lo(facing), hi(facing), along), surf));
}

// ---------------------------------------------------------------- body

Vector2 Crocodile::bend(Vector2 p) const {
	// behind the skull the neck and body trail back almost level, easing down out
	// of sight, with the tail's beat felt as a slow sway down there
	if (p.x < NECK_X) {
		const Vector2 S(NECK_X, 8.0f);
		float k = clamp01((NECK_X - p.x) / 150.0f);
		p.y += tail_amp * k * std::sin(tail_phase - p.x * 0.05f);
		float a = -0.36f * k; // a long, gentle curve
		p = S + rot(p - S, a);
	}
	// lunge: head and shoulders rear up out of the water and surge forward
	if (rise > 0.0f) {
		const Vector2 P(-10.0f, 10.0f);
		float a = -rise * 0.55f * smoothstep(-50.0f, NECK_X, p.x); // the skull stays rigid
		p = P + rot(p - P, a);
		p.y -= rise * 16.0f;
	}
	// the jaws clamp and wrench
	if (shake != 0.0f) {
		const Vector2 P(-10.0f, 10.0f);
		p = P + rot(p - P, shake * smoothstep(-50.0f, NECK_X, p.x));
	}
	p.x += fwd;
	return p;
}

// ---------------------------------------------------------------- movement

// Node x range keeping the head inside the river (the body behind may run
// under the far bank: it's deep, and the bank is drawn in front of it).
float Crocodile::lo(int f) const {
	float a = f > 0 ? x0 + 12.0f : x0 + SNOUT * SCALE + 4.0f;
	float b = f > 0 ? x1 - SNOUT * SCALE - 4.0f : x1 - 12.0f;
	return a <= b ? a : (x0 + x1) * 0.5f;
}

float Crocodile::hi(int f) const {
	float a = f > 0 ? x0 + 12.0f : x0 + SNOUT * SCALE + 4.0f;
	float b = f > 0 ? x1 - SNOUT * SCALE - 4.0f : x1 - 12.0f;
	return a <= b ? b : (x0 + x1) * 0.5f;
}

bool Crocodile::head_at_wall() const {
	const float x = get_position().x;
	return facing > 0 ? x >= hi(facing) - 20.0f : x <= lo(facing) + 20.0f;
}

// Turning round: it sinks out of sight, and comes back up facing the other way.
void Crocodile::want_face(int f) {
	if (f != 0 && f != facing && turn_to == 0 && turn_cool <= 0.0f) {
		turn_to = f;
	}
}

void Crocodile::move_to(float x, float speed, float dt) {
	const float px = get_position().x;
	float want = Math::clamp((x - px) * 3.0f, -speed, speed);
	vx = approach(vx, want, 420.0f * dt);
}

// ---------------------------------------------------------------- senses

bool Crocodile::baboon_in_river() const {
	if (!target || !target->is_swimming() || target->is_seized()) {
		return false;
	}
	const Vector2 bp = target->get_position();
	return bp.x > x0 && bp.x < x1 && bp.y > surf - 10.0f && bp.y < surf + 400.0f;
}

bool Crocodile::baboon_near() const {
	if (!target) {
		return false;
	}
	const Vector2 bp = target->get_position();
	return bp.x > x0 - notice_dist && bp.x < x1 + notice_dist && bp.y > surf - 320.0f && bp.y < surf + 400.0f;
}

// A baboon at the edge of the bank the head is at, low enough to reach.
bool Crocodile::bank_target() const {
	if (!target || target->is_swimming() || target->hurt_timer > 0.0f || !head_at_wall()) {
		return false;
	}
	const Vector2 bp = target->get_position();
	const float wall = facing > 0 ? x1 : x0;
	const float d = (bp.x - wall) * facing; // + up the bank, - out over the water
	return d > -70.0f && d < 120.0f && bp.y > surf - lunge_reach_up && bp.y < surf + 20.0f;
}

// A baboon out on a log (a one-way platform) over the river, low enough to reach.
bool Crocodile::log_target() const {
	if (!target || target->is_swimming() || target->hurt_timer > 0.0f) {
		return false;
	}
	const Vector2 bp = target->get_position();
	return bp.x > x0 + 8.0f && bp.x < x1 - 8.0f && bp.y > surf - lunge_reach_up && bp.y < surf - 8.0f;
}

// Are the jaws (at the bite point) on the baboon's body box?
bool Crocodile::jaws_on_baboon(float slack) const {
	if (!target) {
		return false;
	}
	const Vector2 w = local_to_world(Vector2(BITE_X, 8.0f));
	const Vector2 bp = target->get_position();
	const float dx = Math::max(0.0f, std::abs(w.x - bp.x) - 46.0f);
	const float dy = w.y < bp.y - 80.0f ? bp.y - 80.0f - w.y : Math::max(0.0f, w.y - bp.y);
	return dx * dx + dy * dy < slack * slack;
}

// ---------------------------------------------------------------- behaviour

void Crocodile::set_ai(int s) {
	if (log_ai) {
		static const char *names[] = { "lurk", "watch", "tense", "lunge", "hold", "return", "chase", "bite-tense", "bite", "roll", "dive" };
		UtilityFunctions::print("croc ", names[ai], " -> ", names[s], " after ", ai_t, "s  croc x ", get_position().x, " facing ", facing,
				"  baboon ", target ? target->get_position() : Vector2(), "  health ", target ? target->health : 0.0f);
	}
	ai = s;
	ai_t = 0.0f;
	if (s == AI_TENSE && level) {
		// rings from the head as it sinks: part of the tell
		level->splash(Vector2(local_to_world(Vector2(56.0f, 0.0f)).x, surf), 0.28f);
	}
	struck = false;
}

void Crocodile::finish_roll() {
	if (target && target->is_seized()) {
		target->dead = true; // pulled under: the level starts again
	}
}

void Crocodile::_physics_process(double p_delta) {
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	const float dt = (float)p_delta;
	ai_t += dt;
	cooldown = Math::max(0.0f, cooldown - dt);
	turn_cool = Math::max(0.0f, turn_cool - dt);
	const float mid = (x0 + x1) * 0.5f;
	const Vector2 bp = target ? target->get_position() : Vector2();
	if (rolling) {
		roll += 1.5f * dt;
		gape = 0.3f + 0.3f * std::sin(roll * 0.23f);
		set_position(Vector2(get_position().x, surf - 110.0f));
		return;
	}
	const bool in_river = !showcase && baboon_in_river();
	const bool near = !showcase && baboon_near();

	float sub_t = 0.0f, tense_t = 0.0f, rise_t = 0.0f, fwd_t = 0.0f, gape_t = 0.0f;
	float speed_k = 0.0f; // swimming effort (tail beat)

	switch (ai) {
		case AI_LURK: {
			sub_t = 0.26f + 0.04f * std::sin(ai_t * 0.9f); // eyes and nostrils up, breathing
			if (pause_t > 0.0f) {
				pause_t -= dt;
				move_to(get_position().x, patrol_speed, dt);
				if (pause_t <= 0.0f) {
					want_face(-facing);
				}
			} else {
				float end = facing > 0 ? hi(facing) : lo(facing);
				move_to(end, patrol_speed, dt);
				if (std::abs(end - get_position().x) < 4.0f) {
					pause_t = 2.0f + 1.5f * std::abs(std::sin(ai_t * 3.1f));
				}
			}
			if (in_river) {
				react += dt;
				if (react >= react_lurk) {
					set_ai(AI_CHASE);
				}
			} else {
				react = 0.0f;
				if (near) {
					set_ai(AI_WATCH);
				}
			}
			if (showcase && ai_t > 3.0f) {
				show_side = -show_side;
				set_ai(AI_WATCH);
			}
			break;
		}
		case AI_WATCH: {
			sub_t = 0.36f; // it has seen something: lower, just the eyes and the tip of the snout
			int side = showcase ? show_side : (bp.x > mid ? 1 : -1);
			want_face(side);
			// a baboon out on a log: get under it (jaws reaching to where it stands)
			// and burst up; otherwise shadow it to the nearer bank
			const bool on_log = !showcase && log_target();
			bool log_lined_up = false;
			if (on_log) {
				move_to(Math::clamp(bp.x - facing * LUNGE_AHEAD, lo(facing), hi(facing)), log_speed, dt);
				log_lined_up = std::abs(get_position().x + facing * LUNGE_AHEAD - bp.x) < 40.0f;
			} else {
				move_to(facing > 0 ? hi(facing) : lo(facing), watch_speed, dt);
			}
			if (in_river) {
				react += dt;
				if (react >= react_watch) {
					set_ai(AI_CHASE);
				}
				break;
			}
			react = 0.0f;
			far_t = near ? 0.0f : far_t + dt;
			if (!showcase && far_t > 3.0f) {
				set_ai(AI_LURK);
			} else if (cooldown <= 0.0f && facing == side
					&& (showcase ? ai_t > 2.0f && head_at_wall() : on_log ? log_lined_up : bank_target())) {
				set_ai(AI_TENSE);
			}
			break;
		}
		case AI_TENSE:
			sub_t = 0.5f; // the eyes sink, and it draws back like a spring
			tense_t = 1.0f;
			fwd_t = -10.0f;
			move_to(get_position().x, watch_speed, dt);
			if (ai_t >= tense_time) {
				set_ai(AI_LUNGE);
				if (level) {
					level->splash(Vector2(local_to_world(Vector2(60.0f, 0.0f)).x, surf), 1.0f);
				}
			}
			break;
		case AI_LUNGE: {
			const float u = ai_t / LUNGE_TIME;
			rise = Math::max(rise, 1.0f - (1.0f - Math::min(u * 1.25f, 1.0f)) * (1.0f - Math::min(u * 1.25f, 1.0f)));
			rise_t = rise;
			fwd_t = 45.0f * rise;
			gape_t = ai_t < LUNGE_SNAP ? 1.0f : 0.0f;
			vx = 0.0f;
			if (!struck && ai_t >= LUNGE_SNAP) {
				struck = true;
				if (!showcase && target && !target->is_swimming() && target->hurt_timer <= 0.0f && jaws_on_baboon(40.0f)
						&& target->hurt(bank_damage)) {
					target->knockback(Vector2(facing * 430.0f, -420.0f)); // thrown up the bank
				}
			}
			if (ai_t >= LUNGE_TIME) {
				set_ai(AI_HOLD);
			}
			break;
		}
		case AI_HOLD:
			rise_t = 1.0f;
			fwd_t = 45.0f;
			shake = 0.075f * std::sin(ai_t * 40.0f) * std::exp(-ai_t * 7.0f);
			if (ai_t >= HOLD_TIME) {
				set_ai(AI_RETURN);
			}
			break;
		case AI_RETURN:
			sub_t = 0.15f;
			if (ai_t >= RETURN_TIME * 0.5f && ai_t - dt < RETURN_TIME * 0.5f && level) {
				level->splash(Vector2(local_to_world(Vector2(60.0f, 0.0f)).x, surf), 0.8f);
			}
			if (ai_t >= RETURN_TIME) {
				// a pause before the next lunge at the bank; in the water it goes straight after you
				const bool chase = showcase || in_river;
				cooldown = chase ? 0.0f : 1.6f;
				set_ai(chase ? AI_CHASE : AI_WATCH);
			}
			break;
		case AI_CHASE: {
			sub_t = 0.3f;
			speed_k = 1.0f;
			float tx = showcase ? (show_side > 0 ? x0 : x1) : bp.x;
			if (in_river) {
				// where it will be when the jaws shut, if it doesn't turn back, less
				// the lurch that carries them there
				tx = Math::clamp(tx + target->get_velocity().x * (bite_tense_time + BITE_SNAP) * bite_lead, x0 + 46.0f, x1 - 46.0f)
						- facing * BITE_LURCH * SCALE * bite_lead;
			}
			if (std::abs(tx - get_position().x) > 40.0f) {
				want_face(tx > get_position().x ? 1 : -1);
			}
			move_to(tx - facing * BITE_X * SCALE, chase_speed, dt);
			const float jaw_x = get_position().x + facing * BITE_X * SCALE;
			if (!showcase && !in_river) {
				cooldown = Math::max(cooldown, 0.4f);
				set_ai(AI_WATCH);
			} else if (cooldown <= 0.0f && std::abs(jaw_x - tx) < 50.0f && (tx - get_position().x) * facing > 0.0f) {
				set_ai(AI_BITE_TENSE);
			} else if (showcase && ai_t > 2.5f) {
				set_ai(AI_BITE_TENSE);
			}
			break;
		}
		case AI_BITE_TENSE:
			sub_t = 0.25f;
			tense_t = 0.7f;
			vx = approach(vx, 0.0f, 600.0f * dt);
			if (ai_t >= bite_tense_time) {
				set_ai(AI_BITE);
				if (level) {
					level->splash(Vector2(local_to_world(Vector2(BITE_X, 0.0f)).x, surf), 0.6f);
				}
			}
			break;
		case AI_BITE: {
			const float u = ai_t / BITE_TIME;
			sub_t = 0.1f;
			fwd_t = BITE_LURCH * std::sin((float)Math::PI * Math::min(u, 1.0f));
			fwd = fwd_t; // the lurch is quick: no smoothing
			rise_t = 0.2f;
			gape_t = ai_t < BITE_SNAP ? 1.0f : 0.0f;
			vx = 0.0f;
			if (!struck && ai_t >= BITE_SNAP) {
				struck = true;
				if (showcase) {
					set_ai(AI_ROLL);
					break;
				}
				if (target && in_river && target->hurt_timer <= 0.0f && jaws_on_baboon(30.0f)) {
					target->seize();
					target->facing = -facing;
					set_ai(AI_ROLL);
					break;
				}
			}
			// hauling itself out, not clear yet
			if (ai_t >= BITE_SNAP && ai_t - dt < BITE_SNAP && !showcase && target && !target->is_swimming() && target->hurt_timer <= 0.0f && jaws_on_baboon(30.0f)) {
				target->hurt(nip_damage);
			}
			if (ai_t >= BITE_TIME) {
				cooldown = miss_time;
				set_ai(in_river ? AI_CHASE : AI_WATCH);
			}
			break;
		}
		case AI_ROLL: {
			// thrash at the surface, then drag the baboon under
			sub_t = ai_t < 0.35f ? 0.3f : 2.3f;
			vx = 0.0f;
			roll += 11.0f * dt;
			splash_t -= dt;
			if (splash_t <= 0.0f && level) {
				splash_t = 0.16f;
				level->splash(Vector2(local_to_world(Vector2(40.0f, 0.0f)).x, surf), 0.55f);
			}
			if (target && target->is_seized()) {
				Vector2 w = local_to_world(Vector2(BITE_X - 10.0f, 8.0f));
				target->set_position(w + Vector2(0.0f, 55.0f)); // held by the middle
			}
			if (ai_t >= roll_time) {
				finish_roll();
				set_ai(AI_DIVE);
			}
			break;
		}
		case AI_DIVE: {
			// finish the turn of the roll, then surface slowly
			float k = std::ceil(roll / TAU - 0.02f) * TAU;
			roll = approach(roll, k, 8.0f * dt);
			sub_t = ai_t < DIVE_TIME * 0.5f ? 1.5f : 0.22f;
			if (ai_t >= DIVE_TIME) {
				roll = 0.0f;
				cooldown = 2.0f;
				react = 0.0f;
				set_ai(showcase ? AI_LURK : (near ? AI_WATCH : AI_LURK));
			}
			break;
		}
	}

	// --- turning round, out of sight ---
	if (turn_to != 0) {
		sub_t = TURN_DEPTH;
		vx = approach(vx, 0.0f, 600.0f * dt);
		if (sub > TURN_DEPTH - 0.5f) {
			facing = turn_to;
			turn_to = 0;
			turn_cool = 0.6f;
			Vector2 p = get_position();
			p.x = Math::clamp(p.x, lo(facing), hi(facing));
			set_position(p);
		}
	}

	// --- pose smoothing ---
	sub = damp(sub, sub_t, ai == AI_DIVE ? 1.6f : (turn_to != 0 ? 9.0f : 6.0f), dt);
	tense = damp(tense, tense_t, 10.0f, dt);
	if (ai != AI_LUNGE) {
		rise = damp(rise, rise_t, ai == AI_RETURN ? 6.0f : 14.0f, dt);
	}
	if (ai != AI_BITE) {
		fwd = damp(fwd, fwd_t, ai == AI_LUNGE || ai == AI_HOLD ? 40.0f : 6.0f, dt);
	}
	gape = damp(gape, gape_t, gape_t > gape ? 22.0f : 40.0f, dt);
	if (ai != AI_ROLL && ai != AI_DIVE) {
		roll = 0.0f;
	}
	if (ai != AI_HOLD) {
		shake = 0.0f;
	}

	// --- move, keeping the body inside the river ---
	Vector2 p = get_position();
	p.x += vx * dt;
	const float a = lo(facing), b = hi(facing);
	if (p.x < a) {
		p.x = Math::min(a, p.x + 160.0f * dt); // after a turn near a wall
		vx = Math::max(vx, 0.0f);
	} else if (p.x > b) {
		p.x = Math::max(b, p.x - 160.0f * dt);
		vx = Math::min(vx, 0.0f);
	}
	p.y = surf + sub * SUB_DEPTH;
	set_position(p);

	// tail beat: slow drift, hard strokes when chasing
	const float effort = Math::max(speed_k * clamp01(std::abs(vx) / chase_speed), clamp01(std::abs(vx) / 80.0f) * 0.5f);
	tail_amp = damp(tail_amp, 2.0f + 5.0f * effort, 4.0f, dt);
	tail_phase += dt * (1.6f + 7.0f * effort);

	// a V of ripples from the head when it moves at the surface
	wake_t -= dt;
	if (wake_t <= 0.0f && std::abs(vx) > 30.0f && sub < 0.5f && level) {
		wake_t = 0.3f - 0.15f * effort;
		level->splash(Vector2(local_to_world(Vector2(118.0f, 0.0f)).x, surf), 0.14f + 0.14f * effort);
	}
}
