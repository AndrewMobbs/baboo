#include "python_bot.h"
#include "baboon.h"
#include "fruit.h"
#include "level.h"
#include "rock_python.h"

#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <cmath>

using namespace godot;

void PythonBot::tune(RockPython *p, const String &p_spec) {
	const struct {
		const char *name;
		float *v;
	} vars[] = {
		{ "watch_range", &p->watch_range }, { "strike_range", &p->strike_range }, { "hit_radius", &p->hit_radius },
		{ "reach", &p->reach }, { "draw_time", &p->draw_time }, { "strike_time", &p->strike_time },
		{ "hold_time", &p->hold_time }, { "recoil_time", &p->recoil_time }, { "strike_cool", &p->strike_cool }, { "cock_time", &p->cock_time },
	};
	const PackedStringArray items = p_spec.split(",", false);
	for (int i = 0; i < items.size(); i++) {
		const PackedStringArray kv = items[i].split(":");
		bool known = false;
		for (const auto &v : vars) {
			if (kv.size() == 2 && kv[0] == v.name) {
				*v.v = kv[1].to_float();
				known = true;
			}
		}
		if (!known) {
			UtilityFunctions::push_warning("--python-tune: unknown setting ", items[i]);
		}
	}
}

void PythonBot::setup(Level *p_level, Baboon *p_player, FruitSet *p_fruit, const std::vector<RockPython *> &p_pythons) {
	level = p_level;
	player = p_player;
	fruit = p_fruit;
	int which = 0, seed = 1;
	const PackedStringArray args = OS::get_singleton()->get_cmdline_user_args();
	for (int i = 0; i < args.size(); i++) {
		const String &a = args[i];
		if (a.begins_with("--bot-python=")) {
			which = a.substr(13).to_int();
		} else if (a.begins_with("--bot-trials=")) {
			trials = a.substr(13).to_int();
		} else if (a.begins_with("--bot-react=")) {
			react_mean = a.substr(12).to_float();
		} else if (a.begins_with("--bot-dither=")) {
			dither_mean = a.substr(13).to_float();
		} else if (a.begins_with("--bot-seed=")) {
			seed = a.substr(11).to_int();
		} else if (a == "--bot-style=creep") {
			creep = true;
		} else if (a == "--bot-style=rush") {
			rush = true;
		} else if (a == "--bot-style=freeze") {
			freeze = true;
		} else if (a == "--bot-style=creep-freeze") {
			creep = freeze = true;
		} else if (a == "--bot-log") {
			log = true;
		}
	}
	python = p_pythons[Math::clamp(which, 0, (int)p_pythons.size() - 1)];
	rng.instantiate();
	rng->set_seed(seed);

	// the tree it's in, and the fork (its lowest free-standing bough)
	const Vector2 base = python->get_position();
	const TreePlatform *own = nullptr, *fork = nullptr;
	for (const TreePlatform &p : level->get_tree_platforms()) {
		if (p.x0 == python->bough_x0 && p.x1 == python->bough_x1) {
			own = &p;
		}
	}
	for (const TreePlatform &p : level->get_tree_platforms()) {
		if (own && p.tree == own->tree && p.side == 0 && (!fork || p.y > fork->y)) {
			fork = &p;
		}
	}
	if (!fork) {
		return;
	}
	fork_x0 = fork->x0;
	fork_x1 = fork->x1;
	fork_y = fork->y;
	in = std::abs(fork_x0 - base.x) > std::abs(fork_x1 - base.x) ? 1 : -1;
	start_x = in > 0 ? fork_x0 + 42.0f : fork_x1 - 42.0f;
	const std::vector<FruitSpot> &spots = level->get_fruit_spots();
	String s;
	for (size_t i = 0; i < spots.size(); i++) {
		const Vector2 f = spots[i].pos;
		if (f.x > own->x0 - 50.0f && f.x < own->x1 + 50.0f && f.y < own->y + 10.0f && f.y > own->y - 130.0f) {
			guarded.push_back((int)i);
			s += String(" (") + String::num(f.x - base.x, 0) + "," + String::num(f.y - base.y, 0) + ")";
		}
	}
	const Vector2 far_chest(start_x, fork_y - 45.0f), near_chest(in > 0 ? fork_x1 : fork_x0, fork_y - 45.0f);
	UtilityFunctions::print("bot: python base ", base, " facing ", python->facing, "  bough ", own->x0 - base.x, "..", own->x1 - base.x,
			"  fork ", fork_x0 - base.x, "..", fork_x1 - base.x, " y ", fork_y - base.y, "  chest distance far end ", far_chest.distance_to(base),
			" near end ", near_chest.distance_to(base), "  guarded fruit", s);
}

