#pragma once

#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/shader_material.hpp>

#include "cheetah_bot.h"
#include "croc_bot.h"
#include "python_bot.h"

#include <vector>

namespace godot {

class Baboon;
class FollowCamera;
class Level;
class FruitSet;
class Hud;
class Lion;
class Cheetah;
class Leopard;
class Crocodile;
class RockPython;

// Root node: sets up input, builds the level, spawns the player and camera.
// Command-line (after `--`): --demo[=climb|ledge]  runs a scripted input sequence (for capture)
//                            --start=<tile column>  spawn somewhere else
//                            --hurt-test  take a hit every 2 s (to check the health HUD)
//                            --lion[=<tile column>]  a lion running its showcase loop (every gait and pose)
//                            --lion-pace[=<tile column>]  a lion pacing back and forth (no interaction)
//                            --watch=lion  centre the camera on the (first) lion
//                            --no-lions  leave out the level's hunting lions
//                            --cheetah[=<tile column>]  a cheetah looping through its gaits and poses
//                            --no-cheetahs  leave out the level's cheetahs
//                            --cheetah-log  print the cheetahs' state changes
//                            --watch=cheetah  centre the camera on the (first) cheetah
//                            --demo=cheetah-scare|cheetah-early|cheetah-late|cheetah-run  walk onto the
//                              plain (use --start=140) and display as it sets / while it stalks / once
//                              it's sprinting, or try to outrun it
//                            --leopard[=<tile column>]  a leopard looping through its gaits and poses
//                            --no-leopards  leave out the level's leopards
//                            --leopard-log  print the leopards' state changes
//                            --watch=leopard  centre the camera on the (first) leopard
//                            --demo=leopard|leopard-display|leopard-bough  (use with --start=262): walk up to
//                              the leopard's tree and get caught / display as it charges and gallop off /
//                              start out on a thin bough of its tree, out of its reach
//                            --croc[=<tile column>]  a crocodile (in the river at that column, default the
//                              forest river) looping through its behaviours
//                            --no-crocs  leave out the level's crocodiles
//                            --croc-log  print the crocodiles' state changes
//                            --watch=croc  centre the camera on the (first) crocodile
//                            --demo=croc-bank|croc-swim|croc-escape  (use with --start=190): stand at the
//                              river's edge and get lunged at / jump in and dawdle (death roll) / jump in
//                              short and swim hard for the far bank
//                            --python[=<tile column>]  a rock python (on the bough nearest that column,
//                              default the start's) looping through its behaviours
//                            --no-pythons  leave out the level's pythons
//                            --python-log  print the pythons' state changes
//                            --watch=python  centre the camera on the (first) python
//                            --demo=python|python-bait  (use with --at=13640,1500, the fork under the demo level's
//                              python): leap up onto its bough and get bitten / edge in, skip back at its tell so
//                              the strike falls short, then go up while it gathers itself
//                            --demo=python-bot  a bot with human reactions plays the bait-and-grab at a python
//                              over and over, prints how often it works, and quits (see python_bot.h)
//                            --demo=cheetah-bot  the same for meeting a cheetah (cheetah_bot.h); --cheetah-tune=..
//                            --demo=croc-bot  the same for falling in with a crocodile (croc_bot.h); --croc-tune=..
//                            --python-tune=<name>:<value>,..  override the pythons' tuning (python_bot.cpp)
//                            --level=<n>|demo  start on levels/level<n>.txt, or levels/demo.txt (the
//                              development level with every feature). Default 1, or the demo level
//                              when a showcase/demo argument (--demo, --lion, --start, --at, ...) is
//                              given: their columns and positions are the demo level's.
//                            --fruit-test[=<n>]  take all the fruit but the <n> pieces nearest the start
//                              (default 1; 0 ends the level at once), to test the level's end
//                            --dump-trees  print the climbable trees' boughs (a level design aid)
//                            --at=<x>,<y>  start the baboon at a pixel position (e.g. on a bough)
//                            --player-log  print the baboon's position and state four times a second
//                            --demo=bough  trot right, jump at --jump-at=<s> (default 0.8): with --at,
//                              tests a leap between boughs
//                            --demo=cross  trot right for --hold=<s> (default 5), jumping at each of
//                              --jump-at=<s>,<s>..: for testing a level's crossings (with --level, --start)
//                            Without --lion/--lion-pace, lions start at the level's 'L' markers and hunt.
//
// A level ends when all its fruit is gathered: a banner, then Space (pad A)
// goes on to the next level; after the last, back to level 1 (the demo level
// leads into level 1).
class Game : public Node2D {
	GDCLASS(Game, Node2D)

public:
	void _ready() override;
	void _process(double p_delta) override;

protected:
	static void _bind_methods() {}

private:
	struct DemoStep {
		float t;
		const char *action;
		bool press;
	};
	Level *level = nullptr;
	Baboon *player = nullptr;
	FollowCamera *camera = nullptr;
	FruitSet *fruit_set = nullptr;
	Hud *hud = nullptr;
	std::vector<Lion *> lions;
	std::vector<Cheetah *> cheetahs;
	std::vector<Leopard *> leopards;
	std::vector<Crocodile *> crocs;
	std::vector<RockPython *> pythons;
	PythonBot python_bot; // --demo=python-bot
	CheetahBot cheetah_bot; // --demo=cheetah-bot
	CrocBot croc_bot; // --demo=croc-bot
	Ref<ShaderMaterial> sky_mat;
	// levels
	static int next_level;   // set when a level ends or restarts; the reloaded scene starts on it (0: from args)
	int level_num = 1;
	bool level_done = false;
	float level_done_t = 0.0f;
	bool last_level = false;
	bool demo = false;
	String demo_name;
	bool closeup = false;
	float zoom = 0.0f;
	bool hurt_test = false;
	float hurt_test_t = 0.0f;
	int seen_respawns = 0;
	float demo_t = 0.0f;
	float demo_jump_at = 0.8f; // --jump-at, for the bough demo
	std::vector<float> demo_jumps; // --jump-at=<t>,<t>.. for the cross demo
	float demo_hold = 5.0f;        // --hold, for the cross demo
	bool demo_gallop = false;      // --gallop, for the cross demo
	bool player_log = false; // --player-log: print the baboon's position four times a second
	float player_log_t = 0.0f;
	size_t demo_i = 0;
	std::vector<DemoStep> demo_steps;
	// cheetah demos: the display is pressed on the cheetah's cue, not the clock
	int demo_ck_ai = -1;      // the first cheetah's state last frame
	float demo_ck_t = 0.0f;   // time in that state
	bool demo_ck_done = false;
	float demo_ck_until = 0.0f; // cheetah-return: trot on until then (--hold)

	void step_cheetah_demo(float dt);
	void step_leopard_demo(float dt);
	void step_python_demo(float dt);
	int demo_phase = 0;
	void setup_input();
	void setup_sky();
	void setup_hud();
};

} // namespace godot
