#include "level.h"
#include "rock_art.h"
#include "water.h"

#include <godot_cpp/classes/canvas_item_material.hpp>
#include <godot_cpp/classes/collision_shape2d.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/parallax2d.hpp>
#include <godot_cpp/classes/rectangle_shape2d.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/shader.hpp>
#include <godot_cpp/classes/sprite2d.hpp>
#include <godot_cpp/classes/static_body2d.hpp>
#include <godot_cpp/classes/tile_data.hpp>
#include <godot_cpp/classes/tile_map_layer.hpp>
#include <godot_cpp/classes/tile_set.hpp>
#include <godot_cpp/classes/tile_set_atlas_source.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <cmath>
#include <map>

using namespace godot;

namespace {
constexpr int CELL = 96;          // atlas cell size (tile + overhang for grass, edges)
constexpr float SCREEN_W = 1920.0f;

float smooth01(float x) {
	x = Math::clamp(x, 0.0f, 1.0f);
	return x * x * (3 - 2 * x);
}

const char *HAZE_SHADER = R"(
shader_type canvas_item;
uniform vec4 haze : source_color = vec4(1.0);
uniform float amount = 0.0;
void fragment() {
	vec4 c = texture(TEXTURE, UV) * COLOR;
	COLOR = vec4(mix(c.rgb, haze.rgb, amount), c.a);
}
)";
} // namespace

char Level::at(int x, int y) const {
	if (y < 0 || y >= height || x < 0 || x >= width) {
		return '.';
	}
	const std::string &r = rows[y];
	return x < (int)r.size() ? r[x] : '.';
}

bool Level::solid(int x, int y) const {
	if (x < 0) {
		x = 0;
	}
	if (x >= width) {
		x = width - 1;
	}
	if (y >= height) {
		return is_ground(at(x, height - 1));
	}
	return is_ground(at(x, y));
}

bool Level::is_solid_cell(int x, int y) const {
	if (x < 0 || x >= width) {
		return y >= 0;
	}
	if (y < 0) {
		return false;
	}
	return solid(x, y);
}

bool Level::is_climbable_face(int x, int y, int side, int min_run) const {
	auto exposed = [&](int yy) { return is_solid_cell(x, yy) && !is_solid_cell(x + side, yy) && x >= 0 && x < width; };
	if (!exposed(y)) {
		return false;
	}
	int run = 1;
	for (int yy = y - 1; yy >= 0 && exposed(yy); yy--) {
		run++;
	}
	for (int yy = y + 1; yy < height && exposed(yy); yy++) {
		run++;
	}
	return run >= min_run;
}

float Level::water_surface(float x) const {
	int c = cell_of(x);
	if (c < 0 || c >= (int)water_top.size()) {
		return std::numeric_limits<float>::infinity();
	}
	return water_top[c];
}

bool Level::water_span(float x, float &r_x0, float &r_x1, float &r_surface) const {
	const int c = cell_of(x);
	if (c < 0 || c >= (int)water_top.size() || !std::isfinite(water_top[c])) {
		return false;
	}
	int a = c, b = c;
	while (a > 0 && water_top[a - 1] == water_top[c]) {
		a--;
	}
	while (b + 1 < (int)water_top.size() && water_top[b + 1] == water_top[c]) {
		b++;
	}
	r_x0 = a * (float)TILE;
	r_x1 = (b + 1) * (float)TILE;
	r_surface = water_top[c];
	return true;
}

void Level::splash(Vector2 p, float strength) {
	if (water_fx) {
		water_fx->splash(p.x, strength);
	}
}

