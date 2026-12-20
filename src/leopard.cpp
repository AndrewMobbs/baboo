#include "leopard.h"
#include "baboon.h"
#include "level.h"
#include "leopard_rig.h"

#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <cmath>

using namespace godot;
using cat::damp_to;
using cat::smoothstep;

Leopard::Leopard() {
	walk_speed = 100.0f;
	trot_speed = 270.0f;
	run_speed = 470.0f; // between the baboon's trot (320) and gallop (600)
	accel = 900.0f;
	run_accel = 1700.0f;
	decel = 2000.0f;
	turn_speed = 90.0f;
	skid_speed = 380.0f;
	box_size = Vector2(190, 96);
	half_body = 95.0f;
}

CatRig *Leopard::make_rig() {
	return memnew(LeopardRig);
}

void Leopard::think(float dt) {
	if (showcase) {
		step_showcase(dt);
	} else if (target) {
		step_hunt(dt);
	} else {
		want_lie = true;
	}
}

// ---------------------------------------------------------------- the tree

void Leopard::enter_tree_rest(const TreeTrunk &t) {
	tree = t;
	kinematic = true;
	climbing = false;
	set_position(Vector2(tree_cx(t), t.y_top));
	set_velocity(Vector2());
	want_lie = true;
	tail_hang = true;
}

void Leopard::start_climb(const TreeTrunk &t) {
	tree = t;
	const Vector2 me = get_position();
	facing = me.x < tree_cx(t) ? 1 : -1; // facing the trunk, which is its ground now
	kinematic = true;
	climbing = true;
	want_lie = false;
	tail_hang = false;
	set_position(Vector2(facing > 0 ? t.x0 : t.x1, Math::min(me.y, t.y_bottom) - 60.0f));
	set_velocity(Vector2(0.0f, -climb_speed));
}

void Leopard::on_fork(const TreeTrunk &t) {
	climbing = false;
	kinematic = true;
	tree_vx = 0.0f;
	const float cx = tree_cx(t);
	set_position(Vector2(Math::clamp(get_position().x + facing * 30.0f, cx - fork_room, cx + fork_room), t.y_top));
	set_velocity(Vector2());
}

void Leopard::leap_down(int dir) {
	kinematic = false;
	climbing = false;
	tail_hang = false;
	want_lie = false;
	facing = dir;
	grounded = true; // leap() starts from a footing
	leap(320.0f, dir * 260.0f);
}

// Along the fork, keeping to the thick wood by the trunk.
void Leopard::perch_move(float goal_x, float dt) {
	const float cx = tree_cx(tree);
	const float x = get_position().x;
	const float goal = Math::clamp(goal_x, cx - fork_room, cx + fork_room);
	const float d = goal - x;
	const float want = std::abs(d) > 6.0f ? Math::sign(d) * walk_speed : 0.0f;
	tree_vx = cat::approach(tree_vx, want, 900.0f * dt);
	float nx = Math::clamp(x + tree_vx * dt, cx - fork_room, cx + fork_room);
	set_position(Vector2(nx, tree.y_top));
	set_velocity(Vector2(tree_vx, 0.0f));
}

float Leopard::ground_below(float x, float y) const {
	if (!level) {
		return y;
	}
	const int col = Level::cell_of(x);
	const int h = level->get_height_px() / Level::TILE;
	int r = Math::max(0, Level::cell_of(y - 1.0f));
	while (r < h && !level->is_solid_cell(col, r)) {
		r++;
	}
	return r * (float)Level::TILE;
}

// From standing on the fork onto the trunk, head up, on the side toward the
// baboon (it climbs down to one on a low bough).
void Leopard::cling(int side) {
	facing = -side; // facing the trunk from that side
	kinematic = true;
	climbing = true;
	want_lie = false;
	tail_hang = false;
	set_position(Vector2(side < 0 ? tree.x0 : tree.x1, tree.y_top + 40.0f));
	set_velocity(Vector2());
}

