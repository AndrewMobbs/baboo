#pragma once

#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/shader_material.hpp>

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
//                            Without --lion/--lion-pace, lions start at the level's 'L' markers and hunt.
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
	Ref<ShaderMaterial> sky_mat;
	bool demo = false;
	String demo_name;
	bool closeup = false;
	float zoom = 0.0f;
	bool hurt_test = false;
	float hurt_test_t = 0.0f;
	int seen_respawns = 0;
	float demo_t = 0.0f;
	size_t demo_i = 0;
	std::vector<DemoStep> demo_steps;
	// cheetah demos: the display is pressed on the cheetah's cue, not the clock
	int demo_ck_ai = -1;      // the first cheetah's state last frame
	float demo_ck_t = 0.0f;   // time in that state
	bool demo_ck_done = false;

	void step_cheetah_demo(float dt);
	void step_leopard_demo(float dt);
	void setup_input();
	void setup_sky();
	void setup_hud();
};

} // namespace godot