// Water fills the '~' cells: one span per run of watery columns, drawn in
// front of whatever is in it (a murky savannah river).
void Level::build_water() {
	water_top.assign(width, std::numeric_limits<float>::infinity());
	for (int x = 0; x < width; x++) {
		for (int y = 0; y < height; y++) {
			if (at(x, y) == '~') {
				water_top[x] = y * TILE - WATER_DROP;
				break;
			}
		}
	}
	water_fx = memnew(WaterFx);
	water_fx->set_name("Water");
	water_fx->set_z_index(3); // in front of the player: the submerged body is tinted
	for (int x = 0; x < width;) {
		if (!std::isfinite(water_top[x])) {
			x++;
			continue;
		}
		int x1 = x;
		while (x1 + 1 < width && water_top[x1 + 1] == water_top[x]) {
			x1++;
		}
		water_fx->add_span(x * TILE, (x1 + 1) * TILE, water_top[x], get_height_px() + 400.0f);
		x = x1 + 1;
	}
	add_child(water_fx);
}

float Level::forest_weight(float world_x) const {
	float b = forest_col * (float)TILE;
	return smooth01((world_x - (b - 900.0f)) / 1800.0f);
}

bool Level::load(const String &p_path) {
	String text = FileAccess::get_file_as_string(p_path);
	if (text.is_empty()) {
		UtilityFunctions::push_error("Level: could not read ", p_path);
		return false;
	}
	rng.instantiate();
	rng->set_seed(1337);

	PackedStringArray lines = text.split("\n");
	for (int i = 0; i < lines.size(); i++) {
		String l = lines[i].strip_edges(false, true);
		if (l.begins_with(";")) {
			PackedStringArray parts = l.substr(1).strip_edges().split(" ", false);
			if (parts.size() >= 2 && parts[0] == "forest" && parts[1].is_valid_int()) { // (not the legend's "forest <column>:")
				forest_col = parts[1].to_int();
			} else if (parts.size() >= 2 && parts[0] == "title") {
				title = l.substr(1).strip_edges().substr(5).strip_edges();
			}
			continue;
		}
		if (l.is_empty()) {
			continue;
		}
		rows.push_back(std::string(l.utf8().get_data()));
	}
	height = (int)rows.size();
	for (const auto &r : rows) {
		width = Math::max(width, (int)r.size());
	}
	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++) {
			if (at(x, y) == 'P') {
				spawn = Vector2((x + 0.5f) * TILE, (y + 1) * TILE);
			} else if (at(x, y) == 'L') {
				lion_spawns.push_back(Vector2((x + 0.5f) * TILE, (y + 1) * TILE - 1.0f));
			} else if (at(x, y) == 'C') {
				cheetah_spawns.push_back(Vector2((x + 0.5f) * TILE, (y + 1) * TILE - 1.0f));
			} else if (at(x, y) == 'E') {
				leopard_spawns.push_back(Vector2((x + 0.5f) * TILE, (y + 1) * TILE - 1.0f));
			} else if (at(x, y) == 'N') {
				croc_spawns.push_back(Vector2((x + 0.5f) * TILE, (y + 0.5f) * TILE));
			} else if (at(x, y) == 'R') {
				python_spawns.push_back(Vector2((x + 0.5f) * TILE, (y + 0.5f) * TILE));
			}
		}
	}

	haze_shader.instantiate();
	haze_shader->set_code(HAZE_SHADER);

	build_background();
	build_props();
	build_trees();
	build_tiles();
	build_rocks();
	build_collision();
	build_water();
	return true;
}

Ref<Texture2D> Level::tex(const String &p_name) {
	return ResourceLoader::get_singleton()->load("res://assets/" + p_name);
}

Ref<ShaderMaterial> Level::haze(const Color &p_color, float p_amount) {
	Ref<ShaderMaterial> m;
	m.instantiate();
	m->set_shader(haze_shader);
	m->set_shader_parameter("haze", p_color);
	m->set_shader_parameter("amount", p_amount);
	return m;
}

Node2D *Level::sprite(Node *p_parent, const String &p_tex, Vector2 p_base, float p_scale, bool p_flip, const Ref<Material> &p_mat) {
	Ref<Texture2D> t = tex(p_tex);
	Sprite2D *s = memnew(Sprite2D);
	s->set_texture(t);
	s->set_centered(false);
	if (t.is_valid()) {
		Vector2 sz = t->get_size();
		s->set_offset(Vector2(-sz.x * 0.5f, -sz.y));
	}
	s->set_position(p_base);
	s->set_scale(Vector2(p_flip ? -p_scale : p_scale, p_scale));
	if (p_mat.is_valid()) {
		s->set_material(p_mat);
	}
	p_parent->add_child(s);
	return s;
}