// ---------------------------------------------------------------- hunting

bool Leopard::baboon_in_tree(TreeTrunk &r_tree) const {
	if (!target || !level || target->is_swimming()) {
		return false;
	}
	const Vector2 tp = target->get_position();
	const TreeTrunk *t = level->nearest_trunk(tp.x, 330.0f);
	// within its reach from the ground (a low bough) counts as on the ground
	if (!t || ground_below(tp.x, tp.y) - tp.y < reach_height || !in_range(tree_cx(*t), 60.0f)) {
		return false;
	}
	r_tree = *t;
	return true;
}

bool Leopard::baboon_on_ground() const {
	if (!target || target->is_swimming()) {
		return false;
	}
	const Vector2 tp = target->get_position();
	if (!in_range(tp.x, 100.0f)) {
		return false; // across a pit
	}
	// within reach of the ground under it, and that ground is the leopard's
	// level (not up on a block it can't hop)
	const float gb = ground_below(tp.x, tp.y);
	return gb - tp.y < reach_height && (kinematic || std::abs(gb - get_position().y) < 140.0f);
}

bool Leopard::strike() {
	return try_strike(hit_damage, Vector2(420.0f, -420.0f), half_body + 45.0f, 170.0f);
}

void Leopard::set_ai(int s) {
	if (log_ai) {
		static const char *names[] = { "rest", "notice", "descend", "stalk", "charge", "pounce", "recover", "tired", "to-tree",
			"climb", "perch", "pause", "wait", "home" };
		UtilityFunctions::print("leopard ", names[ai], " -> ", names[s], " after ", ai_t, "s  at ", get_position(),
				"  baboon ", target ? target->get_position() : Vector2(), "  stamina ", stamina, "  health ",
				target ? target->health : 0.0f);
	}
	ai = s;
	ai_t = 0.0f;
	unreach_t = 0.0f;
	if (s == AI_POUNCE) {
		hit_this_pounce = false;
	}
}

