#include "cheetah_bot.h"
#include "baboon.h"
#include "cheetah.h"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/main_loop.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <cmath>

using namespace godot;

void CheetahBot::tune(Cheetah *c, const String &p_spec) {
	const struct {
		const char *name;
		float *v;
	} vars[] = {
		{ "notice_range", &c->notice_range }, { "set_range", &c->set_range }, { "scare_range", &c->scare_range },
		{ "stalk_speed", &c->stalk_speed }, { "set_time", &c->set_time }, { "reset_time", &c->reset_time },
		{ "waver_time", &c->waver_time }, { "scare_grace", &c->scare_grace }, { "hesitate_time", &c->hesitate_time },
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
			UtilityFunctions::push_warning("--cheetah-tune: unknown setting ", items[i]);
		}
	}
}

void CheetahBot::setup(Baboon *p_player, Cheetah *p_cheetah) {
	player = p_player;
	cheetah = p_cheetah;
	int seed = 1;
	const PackedStringArray args = OS::get_singleton()->get_cmdline_user_args();
	for (int i = 0; i < args.size(); i++) {
		const String &a = args[i];
		if (a.begins_with("--bot-trials=")) {
			trials = a.substr(13).to_int();
		} else if (a.begins_with("--bot-react=")) {
			react_mean = a.substr(12).to_float();
		} else if (a.begins_with("--bot-seed=")) {
			seed = a.substr(11).to_int();
		} else if (a.begins_with("--bot-style=")) {
			style = a.substr(12);
		} else if (a == "--bot-log") {
			log = true;
		}
	}
	rng.instantiate();
	rng->set_seed(seed);
	start_x = cheetah->get_position().x - cheetah->notice_range - 60.0f;
}

void CheetahBot::begin() {
	trial++;
	player->respawn_point = Vector2(start_x - rng->randf_range(0.0f, 120.0f), player->get_position().y);
	player->respawn();
	player->facing = 1;
	player->health = 1.0f;
	player->hurt_timer = 0.0f;
	player->display_cool = 0.0f;
	cheetah->reset();
	seen.clear();
	react = Math::max(0.16f, rng->randfn(react_mean, 0.05f));
	if (rng->randf() < 0.1f) {
		react += rng->randf_range(0.1f, 0.25f); // caught napping
	}
	judge = Math::max(0.6f, rng->randfn(1.0f, 0.12f));
	t = 0.0f;
	set_t = waver_t = launch_t = press_t = -1.0f;
	last_ai = cheetah->ai;
	hurts0 = player->hurt_count;
	displays0 = player->display_count;
	over = false;
}

void CheetahBot::end(const char *why) {
	if (log) {
		UtilityFunctions::print("  trial ", trial, " ", why, "  react ", react, "  set at ", set_t, "  in range +", waver_t - set_t, "  display +",
				press_t - set_t, " from ", press_dist, " px  launch +", launch_t - set_t);
	}
	over = true;
	over_t = 0.0f;
}

void CheetahBot::step(float dt) {
	Input *in = Input::get_singleton();
	auto set = [&](const char *a, bool on) {
		if (on != in->is_action_pressed(a)) {
			on ? in->action_press(a) : in->action_release(a);
		}
	};
	t += dt;
	if (over) {
		set("move_right", false);
		set("run", false);
		set("display", false);
		over_t += dt;
		if (trial + 1 >= trials) {
			UtilityFunctions::print("BOT ", style, " react ", react_mean, "  scared it off unhurt ", 100 * n_scared / trials, "%  hit first ", 100 * n_hit / trials,
					"%  mean time in range before it springs ", n_window ? sum_window / n_window : 0.0f, "s");
			trials = 1 << 30;
			over_t = -1e9f;
			Engine::get_singleton()->get_main_loop()->call("quit");
		} else if (over_t > 0.6f) {
			begin();
		}
		return;
	}

	// --- the referee: what really happens ---
	const float dist = std::abs(cheetah->get_position().x - player->get_position().x);
	const int ai_now = cheetah->ai;
	if (ai_now != last_ai) {
		if (ai_now == Cheetah::AI_SET && set_t < 0.0f) {
			set_t = t;
		} else if (ai_now == Cheetah::AI_SPRINT && launch_t < 0.0f) {
			launch_t = t;
			if (waver_t >= 0.0f) {
				sum_window += launch_t - waver_t;
				n_window++;
			}
		}
		last_ai = ai_now;
	}
	if (cheetah->wavering && waver_t < 0.0f) {
		waver_t = t;
	}
	if (player->display_count != displays0) {
		displays0 = player->display_count;
		press_t = t;
		press_dist = dist;
	}
	if (ai_now == Cheetah::AI_FLEE) {
		n_scared++;
		end("scared off");
		return;
	}
	if (player->hurt_count != hurts0) {
		n_hit++;
		end("HIT");
		return;
	}
	if (t > 25.0f) {
		end("gave up");
		return;
	}

	// --- the player: sees the cheetah as it was `react` ago ---
	seen.push_back({ t, ai_now, cheetah->wavering, dist });
	while (seen.size() > 1 && seen[1].t <= t - react) {
		seen.pop_front();
	}
	const Seen &s = seen.front();
	const bool up = s.ai != Cheetah::AI_IDLE, gathered = s.ai == Cheetah::AI_SET || s.ai == Cheetah::AI_SPRINT;
	bool go = true, run = false, show = s.waver;
	if (style == "charge") {
		run = gathered;
	} else if (style == "judge") {
		// it knows roughly how near it has to be, and anticipates its own reaction
		show = gathered && dist < cheetah->scare_range * 0.94f * judge;
	} else if (style == "wary") {
		go = !up || gathered;
	} else if (style == "stand") {
		go = !up;
		show = gathered;
	} else if (style == "early") {
		show = gathered;
	} else if (style == "stalked") {
		show = s.waver || (s.ai == Cheetah::AI_STALK && press_t < 0.0f);
	}
	set("move_right", go);
	set("run", run);
	// tapped again as long as it seems called for
	set("display", show && !in->is_action_pressed("display"));
}