Parallax2D *Level::make_layer(float p_scroll, int p_z) {
	Parallax2D *p = memnew(Parallax2D);
	p->set_scroll_scale(Vector2(p_scroll, p_scroll));
	p->set_z_index(p_z);
	add_child(p);
	return p;
}

// ------------------------------------------------------------------ terrain

// Granite ('g'): no tiles; drawn whole, outcrop by outcrop, as boulders.
void Level::build_rocks() {
	RockArt *art = memnew(RockArt);
	art->set_name("Granite");
	add_child(art);
	art->build(rows, TILE, forest_col, 4242);
	// the plants growing on them, in front of the rock (behind the animals)
	auto pick = [&](std::initializer_list<const char *> names) {
		int i = rng->randi_range(0, (int)names.size() - 1);
		return String(*(names.begin() + i));
	};
	Node2D *plants = memnew(Node2D);
	plants->set_name("GranitePlants");
	add_child(plants);
	for (const RockArt::Plant &p : art->get_plants()) {
		const bool forest = is_forest_col(cell_of(p.base.x));
		switch (p.kind) {
			case RockArt::PLANT_GRASS:
				if (forest) {
					sprite(plants, pick({ "props/fern_1.svg", "props/fern_2.svg" }), p.base, p.scale * 0.8f, p.flip);
				} else {
					sprite(plants, pick({ "props/grass_1.svg", "props/grass_2.svg", "props/grass_3.svg" }), p.base, p.scale, p.flip);
				}
				break;
			case RockArt::PLANT_BUSH:
				sprite(plants, forest ? String("props/bush_for_1.svg") : pick({ "props/bush_sav_1.svg", "props/bush_sav_2.svg" }), p.base, p.scale, p.flip);
				break;
			case RockArt::PLANT_ALOE:
				sprite(plants, forest ? String("props/fern_1.svg") : String("props/aloe_1.svg"), p.base, p.scale, p.flip);
				break;
			case RockArt::PLANT_ALOE_SMALL:
				sprite(plants, forest ? String("props/fern_2.svg") : String("props/aloe_2.svg"), p.base, p.scale, p.flip);
				break;
			case RockArt::PLANT_EUPHORBIA:
				if (!forest) {
					sprite(plants, "props/euphorbia_1.svg", p.base, p.scale, p.flip);
				}
				break;
			default:
				break;
		}
	}
}

void Level::build_tiles() {
	Ref<TileSet> ts;
	ts.instantiate();
	ts->set_tile_size(Vector2i(TILE, TILE));
	Ref<TileSetAtlasSource> src;
	src.instantiate();
	src->set_texture(tex("tiles/terrain.png"));
	src->set_texture_region_size(Vector2i(CELL, CELL));
	for (int y = 0; y < 7; y++) {
		for (int x = 0; x < 6; x++) {
			src->create_tile(Vector2i(x, y));
			// atlas cell holds the 64px tile at (16,32) with overhang above & to the sides
			src->get_tile_data(Vector2i(x, y), 0)->set_texture_origin(Vector2i(0, 16));
		}
	}
	ts->add_source(src, 0);

	TileMapLayer *tm = memnew(TileMapLayer);
	tm->set_name("Terrain");
	tm->set_tile_set(ts);
	add_child(tm);

	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++) {
			char c = at(x, y);
			int b = is_forest_col(x) ? 1 : 0;
			if (c == '#') {
				bool top = !solid(x, y - 1), bottom = !solid(x, y + 1);
				bool left = !solid(x - 1, y), right = !solid(x + 1, y);
				int row = top ? 0 : (bottom ? 2 : 1);
				int var = (int)((x * 7 + y * 13) % 3);
				int col = (left && right) ? 5 : left ? 0 : right ? 4 : 1 + var;
				tm->set_cell(Vector2i(x, y), 0, Vector2i(col, b * 3 + row));
			} else if (c == '=') {
				bool l = at(x - 1, y) != '=', r = at(x + 1, y) != '=';
				int col = (l && r) ? 1 : l ? 0 : r ? 2 : 1;
				tm->set_cell(Vector2i(x, y), 0, Vector2i(b * 3 + col, 6));
			}
		}
	}
}

