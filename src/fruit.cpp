#include "fruit.h"
#include "baboon.h"
#include "baboon_rig.h"
#include "canvas_mesh.h"
#include "rig_util.h"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/font.hpp>
#include <godot_cpp/classes/texture2d.hpp>
#include <godot_cpp/classes/theme_db.hpp>
#include <godot_cpp/core/math.hpp>

#include <algorithm>
#include <cmath>

using namespace godot;

namespace {

constexpr float PI = 3.14159265358979f;
constexpr float TAU = 6.28318530717959f;

Color hex(uint32_t c, float a = 1.0f) {
	return Color(((c >> 16) & 0xff) / 255.0f, ((c >> 8) & 0xff) / 255.0f, (c & 0xff) / 255.0f, a);
}
const Color C_OUTLINE = hex(0x2a2316);

struct FruitLook {
	Color fill, shade, light;
};
// Ripe colours pushed brighter than life so prizes pop against the foliage.
const FruitLook LOOKS[4] = {
	{ hex(0xe0587a), hex(0xa83a58), hex(0xffd0d8) }, // sycamore fig: rosy pink-red
	{ hex(0xf7b52e), hex(0xcf8418), hex(0xfff2b8) }, // jackalberry: golden orange
	{ hex(0xf36b26), hex(0xbd4515), hex(0xffd2a6) }, // Cape fig (Ficus sur): orange-red
	{ hex(0xcf8d4c), hex(0x9c6230), hex(0xf6cf96) }, // tamarind pods: cinnamon
};

void round_fruit(CanvasMesh &m, Vector2 c, float r, const FruitLook &L) {
	m.circle(c, r, L.shade);
	m.circle(c + Vector2(-0.18f, -0.22f) * r, r * 0.78f, L.fill);
	m.circle(c + Vector2(-0.38f, -0.42f) * r, r * 0.26f, L.light);
}

PackedVector2Array star_points(Vector2 c, float r) {
	PackedVector2Array p;
	for (int i = 0; i < 8; i++) {
		float a = PI * 0.25f * i;
		float rr = (i % 2 == 0) ? r : r * 0.3f;
		p.push_back(c + Vector2(std::cos(a), std::sin(a)) * rr);
	}
	return p;
}

void star(CanvasItem *ci, Vector2 c, float r, Color col) {
	if (r < 4.0f) { // the triangulator rejects very small polygons
		if (r > 0.5f) {
			ci->draw_circle(c, r * 0.5f, col, true, -1.0f, true);
		}
		return;
	}
	ci->draw_colored_polygon(star_points(c, r), col);
}

} // namespace

void FruitSet::draw_prize(CanvasItem *ci, Vector2 c, int kind, float s, float glow) const {
	// Placed with draw_set_transform, not draw_mesh's own transform: Godot leaves
	// that one out of the item's bounds, and culls the lot as if it were at the
	// origin whenever nothing else is drawn on screen.
	ci->draw_set_transform(c, 0.0f, Vector2(s, s));
	if (glow > 0.0f) {
		ci->draw_mesh(glow_mesh, Ref<Texture2D>(), Transform2D(), Color(1.0f, 1.0f, 1.0f, glow));
	}
	ci->draw_mesh(prize_mesh[Math::clamp(kind, 0, 3)], Ref<Texture2D>());
	ci->draw_set_transform(Vector2());
}

