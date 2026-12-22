#pragma once

#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include <deque>
#include <vector>

namespace godot {

class Baboon;
class Crocodile;

// Falls into a crocodile's river over and over and tries to get out as a person
// would, to tune it (--demo=croc-bot): trots or gallops up, sometimes
// waiting on the bank first, and jumps short or walks off the edge. It sees what has happened, and
// what the crocodile does, only after a reaction time, which varies. A trial ends
// when the baboon is clear on a bank, taken, or drowned. Prints how each way of
// playing fares, then how that depends on the time spent in the water, and quits.
class CrocBot {
public:
	// Arguments: --bot-croc=<i> --bot-trials=<n per style> --bot-react=<mean s>
	// --bot-seed=<n> --bot-log --bot-style=<how it plays, one or several; default all>:
	//   on      keeps swimming the way it was going
	//   near    takes stock, then makes for the nearer bank
	//   away    takes stock, then makes for the bank away from the crocodile's head
	//   dodge   like near, but doubles back when it sees the jaws about to snap
	//   dither  treads water, at a loss, for a second or two, then like near
	//   paddle  swims to and fro for some seconds, then like near
	//   cross   walks off the bank and swims the whole river
	// --croc-tune=<name>:<value>,.. (any level's crocodiles; see tune)
	void setup(Baboon *p_player, const std::vector<Crocodile *> &p_crocs);
	void step(float dt);
	static void tune(Crocodile *c, const String &p_spec);

private:
	struct Seen {
		float t;
		bool swimming, snapping;
		float head_x;
	};
	struct Tally {
		int n = 0, caught = 0, drowned = 0, bitten = 0, snaps = 0, snapped_out = 0;
		float wet = 0.0f; // time in the water of those that got out
	};
	Baboon *player = nullptr;
	Crocodile *croc = nullptr;
	Ref<RandomNumberGenerator> rng;
	PackedStringArray styles;
	int style = 0, trials = 40, trial = -1, seed = 1, which = 0;
	float react_mean = 0.3f;
	bool log = false;

	std::deque<Seen> seen;
	bool over = true, was_wet = false, out = false, done = false;
	float t = 0.0f, over_t = 0.0f, react = 0.3f;
	float wait = 0.0f, jump_at = 0.0f, jump_hold = 0.0f, jump_t = -1.0f, think = 0.0f, misjudge = 0.0f;
	float wet_t = 0.0f, out_t = 0.0f, decide_t = -1.0f, dodge_t = -1.0f, swap_t = 0.0f;
	int dir = 1, go = 0, swim_dir = 0, snaps = 0, last_ai = 0, hurts0 = 0;
	bool snap_seen = false, run = false;
	Tally tally, total, by_time[4];

	void begin();
	void end(const char *why);
	static void print(const String &p_name, const Tally &p_tally);
};

} // namespace godot