void Level::build_collision() {
	// Greedy-merge solid cells into large rectangles: fewer shapes, no seams to snag on.
	std::vector<std::vector<bool>> used(height, std::vector<bool>(width, false));
	StaticBody2D *bodyb = memnew(StaticBody2D);
	bodyb->set_name("Collision");
	add_child(bodyb);
	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++) {
			if (used[y][x] || !is_ground(at(x, y))) {
				continue;
			}
			int w = 0;
			while (x + w < width && is_ground(at(x + w, y)) && !used[y][x + w]) {
				w++;
			}
			int h = 1;
			bool grow = true;
			while (grow && y + h < height) {
				for (int i = 0; i < w; i++) {
					if (!is_ground(at(x + i, y + h)) || used[y + h][x + i]) {
						grow = false;
						break;
					}
				}
				if (grow) {
					h++;
				}
			}
			for (int j = 0; j < h; j++) {
				for (int i = 0; i < w; i++) {
					used[y + j][x + i] = true;
				}
			}
			CollisionShape2D *cs = memnew(CollisionShape2D);
			Ref<RectangleShape2D> r;
			r.instantiate();
			float extra = (y + h >= height) ? 256.0f : 0.0f; // extend the bottom row downwards
			r->set_size(Vector2(w * TILE, h * TILE + extra));
			cs->set_shape(r);
			cs->set_position(Vector2((x + w * 0.5f) * TILE, (y + h * 0.5f) * TILE + extra * 0.5f));
			bodyb->add_child(cs);
		}
	}
	// one-way platforms
	StaticBody2D *ow = memnew(StaticBody2D);
	ow->set_name("Platforms");
	add_child(ow);
	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++) {
			if (at(x, y) != '=' || at(x - 1, y) == '=') {
				continue;
			}
			int w = 0;
			while (at(x + w, y) == '=') {
				w++;
			}
			CollisionShape2D *cs = memnew(CollisionShape2D);
			Ref<RectangleShape2D> r;
			r.instantiate();
			r->set_size(Vector2(w * TILE - 8, 20));
			cs->set_shape(r);
			cs->set_one_way_collision(true);
			cs->set_one_way_collision_margin(8.0f);
			cs->set_position(Vector2((x + w * 0.5f) * TILE, y * TILE + 10));
			ow->add_child(cs);
		}
	}
}

// ------------------------------------------------------------------ props

