#include "croc_bot.h"
#include "baboon.h"
#include "crocodile.h"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/main_loop.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <cmath>

using namespace godot;

void CrocBot::tune(Crocodile *c, const String &p_spec) {
	const struct {
		const char *name;
		float *v;
	} vars[] = {
		{ "chase_speed", &c->chase_speed }, { "react_lurk", &c->react_lurk }, { "react_watch", &c->react_watch },
		{ "bite_tense_time", &c->bite_tense_time }, { "bite_lead", &c->bite_lead }, { "miss_time", &c->miss_time },
		{ "nip_damage", &c->nip_damage },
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
			UtilityFunctions::push_warning("--croc-tune: unknown setting ", items[i]);
		}
	}
}

void CrocBot::setup(Baboon *p_player, const std::vector<Crocodile *> &p_crocs) {
	player = p_player;
	styles = String("on,near,away,dodge,dither,paddle,cross").split(",");
	const PackedStringArray args = OS::get_singleton()->get_cmdline_user_args();
	for (int i = 0; i < args.size(); i++) {
		const String &a = args[i];
		if (a.begins_with("--bot-croc=")) {
			which = a.substr(11).to_int();
		} else if (a.begins_with("--bot-trials=")) {
			trials = a.substr(13).to_int();
		} else if (a.begins_with("--bot-react=")) {
			react_mean = a.substr(12).to_float();
		} else if (a.begins_with("--bot-seed=")) {
			seed = a.substr(11).to_int();
		} else if (a.begins_with("--bot-style=")) {
			styles = a.substr(12).split(",", false);
		} else if (a == "--bot-log") {
			log = true;
		}
	}
	which = Math::clamp(which, 0, (int)p_crocs.size() - 1);
	croc = p_crocs[which];
	rng.instantiate();
}

void CrocBot::begin() {
	trial++;
	// the same falls for every style and tuning, to compare them fairly
	rng->set_seed(seed * 100003 + trial * 7919 + (int)croc->river_left());
	const String &st = styles[style];
	dir = trial % 2 ? -1 : 1;
	const float edge = dir > 0 ? croc->river_left() : croc->river_right();
	run = rng->randf() < 0.5f;
	const float back = run ? rng->randf_range(300.0f, 380.0f) : rng->randf_range(170.0f, 260.0f);
	player->respawn_point = Vector2(edge - dir * back, croc->surface() - 66.0f);
	player->respawn();
	player->facing = dir;
	player->health = 1.0f;
	player->hurt_timer = 0.0f;
	croc->reset(rng->randf(), rng->randf() < 0.5f ? 1 : -1);
	seen.clear();
	react = Math::max(0.16f, rng->randfn(react_mean, 0.05f));
	if (rng->randf() < 0.1f) {
		react += rng->randf_range(0.1f, 0.25f); // caught napping
	}
	wait = rng->randf() < 0.5f ? 0.3f : rng->randf_range(0.3f, 3.0f);
	jump_at = rng->randf() < 0.25f ? -1000.0f : run ? rng->randf_range(80.0f, 280.0f) : rng->randf_range(10.0f, 130.0f); // before the edge; or it walks off
	jump_hold = rng->randf_range(0.05f, 0.35f);
	think = rng->randf_range(0.05f, 0.35f);
	misjudge = rng->randfn(0.0f, 30.0f);
	if (st == "dither") {
		think += rng->randf_range(0.8f, 2.0f);
	} else if (st == "paddle") {
		think += rng->randf_range(2.0f, 3.2f);
	} else if (st == "cross") {
		jump_at = -1000.0f;
		run = false;
	}
	t = wet_t = out_t = 0.0f;
	jump_t = decide_t = dodge_t = -1.0f;
	swap_t = 0.0f;
	go = dir;
	swim_dir = 0;
	snaps = 0;
	last_ai = croc->ai;
	hurts0 = player->hurt_count;
	over = was_wet = out = snap_seen = false;
}

void CrocBot::end(const char *why) {
	const bool caught = String(why) == "TAKEN" || String(why) == "KILLED", drowned = String(why) == "drowned";
	if (log) {
		UtilityFunctions::print("  ", styles[style], " ", trial, " ", why, "  react ", react, "  in the water ", wet_t, "s  snaps ", snaps, "  bitten ", player->hurt_count - hurts0);
	}
	if (was_wet) {
		const int b = wet_t < 1.0f ? 0 : wet_t < 2.0f ? 1 : wet_t < 3.0f ? 2 : 3;
		for (Tally *y : { &tally, &total, &by_time[b] }) {
			y->n++;
			y->caught += caught;
			y->drowned += drowned;
			y->bitten += !caught && player->hurt_count != hurts0;
			y->snaps += snaps;
			y->snapped_out += !caught && !drowned && snaps > 0 && player->hurt_count == hurts0;
			y->wet += wet_t;
		}
	}
	over = true;
	over_t = 0.0f;
	croc->reset(0.5f, 1);
	player->respawn();
	player->health = 1.0f;
}

