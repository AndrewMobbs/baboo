#pragma once

#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/classes/shader_material.hpp>
#include <godot_cpp/classes/texture2d.hpp>
#include <godot_cpp/core/math.hpp>

#include <string>
#include <vector>

namespace godot {

class Parallax2D;

// Builds a level from an ASCII map (see game/levels/level1.txt):
// terrain tiles + merged collision, props, and parallax scenery.
class Level : public Node2D {
	GDCLASS(Level, Node2D)

public:
	static constexpr int TILE = 64;

	bool load(const String &p_path);

	Vector2 get_spawn() const { return spawn; }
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

protected:
	static void _bind_methods() {}

private:
	int width = 0, height = 0;
	int forest_col = 1 << 30;
	std::vector<std::string> rows;
	Vector2 spawn;
	Ref<RandomNumberGenerator> rng;
	Ref<Shader> haze_shader;

	char at(int x, int y) const;
	bool solid(int x, int y) const;
	bool is_forest_col(int x) const { return x >= forest_col; }

	void build_tiles();
	void build_collision();
	void build_props();
	void build_background();

	Ref<Texture2D> tex(const String &p_name);
	Ref<ShaderMaterial> haze(const Color &p_color, float p_amount);
	Node2D *sprite(Node *p_parent, const String &p_tex, Vector2 p_base, float p_scale, bool p_flip, const Ref<Material> &p_mat = Ref<Material>());
	Parallax2D *make_layer(float p_scroll, int p_z);
};

} // namespace godot