void Level::build_props() {
	Node2D *back = memnew(Node2D); // big props behind the terrain
	back->set_name("PropsBack");
	back->set_z_index(-1);
	add_child(back);
	Node2D *front = memnew(Node2D); // grass etc. over the terrain edge
	front->set_name("PropsFront");
	front->set_z_index(1);
	add_child(front);

	auto pick = [&](std::initializer_list<const char *> names) {
		int n = (int)names.size();
		int i = rng->randi_range(0, n - 1);
		return String(*(names.begin() + i));
	};

	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++) {
			char c = at(x, y);
			Vector2 base((x + 0.5f) * TILE, (y + 1) * TILE);
			bool flip = rng->randf() < 0.5f;
			switch (c) {
				case 'T': sprite(back, pick({ "props/acacia_1.svg", "props/acacia_2.svg", "props/acacia_3.svg" }), base + Vector2(0, 10), rng->randf_range(0.9f, 1.1f), flip); break;
				case 'O': sprite(back, "props/baobab.svg", base + Vector2(0, 12), 1.0f, flip); break;
				case 'K':
					if (at(x, y + 1) != 'g') { // on granite it's a tor, drawn with the rock
						sprite(back, pick({ "props/kopje_1.svg", "props/kopje_2.svg" }), base + Vector2(0, 16), 1.0f, flip);
					}
					break;
				case 'M': sprite(back, "props/termite_mound.svg", base + Vector2(0, 10), 1.0f, flip); break;
				case 'b': sprite(back, pick({ "props/bush_sav_1.svg", "props/bush_sav_2.svg" }), base + Vector2(0, 8), rng->randf_range(0.85f, 1.1f), flip); break;
				case 'r': sprite(front, pick({ "props/rock_1.svg", "props/rock_2.svg" }), base + Vector2(0, 6), rng->randf_range(0.8f, 1.1f), flip); break;
				case 'F': sprite(back, pick({ "props/tree_1.svg", "props/tree_2.svg" }), base + Vector2(0, 14), rng->randf_range(0.95f, 1.1f), flip); break;
				case 'f': sprite(front, pick({ "props/fern_1.svg", "props/fern_2.svg" }), base + Vector2(0, 6), rng->randf_range(0.8f, 1.1f), flip); break;
				case 'd': sprite(back, pick({ "props/bush_for_1.svg", "props/fern_1.svg" }), base + Vector2(0, 8), 1.0f, flip); break;
				case 'v': {
					Node2D *s = sprite(back, pick({ "props/vine_1.svg", "props/vine_2.svg" }), Vector2(base.x, y * TILE), 1.0f, flip);
					s->set_scale(Vector2(flip ? -1 : 1, -1)); // hang downwards from the cell top
					break;
				}
				default: break;
			}
		}
	}

	// automatic ground cover on exposed terrain tops
	for (int x = 0; x < width; x++) {
		for (int y = 1; y < height; y++) {
			if (!is_ground(at(x, y)) || solid(x, y - 1) || at(x, y - 1) != '.') {
				continue;
			}
			float r = rng->randf();
			Vector2 base((x + rng->randf_range(0.1f, 0.9f)) * TILE, y * TILE + 8);
			bool flip = rng->randf() < 0.5f;
			if (at(x, y) == 'g') {
				// granite: its plants grow in its cracks (build_rocks)
			} else if (!is_forest_col(x)) {
				if (r < 0.55f) {
					sprite(front, pick({ "props/grass_1.svg", "props/grass_2.svg", "props/grass_3.svg" }), base, rng->randf_range(0.7f, 1.1f), flip);
				}
			} else {
				if (r < 0.25f) {
					sprite(front, pick({ "props/fern_1.svg", "props/fern_2.svg" }), base, rng->randf_range(0.55f, 0.8f), flip);
				} else if (r < 0.45f) {
					sprite(front, "props/grass_forest.svg", base, rng->randf_range(0.7f, 1.0f), flip);
				}
			}
		}
	}
}

// ------------------------------------------------------------------ trees

// Fruit trees from the map: Y sycamore fig, J jackalberry, S Ficus sur (Cape fig),
// A tamarind. The letter sits on the ground cell's row above, at the trunk.
void Level::build_trees() {
	Node2D *holder = memnew(Node2D);
	holder->set_name("Trees");
	holder->set_z_index(-1); // behind the terrain edge (roots tuck under), in front of scenery
	add_child(holder);
	StaticBody2D *boughs = memnew(StaticBody2D);
	boughs->set_name("TreeBoughs");
	boughs->set_collision_layer(2); // own layer: trunk climbing passes through boughs
	boughs->set_collision_mask(0);
	add_child(boughs);

	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++) {
			int sp = -1;
			switch (at(x, y)) {
				case 'Y': sp = TREE_SYCAMORE_FIG; break;
				case 'J': sp = TREE_JACKALBERRY; break;
				case 'S': sp = TREE_CAPE_FIG; break;
				case 'A': sp = TREE_TAMARIND; break;
				default: break;
			}
			if (sp < 0) {
				continue;
			}
			FruitTree *t = memnew(FruitTree);
			t->set_name(vformat("Tree%d_%d", x, y));
			t->set_position(Vector2((x + 0.5f) * TILE, (y + 1) * TILE));
			holder->add_child(t);
			const int index = (int)trunks.size();
			t->generate(sp, (int64_t)x * 7919 + y * 104729 + sp * 31, index);
			trunks.push_back(t->trunk);
			species.push_back(sp);
			for (const TreePlatform &p : t->platforms) {
				tree_platforms.push_back(p);
				CollisionShape2D *cs = memnew(CollisionShape2D);
				Ref<RectangleShape2D> r;
				r.instantiate();
				r->set_size(Vector2(p.x1 - p.x0, 20.0f));
				cs->set_shape(r);
				cs->set_one_way_collision(true);
				cs->set_one_way_collision_margin(8.0f);
				cs->set_position(Vector2((p.x0 + p.x1) * 0.5f, p.y + 10.0f));
				boughs->add_child(cs);
			}
			for (const FruitSpot &f : t->fruit) {
				fruit_spots.push_back(f);
			}
		}
	}
}

