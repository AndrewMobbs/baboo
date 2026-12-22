#pragma once

#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/variant/string.hpp>

#include <deque>
#include <vector>

namespace godot {

class Baboon;
class FruitSet;
class Level;
class RockPython;

// Plays the python's puzzle over and over as a person would, to tune it
// (--demo=python-bot): from the fork under its bough, go in until it draws
// back to strike, back off, then while it recovers jump up, take a fruit from
// its bough and get out. It isn't perfect: it sees what the python does only
// after a reaction time, which varies, and misjudges distances a little.
// Prints one line per trial and a summary, then quits.
class PythonBot {
public:
	// Arguments: --bot-python=<i> --bot-trials=<n> --bot-react=<mean s> --bot-seed=<n>
	// --bot-dither=<mean s> (hesitation before going up, and before leaving)
	// --bot-style=walk|creep|rush|freeze|creep-freeze (keep walking in; go in by short steps;
	// skip the baiting and go straight up; stop dead at the tell instead of
	// backing off: rush and the freezes should mostly get bitten)
	// --bot-log; --python-tune=<name>:<value>,.. (any level's pythons; see tune)
	void setup(Level *p_level, Baboon *p_player, FruitSet *p_fruit, const std::vector<RockPython *> &p_pythons);
	void step(float dt);
	static void tune(RockPython *p, const String &p_spec);

private:
	enum Phase { WAIT, GO_IN, BACK_OFF, GO_UP, GET_OUT, OVER };
	struct Seen {
		float t;
		int ai;
		float cock;
	};
	Level *level = nullptr;
	Baboon *player = nullptr;
	FruitSet *fruit = nullptr;
	RockPython *python = nullptr;
	Ref<RandomNumberGenerator> rng;
	int trials = 40, trial = -1;
	float react_mean = 0.3f, dither_mean = 0.25f;
	float dither_up = 0.0f, dither_out = 0.0f, slip = 0.0f;
	bool creep = false, rush = false, freeze = false, log = false;
	// the ground of the puzzle
	float fork_x0 = 0.0f, fork_x1 = 0.0f, fork_y = 0.0f, start_x = 0.0f;
	int in = 1; // direction from the fork's safe end toward the python
	std::vector<int> guarded; // fruit within reach from its bough

	Phase phase = OVER;
	float t = 0.0f, phase_t = 0.0f, react = 0.3f, judge = 0.0f, creep_t = 0.0f, over_t = 0.0f;
	int target = -1, hurts0 = 0, strikes = 0, last_ai = 0;
	float window = 0.0f; // time from the miss to the next strike
	float miss_t = -1.0f, fruit_t = -1.0f, bait_dist = 0.0f;
	std::deque<Seen> seen;
	int n_bait = 0, n_fruit = 0, n_clean = 0;
	float sum_fruit_t = 0.0f, sum_window = 0.0f;
	int n_window = 0;

	void begin();
	void end(const char *why);
	void set_phase(Phase p);
	void hold(float dir, bool jump, bool down);
	float chest_dist() const;
};

} // namespace godot
