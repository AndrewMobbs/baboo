#pragma once

#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/classes/shader_material.hpp>
#include <godot_cpp/classes/texture2d.hpp>
#include <godot_cpp/core/math.hpp>

#include "fruit_tree.h"

#include <limits>

#include <string>
#include <vector>

namespace godot {

class Parallax2D;
class WaterFx;

// Builds a level from an ASCII map (see game/levels/demo.txt):
// terrain tiles ('#' soil; 'g' granite, drawn by RockArt) + merged collision,
// props, and parallax scenery.
class Level : public Node2D {
	GDCLASS(Level, Node2D)

public:
	static constexpr int TILE = 64;

	bool load(const String &p_path);

	Vector2 get_spawn() const { return spawn; }
	// "; title <text>" in the map's header
	String get_title() const { return title; }
	// 'L' markers: where lions start (feet position)
	const std::vector<Vector2> &get_lion_spawns() const { return lion_spawns; }
	// 'C' markers: where cheetahs start (feet position)
	const std::vector<Vector2> &get_cheetah_spawns() const { return cheetah_spawns; }
	// 'E' markers: where leopards start (feet position; they lie up in the nearest tree)
	const std::vector<Vector2> &get_leopard_spawns() const { return leopard_spawns; }
	// 'N' markers: crocodiles (cell centre, above the river they live in)
	const std::vector<Vector2> &get_croc_spawns() const { return croc_spawns; }
	// 'R' markers: rock pythons (cell centre; they lie up on the nearest bough,
	// the body draped off its end nearer the marker)
	const std::vector<Vector2> &get_python_spawns() const { return python_spawns; }
	int get_width_px() const { return width * TILE; }
	int get_height_px() const { return height * TILE; }
	// 0 = savannah, 1 = forest, smooth across the transition
	float forest_weight(float world_x) const;

	// --- cell queries for movement (cell coordinates) ---
	// Solid ground; cells left/right of the map count as solid (the level's
	// walls continue forever), cells above it are open.
	bool is_solid_cell(int x, int y) const;
	bool is_platform_cell(int x, int y) const { return at(x, y) == '='; }
	// A climbable face: the side of a solid cell facing `side` (-1 = its left
	// face, +1 = its right face) is exposed, and is part of an exposed run at
	// least `min_run` cells tall (so low steps are not walls).
	bool is_climbable_face(int x, int y, int side, int min_run = 4) const;
	static int cell_of(float px) { return (int)Math::floor(px / TILE); }

	// --- trees (world coordinates) ---
	// Is x on a tree bough / fork whose top is at feet_y (within tol)?
	bool tree_platform_at(float x, float feet_y, float tol = 3.0f) const;
	// Highest-y (nearest to the feet) one-way platform top over x within [y_min, y_max]:
	// map platforms and tree boughs alike.
	bool find_platform_top(float x, float y_min, float y_max, float &r_top) const;
	// A trunk overlapping [x0, x1] horizontally at height y, or nullptr.
	const TreeTrunk *find_trunk(float x0, float x1, float y) const;
	// The trunk whose centre is nearest x, within max_dx, or nullptr.
	const TreeTrunk *nearest_trunk(float x, float max_dx) const;
	// A bough attached to `side` of the trunk with its top near feet_y, or nullptr.
	const TreePlatform *bough_beside(const TreeTrunk &t, int side, float feet_y, float tol) const;
	const std::vector<FruitSpot> &get_fruit_spots() const { return fruit_spots; }
	const std::vector<TreePlatform> &get_tree_platforms() const { return tree_platforms; }
	// TreeSpecies of the tree with this index (TreePlatform::tree)
	int tree_species(int p_tree) const { return p_tree >= 0 && p_tree < (int)species.size() ? species[p_tree] : 0; }

	// --- water ('~' cells, world coordinates) ---
	// The water surface over x (it sits a little below the top of the first
	// '~' cell, under the banks), or +inf where there is no water.
	float water_surface(float x) const;
	bool in_water(Vector2 p) const { return p.y > water_surface(p.x); }
	// The run of water columns under x, with one surface: its edges (the
	// banks' faces) and surface. False if there's no water under x.
	bool water_span(float x, float &r_x0, float &r_x1, float &r_surface) const;
	// Disturb the surface at x: a ripple, plus droplets for strength > ~0.3 (0..1+).
	void splash(Vector2 p, float strength);
	static constexpr float WATER_DROP = 40.0f; // surface below the '~' cell's top

protected:
	static void _bind_methods() {}

private:
	int width = 0, height = 0;
	int forest_col = 1 << 30;
	String title;
	std::vector<std::string> rows;
	Vector2 spawn;
	std::vector<Vector2> lion_spawns;
	std::vector<Vector2> cheetah_spawns;
	std::vector<Vector2> leopard_spawns;
	std::vector<Vector2> croc_spawns;
	std::vector<Vector2> python_spawns;
	Ref<RandomNumberGenerator> rng;
	Ref<Shader> haze_shader;

	char at(int x, int y) const;
	bool solid(int x, int y) const;
	bool is_forest_col(int x) const { return x >= forest_col; }

	static bool is_ground(char c) { return c == '#' || c == 'g'; } // soil or granite
	void build_tiles();
	void build_rocks();
	void build_collision();
	void build_props();
	void build_background();
	void build_trees();
	void build_water();

	std::vector<float> water_top; // per column, +inf if none
	WaterFx *water_fx = nullptr;

	std::vector<TreePlatform> tree_platforms;
	std::vector<TreeTrunk> trunks;
	std::vector<int> species; // per tree
	std::vector<FruitSpot> fruit_spots;

	Ref<Texture2D> tex(const String &p_name);
	Ref<ShaderMaterial> haze(const Color &p_color, float p_amount);
	Node2D *sprite(Node *p_parent, const String &p_tex, Vector2 p_base, float p_scale, bool p_flip, const Ref<Material> &p_mat = Ref<Material>());
	Parallax2D *make_layer(float p_scroll, int p_z);
};

} // namespace godot