void CrocBot::print(const String &p_name, const Tally &y) {
	const int n = Math::max(y.n, 1);
	UtilityFunctions::print("BOT ", p_name.rpad(8), " swims ", y.n, "  taken ", 100 * y.caught / n, "%  drowned ", 100 * y.drowned / n, "%  out but hurt ", 100 * y.bitten / n,
			"%  snapped at but unhurt ", 100 * y.snapped_out / n, "%  snaps ", Math::snapped(y.snaps / (double)n, 0.01), "  mean time in the water ", Math::snapped(y.wet / (double)n, 0.01), "s");
}

void CrocBot::step(float dt) {
	if (done) {
		return;
	}
	Input *in = Input::get_singleton();
	auto set = [&](const char *a, bool on) {
		if (on != in->is_action_pressed(a)) {
			on ? in->action_press(a) : in->action_release(a);
		}
	};
	t += dt;
	if (over) {
		set("move_right", false);
		set("move_left", false);
		set("jump", false);
		set("run", false);
		over_t += dt;
		if (over_t < 0.3f) {
			return;
		}
		if (trial + 1 >= trials) {
			print(styles[style], tally);
			tally = Tally();
			trial = -1;
			if (++style >= styles.size()) {
				static const char *spans[] = { "< 1 s", "1-2 s", "2-3 s", "> 3 s" };
				print("ALL", total);
				for (int i = 0; i < 4; i++) {
					print(spans[i], by_time[i]);
				}
				done = true;
				Engine::get_singleton()->get_main_loop()->call("quit");
				return;
			}
		}
		begin();
		return;
	}

	// --- the referee: what really happens ---
	const float x = player->get_position().x;
	const bool wet = player->is_swimming();
	if (croc->ai != last_ai) {
		if (log && last_ai == Crocodile::AI_BITE && !player->is_seized()) {
			const float jaw = croc->local_to_world(Vector2(Crocodile::BITE_X, 0.0f)).x;
			UtilityFunctions::print("    missed by ", (int)((x - jaw) * croc->facing), "  baboon going ", (int)(player->get_velocity().x * croc->facing), "  ", wet ? "swimming" : "out of the water", "  at ", wet_t);
		}
		last_ai = croc->ai;
		snaps += last_ai == Crocodile::AI_BITE;
	}
	if (player->is_seized()) {
		end("TAKEN");
		return;
	}
	if (player->dead) {
		end("KILLED"); // bitten once too often
		return;
	}
	if (player->sinking) {
		end("drowned");
		return;
	}
	if (wet) {
		was_wet = true;
		out = false;
		wet_t += dt;
	} else if (was_wet && player->is_on_floor() && (x < croc->river_left() || x > croc->river_right())) {
		out = true;
	}
	if (out) {
		out_t += dt;
		if (out_t > 0.8f) {
			end("out");
			return;
		}
	}
	if (!was_wet && (player->hurt_count != hurts0 || (x - (dir > 0 ? croc->river_right() : croc->river_left())) * dir > 60.0f)) {
		end("never in"); // bitten on the bank, or cleared it
		return;
	}
	if (t > 25.0f) {
		end("gave up");
		return;
	}

	// --- the player: sees things as they were `react` ago ---
	seen.push_back({ t, wet, croc->ai == Crocodile::AI_BITE_TENSE || croc->ai == Crocodile::AI_BITE, croc->local_to_world(Vector2(Crocodile::BITE_X, 0.0f)).x });
	while (seen.size() > 1 && seen[1].t <= t - react) {
		seen.pop_front();
	}
	const Seen &s = seen.front();
	const String &st = styles[style];
	const float mid = (croc->river_left() + croc->river_right()) * 0.5f;
	const float edge = dir > 0 ? croc->river_left() : croc->river_right();
	if (!was_wet) {
		go = t > wait ? dir : 0;
		if (jump_t < 0.0f && player->is_on_floor() && (edge - x) * dir < jump_at) {
			jump_t = t;
		}
	} else if (st != "on" && st != "cross") {
		if (decide_t < 0.0f && s.swimming) { // it's in the water!
			decide_t = t + think;
			go = 0;
		}
		if (decide_t >= 0.0f && t < decide_t && st == "paddle" && t >= swap_t) {
			swim_dir = swim_dir ? -swim_dir : -dir;
			go = swim_dir;
			swap_t = t + rng->randf_range(0.6f, 1.3f);
		}
		if (decide_t >= 0.0f && t >= decide_t && decide_t < 1000.0f) {
			go = st == "away" ? (s.head_x > x ? -1 : 1) : (x + misjudge > mid ? 1 : -1);
			swim_dir = go;
			decide_t = 1.0e6f; // and it sticks to it
		}
		if (st == "dodge" && decide_t > 1000.0f && wet) {
			if (s.snapping && !snap_seen) {
				dodge_t = t + rng->randf_range(0.35f, 0.6f);
			}
			go = t < dodge_t ? -swim_dir : swim_dir;
		}
		snap_seen = s.snapping;
	}
	set("run", run && !was_wet && t > wait);
	const bool on_tree = !was_wet && player->move_state == Baboon::MOVE_CLIMB; // caught hold of a trunk: leap on
	set("jump", (jump_t >= 0.0f && t < jump_t + jump_hold) || (on_tree && !in->is_action_pressed("jump")));
	set("move_right", go > 0);
	set("move_left", go < 0);
}