namespace {

// One prize of `kind`, centred on the origin.
Ref<ArrayMesh> paint_prize(int kind) {
	CanvasMesh m;
	const Vector2 c;
	const float s = 1.0f;
	const FruitLook &L = LOOKS[kind];
	if (kind == TREE_TAMARIND) {
		// two beaded, gently curved pods hanging from a stalk
		for (int pod = 0; pod < 2; pod++) {
			float sx = pod == 0 ? -6.0f : 7.0f;
			float bend = pod == 0 ? -0.25f : 0.3f;
			std::vector<Vector2> beads;
			for (int i = 0; i < 5; i++) {
				float u = i / 4.0f;
				beads.push_back(c + Vector2(sx + bend * 22.0f * u * u, -14.0f + 30.0f * u) * s);
			}
			for (const Vector2 &b : beads) {
				m.circle(b, 7.6f * s, C_OUTLINE);
			}
			for (const Vector2 &b : beads) {
				round_fruit(m, b, 5.6f * s, L);
			}
		}
		m.line(PackedVector2Array({ c + Vector2(-6.0f, -18.0f) * s, c + Vector2(7.0f, -18.0f) * s }), C_OUTLINE, 2.5f * s);
		return m.build();
	}
	Vector2 pts[4];
	int n;
	float r;
	if (kind == TREE_CAPE_FIG) { // bigger figs, crowded in a clump
		n = 4;
		r = 10.5f;
		pts[0] = Vector2(-9.5f, 3.0f);
		pts[1] = Vector2(9.5f, 4.0f);
		pts[2] = Vector2(0.0f, -7.0f);
		pts[3] = Vector2(0.5f, 12.0f);
	} else {
		n = 3;
		r = kind == TREE_JACKALBERRY ? 9.5f : 9.5f;
		pts[0] = Vector2(-8.5f, 3.0f);
		pts[1] = Vector2(8.5f, 4.0f);
		pts[2] = Vector2(0.0f, -7.0f);
	}
	// stalks
	for (int i = 0; i < n; i++) {
		m.line(PackedVector2Array({ c + Vector2(0.0f, -17.0f) * s, c + pts[i] * s }), C_OUTLINE, 2.2f * s);
	}
	for (int i = 0; i < n; i++) {
		m.circle(c + pts[i] * s, (r + 2.6f) * s, C_OUTLINE);
	}
	for (int i = 0; i < n; i++) {
		round_fruit(m, c + pts[i] * s, r * s, L);
		if (kind == TREE_JACKALBERRY) { // green four-lobed calyx cap
			m.polygon(star_points(c + (pts[i] + Vector2(0.0f, -r * 0.8f)) * s, 5.0f * s), hex(0x4f6e2a));
		} else { // the fig's "eye"
			m.circle(c + (pts[i] + Vector2(0.5f, r * 0.62f)) * s, 1.3f * s, L.shade.darkened(0.3f));
		}
	}
	return m.build();
}

} // namespace

void FruitSet::setup(const std::vector<FruitSpot> &p_spots, Baboon *p_player) {
	player = p_player;
	for (int k = 0; k < 4; k++) {
		prize_mesh[k] = paint_prize(k);
	}
	CanvasMesh g;
	g.circle(Vector2(), 38.0f, Color(1.0f, 0.93f, 0.55f, 0.10f));
	g.circle(Vector2(), 27.0f, Color(1.0f, 0.95f, 0.65f, 0.22f));
	glow_mesh = g.build();
	items.clear();
	for (size_t i = 0; i < p_spots.size(); i++) {
		Item it;
		it.pos = p_spots[i].pos;
		it.kind = p_spots[i].kind;
		it.phase = std::fmod(p_spots[i].pos.x * 0.013f + p_spots[i].pos.y * 0.007f, TAU);
		items.push_back(it);
	}
	collected = 0;
}

void FruitSet::debug_reset() {
	for (Item &it : items) {
		it.taken = false;
	}
	collected = 0;
}

void FruitSet::debug_take_all_but(int keep) {
	if (!player) {
		return;
	}
	const Vector2 b = player->get_global_position();
	std::vector<size_t> order(items.size());
	for (size_t i = 0; i < order.size(); i++) {
		order[i] = i;
	}
	std::sort(order.begin(), order.end(), [&](size_t a, size_t c) { return items[a].pos.distance_to(b) < items[c].pos.distance_to(b); });
	collected = 0;
	for (size_t k = 0; k < order.size(); k++) {
		Item &it = items[order[k]];
		it.taken = (int)k >= keep;
		it.taken_t = 10.0f; // long gone: no pop animation
		collected += it.taken ? 1 : 0;
	}
}

void FruitSet::_process(double p_delta) {
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	const float dt = (float)p_delta;
	t += dt;
	if (player) {
		const Vector2 body = player->get_global_position() + Vector2(0.0f, -42.0f);
		// and the mouth, so fruit right at the muzzle of an outstretched head counts
		BaboonRig *rig = player->get_rig();
		const Vector2 mouth = rig ? rig->mouth_global() : body;
		for (Item &it : items) {
			if (it.taken) {
				it.taken_t += dt;
				continue;
			}
			if (body.distance_to(it.pos) < pickup_radius || mouth.distance_to(it.pos) < mouth_radius) {
				it.taken = true;
				collected++;
				player->energy = Math::min(1.0f, player->energy + energy_per_fruit);
				const FruitLook &L = LOOKS[Math::clamp(it.kind, 0, 3)];
				for (int k = 0; k < 14; k++) {
					float a = TAU * k / 14.0f + it.phase;
					float sp = 120.0f + 90.0f * ((k * 37) % 7) / 7.0f;
					sparks.push_back({ it.pos, Vector2(std::cos(a), std::sin(a)) * sp, 0.55f, 0.55f, k % 2 ? 5.0f : 7.0f, k % 3 == 0 ? Color(1.0f, 0.95f, 0.6f) : L.fill });
				}
			}
		}
	}
	for (Spark &s : sparks) {
		s.life -= dt;
		s.p += s.v * dt;
		s.v *= std::exp(-5.0f * dt);
		s.v.y += 120.0f * dt;
	}
	for (size_t i = 0; i < sparks.size();) {
		if (sparks[i].life <= 0.0f) {
			sparks[i] = sparks.back();
			sparks.pop_back();
		} else {
			i++;
		}
	}
	queue_redraw();
}

