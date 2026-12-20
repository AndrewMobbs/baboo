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

// Root node: sets up input, builds the level, spawns the player and camera.
// Command-line (after `--`): --demo[=climb|ledge]  runs a scripted input sequence (for capture)
//                            --start=<tile column>  spawn somewhere else
//                            --hurt-test  take a hit every 2 s (to check the health HUD)
//                            --lion[=<tile column>]  a lion running its showcase loop (every gait and pose)
//                            --lion-pace[=<tile column>]  a lion pacing back and forth (no interaction)
//                            --watch=lion  centre the camera on the (first) lion
//                            --no-lions  leave out the level's hunting lions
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

	void setup_input();
	void setup_sky();
	void setup_hud();
};

} // namespace godot
