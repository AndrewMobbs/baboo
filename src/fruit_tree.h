#pragma once

#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/random_number_generator.hpp>

#include <vector>

namespace godot {

// Fruit-bearing trees eaten by olive baboons (figs and jackalberry are major
// foods; tamarind is a regular one). Kinds index FruitSet's drawing too.
enum TreeSpecies {
	TREE_SYCAMORE_FIG = 0, // Ficus sycomorus: savannah / riverine, figs on trunk & boughs
	TREE_JACKALBERRY = 1,  // Diospyros mespiliformis: dark-barked savannah tree, yellow-orange fruit
	TREE_CAPE_FIG = 2,     // Ficus sur: forest fig, big red-orange clusters on the trunk
	TREE_TAMARIND = 3,     // Tamarindus indica: feathery crown, curved pods
};

struct TreePlatform {
	float x0, x1, y; // world; y is the walkable top
	int side;         // -1 / +1: attached to that side of the trunk; 0 = not attached
	int tree;         // index of the owning tree
};

struct TreeTrunk {
	float x0, x1;       // world x of the trunk's left / right faces
	float y_top, y_bottom; // fork (top of the climbable trunk) and ground
	int tree;
};

// The leaf colours of a species' crown (for things drawn among its leaves).
void tree_leaf_colors(int species, Color &r_leaf, Color &r_shade, Color &r_light);

struct FruitSpot {
	Vector2 pos; // world
	int kind;    // TreeSpecies of the fruit
};

// A procedurally generated, climbable fruit tree. Geometry comes from the
// species' style plus a seed, so no two trees look the same. Position the node
// at the trunk's foot (ground level), then call generate().
class FruitTree : public Node2D {
	GDCLASS(FruitTree, Node2D)

public:
	void generate(int p_species, int64_t p_seed, int p_index);

	// world-space results for the level / player
	std::vector<TreePlatform> platforms;
	TreeTrunk trunk{};
	std::vector<FruitSpot> fruit;

	void _draw() override;

protected:
	static void _bind_methods() {}

private:
	struct Limb {
		Vector2 a, c, b; // quadratic curve
		float wa, wb;    // half widths
	};
	struct Blob {
		Vector2 c;
		float r;
	};
	struct Leaf {
		Vector2 p;
		float ang, len;
	};

	Ref<ArrayMesh> art; // all of it, painted once
	void paint();

	int species = 0;
	Ref<RandomNumberGenerator> rng;
	float h = 300.0f, hw = 30.0f, hw_top = 22.0f, buttress = 0.4f;
	std::vector<Limb> limbs;      // wood, drawn over the canopy
	std::vector<Blob> canopy;     // foliage behind the wood
	std::vector<Blob> tufts;      // small foliage over twig ends
	std::vector<Leaf> leaves;     // species-shaped leaves on the silhouette
	std::vector<PackedVector2Array> bark_lines;
	float wobble_a = 0.0f, wobble_b = 0.0f;

	float trunk_hw(float t) const; // half width at height fraction t
	PackedVector2Array trunk_poly() const;
	static PackedVector2Array limb_poly(const Limb &l, float grow);
	void add_bough(float x_from, float x_to, float y, int side, int tree_index, bool attached, float w_in, float w_out);
};

} // namespace godot