void FruitSet::_draw() {
	const Rect2 view = rig::view_rect(this, 120.0f);
	for (const Item &it : items) {
		if (!view.has_point(it.pos)) {
			continue;
		}
		if (it.taken) {
			if (it.taken_t < 0.25f) { // pop: swell, fade, and a ring
				float k = it.taken_t / 0.25f;
				draw_arc(it.pos, 20.0f + 40.0f * k, 0.0f, TAU, 32, Color(1.0f, 0.95f, 0.6f, 1.0f - k), 4.0f * (1.0f - k) + 1.0f, true);
			}
			continue;
		}
		float bob = std::sin(t * 2.2f + it.phase) * 3.0f;
		float glow = 0.75f + 0.25f * std::sin(t * 3.1f + it.phase * 1.7f);
		draw_prize(this, it.pos + Vector2(0.0f, bob), it.kind, 1.0f, glow);
		// an occasional twinkle
		float tw = std::fmod(t * 0.7f + it.phase, 2.4f);
		if (tw < 0.3f) {
			float a = std::sin(tw / 0.3f * PI);
			star(this, it.pos + Vector2(-12.0f, -16.0f + bob), 9.0f * a, Color(1, 1, 0.9f, 0.9f * a));
		}
	}
	for (const Spark &s : sparks) {
		float k = s.life / s.max_life;
		Color c = s.c;
		c.a *= k;
		star(this, s.p, s.size * (0.5f + 0.5f * k), c);
	}
}

// ------------------------------------------------------------------ HUD

void Hud::_process(double p_delta) {
	t += (float)p_delta;
	if (fruit && fruit->get_collected() != shown) {
		if (shown >= 0) {
			bump = 1.0f;
		}
		shown = fruit->get_collected();
	}
	bump = Math::max(0.0f, bump - (float)p_delta * 4.0f);
	if (banner_t >= 0.0f) {
		banner_t += (float)p_delta;
	}

	if (player) {
		const float dt = (float)p_delta;
		if (player->hurt_count != seen_hurts) {
			seen_hurts = player->hurt_count;
			hit_flash = 1.0f;
			lag_hold = 0.6f;
		}
		hit_flash = Math::max(0.0f, hit_flash - dt * 3.0f);
		if (player->display_fail_count != seen_display_fails) {
			seen_display_fails = player->display_fail_count;
			energy_flash = 1.0f;
		}
		energy_flash = Math::max(0.0f, energy_flash - dt * 3.0f);
		if (player->health >= health_lag) {
			health_lag = player->health; // healing (or a respawn) shows at once
		} else if ((lag_hold -= dt) <= 0.0f) {
			health_lag = Math::max(player->health, health_lag - dt * 0.6f);
		}
	}
	queue_redraw();
}

// A labelled bar: `lag` (>= value) is drawn as a pale "just lost" segment.
void Hud::draw_bar(Vector2 pos, float value, float lag, const Color &fill, const String &label, float flash) {
	Ref<Font> font = ThemeDB::get_singleton()->get_fallback_font();
	const float bw = 250.0f, bh = 18.0f;
	value = Math::clamp(value, 0.0f, 1.0f);
	lag = Math::clamp(lag, value, 1.0f);
	Color frame = Color(0.1f, 0.07f, 0.03f, 0.8f).lerp(Color(1.0f, 0.95f, 0.85f, 0.95f), flash);
	draw_rect(Rect2(pos.x - 3.0f, pos.y - 3.0f, bw + 6.0f, bh + 6.0f), frame, true);
	draw_rect(Rect2(pos.x, pos.y, bw, bh), Color(0.25f, 0.2f, 0.12f, 0.9f), true);
	if (lag > value) {
		draw_rect(Rect2(pos.x + bw * value, pos.y, bw * (lag - value), bh), Color(1.0f, 0.88f, 0.7f, 0.85f), true);
	}
	draw_rect(Rect2(pos.x, pos.y, bw * value, bh), fill, true);
	draw_rect(Rect2(pos.x, pos.y, bw * value, bh * 0.35f), Color(1, 1, 1, 0.25f), true);
	draw_string_outline(font, Vector2(pos.x + 6.0f, pos.y + bh + 22.0f), label, HORIZONTAL_ALIGNMENT_LEFT, -1, 18, 6, Color(0.1f, 0.07f, 0.03f, 0.8f));
	draw_string(font, Vector2(pos.x + 6.0f, pos.y + bh + 22.0f), label, HORIZONTAL_ALIGNMENT_LEFT, -1, 18, Color(1, 1, 1, 0.85f));
}

