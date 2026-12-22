#include "game.h"
#include "baboon.h"
#include "follow_camera.h"
#include "fruit.h"
#include "level.h"
#include "lion.h"
#include "cheetah.h"
#include "leopard.h"
#include "crocodile.h"
#include "rock_python.h"

#include <godot_cpp/classes/canvas_layer.hpp>
#include <godot_cpp/classes/color_rect.hpp>
#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/input_event_joypad_button.hpp>
#include <godot_cpp/classes/input_event_joypad_motion.hpp>
#include <godot_cpp/classes/input_event_key.hpp>
#include <godot_cpp/classes/input_map.hpp>
#include <godot_cpp/classes/label.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/shader.hpp>
#include <godot_cpp/core/math.hpp>

#include <algorithm>

using namespace godot;

int Game::next_level = 0;

namespace {
// level 0 is the demo level (every feature, for development); 1.. are the game
String level_path(int n) {
	return n == 0 ? String("res://levels/demo.txt") : vformat("res://levels/level%d.txt", n);
}

// showcase and scripted-demo arguments are written against the demo level's map,
// so they start there unless --level says otherwise
bool is_demo_arg(const String &a) {
	static const char *const pre[] = { "--demo", "--lion", "--cheetah", "--leopard", "--croc", "--python", "--watch=", "--start=", "--at=" };
	for (const char *p : pre) {
		if (a.begins_with(p)) {
			return true;
		}
	}
	return false;
}

const char *SKY_SHADER = R"(
shader_type canvas_item;
uniform float forest = 0.0;
void fragment() {
	float y = UV.y;
	vec3 sav = mix(vec3(0.38, 0.60, 0.86), vec3(1.00, 0.87, 0.62), smoothstep(0.05, 0.78, y));
	sav = mix(sav, vec3(1.0, 0.78, 0.52), smoothstep(0.6, 0.85, y) * 0.5);
	vec3 fo = mix(vec3(0.22, 0.40, 0.36), vec3(0.62, 0.74, 0.50), smoothstep(0.0, 0.9, y));
	COLOR = vec4(mix(sav, fo, forest), 1.0);
}
)";

void add_key(const char *action, Key k) {
	Ref<InputEventKey> e;
	e.instantiate();
	e->set_physical_keycode(k);
	InputMap::get_singleton()->action_add_event(action, e);
}
void add_pad_button(const char *action, JoyButton b) {
	Ref<InputEventJoypadButton> e;
	e.instantiate();
	e->set_button_index(b);
	InputMap::get_singleton()->action_add_event(action, e);
}
void add_pad_axis(const char *action, JoyAxis a, float v) {
	Ref<InputEventJoypadMotion> e;
	e.instantiate();
	e->set_axis(a);
	e->set_axis_value(v);
	InputMap::get_singleton()->action_add_event(action, e);
}
} // namespace

void Game::setup_input() {
	InputMap *im = InputMap::get_singleton();
	const char *actions[] = { "move_left", "move_right", "move_up", "move_down", "jump", "respawn", "display", "run" };
	for (const char *a : actions) {
		if (!im->has_action(a)) {
			im->add_action(a, 0.25f);
		}
	}
	// up/down on the stick climb, and down drops off a bough: only on a firm push,
	// so a sloppy diagonal while running along a bough doesn't drop the baboon
	im->action_set_deadzone("move_up", 0.5f);
	im->action_set_deadzone("move_down", 0.5f);
	add_key("move_left", KEY_LEFT);
	add_key("move_left", KEY_A);
	add_key("move_right", KEY_RIGHT);
	add_key("move_right", KEY_D);
	add_key("jump", KEY_SPACE);
	add_key("jump", KEY_UP);
	add_key("jump", KEY_W);
	add_key("move_up", KEY_UP);
	add_key("move_up", KEY_W);
	add_key("move_down", KEY_DOWN);
	add_key("move_down", KEY_S);
	add_key("respawn", KEY_R);
	add_key("display", KEY_SHIFT);
	add_pad_axis("move_left", JOY_AXIS_LEFT_X, -1.0f);
	add_pad_axis("move_right", JOY_AXIS_LEFT_X, 1.0f);
	add_pad_button("move_left", JOY_BUTTON_DPAD_LEFT);
	add_pad_button("move_right", JOY_BUTTON_DPAD_RIGHT);
	add_pad_axis("move_up", JOY_AXIS_LEFT_Y, -1.0f);
	add_pad_axis("move_down", JOY_AXIS_LEFT_Y, 1.0f);
	add_pad_button("move_up", JOY_BUTTON_DPAD_UP);
	add_pad_button("move_down", JOY_BUTTON_DPAD_DOWN);
	add_pad_button("jump", JOY_BUTTON_Y);
	add_pad_button("jump", JOY_BUTTON_A);
	add_pad_button("run", JOY_BUTTON_RIGHT_SHOULDER); // hold to gallop
	add_pad_button("respawn", JOY_BUTTON_BACK);
	add_pad_button("display", JOY_BUTTON_X);
}

void Game::setup_sky() {
	CanvasLayer *cl = memnew(CanvasLayer);
	cl->set_layer(-100);
	add_child(cl);
	ColorRect *r = memnew(ColorRect);
	r->set_anchors_preset(Control::PRESET_FULL_RECT);
	Ref<Shader> sh;
	sh.instantiate();
	sh->set_code(SKY_SHADER);
	sky_mat.instantiate();
	sky_mat->set_shader(sh);
	r->set_material(sky_mat);
	cl->add_child(r);
}