void Leopard::step_hunt(float dt) {
	if (!home_set) {
		set_home();
		seen_respawns = target->respawn_count;
		const TreeTrunk *t = level ? level->nearest_trunk(get_position().x, 5.0f * Level::TILE) : nullptr;
		if (t) {
			has_home_tree = true;
			home_tree = *t;
			enter_tree_rest(*t);
		}
	}
	if (target->respawn_count != seen_respawns) {
		seen_respawns = target->respawn_count;
		ignore_t = 3.0f;
		if (kinematic && !climbing) {
			set_ai(AI_PERCH);
			perch_t = perch_give_up; // gives up straight away
		} else if (ai != AI_REST) {
			set_ai(AI_HOME);
		}
	}
	ai_t += dt;
	ignore_t = Math::max(0.0f, ignore_t - dt);
	immune_t = Math::max(0.0f, immune_t - dt);
	strike_cool = Math::max(0.0f, strike_cool - dt);
	if (ai != AI_CHARGE && ai != AI_POUNCE) {
		stamina = Math::min(1.0f, stamina + dt / 6.0f);
	}

	const Vector2 me = get_position(), tp = target->get_position();
	const float dx = tp.x - me.x;
	const int dir = dx >= 0 ? 1 : -1;
	const float dist = std::abs(dx);
	const float dist2 = (tp - me).length();
	TreeTrunk bt{};
	const bool b_tree = baboon_in_tree(bt);
	const bool b_ground = !b_tree && baboon_on_ground();
	const bool same_tree = b_tree && kinematic && bt.tree == tree.tree;

	crouch = 0.0f;
	coil = 0.0f;
	fear = 0.0f;
	panting = false;
	want_lie = false;
	tail_hang = false;
	has_look = dist2 < notice_range * 1.3f;
	float snarl_tgt = 0.0f;

	// The display: it stops short (ears back, a snarl), then presses on.
	if (immune_t <= 0.0f && target->display_threat() > 0.0f && dist2 < 700.0f && dx * facing > 0.0f && ai != AI_PAUSE
			&& ai != AI_POUNCE && ai != AI_DESCEND && ai != AI_REST && ai != AI_HOME) {
		resume = kinematic ? (climbing ? AI_CLIMB : AI_PERCH) : AI_STALK;
		set_ai(AI_PAUSE);
	}

	switch (ai) {
		case AI_REST: {
			// lying up: on the fork with the tail hanging down (or on the ground)
			want_lie = true;
			tail_hang = kinematic;
			want_speed = 0.0f;
			if (kinematic) {
				set_velocity(Vector2());
			}
			if (ignore_t <= 0.0f && dist2 < notice_range && (b_ground || b_tree)) {
				set_ai(AI_NOTICE);
			}
		} break;
		case AI_NOTICE: {
			// up and staring
			want_speed = dir * 2.0f;
			crouch = smoothstep(0.2f, 0.8f, ai_t) * 0.4f;
			if (kinematic) {
				facing = dir;
				if (same_tree) {
					set_ai(AI_PERCH); // it came up its tree
					perch_t = 0.0f;
					break;
				}
			}
			if (!b_tree && !b_ground && ai_t > 1.0f) {
				set_ai(AI_REST);
			} else if (ai_t > 0.8f) {
				if (kinematic) {
					leap_down(dir);
					resume = AI_STALK;
					set_ai(AI_DESCEND);
				} else if (b_tree) {
					tree = bt;
					set_ai(AI_TO_TREE);
				} else {
					set_ai(dist < charge_range ? AI_CHARGE : AI_STALK);
				}
			}
		} break;
		case AI_DESCEND: {
			want_speed = get_velocity().x;
			if (grounded && ai_t > 0.2f) {
				want_speed = 0.0f;
				if (resume == AI_HOME) {
					set_ai(AI_HOME);
				} else if (b_tree) {
					tree = bt;
					set_ai(AI_TO_TREE);
				} else if (b_ground) {
					set_ai(dist < charge_range ? AI_CHARGE : AI_STALK);
				} else {
					set_ai(AI_WAIT);
				}
			}
		} break;
		case AI_STALK: {
			crouch = 1.0f;
			want_speed = dir * stalk_speed;
			const bool fleeing = target->get_velocity().x * dir > 380.0f;
			unreach_t = b_ground ? 0.0f : unreach_t + dt;
			if (strike()) {
				set_ai(AI_RECOVER);
			} else if (b_tree) {
				tree = bt;
				set_ai(AI_TO_TREE);
			} else if (unreach_t > 0.6f) {
				set_ai(AI_WAIT);
			} else if (dist < charge_range || (fleeing && dist < notice_range)) {
				set_ai(AI_CHARGE);
			} else if (dist > notice_range * 1.4f) {
				set_ai(AI_HOME);
			}
		} break;
		case AI_CHARGE: {
			want_speed = dir * run_speed;
			snarl_tgt = 0.35f;
			stamina -= dt / charge_time;
			unreach_t = b_ground ? 0.0f : unreach_t + dt;
			const float vx = get_velocity().x;
			if (strike()) {
				set_ai(AI_RECOVER);
			} else if (b_tree) {
				tree = bt;
				set_ai(AI_TO_TREE);
			} else if (unreach_t > 0.5f) {
				set_ai(AI_WAIT);
			} else if (stamina <= 0.0f) {
				set_ai(AI_TIRED);
			} else if (grounded && facing == dir && dist < pounce_range && vx * dir > 220.0f) {
				float pvx = dir * Math::max(std::abs(vx), 480.0f);
				float land = me.x + pvx * (2.0f * 480.0f / gravity);
				if (land > terr_min && land < terr_max) {
					leap(480.0f, pvx);
					stamina -= 0.15f;
					set_ai(AI_POUNCE);
				}
			} else if (grounded && facing == dir && dist < 150.0f && std::abs(vx) < 220.0f) {
				float land = me.x + dir * 300.0f * (2.0f * 360.0f / gravity);
				if (land > terr_min && land < terr_max) {
					leap(360.0f, dir * 300.0f);
					stamina -= 0.15f;
					set_ai(AI_POUNCE);
				}
			}
		} break;
		case AI_POUNCE: {
			snarl_tgt = 1.0f;
			want_speed = get_velocity().x;
			if (!hit_this_pounce && strike()) {
				hit_this_pounce = true;
			}
			if (grounded && ai_t > 0.15f) {
				want_speed = 0.0f;
				set_ai(AI_RECOVER);
			}
		} break;
		case AI_RECOVER: {
			want_speed = 0.0f;
			snarl_tgt = 1.0f - smoothstep(0.4f, 1.0f, ai_t);
			if (ai_t > 1.0f) {
				if (b_tree) {
					tree = bt;
					set_ai(AI_TO_TREE);
				} else if (stamina < 0.25f) {
					set_ai(AI_TIRED);
				} else if (!b_ground) {
					set_ai(AI_WAIT);
				} else {
					set_ai(dist < charge_range ? AI_CHARGE : AI_STALK);
				}
			}
		} break;
		case AI_TIRED: {
			panting = true;
			want_speed = (b_ground && dist > 160.0f) ? dir * walk_speed : 0.0f;
			if (strike()) {
				set_ai(AI_RECOVER);
			} else if (b_tree && ai_t > 1.0f) {
				tree = bt;
				set_ai(AI_TO_TREE);
			} else if (ai_t > 3.0f && stamina >= 0.6f) {
				set_ai(b_ground ? AI_STALK : AI_WAIT);
			}
		} break;
		case AI_TO_TREE: {
			// to the foot of the trunk, then up
			if (b_tree) {
				tree = bt;
			}
			const float cx = tree_cx(tree);
			const int side = me.x < cx ? 1 : -1; // which way the trunk is
			const float face = side > 0 ? tree.x0 : tree.x1;
			const float goal = face - side * 10.0f;
			const float d = goal - me.x;
			want_speed = std::abs(d) > 20.0f ? Math::sign(d) * (std::abs(d) > 250.0f ? run_speed : trot_speed) : 0.0f;
			snarl_tgt = 0.2f;
			if (strike()) {
				set_ai(AI_RECOVER);
			} else if (!b_tree && b_ground) {
				set_ai(AI_STALK);
			} else if (!b_tree && !b_ground && ai_t > 0.5f) {
				set_ai(AI_WAIT);
			} else if (grounded && std::abs(d) < 45.0f) {
				start_climb(tree);
				resume = AI_PERCH;
				perch_t = 0.0f;
				set_ai(AI_CLIMB);
			}
		} break;
		case AI_CLIMB: {
			// along the trunk in bounds: up to the fork, or down to a baboon on a
			// low bough; swiping at one within reach of its head
			Vector2 p = get_position();
			const float fork_y = tree.y_top + 30.0f;
			float goal = fork_y;
			const bool hunting = resume != AI_REST;
			const bool here = b_tree && bt.tree == tree.tree;
			if (hunting && here && tp.y > tree.y_top + 90.0f) {
				goal = Math::clamp(tp.y + 20.0f, fork_y, tree.y_bottom - 70.0f);
			}
			const float vy = Math::clamp((goal - p.y) / Math::max(dt, 1e-4f), -climb_speed, climb_speed * 0.7f);
			p.y += vy * dt;
			set_position(p);
			set_velocity(Vector2(0.0f, vy));
			const Vector2 head = p + Vector2(-facing * 12.0f, -62.0f);
			if (strike_cool <= 0.0f && target->hurt_timer <= 0.0f && (tp + Vector2(0.0f, -40.0f) - head).length() < 75.0f
					&& target->hurt(hit_damage)) {
				target->knockback(Vector2(-facing * 320.0f, -220.0f));
				strike_count++;
				strike_cool = 1.0f;
			}
			if (hunting) {
				perch_t += dt;
			}
			if (goal == fork_y && p.y <= fork_y + 0.5f) {
				on_fork(tree);
				set_ai(resume == AI_REST ? AI_REST : AI_PERCH);
			} else if (hunting && !here && (b_ground || b_tree)) {
				leap_down(-facing); // it came down, or went to another tree: off the trunk after it
				resume = AI_STALK;
				set_ai(AI_DESCEND);
			} else if (hunting && perch_t > perch_give_up) {
				ignore_t = ignore_time;
				leap_down(-facing);
				resume = AI_HOME;
				set_ai(AI_DESCEND);
			}
		} break;
		case AI_PERCH: {
			// on the fork: as close as the thick wood allows, swiping
			perch_t += dt;
			if (same_tree && tp.y > me.y + 90.0f) {
				cling(tp.x < tree_cx(tree) ? -1 : 1); // below the fork: down the trunk to it
				resume = AI_PERCH;
				set_ai(AI_CLIMB);
			} else if (same_tree) {
				perch_move(tp.x, dt);
				facing = dir;
				const bool can_reach = dist <= half_body + 25.0f && tp.y > me.y - 190.0f && tp.y < me.y + 90.0f;
				unreach_t = can_reach ? 0.0f : unreach_t + dt;
				snarl_tgt = can_reach ? 0.8f : 0.3f * (1.0f - smoothstep(3.0f, 4.0f, unreach_t));
				if (strike_cool <= 0.0f && try_strike(hit_damage, Vector2(380.0f, -300.0f), half_body + 25.0f, 190.0f)) {
					strike_cool = 1.0f;
				}
				if (unreach_t > 4.0f) {
					// out along a thin bough: it lies down to watch, tail hanging
					want_lie = true;
					tail_hang = true;
				}
				if (perch_t > perch_give_up) {
					ignore_t = ignore_time;
					if (has_home_tree && tree.tree == home_tree.tree) {
						set_ai(AI_REST); // its own tree: it lies up and ignores the baboon a while
					} else {
						leap_down(-dir);
						resume = AI_HOME;
						set_ai(AI_DESCEND);
					}
				}
			} else {
				perch_move(get_position().x, dt);
				if (b_ground || b_tree) {
					leap_down(dir); // it came down, or went to another tree
					resume = AI_STALK;
					set_ai(AI_DESCEND);
				} else if (ai_t > 3.0f || perch_t > perch_give_up) {
					if (has_home_tree && tree.tree == home_tree.tree) {
						set_ai(AI_REST);
					} else {
						leap_down(has_home_tree && tree_cx(home_tree) < me.x ? -1 : 1);
						resume = AI_HOME;
						set_ai(AI_DESCEND);
					}
				}
			}
		} break;
		case AI_PAUSE: {
			// stopped short by the display: crouched back, ears flat, a snarl
			want_speed = 0.0f;
			crouch = 0.6f;
			fear = 0.45f;
			snarl_tgt = 1.0f - smoothstep(pause_time - 0.5f, pause_time, ai_t);
			if (kinematic) {
				tree_vx = 0.0f;
				set_velocity(Vector2());
			}
			if (ai_t > pause_time) {
				immune_t = pause_immune;
				set_ai(resume);
			}
		} break;
		case AI_WAIT: {
			// somewhere it can't follow: watches the nearest point, then gives up
			const float wx = Math::clamp(tp.x, terr_min, terr_max);
			float d = wx - me.x;
			want_speed = std::abs(d) > 40.0f && ai_t < 3.0f ? Math::sign(d) * walk_speed : dir * 2.0f;
			if (b_tree) {
				tree = bt;
				set_ai(AI_TO_TREE);
			} else if (b_ground) {
				set_ai(AI_STALK);
			} else if (ai_t > 5.0f) {
				ignore_t = Math::max(ignore_t, 4.0f);
				set_ai(AI_HOME);
			}
		} break;
		case AI_HOME: {
			// back to its tree, and up it to lie up again
			if (!has_home_tree) {
				float d = home_x - me.x;
				want_speed = std::abs(d) > 20.0f ? Math::sign(d) * walk_speed : 0.0f;
				if (std::abs(d) <= 20.0f) {
					set_ai(AI_REST);
				}
			} else {
				const float cx = tree_cx(home_tree);
				const int side = me.x < cx ? 1 : -1;
				const float goal = (side > 0 ? home_tree.x0 : home_tree.x1) - side * 10.0f;
				const float d = goal - me.x;
				want_speed = std::abs(d) > 20.0f ? Math::sign(d) * walk_speed : 0.0f;
				if (grounded && std::abs(d) < 45.0f) {
					start_climb(home_tree);
					resume = AI_REST;
					set_ai(AI_CLIMB);
				}
			}
			if (ignore_t <= 0.0f && dist2 < notice_range * 0.7f && (b_ground || b_tree)) {
				set_ai(AI_NOTICE);
			}
		} break;
	}
	snarl = damp_to(snarl, snarl_tgt, dt);
	if (kinematic || !grounded) {
		return;
	}
	want_speed = edge_limited(want_speed);
	hop_steps();
}