void Hud::_draw() {
	if (!fruit || !player) {
		return;
	}
	Ref<Font> font = ThemeDB::get_singleton()->get_fallback_font();
	const float x = 1920.0f - 330.0f, y = 70.0f;

	// fruit count
	float s = 1.25f + 0.35f * bump;
	fruit->draw_prize(this, Vector2(x + 24.0f, y - 6.0f), TREE_SYCAMORE_FIG, s, 0.6f);
	String txt = vformat("%d / %d", fruit->get_collected(), fruit->get_total());
	draw_string_outline(font, Vector2(x + 62.0f, y + 6.0f), txt, HORIZONTAL_ALIGNMENT_LEFT, -1, 34, 8, Color(0.1f, 0.07f, 0.03f, 0.85f));
	draw_string(font, Vector2(x + 62.0f, y + 6.0f), txt, HORIZONTAL_ALIGNMENT_LEFT, -1, 34, Color(1.0f, 0.97f, 0.88f));

	// health: a warm red that deepens and pulses when low
	float h = Math::clamp(player->health, 0.0f, 1.0f);
	Color hfill = Color(0.86f, 0.24f, 0.2f).lerp(Color(0.95f, 0.45f, 0.3f), h);
	if (h < 0.25f) {
		hfill = hfill.lerp(Color(1, 1, 1), 0.25f + 0.25f * std::sin(t * 9.0f));
	}
	draw_bar(Vector2(x + 2.0f, y + 34.0f), h, health_lag, hfill, "health", hit_flash);

	// gallop energy
	float e = Math::clamp(player->energy, 0.0f, 1.0f);
	Color fill = e > 0.5f ? Color(0.55f, 0.78f, 0.25f).lerp(Color(0.95f, 0.82f, 0.25f), (1.0f - e) * 2.0f)
						  : Color(0.95f, 0.82f, 0.25f).lerp(Color(0.92f, 0.32f, 0.18f), (0.5f - e) * 2.0f);
	if (e < 0.15f) {
		fill = fill.lerp(Color(1, 1, 1), 0.3f + 0.3f * std::sin(t * 12.0f));
	}
	draw_bar(Vector2(x + 2.0f, y + 34.0f + 64.0f), e, e, fill, "energy", energy_flash);
	// tick at the display's cost: below it there isn't enough for one
	const float bw = 250.0f;
	float tx = x + 2.0f + bw * player->display_cost;
	draw_line(Vector2(tx, y + 34.0f + 64.0f), Vector2(tx, y + 34.0f + 64.0f + 18.0f), Color(0.1f, 0.07f, 0.03f, 0.7f), 2.0f);
	draw_banner();
}

void Hud::draw_banner() {
	if (banner_t < 0.0f) {
		return;
	}
	float a = Math::min(1.0f, banner_t / 0.35f);
	if (banner_hold >= 0.0f) {
		a *= 1.0f - Math::clamp((banner_t - banner_hold) / 0.6f, 0.0f, 1.0f);
	}
	if (a <= 0.0f) {
		return;
	}
	Ref<Font> font = ThemeDB::get_singleton()->get_fallback_font();
	const float cx = 960.0f, cy = 430.0f;
	const Color ink(1.0f, 0.97f, 0.88f, a), edge(0.1f, 0.07f, 0.03f, 0.85f * a);
	draw_rect(Rect2(cx - 560.0f, cy - 105.0f, 1120.0f, banner_sub.is_empty() ? 150.0f : 230.0f), Color(0.08f, 0.06f, 0.03f, 0.55f * a));
	auto line = [&](const String &s, float y, int size, const Color &c) {
		Vector2 sz = font->get_string_size(s, HORIZONTAL_ALIGNMENT_LEFT, -1, size);
		Vector2 p(cx - sz.x * 0.5f, y);
		draw_string_outline(font, p, s, HORIZONTAL_ALIGNMENT_LEFT, -1, size, 10, edge);
		draw_string(font, p, s, HORIZONTAL_ALIGNMENT_LEFT, -1, size, c);
	};
	line(banner_title, cy, 64, ink);
	if (!banner_sub.is_empty()) {
		line(banner_sub, cy + 62.0f, 34, ink);
	}
	if (!banner_hint.is_empty() && banner_t >= banner_hint_at) {
		float p = 0.75f + 0.25f * std::sin(t * 4.0f);
		line(banner_hint, cy + (banner_sub.is_empty() ? 62.0f : 112.0f), 28, Color(1.0f, 0.9f, 0.6f, a * p));
	}
}