float PythonBot::chest_dist() const {
	return (player->get_position() + Vector2(0.0f, -45.0f)).distance_to(python->get_position());
}

void PythonBot::hold(float dir, bool jump, bool down) {
	Input *i = Input::get_singleton();
	auto set = [&](const char *a, bool on) {
		if (on != i->is_action_pressed(a)) {
			on ? i->action_press(a) : i->action_release(a);
		}
	};
	set("move_right", dir > 0.0f);
	set("move_left", dir < 0.0f);
	set("jump", jump);
	set("move_down", down);
}

void PythonBot::set_phase(Phase p) {
	phase = p;
	phase_t = 0.0f;
}

void PythonBot::begin() {
	trial++;
	hold(0.0f, false, false);
	player->respawn_point = Vector2(start_x, fork_y - 1.0f);
	player->respawn();
	player->facing = in;
	player->health = 1.0f;
	player->hurt_timer = 0.0f;
	player->energy = 1.0f;
	fruit->debug_reset();
	python->reset();
	seen.clear();
	react = Math::max(0.16f, rng->randfn(react_mean, 0.05f));
	judge = rng->randfn(0.0f, 18.0f);
	dither_up = Math::max(0.0f, rng->randfn(dither_mean, dither_mean * 0.4f));
	dither_out = Math::max(0.0f, rng->randfn(dither_mean, dither_mean * 0.4f));
	slip = rng->randf() < 0.25f ? rng->randf_range(0.2f, 0.5f) : 0.0f; // one jump in four mistimed
	creep_t = 0.0f;
	target = -1;
	t = 0.0f;
	hurts0 = player->hurt_count;
	strikes = 0;
	last_ai = 0;
	miss_t = fruit_t = -1.0f;
	bait_dist = 0.0f;
	set_phase(WAIT);
}

void PythonBot::end(const char *why) {
	const bool baited = miss_t >= 0.0f, got = fruit_t >= 0.0f, hurt = player->hurt_count != hurts0;
	n_bait += baited;
	n_fruit += got;
	n_clean += got && !hurt;
	if (got) {
		sum_fruit_t += fruit_t - miss_t;
	}
	if (log) {
		UtilityFunctions::print("  trial ", trial, " ", why, "  react ", react, "  bait distance ", bait_dist, "  strikes ", strikes, "  t ", t,
				"  fruit after miss ", got ? fruit_t - miss_t : -1.0f, "  baboon - base ", player->get_position() - python->get_position());
	}
	hold(0.0f, false, false);
	over_t = 0.0f;
	set_phase(OVER);
}