void Game::setup_hud() {
	CanvasLayer *cl = memnew(CanvasLayer);
	cl->set_layer(10);
	add_child(cl);
	Label *l = memnew(Label);
	l->set_text(U"←/→ or A/D: trot    double-tap & hold: gallop    Space/W/↑: jump (hold for higher)    ↑/↓ on a wall: climb (Space: leap off)    ↓ on a bough: drop    Shift: fierce display    R: respawn\n"
				U"Pad: stick/D-pad: move    hold RB: gallop    Y or A: jump    X: fierce display    Back: respawn");
	l->set_position(Vector2(24, 18));
	l->add_theme_color_override("font_color", Color(1, 1, 1, 0.85f));
	l->add_theme_color_override("font_outline_color", Color(0.1f, 0.07f, 0.03f, 0.8f));
	l->add_theme_constant_override("outline_size", 6);
	l->add_theme_font_size_override("font_size", 22);
	cl->add_child(l);

	hud = memnew(Hud);
	hud->set_name("Hud");
	cl->add_child(hud);
	hud->setup(fruit_set, player);
}

void Game::_ready() {
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	setup_input();
	setup_sky();

	level = memnew(Level);
	level->set_name("Level");
	add_child(level);
	// which level: the one the last level ended into, else --level=<n|demo>, else
	// the demo level when a showcase/demo argument is given, else 1
	{
		PackedStringArray pre = OS::get_singleton()->get_cmdline_user_args();
		int chosen = -1;
		bool demo_args = false;
		for (int i = 0; i < pre.size(); i++) {
			if (pre[i].begins_with("--level=")) {
				String v = pre[i].substr(8);
				chosen = v == "demo" ? 0 : Math::max(0, (int)v.to_int());
			} else if (is_demo_arg(pre[i])) {
				demo_args = true;
			}
		}
		level_num = chosen >= 0 ? chosen : (demo_args ? 0 : 1);
		if (next_level > 0) {
			level_num = next_level;
		}
		if (!FileAccess::file_exists(level_path(level_num))) {
			level_num = 1;
		}
		// the demo level leads into level 1, so it is never the last
		last_level = level_num > 0 && !FileAccess::file_exists(level_path(level_num + 1));
	}
	level->load(level_path(level_num));

	Vector2 spawn = level->get_spawn();
	int lion_col = -1;
	bool watch_lion = false;
	bool lion_pace = false, lion_turn = false;
	bool no_lions = false;
	bool lion_log = false;
	int cheetah_col = -1;
	bool no_cheetahs = false, cheetah_log = false, watch_cheetah = false, cheetah_turn = false;
	int leopard_col = -1;
	bool no_leopards = false, leopard_log = false, watch_leopard = false, leopard_turn = false;
	int croc_col = -1;
	bool no_crocs = false, croc_log = false, watch_croc = false, croc_roll = false;
	int python_col = -1;
	bool no_pythons = false, python_log = false, watch_python = false;
	auto ground_at = [&](int col) {
		int row = 0; // the first ground in that column
		while (row < level->get_height_px() / Level::TILE && !level->is_solid_cell(col, row)) {
			row++;
		}
		return Vector2((col + 0.5f) * Level::TILE, row * (float)Level::TILE - 1.0f);
	};
	PackedStringArray args = OS::get_singleton()->get_cmdline_user_args();
	for (int i = 0; i < args.size(); i++) {
		String a = args[i];
		if (a == "--demo") {
			demo = true;
		} else if (a.begins_with("--demo=")) {
			demo = true;
			demo_name = a.substr(7);
		} else if (a == "--lion") {
			lion_col = 0;
		} else if (a.begins_with("--lion=")) {
			lion_col = a.substr(7).to_int();
		} else if (a == "--lion-turn") {
			lion_col = 0;
			lion_turn = true;
		} else if (a.begins_with("--lion-turn=")) {
			lion_col = a.substr(12).to_int();
			lion_turn = true;
		} else if (a == "--lion-pace") {
			lion_col = 0;
			lion_pace = true;
		} else if (a.begins_with("--lion-pace=")) {
			lion_col = a.substr(12).to_int();
			lion_pace = true;
		} else if (a == "--cheetah-turn") {
			cheetah_col = 0;
			cheetah_turn = true;
		} else if (a.begins_with("--cheetah-turn=")) {
			cheetah_col = a.substr(15).to_int();
			cheetah_turn = true;
		} else if (a == "--cheetah") {
			cheetah_col = 0;
		} else if (a.begins_with("--cheetah=")) {
			cheetah_col = a.substr(10).to_int();
		} else if (a == "--no-cheetahs") {
			no_cheetahs = true;
		} else if (a == "--cheetah-log") {
			cheetah_log = true;
		} else if (a == "--watch=cheetah") {
			watch_cheetah = true;
		} else if (a == "--leopard-turn") {
			leopard_col = 0;
			leopard_turn = true;
		} else if (a.begins_with("--leopard-turn=")) {
			leopard_col = a.substr(15).to_int();
			leopard_turn = true;
		} else if (a == "--leopard") {
			leopard_col = 0;
		} else if (a.begins_with("--leopard=")) {
			leopard_col = a.substr(10).to_int();
		} else if (a == "--no-leopards") {
			no_leopards = true;
		} else if (a == "--croc-roll") {
			croc_col = 0;
			croc_roll = true;
		} else if (a == "--croc") {
			croc_col = 0;
		} else if (a.begins_with("--croc=")) {
			croc_col = a.substr(7).to_int();
		} else if (a == "--no-crocs") {
			no_crocs = true;
		} else if (a == "--croc-log") {
			croc_log = true;
		} else if (a == "--watch=croc") {
			watch_croc = true;
		} else if (a == "--python") {
			python_col = 0;
		} else if (a.begins_with("--python=")) {
			python_col = a.substr(9).to_int();
		} else if (a == "--no-pythons") {
			no_pythons = true;
		} else if (a == "--python-log") {
			python_log = true;
		} else if (a == "--watch=python") {
			watch_python = true;
		} else if (a == "--leopard-log") {
			leopard_log = true;
		} else if (a == "--watch=leopard") {
			watch_leopard = true;
		} else if (a == "--lion-log") {
			lion_log = true;
		} else if (a == "--no-lions") {
			no_lions = true;
		} else if (a == "--watch=lion") {
			watch_lion = true;
		} else if (a == "--hurt-test") {
			hurt_test = true;
		} else if (a == "--closeup") {
			closeup = true;
		} else if (a.begins_with("--zoom=")) {
			zoom = a.substr(7).to_float(); // < 1 zooms out (whole trees in view, for captures)
		} else if (a.begins_with("--start=")) {
			spawn = ground_at(a.substr(8).to_int());
		} else if (a.begins_with("--at=")) {
			// spawn at a pixel position, e.g. on a bough (a level testing aid)
			PackedStringArray xy = a.substr(5).split(",");
			if (xy.size() == 2) {
				spawn = Vector2(xy[0].to_float(), xy[1].to_float());
			}
		} else if (a == "--player-log") {
			player_log = true;
		} else if (a.begins_with("--jump-at=")) {
			PackedStringArray ts = a.substr(10).split(",");
			demo_jump_at = ts[0].to_float();
			demo_jumps.clear();
			for (const String &s : ts) {
				demo_jumps.push_back(s.to_float());
			}
		} else if (a == "--gallop") {
			demo_gallop = true;
		} else if (a.begins_with("--hold=")) {
			demo_hold = a.substr(7).to_float();
		}
	}

	player = memnew(Baboon);
	player->set_name("Baboon");
	player->set_position(spawn);
	player->set_level(level);
	player->set_z_index(2);
	add_child(player);

	camera = memnew(FollowCamera);
	camera->set_limit(SIDE_LEFT, 0);
	camera->set_limit(SIDE_TOP, 0);
	camera->set_limit(SIDE_RIGHT, level->get_width_px());
	camera->set_limit(SIDE_BOTTOM, level->get_height_px());
	add_child(camera);
	camera->make_current();
	camera->set_target(player);
	if (zoom > 0.0f) {
		camera->set_zoom(Vector2(zoom, zoom));
		camera->set_limit(SIDE_TOP, -100000);
		camera->set_limit(SIDE_LEFT, -100000);
		camera->set_limit(SIDE_RIGHT, 100000);
	}
	if (closeup) {
		camera->closeup = true;
		camera->set_zoom(Vector2(3.0f, 3.0f));
		camera->set_limit(SIDE_LEFT, -100000);
		camera->set_limit(SIDE_RIGHT, 100000);
		camera->set_limit(SIDE_TOP, -100000);
		camera->set_limit(SIDE_BOTTOM, 100000);
	}

	auto add_lion = [&](Vector2 at) {
		Lion *lion = memnew(Lion);
		lion->set_name("Lion");
		lion->set_position(at);
		lion->set_level(level);
		lion->set_z_index(1);
		lion->has_look = true;
		add_child(lion);
		lions.push_back(lion);
		return lion;
	};
	if (lion_col >= 0) {
		// a single demonstration lion: showcase loop or pacing, ignoring the baboon
		Lion *lion = add_lion(ground_at(lion_col > 0 ? lion_col : Level::cell_of(spawn.x) + (lion_pace ? 12 : 3)));
		lion->showcase = !lion_pace;
		lion->pacing = lion_pace;
		lion->turning = lion_turn;
	} else if (!no_lions) {
		for (const Vector2 &p : level->get_lion_spawns()) {
			Lion *lion = add_lion(p);
			lion->set_target(player);
			lion->log_ai = lion_log;
		}
	}
	if (watch_lion && !lions.empty()) {
		camera->watch = lions[0];
	}

	auto add_cheetah = [&](Vector2 at) {
		Cheetah *c = memnew(Cheetah);
		c->set_name("Cheetah");
		c->set_position(at);
		c->set_level(level);
		c->set_z_index(1);
		c->has_look = true;
		add_child(c);
		cheetahs.push_back(c);
		return c;
	};
	if (cheetah_col >= 0) {
		// a demonstration cheetah looping through its gaits and poses
		Cheetah *c = add_cheetah(ground_at(cheetah_col > 0 ? cheetah_col : Level::cell_of(spawn.x) + 3));
		c->showcase = true;
		c->turning = cheetah_turn;
	} else if (!no_cheetahs) {
		for (const Vector2 &p : level->get_cheetah_spawns()) {
			Cheetah *c = add_cheetah(p);
			c->set_target(player);
			c->log_ai = cheetah_log;
			for (const String &a : OS::get_singleton()->get_cmdline_user_args()) {
				if (a.begins_with("--cheetah-tune=")) {
					CheetahBot::tune(c, a.substr(15));
				}
			}
		}
	}
	if (watch_cheetah && !cheetahs.empty()) {
		camera->watch = cheetahs[0];
	}

	auto add_leopard = [&](Vector2 at) {
		Leopard *c = memnew(Leopard);
		c->set_name("Leopard");
		c->set_position(at);
		c->set_level(level);
		c->set_z_index(1);
		add_child(c);
		leopards.push_back(c);
		return c;
	};
	if (demo && demo_name == "climb") {
		no_leopards = true; // the end wall is in the leopard's range: keep the demo about climbing
	}
	if (leopard_col >= 0) {
		// a demonstration leopard looping through its gaits and poses
		Leopard *c = add_leopard(ground_at(leopard_col > 0 ? leopard_col : Level::cell_of(spawn.x) + 3));
		c->showcase = true;
		c->turning = leopard_turn;
		c->has_look = true;
	} else if (!no_leopards) {
		for (const Vector2 &p : level->get_leopard_spawns()) {
			Leopard *c = add_leopard(p);
			c->set_target(player);
			c->log_ai = leopard_log;
		}
	}
	if (watch_leopard && !leopards.empty()) {
		camera->watch = leopards[0];
	}

	// crocodiles: behind the terrain (the banks hide the body where it runs
	// under them; only the head comes up over the edge) and the water
	auto add_croc = [&](Vector2 at) {
		Crocodile *c = memnew(Crocodile);
		c->set_name("Crocodile");
		c->set_position(at);
		c->set_level(level);
		c->set_z_index(-1);
		add_child(c);
		crocs.push_back(c);
		return c;
	};
	if (croc_col >= 0) {
		// a demonstration crocodile looping through its behaviours
		const int col = croc_col > 0 ? croc_col : 237;
		Crocodile *c = add_croc(Vector2((col + 0.5f) * Level::TILE, 0.0f));
		c->showcase = true;
		c->rolling = croc_roll;
	} else if (!no_crocs) {
		for (const Vector2 &p : level->get_croc_spawns()) {
			Crocodile *c = add_croc(p);
			c->set_target(player);
			c->log_ai = croc_log;
			for (const String &a : OS::get_singleton()->get_cmdline_user_args()) {
				if (a.begins_with("--croc-tune=")) {
					CrocBot::tune(c, a.substr(12));
				}
			}
		}
	}
	if (watch_croc && !crocs.empty()) {
		camera->watch = crocs[0];
	}

	// rock pythons: in front of the trees they lie up in, behind the baboon
	auto add_python = [&](Vector2 at) {
		RockPython *c = memnew(RockPython);
		c->set_name("Python");
		c->set_position(at);
		c->set_level(level);
		c->set_z_index(1);
		add_child(c);
		pythons.push_back(c);
		return c;
	};
	if (python_col >= 0) {
		// a demonstration python looping through its behaviours
		const int col = python_col > 0 ? python_col : Level::cell_of(spawn.x);
		add_python(ground_at(col) + Vector2(0.0f, -300.0f))->showcase = true;
	} else if (!no_pythons) {
		for (const Vector2 &p : level->get_python_spawns()) {
			RockPython *c = add_python(p);
			c->set_target(player);
			c->log_ai = python_log;
			for (int i = 0; i < args.size(); i++) {
				if (args[i].begins_with("--python-tune=")) {
					PythonBot::tune(c, args[i].substr(14));
				}
			}
		}
	}
	if (watch_python && !pythons.empty()) {
		camera->watch = pythons[0];
	}

	fruit_set = memnew(FruitSet);
	fruit_set->set_name("Fruit");
	fruit_set->set_z_index(3);
	add_child(fruit_set);
	fruit_set->setup(level->get_fruit_spots(), player);
	if (demo && demo_name == "cheetah-bot" && !cheetahs.empty()) {
		cheetah_bot.setup(player, cheetahs[0]);
		if (DisplayServer::get_singleton()->get_name() == "headless") {
			set_visible(false);
		}
	}
	if (demo && demo_name == "croc-bot" && !crocs.empty()) {
		croc_bot.setup(player, crocs);
		if (DisplayServer::get_singleton()->get_name() == "headless") {
			set_visible(false);
		}
	}
	if (demo && demo_name == "python-bot" && !pythons.empty()) {
		python_bot.setup(level, player, fruit_set, pythons);
		if (DisplayServer::get_singleton()->get_name() == "headless") {
			set_visible(false); // nothing to see: skip the drawing, most of the time a frame takes
		}
	}

	setup_hud();
	{
		String t = level->get_title();
		hud->show_banner(level_num == 0 ? String("Demo level") : vformat("Level %d", level_num), t, String(), 2.6f);
		UtilityFunctions::print("level ", level_num, " (", t, "): ", fruit_set->get_total(), " fruit");
		if (OS::get_singleton()->get_cmdline_user_args().has("--dump-trees")) {
			// design aid: where the climbable trees' trunks and boughs are
			for (const TreePlatform &q : level->get_tree_platforms()) {
				UtilityFunctions::print("tree ", q.tree, " bough side ", q.side, " x ", q.x0, "..", q.x1, " (cols ", q.x0 / Level::TILE, "..",
						q.x1 / Level::TILE, ") top y ", q.y, " (", (level->get_height_px() - 192.0f - q.y), " px above the ground line)");
			}
		}
	}
	for (const String &a : OS::get_singleton()->get_cmdline_user_args()) {
		// take all the fruit but the nearest few (default 1), to test the level's end
		if (a == "--fruit-test") {
			fruit_set->debug_take_all_but(1);
		} else if (a.begins_with("--fruit-test=")) {
			fruit_set->debug_take_all_but((int)a.substr(13).to_int());
		}
	}

	if (demo && demo_name == "climb") {
		// trot into the end wall, jump and cling, climb to the top, climb down, leap off
		demo_steps = {
			{ 0.3f, "move_right", true },
			{ 1.9f, "jump", true }, { 2.1f, "jump", false },
			{ 2.6f, "move_up", true }, { 6.5f, "move_up", false },
			{ 7.0f, "move_down", true }, { 8.6f, "move_down", false },
			{ 9.0f, "move_right", false }, { 9.0f, "jump", true }, { 9.3f, "jump", false },
		};
	} else if (demo && demo_name == "tree") {
		// walk to a trunk, press Up (also jump, as on a keyboard) to climb, top out
		// into the fork, then walk out along a bough (use --start=20)
		demo_steps = {
			{ 0.4f, "move_right", true }, { 0.95f, "move_right", false },
			{ 1.2f, "move_up", true }, { 1.2f, "jump", true }, { 1.3f, "jump", false },
			{ 4.5f, "move_up", false },
			{ 5.0f, "move_right", true }, { 6.0f, "move_right", false },
			{ 6.3f, "jump", true }, { 6.6f, "jump", false },
		};
	} else if (demo && demo_name == "leap") {
		// trot at a trunk and leap onto it, climb a little, then step out onto a
		// low bough (use --start=17)
		demo_steps = {
			{ 0.3f, "move_right", true },
			{ 1.2f, "jump", true }, { 1.5f, "jump", false },
			{ 2.0f, "move_right", false },
			{ 2.0f, "move_up", true }, { 2.5f, "move_up", false },
			{ 3.0f, "move_left", true }, { 3.4f, "move_left", false },
		};
	} else if (demo && demo_name == "tall") {
		// climb a tall Ficus sur and hop up its crown tiers (use --start=209)
		demo_steps = {
			{ 0.3f, "move_right", true }, { 0.85f, "move_right", false },
			{ 1.0f, "move_up", true }, { 4.0f, "move_up", false },
			{ 4.6f, "jump", true }, { 5.0f, "jump", false },
			{ 6.0f, "jump", true }, { 6.4f, "jump", false },
			{ 7.4f, "jump", true }, { 7.8f, "jump", false },
			{ 8.8f, "jump", true }, { 9.2f, "jump", false },
			{ 10.2f, "jump", true }, { 10.6f, "jump", false },
		};
	} else if (demo && demo_name == "lion") {
		// walk into the lion's range and stand (use --start=62)
		demo_steps = {
			{ 0.3f, "move_right", true }, { 3.0f, "move_right", false },
		};
	} else if (demo && demo_name == "lion-tree") {
		// wait by the jackalberry until the lion is close, then climb out of reach
		// and wait it out (use --start=62)
		demo_steps = {
			{ 0.5f, "move_right", true }, { 3.9f, "move_right", false },
			{ 9.4f, "move_up", true }, { 9.4f, "jump", true }, { 9.5f, "jump", false },
			{ 12.5f, "move_up", false },
		};
	} else if (demo && demo_name == "display") {
		// fierce displays: one, a press during its cool-off (ignored), more until
		// the energy runs out, then a trot and one more try (too little energy: the
		// bar flashes)
		demo_steps = {
			{ 1.0f, "display", true }, { 1.1f, "display", false },
			{ 2.3f, "display", true }, { 2.4f, "display", false },
			{ 3.2f, "display", true }, { 3.3f, "display", false },
			{ 5.4f, "display", true }, { 5.5f, "display", false },
			{ 7.6f, "display", true }, { 7.7f, "display", false },
			{ 9.8f, "display", true }, { 9.9f, "display", false },
			{ 11.0f, "move_right", true }, { 11.5f, "move_right", false }, { 12.1f, "display", true }, { 12.2f, "display", false },
		};
	} else if (demo && demo_name == "edge") {
		// trot to the drop at the end of a block and stop overhanging it (use --start=53)
		demo_steps = {
			{ 0.5f, "move_right", true }, { 1.27f, "move_right", false },
		};
	} else if (demo && demo_name == "ledge") {
		// short hop at a 2-tile step (grab and pull up), then under a one-way platform
		demo_steps = {
			{ 0.5f, "move_right", true },
			{ 1.45f, "jump", true }, { 1.52f, "jump", false },
			{ 3.2f, "move_right", false },
		};
	} else if (demo && demo_name == "swim") {
		// trot off the bank into the river, paddle across and climb out up the far
		// bank (use --start=53)
		demo_steps = {
			{ 0.5f, "move_right", true },
			{ 6.6f, "move_right", false },
		};
	} else if (demo && demo_name == "swim-sink") {
		// into the river and tread water until the energy is gone: drown, and
		// the level restarts (use --start=53)
		demo_steps = {
			{ 0.5f, "move_right", true }, { 1.8f, "move_right", false },
			{ 3.0f, "move_left", true }, { 3.4f, "move_left", false },
		};
	} else if (demo && demo_name == "bough") {
		// trot right and jump at --jump-at (for testing leaps between boughs, with --at)
		demo_steps = {
			{ 0.3f, "move_right", true },
			{ demo_jump_at, "jump", true }, { demo_jump_at + 0.3f, "jump", false },
			{ demo_jump_at + 1.5f, "move_right", false },
		};
	} else if (demo && demo_name == "cross") {
		// level testing: trot (or --gallop) right for --hold seconds, jumping at each --jump-at time
		demo_steps = { { 0.3f, "move_right", true }, { demo_hold, "move_right", false } };
		if (demo_gallop) {
			demo_steps.push_back({ 0.3f, "run", true });
			demo_steps.push_back({ demo_hold, "run", false });
		}
		for (float t : demo_jumps) {
			demo_steps.push_back({ t, "jump", true });
			demo_steps.push_back({ t + 0.3f, "jump", false });
		}
		std::sort(demo_steps.begin(), demo_steps.end(), [](const DemoStep &x, const DemoStep &y) { return x.t < y.t; });
	} else if (demo && demo_name == "drop") {
		// press down: on a bough (start there with --at), drop through it
		demo_steps = {
			{ 0.6f, "move_down", true }, { 0.75f, "move_down", false },
		};
	} else if (demo && demo_name == "run") {
		// hold the run button (pad RB) and go right: a gallop without the double tap
		demo_steps = {
			{ 0.3f, "run", true }, { 0.3f, "move_right", true },
			{ 2.3f, "run", false }, { 3.3f, "move_right", false },
		};
	} else if (demo && demo_name == "swim-left") {
		// swim left and climb out (start in the water with --at; holds up for a high bank)
		demo_steps = {
			{ 0.3f, "move_left", true }, { 0.3f, "move_up", true },
			{ 5.0f, "move_left", false }, { 5.0f, "move_up", false },
		};
	} else if (demo && demo_name == "croc-bot") {
		demo_steps = {}; // plays by itself (croc_bot.h)
	} else if (demo && demo_name == "croc-bank") {
		// trot to the edge of the river and stand there (use --start=190)
		demo_steps = {
			{ 0.5f, "move_right", true }, { 1.25f, "move_right", false },
		};
	} else if (demo && demo_name == "croc-swim") {
		// jump into the middle of the river and tread water (use --start=190)
		demo_steps = {
			{ 0.5f, "move_right", true }, { 1.0f, "jump", true }, { 1.3f, "jump", false },
			{ 1.3f, "move_right", false },
		};
	} else if (demo && demo_name == "croc-escape") {
		// jump in short, swim hard for the far bank and climb out (use --start=190)
		demo_steps = {
			{ 0.5f, "move_right", true }, { 1.1f, "jump", true }, { 1.4f, "jump", false },
			{ 5.0f, "move_right", false },
		};
	} else if (demo && demo_name.begins_with("python")) {
		// python demos script themselves from the python's state (step_python_demo)
		demo_steps = {};
	} else if (demo && demo_name.begins_with("leopard")) {
		// leopard demos script themselves from the leopard's state (step_leopard_demo)
		demo_steps = {};
	} else if (demo && demo_name.begins_with("cheetah")) {
		// cheetah demos script themselves from the cheetah's state (step_cheetah_demo)
		demo_steps = {};
	} else if (demo) {
		// idle (sits), trot, trot jump, double-tap gallop, gallop jump, skid-turn, gallop again
		demo_steps = {
			{ 4.0f, "move_right", true },
			{ 6.0f, "jump", true }, { 6.4f, "jump", false },
			{ 7.5f, "move_right", false }, { 7.6f, "move_right", true }, // double-tap: gallop
			{ 9.6f, "jump", true }, { 9.9f, "jump", false },
			{ 11.5f, "move_right", false }, { 11.5f, "move_left", true },
			{ 12.8f, "move_left", false }, { 12.8f, "move_right", true },
			{ 14.0f, "move_right", false }, { 14.1f, "move_right", true },
			{ 15.0f, "jump", true }, { 15.5f, "jump", false },
			{ 17.0f, "move_right", false },
		};
	}
}