// ---------------------------------------------------------------- showcase

// Its gaits and poses in turn on flat ground, for capture and review: stand,
// walk, trot, run, skid, stalk, the pause (display), lie, rush and pounce.
void Leopard::step_showcase(float dt) {
	struct Step {
		float dur;
		float speed;
		bool lie;
		float crouch, snarl, fear;
	};
	static const Step steps[] = {
		{ 2.0f, 0.0f, false, 0, 0, 0 },     // 0 stand
		{ 3.0f, 100.0f, false, 0, 0, 0 },   // 1 walk
		{ 2.0f, 270.0f, false, 0, 0, 0 },   // 2 trot
		{ 1.8f, 470.0f, false, 0, 0.35f, 0 }, // 3 run
		{ 1.2f, 0.0f, false, 0, 0, 0 },     // 4 skid to a stop
		{ 1.0f, 0.0f, false, 0, 0, 0 },     // 5 stand
		{ 3.0f, -90.0f, false, 1, 0, 0 },   // 6 stalk back
		{ 2.0f, 0.0f, false, 0.6f, 1, 0.45f }, // 7 stopped by a display
		{ 4.0f, 0.0f, true, 0, 0, 0 },      // 8 lie down
		{ 1.0f, 0.0f, false, 0, 0, 0 },     // 9 up
		{ 1.8f, -470.0f, false, 0, 0.35f, 0 }, // 10 rush and pounce
		{ 1.5f, 0.0f, false, 0, 0, 0 },     // 11 stop
		{ 2.0f, 100.0f, false, 0, 0, 0 },   // 12 walk
	};
	const int n = (int)(sizeof(steps) / sizeof(steps[0]));
	float total = 0.0f;
	for (const Step &s : steps) {
		total += s.dur;
	}
	float t0 = showcase_t;
	showcase_t += dt;
	float tt = std::fmod(showcase_t, total), tp = std::fmod(t0, total);
	float acc = 0.0f;
	int i = 0;
	for (i = 0; i < n; i++) {
		if (tt < acc + steps[i].dur) {
			break;
		}
		acc += steps[i].dur;
	}
	float local = tt - acc, local_prev = tp - acc;
	want_speed = steps[i].speed;
	want_lie = steps[i].lie;
	crouch = steps[i].crouch;
	fear = steps[i].fear;
	snarl = damp_to(snarl, steps[i].snarl, dt);
	if (i == 10 && local >= 1.2f && local_prev < 1.2f) {
		leap(480.0f, get_velocity().x);
	}
}
