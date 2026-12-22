#pragma once

#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>

#include <cstdint>

#include <string>
#include <vector>

namespace godot {

class RandomNumberGenerator;

// Granite outcrops (kopjes): the map's 'g' cells, drawn instead of tiles.
// Kopje boulders are corestones: bedrock split along its joints, its corners
// then weathered round. So they're made that way here, not piled up: the mass is
// split along near-level beds and steep cross joints, each block's corners are
// rounded, and one smooth warp bends the lot. Neighbours fit, and every block
// sits flat on those below it.
// - the solid cells, in front, crowns on the walking surfaces, so where you
//   can stand still reads;
// - behind them, darker, a mound that falls away from every walking surface no
//   steeper than ~56 degrees, hiding the grid's steps and running down to the
//   ground as flanks;
// - behind that, a tor (a stack of blocks) at each 'K' on the rock;
// - plants where they grow on real kopjes: thicket and candelabra trees at the
//   foot, a bush or aloe in each step's corner, grass and aloes in cracks.
class RockArt : public Node2D {
	GDCLASS(RockArt, Node2D)

public:
	enum PlantKind {
		PLANT_GRASS,
		PLANT_BUSH,
		PLANT_ALOE,       // flowering
		PLANT_ALOE_SMALL, // a rosette in a crack
		PLANT_EUPHORBIA,  // candelabra tree
	};
	struct Plant {
		Vector2 base; // bottom centre
		int kind;
		float scale;
		bool flip;
	};
	// Where plants grow on the outcrops (the level places the sprites).
	const std::vector<Plant> &get_plants() const { return plants; }

	// rows: the map. forest_col: first forest column (moss for lichen).
	void build(const std::vector<std::string> &p_rows, int p_tile, int p_forest_col, uint32_t p_seed);
	void _draw() override;

protected:
	static void _bind_methods() {}

private:
	struct Shape {
		PackedVector2Array pts; // a single point: a dot of radius `width`
		Color color;
		float width; // 0: filled polygon, else a closed outline (or open line if !closed)
		bool closed;
	};
	struct Block {
		PackedVector2Array poly;
		Rect2 box;
		bool on_top; // its crown is a walking surface
	};
	struct Palette {
		Color base, warm, cool, shade, light, joint, lichen1, lichen2, lichen3;
	};
	std::vector<Shape> shapes; // while building
	std::vector<Ref<ArrayMesh>> art;
	void bake();
	std::vector<Plant> plants;

	void paint(const Block &p_block, const std::vector<Block> &p_layer, const Palette &p_pal, RandomNumberGenerator *p_rng);

	void fill(const PackedVector2Array &p_pts, const Color &p_color);
	void line(const PackedVector2Array &p_pts, const Color &p_color, float p_width, bool p_closed);
	void dot(const Vector2 &p_at, float p_radius, const Color &p_color);
};

} // namespace godot