// Cheetah demos react to the first cheetah's state, so the timing holds
// whatever path the hunt takes: walk right onto the plain until it notices,
// then display on its cue (or run for it).
void Game::step_cheetah_demo(float dt) {
	Input *in = Input::get_singleton();
	const Cheetah *c = cheetahs[0];
	if (c->ai != demo_ck_ai) {
		demo_ck_ai = c->ai;
		demo_ck_t = 0.0f;
	} else {
		demo_ck_t += dt;
	}
	// presses go through the step queue so a press and its release land on
	// different frames
	auto tap = [&](const char *action, float at = 0.0f) {
		demo_steps.push_back({ demo_t + at, action, true });
		demo_steps.push_back({ demo_t + at + 0.1f, action, false });
	};
	const bool scare = demo_name == "cheetah-scare" || demo_name == "cheetah-return" || demo_name == "cheetah-respawn";
	if (demo_t > 0.5f && !demo_ck_done && scare && !c->wavering) {
		in->action_press("move_right"); // straight at it, until it wavers
		demo_ck_t = 0.0f;
		return;
	}
	if (demo_t > 0.5f && c->ai == Cheetah::AI_IDLE && !demo_ck_done) {
		in->action_press("move_right"); // walk on until it notices
		return;
	}
	if (demo_ck_done && demo_name == "cheetah-return" && c->gone && demo_t < demo_ck_until) {
		in->action_press("move_right"); // trot on, off its ground
		return;
	}
	in->action_release("move_right");
	if (demo_ck_done) {
		if (demo_name == "cheetah-respawn" && c->gone && demo_ck_t < 60.0f) {
			tap("respawn", 1.0f); // it comes back when the baboon respawns
			demo_ck_t = 60.0f; // once
		}
		return;
	}
	if (scare && c->wavering && demo_ck_t >= 0.2f) {
		tap("display"); // near enough, and it hasn't sprung yet: it bolts
		demo_ck_until = demo_t + demo_hold;
		demo_ck_done = true;
	} else if (demo_name == "cheetah-early" && c->ai == Cheetah::AI_STALK && demo_ck_t >= 0.6f) {
		tap("display"); // still only stalking: it pauses, then carries on
		demo_ck_done = true;
	} else if (demo_name == "cheetah-late" && c->ai == Cheetah::AI_SPRINT && demo_ck_t >= 0.3f) {
		tap("display"); // it's committed: the display doesn't stop it
		demo_ck_done = true;
	} else if (demo_name == "cheetah-run" && c->ai == Cheetah::AI_SET) {
		tap("move_left"); // double tap: gallop away
		demo_steps.push_back({ demo_t + 0.2f, "move_left", true });
		demo_ck_done = true;
	}
}