bool Level::tree_platform_at(float x, float feet_y, float tol) const {
	for (const TreePlatform &p : tree_platforms) {
		if (x >= p.x0 && x <= p.x1 && std::abs(p.y - feet_y) <= tol) {
			return true;
		}
	}
	return false;
}

bool Level::find_platform_top(float x, float y_min, float y_max, float &r_top) const {
	bool found = false;
	float best = -1e9f;
	const int col = cell_of(x);
	for (int r = cell_of(y_min); r <= cell_of(y_max); r++) {
		float top = r * (float)TILE;
		if (top >= y_min && top <= y_max && is_platform_cell(col, r) && top > best) {
			best = top;
			found = true;
		}
	}
	for (const TreePlatform &p : tree_platforms) {
		if (x >= p.x0 && x <= p.x1 && p.y >= y_min && p.y <= y_max && p.y > best) {
			best = p.y;
			found = true;
		}
	}
	if (found) {
		r_top = best;
	}
	return found;
}

const TreeTrunk *Level::find_trunk(float x0, float x1, float y) const {
	for (const TreeTrunk &t : trunks) {
		if (x1 >= t.x0 && x0 <= t.x1 && y >= t.y_top - 40.0f && y <= t.y_bottom + 2.0f) {
			return &t;
		}
	}
	return nullptr;
}

const TreeTrunk *Level::nearest_trunk(float x, float max_dx) const {
	const TreeTrunk *best = nullptr;
	float best_d = max_dx;
	for (const TreeTrunk &t : trunks) {
		float d = std::abs((t.x0 + t.x1) * 0.5f - x);
		if (d <= best_d) {
			best_d = d;
			best = &t;
		}
	}
	return best;
}

const TreePlatform *Level::bough_beside(const TreeTrunk &t, int side, float feet_y, float tol) const {
	for (const TreePlatform &p : tree_platforms) {
		if (p.tree != t.tree || p.side != side) {
			continue;
		}
		if (std::abs(p.y - feet_y) <= tol) {
			return &p;
		}
	}
	return nullptr;
}

// ------------------------------------------------------------------ scenery