void PythonBot::step(float dt) {
	if (guarded.empty()) {
		UtilityFunctions::print("bot: no fruit on the python's bough, or no fork");
		Engine::get_singleton()->get_main_loop()->call("quit");
		return;
	}
	t += dt;
	phase_t += dt;
	if (phase == OVER) {
		over_t += dt;
		if (trial + 1 >= trials) {
			UtilityFunctions::print("BOT react ", react_mean, creep && freeze ? " creep-freeze" : creep ? " creep" : rush ? " rush" : freeze ? " freeze" : " walk", "  baited ", 100 * n_bait / trials, "%  got fruit ", 100 * n_fruit / trials,
					"%  unhurt with fruit ", 100 * n_clean / trials, "%  fruit ", n_fruit ? sum_fruit_t / n_fruit : 0.0f, "s after the miss");
			phase_t = -1e9f;
			trials = 1 << 30;
			Engine::get_singleton()->get_main_loop()->call("quit");
		} else if (over_t > 0.2f) {
			begin();
		}
		return;
	}

	// --- the referee: what really happens ---
	if (python->ai != last_ai) {
		if (python->ai == RockPython::AI_DRAW) {
			strikes++;
			if (strikes == 1) {
				bait_dist = chest_dist();
			}
		}
		if (python->ai == RockPython::AI_RECOIL && miss_t < 0.0f && player->hurt_count == hurts0) {
			miss_t = t;
		}
		last_ai = python->ai;
	}
	if (player->hurt_count != hurts0) {
		end(miss_t < 0.0f ? "bitten baiting" : fruit_t < 0.0f ? "bitten going up" : "bitten getting out");
		return;
	}
	for (int i : guarded) {
		if (fruit_t < 0.0f && fruit->is_taken(i)) {
			fruit_t = t;
		}
	}
	if (t > 25.0f) {
		end("gave up");
		return;
	}

	// --- the player: sees the python as it was `react` ago ---
	seen.push_back({ t, python->ai, python->cock });
	while (seen.size() > 1 && seen[1].t <= t - react) {
		seen.pop_front();
	}
	const int ai = seen.front().ai;
	const bool raised = ai == RockPython::AI_WATCH && seen.front().cock > 0.8f;
	const Vector2 p = player->get_position(), base = python->get_position();
	switch (phase) {
		case WAIT:
			hold(0.0f, false, false);
			if (phase_t > 0.6f && (raised || phase_t > 3.0f)) {
				set_phase(rush ? GO_UP : GO_IN);
				target = guarded[0]; // (baiting, it picks again)
				for (int i : guarded) {
					if (std::abs(level->get_fruit_spots()[i].pos.x - p.x) < std::abs(level->get_fruit_spots()[target].pos.x - p.x)) {
						target = i;
					}
				}
			}
			break;
		case GO_IN: {
			// to the fork's near end at most, or under the python
			const float limit = in > 0 ? Math::min(fork_x1 - 30.0f, base.x) : Math::max(fork_x0 + 30.0f, base.x);
			bool go = (limit - p.x) * in > 0.0f;
			if (creep) { // steps of ~0.16 s, a look after each
				creep_t += dt;
				if (creep_t > 0.16f + 0.45f) {
					creep_t = 0.0f;
				}
				go = go && creep_t < 0.16f;
			}
			hold(go ? in : 0.0f, false, false);
			if (ai == RockPython::AI_DRAW || ai == RockPython::AI_STRIKE || ai == RockPython::AI_HOLD) {
				set_phase(BACK_OFF);
			}
			break;
		}
		case BACK_OFF: {
			// away, as far as the fork's far end
			const bool room = (p.x - (start_x + judge)) * in > 0.0f;
			hold(room && !freeze ? -in : 0.0f, false, false);
			if (ai == RockPython::AI_RECOIL) { // it missed: go
				// the fruit quickest to reach
				float best = 1e9f;
				for (int i : guarded) {
					const float d = std::abs(level->get_fruit_spots()[i].pos.x - p.x);
					if (d < best) {
						best = d;
						target = i;
					}
				}
				set_phase(GO_UP);
			}
			break;
		}
		case GO_UP: {
			if (phase_t < dither_up) { // "it missed .. now!"
				hold(0.0f, false, false);
				break;
			}
			const Vector2 f = level->get_fruit_spots()[target].pos;
			const float dx = f.x - p.x;
			const bool below = p.y > python->get_position().y + 6.0f;
			// jump as soon as its bough is overhead (or nearly), steering for the fruit
			const float edge = in > 0 ? python->bough_x0 : python->bough_x1;
			const bool under = (p.x - edge) * in > -70.0f + judge && phase_t > dither_up + slip;
			hold(std::abs(dx) > 14.0f ? (dx > 0.0f ? 1.0f : -1.0f) : 0.0f, below && under && !(player->grounded && phase_t < 0.02f), false);
			if (below && player->grounded && under && Input::get_singleton()->is_action_pressed("jump") && player->get_velocity().y >= 0.0f && phase_t > dither_up + slip + 1.2f) {
				hold(0.0f, false, false); // it missed the bough: jump again
				phase_t = dither_up + slip + 0.02f;
			}
			if (fruit_t >= 0.0f && t - fruit_t > dither_out) {
				set_phase(GET_OUT);
			}
			break;
		}
		case GET_OUT: {
			// back the way it came, dropping through the bough, to the fork's far end
			const bool on_bough = player->grounded && p.y < python->get_position().y + 6.0f && p.y > python->get_position().y - 10.0f;
			const bool over_fork = p.x > fork_x0 + 10.0f && p.x < fork_x1 - 10.0f;
			hold((p.x - start_x) * in > 0.0f ? -in : 0.0f, false, on_bough && over_fork && std::fmod(phase_t, 0.2f) < 0.1f);
			if (chest_dist() > python->reach + 50.0f || (phase_t > 0.5f && p.y > fork_y + 40.0f)) {
				end("clean");
			}
			break;
		}
		default:
			break;
	}
}