// Leopard demos, from the leopard's state: walk left toward its tree until it
// Python demos (start with --at just out of its reach, e.g. on the fork below
// its bough), facing it:
// - python: leap up onto its bough, into its reach (bitten, knocked off)
// - python-bait: edge in until it draws back to strike, skip back out of reach,
//   then while it draws back after the miss, jump up onto its bough for the
//   fruit, and back down
void Game::step_python_demo(float dt) {
	Input *in = Input::get_singleton();
	const RockPython *c = pythons[0];
	const float base_x = c->get_position().x;
	static int toward = 1; // toward the python, fixed at the start
	if (demo_phase == 0) {
		toward = player->get_position().x < base_x ? 1 : -1;
	}
	const char *in_act = toward > 0 ? "move_right" : "move_left";
	const char *out_act = toward > 0 ? "move_left" : "move_right";
	if (c->ai != demo_ck_ai) {
		demo_ck_ai = c->ai;
		demo_ck_t = 0.0f;
		UtilityFunctions::print("python demo t ", demo_t, " python ai ", c->ai, " baboon x ", player->get_position().x, " health ", player->health,
				" fruit ", fruit_set->get_collected());
	} else {
		demo_ck_t += dt;
	}
	switch (demo_phase) {
		case 0:
			player->facing = toward;
			demo_phase = 1;
			break;
		case 1: // wait for it to rise, then edge in
			if (c->ai == RockPython::AI_WATCH && c->cock > 0.9f && demo_t > 3.2f) { // (after the level banner)
				in->action_press(in_act);
				if (demo_name == "python") {
					in->action_press("jump");
				}
				demo_phase = 2;
				demo_ck_t = 0.0f;
			}
			break;
		case 2:
			if (demo_name == "python-bait" && c->ai == RockPython::AI_DRAW) {
				in->action_release(in_act); // it draws back to strike: skip back out
				in->action_press(out_act);
				demo_phase = 3;
			} else if (demo_name == "python") {
				if (demo_ck_t > 0.3f) {
					in->action_release("jump");
				}
				if (demo_ck_t > 0.45f || player->hurt_timer > 0.0f) {
					in->action_release(in_act); // up on the bough: stand there
				}
				if (player->hurt_timer > 0.0f) {
					demo_phase = 9;
				}
			}
			break;
		case 3:
			if (c->ai == RockPython::AI_RECOIL) { // drawing back: up onto its bough
				in->action_release(out_act);
				in->action_press(in_act);
				in->action_press("jump");
				demo_phase = 4;
				demo_ck_t = 0.0f;
			}
			break;
		case 4:
			if (demo_ck_t > 0.3f) {
				in->action_release("jump");
			}
			if (demo_ck_t > 0.75f) { // and back out
				in->action_release(in_act);
				in->action_press(out_act);
				demo_phase = 5;
				demo_ck_t = 0.0f;
			}
			break;
		case 5:
			if (demo_ck_t > 0.6f) {
				in->action_release(out_act);
				UtilityFunctions::print("python demo done t ", demo_t, " baboon x ", player->get_position().x, " health ", player->health, " fruit ",
						fruit_set->get_collected());
				demo_phase = 9;
			}
			break;
		default:
			break;
	}
}

