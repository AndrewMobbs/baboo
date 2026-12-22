#pragma once

#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/variant/string.hpp>

#include <deque>

namespace godot {

class Baboon;
class Cheetah;

// Plays the first meeting with a cheetah over and over as a person would, to
// tune it (--demo=cheetah-bot): from beyond its notice range, walk up to it and
// display. It sees what the cheetah does only after a reaction time, which
// varies, and judges distance by eye, not exactly. A trial ends when the
// cheetah is scared off or the baboon is hit. Prints a summary, then quits.
class CheetahBot {
public:
	// Arguments: --bot-trials=<n> --bot-react=<mean s> --bot-seed=<n> --bot-log
	// --bot-style=<how it plays; default bold>:
	//   bold    trots straight at it, and displays when it's seen to waver
	//   charge  the same, but breaks into a gallop when it stops to gather itself
	//   judge   trots at it and ignores the waver: displays when it looks near enough
	//   wary    stops when it gets up; trots at it once it gathers itself
	//   stand   stops when it gets up; displays as it gathers itself
	//   early   trots at it, and displays as soon as it gathers itself
	//   stalked trots at it, and displays while it's still stalking, then again on the waver
	// --cheetah-tune=<name>:<value>,.. (any level's cheetahs; see tune)
	void setup(Baboon *p_player, Cheetah *p_cheetah);
	void step(float dt);
	static void tune(Cheetah *c, const String &p_spec);

private:
	struct Seen {
		float t;
		int ai;
		bool waver;
		float dist;
	};
	Baboon *player = nullptr;
	Cheetah *cheetah = nullptr;
	Ref<RandomNumberGenerator> rng;
	String style = "bold";
	int trials = 60, trial = -1;
	float react_mean = 0.3f;
	bool log = false;

	std::deque<Seen> seen;
	float t = 0.0f, over_t = 0.0f, react = 0.3f, judge = 1.0f, start_x = 0.0f;
	float set_t = -1.0f, waver_t = -1.0f, launch_t = -1.0f, press_t = -1.0f, press_dist = 0.0f;
	int last_ai = 0, hurts0 = 0, displays0 = 0;
	bool over = true;
	int n_scared = 0, n_hit = 0, n_window = 0;
	float sum_window = 0.0f;

	void begin();
	void end(const char *why);
};

} // namespace godot