void Level::build_background() {
	const float W = (float)width * TILE;
	const Color sav_haze(0.95f, 0.84f, 0.64f);
	const Color for_haze(0.36f, 0.52f, 0.46f);

	// Place items for a layer of scroll factor s: an item meant to be centred on
	// screen when the camera is centred at world x X lives at 960 + (X - 960) * s.
	auto layer_x = [](float X, float s) { return SCREEN_W * 0.5f + (X - SCREEN_W * 0.5f) * s; };
	auto world_x = [](float px, float s) { return (px - SCREEN_W * 0.5f) / s + SCREEN_W * 0.5f; };
	// typical camera top when standing on the main ground line (3 rows above the
	// map's bottom); scenery is laid out for that view
	const float CAM_TOP_REF = (height - 3) * (float)TILE - 888.0f;
	auto layer_y = [CAM_TOP_REF](float screen_y, float s) { return screen_y + CAM_TOP_REF * s; };

	// --- far: Kilimanjaro + sun (savannah only) ---
	{
		const float s = 0.06f;
		Parallax2D *L = make_layer(s, -60);
		Ref<ShaderMaterial> m = haze(sav_haze, 0.25f);
		sprite(L, "bg/sun.svg", Vector2(layer_x(1500.0f, s) + 380.0f, layer_y(560.0f, s)), 1.0f, false);
		sprite(L, "bg/kilimanjaro.svg", Vector2(layer_x(1900.0f, s), layer_y(720.0f, s)), 1.0f, false, m);
	}

	struct Band {
		float s;
		int z;
		float spacing;
		float screen_y;
		const char *sav[3];
		const char *forr[3];
		float sav_haze, for_haze;
		float scale_lo, scale_hi;
	};
	const Band bands[] = {
		{ 0.15f, -50, 900.0f, 1250.0f, { "bg/hills_sav_1.svg", "bg/hills_sav_2.svg", "bg/hills_sav_1.svg" }, { "bg/hills_for_1.svg", "bg/hills_for_2.svg", "bg/hills_for_1.svg" }, 0.45f, 0.45f, 1.0f, 1.0f },
		{ 0.30f, -40, 620.0f, 1270.0f, { "bg/plain_sav_1.svg", "bg/plain_sav_2.svg", "bg/plain_sav_1.svg" }, { "bg/forest_wall_1.svg", "bg/forest_wall_2.svg", "bg/forest_wall_1.svg" }, 0.30f, 0.40f, 1.0f, 1.0f },
	};
	for (const Band &b : bands) {
		Parallax2D *L = make_layer(b.s, b.z);
		Ref<ShaderMaterial> ms = haze(sav_haze, b.sav_haze), mf = haze(for_haze, b.for_haze);
		float p0 = layer_x(-400.0f, b.s), p1 = layer_x(W + 400.0f, b.s);
		for (float px = p0; px < p1; px += b.spacing * rng->randf_range(0.75f, 1.0f)) {
			bool forest = rng->randf() < forest_weight(world_x(px, b.s));
			int v = rng->randi_range(0, 2);
			sprite(L, forest ? b.forr[v] : b.sav[v], Vector2(px, layer_y(b.screen_y, b.s) + rng->randf_range(0, 30)), 1.0f, rng->randf() < 0.5f, forest ? mf : ms);
		}
	}

	// --- far trees on the plain (savannah) ---
	{
		const float s = 0.30f;
		Parallax2D *L = make_layer(s, -39);
		Ref<ShaderMaterial> ms = haze(sav_haze, 0.42f);
		float p0 = layer_x(-200.0f, s), p1 = layer_x(W + 200.0f, s);
		for (float px = p0; px < p1; px += rng->randf_range(120.0f, 420.0f)) {
			if (rng->randf() < forest_weight(world_x(px, s))) {
				continue;
			}
			const char *opts[] = { "props/acacia_1.svg", "props/acacia_2.svg", "props/acacia_3.svg", "props/bush_sav_1.svg" };
			sprite(L, opts[rng->randi_range(0, 3)], Vector2(px, layer_y(745.0f, s)), rng->randf_range(0.28f, 0.42f), rng->randf() < 0.5f, ms);
		}
	}

	// --- mid layer: acacias & baobabs / forest trunks and canopy ---
	{
		const float s = 0.55f;
		Parallax2D *L = make_layer(s, -30);
		Ref<ShaderMaterial> ms = haze(sav_haze, 0.22f), mf = haze(for_haze, 0.30f);
		float p0 = layer_x(-300.0f, s), p1 = layer_x(W + 300.0f, s);
		for (float px = p0; px < p1;) {
			bool forest = rng->randf() < forest_weight(world_x(px, s));
			bool flip = rng->randf() < 0.5f;
			if (forest) {
				const char *trees[] = { "props/tree_1.svg", "props/tree_2.svg" };
				sprite(L, trees[rng->randi_range(0, 1)], Vector2(px, layer_y(930.0f, s)), rng->randf_range(0.6f, 0.75f), flip, mf);
				px += rng->randf_range(180.0f, 320.0f);
			} else {
				float r = rng->randf();
				if (r < 0.12f) {
					sprite(L, "props/baobab.svg", Vector2(px, layer_y(920.0f, s)), 0.62f, flip, ms);
				} else if (r < 0.75f) {
					const char *trees[] = { "props/acacia_1.svg", "props/acacia_2.svg", "props/acacia_3.svg" };
					sprite(L, trees[rng->randi_range(0, 2)], Vector2(px, layer_y(915.0f, s)), rng->randf_range(0.55f, 0.72f), flip, ms);
				} else {
					sprite(L, "props/bush_sav_2.svg", Vector2(px, layer_y(905.0f, s)), 0.7f, flip, ms);
				}
				px += rng->randf_range(380.0f, 900.0f);
			}
		}
		// canopy along the top in the forest
		Parallax2D *C = make_layer(0.7f, -25);
		Ref<ShaderMaterial> mc = haze(for_haze, 0.18f);
		float q0 = layer_x(-300.0f, 0.7f), q1 = layer_x(W + 300.0f, 0.7f);
		for (float px = q0; px < q1; px += rng->randf_range(220.0f, 360.0f)) {
			float fw = forest_weight(world_x(px, 0.7f));
			if (rng->randf() >= fw) {
				continue;
			}
			const char *cs[] = { "props/canopy_1.svg", "props/canopy_2.svg" };
			sprite(C, cs[rng->randi_range(0, 1)], Vector2(px, layer_y(rng->randf_range(170.0f, 260.0f), 0.7f)), rng->randf_range(0.9f, 1.2f), rng->randf() < 0.5f, mc);
		}
		// light shafts
		Ref<CanvasItemMaterial> add;
		add.instantiate();
		add->set_blend_mode(CanvasItemMaterial::BLEND_MODE_ADD);
		for (float px = q0; px < q1; px += rng->randf_range(500.0f, 900.0f)) {
			if (forest_weight(world_x(px, 0.7f)) < 0.9f) {
				continue;
			}
			Node2D *ray = sprite(C, "props/light_ray.svg", Vector2(px, layer_y(900.0f, 0.7f)), rng->randf_range(0.9f, 1.3f), false, add);
			ray->set_modulate(Color(1.0f, 0.93f, 0.7f, 0.35f));
		}
	}

	// --- foreground: dark grass / ferns crossing the bottom of the screen, leaves at the top ---
	{
		const float s = 1.3f;
		Parallax2D *L = make_layer(s, 10);
		Ref<ShaderMaterial> ms = haze(Color(0.18f, 0.11f, 0.05f), 0.45f), mf = haze(Color(0.03f, 0.08f, 0.06f), 0.55f);
		float p0 = layer_x(-200.0f, s), p1 = layer_x(W + 200.0f, s);
		for (float px = p0; px < p1; px += rng->randf_range(900.0f, 2000.0f)) {
			bool forest = rng->randf() < forest_weight(world_x(px, s));
			const char *sav[] = { "props/grass_fg_1.svg", "props/grass_fg_2.svg" };
			const char *forr[] = { "props/fern_fg_1.svg", "props/fern_fg_1.svg" };
			sprite(L, forest ? forr[rng->randi_range(0, 1)] : sav[rng->randi_range(0, 1)], Vector2(px, layer_y(1130.0f, s)), rng->randf_range(0.6f, 0.85f), rng->randf() < 0.5f, forest ? mf : ms);
			if (forest && rng->randf() < 0.6f) {
				Node2D *lv = sprite(L, "props/leaves_fg.svg", Vector2(px + rng->randf_range(-200, 200), layer_y(-20.0f, s)), rng->randf_range(0.9f, 1.2f), rng->randf() < 0.5f, mf);
				lv->set_scale(Vector2(lv->get_scale().x, -lv->get_scale().y));
			}
		}
	}
}