// notices; then stand (and get caught), or display as it charges and gallop
// away; or start out on the thin end of a bough of its tree.
void Game::step_leopard_demo(float dt) {
	(void)dt;
	Input *in = Input::get_singleton();
	const Leopard *c = leopards[0];
	if (demo_name == "leopard-bough") {
		if (!demo_ck_done && demo_t > 0.3f) {
			// the outer end of the first crown bough (high, unattached) of the
			// tree nearest the leopard
			const TreeTrunk *t = level->nearest_trunk(c->get_position().x, 400.0f);
			const TreePlatform *best = nullptr;
			for (const TreePlatform &p : level->get_tree_platforms()) {
				// the lowest crown bough whose outer end is out of its reach from the
				// fork: long enough, or high enough
				auto reach = [&](const TreePlatform &q) {
					const float cx = (t->x0 + t->x1) * 0.5f;
					return Math::max(std::abs(q.x0 - cx), std::abs(q.x1 - cx));
				};
				if (t && p.tree == t->tree && p.side == 0 && p.y < t->y_top - 40.0f && (reach(p) > 185.0f || p.y < t->y_top - 200.0f)
						&& (!best || p.y > best->y)) {
					best = &p;
				}
			}
			if (best) {
				const float cx = (t->x0 + t->x1) * 0.5f;
				const bool right = std::abs(best->x1 - cx) > std::abs(best->x0 - cx);
				player->set_position(Vector2(right ? best->x1 - 22.0f : best->x0 + 22.0f, best->y - 1.0f));
				player->set_velocity(Vector2());
			}
			demo_ck_done = true;
		}
		return;
	}
	if (c->ai != demo_ck_ai) {
		demo_ck_ai = c->ai;
		demo_ck_t = 0.0f;
	} else {
		demo_ck_t += dt;
	}
	if (demo_t > 0.5f && (c->ai == Leopard::AI_REST || c->ai == Leopard::AI_HOME) && !demo_ck_done) {
		in->action_press("move_left"); // walk on until it notices
		return;
	}
	in->action_release("move_left");
	if (demo_ck_done) {
		return;
	}
	if (demo_name == "leopard-display" && c->ai == Leopard::AI_CHARGE) {
		demo_steps.push_back({ demo_t, "display", true });
		demo_steps.push_back({ demo_t + 0.1f, "display", false });
		// as it stops short: turn and gallop off (double tap and hold)
		demo_steps.push_back({ demo_t + 1.3f, "move_right", true });
		demo_steps.push_back({ demo_t + 1.4f, "move_right", false });
		demo_steps.push_back({ demo_t + 1.5f, "move_right", true });
		demo_ck_done = true;
	}
}

void Game::_process(double p_delta) {
	if (Engine::get_singleton()->is_editor_hint() || !player) {
		return;
	}
	if (demo) {
		demo_t += (float)p_delta;
		while (demo_i < demo_steps.size() && demo_steps[demo_i].t <= demo_t) {
			const DemoStep &s = demo_steps[demo_i++];
			if (s.press) {
				Input::get_singleton()->action_press(s.action);
			} else {
				Input::get_singleton()->action_release(s.action);
			}
		}
	}
	if (player_log) {
		player_log_t += (float)p_delta;
		if (player_log_t >= 0.25f) {
			player_log_t = 0.0f;
			Vector2 p = player->get_global_position();
			UtilityFunctions::print("baboon x ", (int)p.x, " y ", (int)p.y, " col ", (int)(p.x / Level::TILE), " state ", player->move_state,
					player->is_on_floor() ? " floor" : "", " health ", player->health, " energy ", player->energy);
		}
	}
	for (Lion *lion : lions) {
		lion->look_at = player->get_global_position() + Vector2(0, -60);
	}
	for (Cheetah *c : cheetahs) {
		c->look_at = player->get_global_position() + Vector2(0, -60);
	}
	if (demo && demo_name.begins_with("cheetah") && !cheetahs.empty()) {
		if (demo_name == "cheetah-bot") {
			cheetah_bot.step((float)p_delta);
		} else {
			step_cheetah_demo((float)p_delta);
		}
	}
	for (Leopard *c : leopards) {
		c->look_at = player->get_global_position() + Vector2(0, -60);
	}
	if (demo && demo_name.begins_with("leopard") && !leopards.empty()) {
		step_leopard_demo((float)p_delta);
	}
	if (demo && demo_name.begins_with("python") && !pythons.empty()) {
		if (demo_name == "python-bot") {
			python_bot.step((float)p_delta);
		} else {
			step_python_demo((float)p_delta);
		}
	}
	if (demo && demo_name == "croc-bot" && !crocs.empty()) {
		croc_bot.step((float)p_delta);
	} else if (demo && (demo_name.begins_with("swim") || demo_name.begins_with("croc"))) {
		static int last_state = -1;
		static bool last_sink = false;
		if (player->move_state != last_state || player->sinking != last_sink) {
			last_state = player->move_state;
			last_sink = player->sinking;
			UtilityFunctions::print("swim demo t ", demo_t, " state ", last_state, " sinking ", last_sink, " pos ", player->get_position(), " energy ", player->energy);
		}
	}
	// --- the level ends when all the fruit is gathered ---
	if (!level_done && fruit_set->all_collected()) {
		level_done = true;
		level_done_t = 0.0f;
		player->hurt_timer = 1.0e6f; // safe now: nothing can touch the baboon
		const String sub = vformat("All %d fruit gathered", fruit_set->get_total());
		hud->show_banner(last_level ? String("You've finished the game!") : (level_num == 0 ? String("Demo level complete!") : vformat("Level %d complete!", level_num)), sub,
				last_level ? String("Press Space to play again") : String("Press Space for the next level"), -1.0f, 1.2f);
	}
	if (level_done) {
		level_done_t += (float)p_delta;
		player->hurt_timer = 1.0e6f;
		if (hud->banner_hint_shown() && Input::get_singleton()->is_action_just_pressed("jump")) {
			next_level = last_level ? 1 : level_num + 1;
			get_tree()->reload_current_scene(); // deferred by the engine to the end of the frame
			return;
		}
	}
	if (hurt_test && (hurt_test_t += (float)p_delta) >= 2.0f) {
		hurt_test_t = 0.0f;
		player->hurt(0.2f);
	}
	if (player->dead) {
		if (level_done) { // the level is already won: just back to the last ground
			player->health = Math::max(player->health, 0.25f);
			player->respawn();
		} else { // start the level again, fruit and predators and all
			next_level = level_num;
			get_tree()->reload_current_scene();
			return;
		}
	}
	// (no respawning out of drowning)
	if ((Input::get_singleton()->is_action_just_pressed("respawn") && !player->sinking) || player->get_position().y > level->get_height_px() + 300) {
		player->respawn();
	}
	if (player->respawn_count != seen_respawns) { // cut, don't pan back
		seen_respawns = player->respawn_count;
		camera->snap();
	}
	sky_mat->set_shader_parameter("forest", level->forest_weight(camera->get_global_position().x));
}
