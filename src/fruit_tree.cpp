#include "fruit_tree.h"

#include <godot_cpp/classes/geometry2d.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include <cmath>

using namespace godot;

namespace {

// Curved limbs can self-intersect, which the renderer can't triangulate: clean
// such outlines up into simple polygons (Clipper) before drawing.
void fill_poly(CanvasItem *ci, const PackedVector2Array &p, Color c) {
	if (p.size() < 3) {
		return;
	}
	Geometry2D *g = Geometry2D::get_singleton();
	if (!g->triangulate_polygon(p).is_empty()) {
		ci->draw_colored_polygon(p, c);
		return;
	}
	TypedArray<PackedVector2Array> parts = g->offset_polygon(p, 0.01f);
	for (int i = 0; i < parts.size(); i++) {
		PackedVector2Array q = parts[i];
		if (!g->triangulate_polygon(q).is_empty()) { // skips hole outlines too
			ci->draw_colored_polygon(q, c);
		}
	}
}

constexpr float PI = 3.14159265358979f;
constexpr float TAU = 6.28318530717959f;

Color hex(uint32_t c) {
	return Color(((c >> 16) & 0xff) / 255.0f, ((c >> 8) & 0xff) / 255.0f, (c & 0xff) / 255.0f);
}
const Color C_OUTLINE = hex(0x2a2316);

struct Style {
	uint32_t bark, bark_shade, bark_line, leaf, leaf_shade, leaf_light;
	float h0, h1;        // trunk (fork) height range
	float hw0, hw1;      // trunk half width at the foot (before buttress)
	float buttress;      // flare at the foot, relative to hw
	float crown_w, crown_h; // crown half width, height
	float r0, r1;        // canopy blob radii
	int blobs;           // interior blobs
	float leaf_len;      // silhouette leaf length
	int bark_pattern;    // 0 smooth rings, 1 blocky, 2 fissured, 3 fluted ridges
	bool cauliflory;     // fruit grows straight from trunk and boughs
	float upper_reach;   // scales upper bough length
	int crown_limbs;     // extra sinuous limbs showing through the foliage
};

// Cartoon takes on the real trees (checked against photographs):
// - sycamore fig: short, massive, fluted trunk with pale yellow-orange bark,
//   splitting low into thick sinuous limbs under a crown much wider than tall;
//   figs in dense clumps on the trunk and limbs
// - jackalberry: tall, straight, dark trunk; dense, dark, rounded crown
// - Ficus sur: big rounded crown of large bright-green leaves; figs on the trunk
// - tamarind: short gnarled trunk, many sinuous branches showing through a
//   fine, feathery, light-green crown
const Style STYLES[4] = {
	{ 0xc4ae7a, 0x9c8655, 0x7d6a42, 0x5f8034, 0x46622a, 0x82a248, 205, 250, 46, 54, 0.60f, 440, 300, 46, 74, 30, 17, 3, true, 1.20f, 4 },
	{ 0x4f4842, 0x3a3430, 0x221d1a, 0x3e6230, 0x2c4a24, 0x5f8640, 310, 380, 26, 32, 0.25f, 255, 470, 40, 62, 36, 11, 1, false, 0.85f, 1 },
	{ 0x8c8676, 0x6d685a, 0x55503f, 0x4f8a38, 0x3a6a2a, 0x74ac4c, 300, 370, 34, 40, 0.45f, 440, 400, 48, 76, 30, 26, 0, true, 1.3f, 2 },
	{ 0x6e5c49, 0x54453a, 0x3a2f26, 0x7c9a42, 0x5d7932, 0xa0bc60, 220, 270, 32, 38, 0.35f, 345, 330, 20, 32, 95, 9, 2, false, 1.05f, 5 },
};

} // namespace

void godot::tree_leaf_colors(int species, Color &r_leaf, Color &r_shade, Color &r_light) {
	const Style &st = STYLES[species < 0 || species > 3 ? 0 : species];
	r_leaf = hex(st.leaf);
	r_shade = hex(st.leaf_shade);
	r_light = hex(st.leaf_light);
}

namespace {

Vector2 bez(const Vector2 &a, const Vector2 &c, const Vector2 &b, float t) {
	float u = 1.0f - t;
	return a * (u * u) + c * (2.0f * u * t) + b * (t * t);
}
Vector2 bez_d(const Vector2 &a, const Vector2 &c, const Vector2 &b, float t) {
	return (c - a) * (2.0f * (1.0f - t)) + (b - c) * (2.0f * t);
}
Vector2 dirv(float a) { return Vector2(std::cos(a), std::sin(a)); }

bool fillable(const PackedVector2Array &p) {
	return p.size() >= 3 && !Geometry2D::get_singleton()->triangulate_polygon(p).is_empty();
}

PackedVector2Array grow_poly(const PackedVector2Array &p, float by) {
	TypedArray<PackedVector2Array> r = Geometry2D::get_singleton()->offset_polygon(p, by);
	PackedVector2Array best;
	for (int i = 0; i < r.size(); i++) {
		PackedVector2Array q = r[i];
		if (q.size() > best.size()) {
			best = q;
		}
	}
	return best;
}

PackedVector2Array leaf_poly(Vector2 p, float ang, float len, float wid) {
	PackedVector2Array out;
	Vector2 d = dirv(ang), n(-d.y, d.x);
	const int M = 6;
	for (int i = 0; i <= M; i++) {
		float t = (float)i / M;
		out.push_back(p + d * (len * t) + n * (wid * std::sin(PI * t)));
	}
	for (int i = M - 1; i > 0; i--) {
		float t = (float)i / M;
		out.push_back(p + d * (len * t) - n * (wid * std::sin(PI * t)));
	}
	return out;
}

} // namespace

float FruitTree::trunk_hw(float t) const {
	return hw + (hw_top - hw) * t + buttress * hw * std::exp(-t * 7.0f);
}

PackedVector2Array FruitTree::trunk_poly() const {
	PackedVector2Array p;
	const int N = 18;
	auto y_at = [&](float t) { return 22.0f + (-h + 14.0f - 22.0f) * t; };
	for (int i = 0; i <= N; i++) {
		float t = (float)i / N;
		p.push_back(Vector2(-trunk_hw(t) + 2.5f * std::sin(t * 9.0f + wobble_a), y_at(t)));
	}
	for (int i = N; i >= 0; i--) {
		float t = (float)i / N;
		p.push_back(Vector2(trunk_hw(t) + 2.5f * std::sin(t * 8.0f + wobble_b), y_at(t)));
	}
	return p;
}

PackedVector2Array FruitTree::limb_poly(const Limb &l, float grow) {
	PackedVector2Array left, right;
	const int N = 14;
	for (int i = 0; i <= N; i++) {
		float t = (float)i / N;
		Vector2 p = bez(l.a, l.c, l.b, t);
		Vector2 d = bez_d(l.a, l.c, l.b, t).normalized();
		Vector2 n(-d.y, d.x);
		float w = l.wa + (l.wb - l.wa) * t + grow;
		left.push_back(p + n * w);
		right.push_back(p - n * w);
	}
	PackedVector2Array out;
	for (int i = 0; i <= N; i++) {
		out.push_back(left[i]);
	}
	{ // cap at b
		Vector2 d = bez_d(l.a, l.c, l.b, 1.0f).normalized();
		Vector2 n(-d.y, d.x);
		for (int k = 1; k < 6; k++) {
			float a = PI * k / 6.0f;
			out.push_back(l.b + (n * std::cos(a) + d * std::sin(a)) * (l.wb + grow));
		}
	}
	for (int i = N; i >= 0; i--) {
		out.push_back(right[i]);
	}
	{ // cap at a
		Vector2 d = bez_d(l.a, l.c, l.b, 0.0f).normalized();
		Vector2 n(-d.y, d.x);
		for (int k = 1; k < 6; k++) {
			float a = PI * k / 6.0f;
			out.push_back(l.a + (-n * std::cos(a) - d * std::sin(a)) * (l.wa + grow));
		}
	}
	return out;
}

// A walkable bough: its top edge is flat at y between x_walk and x_tip; the limb
// starts at x_root (inside the trunk or a parent limb). A twig with leaves
// continues past the tip.
void FruitTree::add_bough(float x_root, float x_tip, float y, int side, int tree_index, bool attached, float w_in, float w_out) {
	limbs.push_back({ Vector2(x_root, y + w_in), Vector2((x_root + x_tip) * 0.5f, y + (w_in + w_out) * 0.5f), Vector2(x_tip, y + w_out), w_in, w_out });
	// twig and leaves beyond the tip
	float s = (float)side;
	Vector2 tip(x_tip, y + w_out);
	Vector2 twig_end = tip + Vector2(s * rng->randf_range(45.0f, 70.0f), -rng->randf_range(25.0f, 50.0f));
	limbs.push_back({ tip, tip + Vector2(s * 30.0f, -2.0f), twig_end, w_out * 0.8f, 2.5f });
	for (int k = 0; k < 3; k++) {
		tufts.push_back({ twig_end + Vector2(rng->randf_range(-18.0f, 18.0f), rng->randf_range(-16.0f, 8.0f)), rng->randf_range(14.0f, 22.0f) });
	}
	const Vector2 o = get_position();
	float walk_in = attached ? x_root + s * 8.0f : x_root;
	float x0 = Math::min(walk_in, x_tip), x1 = Math::max(walk_in, x_tip);
	platforms.push_back({ o.x + x0, o.x + x1, o.y + y, attached ? side : 0, tree_index });
}

void FruitTree::generate(int p_species, int64_t p_seed, int p_index) {
	species = Math::clamp(p_species, 0, 3);
	const Style &S = STYLES[species];
	rng.instantiate();
	rng->set_seed((uint64_t)p_seed);
	limbs.clear();
	canopy.clear();
	tufts.clear();
	leaves.clear();
	bark_lines.clear();
	platforms.clear();
	fruit.clear();

	h = rng->randf_range(S.h0, S.h1);
	hw = rng->randf_range(S.hw0, S.hw1);
	hw_top = hw * 0.7f;
	buttress = S.buttress * rng->randf_range(0.8f, 1.2f);
	wobble_a = rng->randf_range(0.0f, TAU);
	wobble_b = rng->randf_range(0.0f, TAU);
	const Vector2 o = get_position();
	auto W = [&](Vector2 local) { return o + local; };
	auto add_fruit = [&](Vector2 local) { fruit.push_back({ W(local), species }); };

	// climbable trunk: faces at mid height, from the ground up to the fork
	trunk = { o.x - trunk_hw(0.5f), o.x + trunk_hw(0.5f), o.y - h, o.y, p_index };

	// roots
	for (int s = -1; s <= 1; s += 2) {
		limbs.push_back({ Vector2(s * hw * 0.5f, -16.0f), Vector2(s * hw * 1.3f, -6.0f), Vector2(s * hw * 2.0f, 14.0f), 13.0f, 4.0f });
	}

	// fork: a broad crotch on top of the trunk, walkable across
	const float fork_half = hw_top + 70.0f;
	limbs.push_back({ Vector2(-fork_half, -h + 14.0f), Vector2(0.0f, -h + 18.0f), Vector2(fork_half, -h + 14.0f), 14.0f, 14.0f });
	platforms.push_back({ o.x - fork_half, o.x + fork_half, o.y - h, 0, p_index });
	add_fruit(Vector2((rng->randf() < 0.5f ? -1.0f : 1.0f) * (hw_top + 40.0f), -h - 34.0f));

	// low boughs straight off the trunk (reachable by climbing, or a jump from the ground)
	// (short-trunked trees fork within jumping reach and have none)
	const bool low_room = h - 110.0f > 190.0f;
	const int n_low = !low_room ? 0 : (species == TREE_TAMARIND ? 1 : 1 + (int)rng->randi_range(0, 1));
	int first_side = rng->randf() < 0.5f ? -1 : 1;
	float low_y_used = 1e9f;
	bool ground_fruit = false;
	for (int i = 0; i < n_low; i++) {
		int side = i == 0 ? first_side : -first_side;
		float up = rng->randf_range(175.0f, h - 110.0f);
		if (i > 0 && std::abs(up - low_y_used) < 70.0f) {
			up = up > low_y_used ? Math::min(h - 110.0f, low_y_used + 80.0f) : Math::max(175.0f, low_y_used - 80.0f);
		}
		low_y_used = up;
		float edge = trunk_hw(up / h);
		float len = rng->randf_range(150.0f, 220.0f);
		float x_root = side * (edge - 8.0f), x_tip = side * (edge + len);
		add_bough(x_root, x_tip, -up, side, p_index, true, 13.0f, 8.0f);
		add_fruit(Vector2(side * (edge + len * 0.55f), -up - 34.0f));
		if (up >= 285.0f && !ground_fruit) { // hangs low enough to leap for from the ground
			add_fruit(Vector2(side * (edge + len * 0.75f), -228.0f));
			ground_fruit = true;
		}
	}
	if (!ground_fruit) { // hanging from the end of the fork instead
		int side = -first_side;
		add_fruit(Vector2(side * (fork_half + 50.0f), -228.0f));
	}

	// the crown: a ladder of boughs off a central leader, alternating sides, each
	// a jump (<= ~175 px) above the last. Tall species get more tiers, so their
	// tops are well out of sight from the ground.
	int tiers;
	switch (species) {
		case TREE_SYCAMORE_FIG: tiers = 2 + (int)rng->randi_range(0, 1); break;
		case TREE_JACKALBERRY: tiers = 3 + (int)rng->randi_range(0, 2); break;
		case TREE_CAPE_FIG: tiers = 3 + (int)rng->randi_range(0, 1); break;
		default: tiers = 2 + (int)rng->randi_range(0, 1); break;
	}
	Vector2 leader(0.0f, -h + 10.0f);
	float lw = hw_top * 0.85f;
	std::vector<Blob> lobes; // a clump of foliage around each bough: c = centre, r = half width
	float max_reach = 0.0f;
	float y_prev = -h;
	int side = rng->randf() < 0.5f ? -1 : 1;
	for (int k = 0; k < tiers; k++) {
		float y = y_prev - rng->randf_range(125.0f, 170.0f);
		// leader grows up to this bough's height
		Vector2 l2(rng->randf_range(-22.0f, 22.0f), y + 26.0f);
		limbs.push_back({ leader, (leader + l2) * 0.5f + Vector2(rng->randf_range(-14.0f, 14.0f), 0.0f), l2, lw, lw * 0.86f });
		leader = l2;
		lw *= 0.86f;
		const float s = (float)side;
		float x_in = l2.x + s * (lw + rng->randf_range(8.0f, 36.0f));
		float len = rng->randf_range(140.0f, 215.0f) * S.upper_reach * (1.0f - 0.04f * k);
		float x_tip = x_in + s * len;
		limbs.push_back({ Vector2(l2.x + s * lw * 0.3f, l2.y + 4.0f), Vector2(x_in - s * 10.0f, y + 16.0f), Vector2(x_in, y + 13.0f), Math::max(lw * 0.75f, 12.0f), 13.0f });
		add_bough(x_in, x_tip, y, side, p_index, false, 13.0f, 8.0f);
		lobes.push_back({ Vector2(x_in + s * len * 0.62f, y - 62.0f), len * 0.62f + 40.0f });
		max_reach = Math::max(max_reach, std::abs(x_tip) + 60.0f);
		add_fruit(Vector2(x_in + s * len * 0.6f, y - 34.0f));
		if (rng->randf() < 0.75f) {
			add_fruit(Vector2(x_tip + s * rng->randf_range(40.0f, 60.0f), y - rng->randf_range(95.0f, 120.0f))); // leap for it
		}
		y_prev = y;
		side = -side;
	}

	// top bough in the crown, above the leader
	float top_y;
	{
		float y = y_prev - rng->randf_range(125.0f, 160.0f);
		float cx = leader.x + rng->randf_range(-30.0f, 30.0f);
		float half = rng->randf_range(95.0f, 130.0f);
		limbs.push_back({ leader, (leader + Vector2(cx, y + 12.0f)) * 0.5f, Vector2(cx, y + 12.0f), lw, Math::max(lw * 0.8f, 10.0f) });
		limbs.push_back({ Vector2(cx - half, y + 10.0f), Vector2(cx, y + 12.0f), Vector2(cx + half, y + 10.0f), 10.0f, 10.0f });
		for (int si = -1; si <= 1; si += 2) {
			Vector2 tip(cx + si * half, y + 10.0f);
			Vector2 end = tip + Vector2(si * 40.0f, -rng->randf_range(30.0f, 50.0f));
			limbs.push_back({ tip, tip + Vector2(si * 20.0f, -4.0f), end, 7.0f, 2.5f });
			for (int q = 0; q < 2; q++) {
				tufts.push_back({ end + Vector2(rng->randf_range(-14.0f, 14.0f), rng->randf_range(-14.0f, 6.0f)), rng->randf_range(14.0f, 20.0f) });
			}
		}
		platforms.push_back({ o.x + cx - half, o.x + cx + half, o.y + y, 0, p_index });
		add_fruit(Vector2(cx + rng->randf_range(-40.0f, 40.0f), y - 34.0f));
		add_fruit(Vector2(cx + rng->randf_range(-30.0f, 30.0f), y - 125.0f)); // crown prize
		top_y = y;
	}

	// figs: clusters straight on the trunk, picked while climbing
	if (S.cauliflory) {
		int s = rng->randf() < 0.5f ? -1 : 1;
		for (float t : { 0.36f, 0.74f }) {
			add_fruit(Vector2(s * (trunk_hw(t) + 12.0f), -h * t));
			s = -s;
		}
	}

	// canopy: a crown of overlapping blobs, scalloped at the silhouette
	{
		const float bottom = -h - 60.0f;
		// the crown covers every tier, with a margin above the top bough, and is at
		// least as wide as the boughs reach
		const float ch = Math::max(S.crown_h * rng->randf_range(0.9f, 1.1f), bottom - (top_y - 240.0f));
		const float cw = Math::max(S.crown_w * rng->randf_range(0.88f, 1.12f), max_reach * 0.85f);
		const Vector2 cc(rng->randf_range(-30.0f, 30.0f), bottom - ch * 0.5f);
		const float rx = cw, ry = ch * 0.5f;
		const float r_mid = (S.r0 + S.r1) * 0.5f;
		// dense enough that no gaps show: about twice coverage of the ellipse
		const int n_blobs = Math::min(420, (int)(2.0f * PI * rx * ry * 0.85f * 0.85f / (PI * r_mid * r_mid)));
		for (int k = 0; k < n_blobs; k++) {
			float a = rng->randf_range(0.0f, TAU);
			float rr = std::sqrt(rng->randf()) * 0.85f;
			Vector2 p = cc + Vector2(std::cos(a) * rx * rr, std::sin(a) * ry * rr);
			if (species == TREE_SYCAMORE_FIG && p.y > cc.y + ry * 0.35f) {
				p.y = cc.y + ry * 0.35f + (p.y - cc.y - ry * 0.35f) * 0.3f; // umbrella: flatter underside
			}
			canopy.push_back({ p, rng->randf_range(S.r0, S.r1) });
		}
		// leafy clumps around each bough make the silhouette lumpy and layered
		for (const Blob &L : lobes) {
			int n = (int)(L.r * 90.0f / (r_mid * r_mid)) + 4;
			for (int k = 0; k < n; k++) {
				Vector2 p = L.c + Vector2(rng->randf_range(-1.0f, 1.0f) * L.r, rng->randf_range(-1.0f, 0.6f) * 70.0f);
				canopy.push_back({ p, rng->randf_range(S.r0, S.r1) });
			}
			for (int j = 0; j < 6; j++) { // leaves on the clump's edge
				float la = rng->randf_range(-PI, 0.0f);
				Vector2 p = L.c + Vector2(std::cos(la) * L.r, std::sin(la) * 80.0f);
				leaves.push_back({ p, la + rng->randf_range(-0.4f, 0.4f), S.leaf_len * rng->randf_range(0.8f, 1.25f) });
			}
		}
		const float r_avg = (S.r0 + S.r1) * 0.5f;
		const int ring = (int)(TAU * (rx + ry) * 0.5f / (r_avg * 1.05f));
		for (int k = 0; k < ring; k++) {
			float a = TAU * (k + rng->randf_range(-0.3f, 0.3f)) / ring;
			Vector2 p = cc + Vector2(std::cos(a) * rx * 0.9f, std::sin(a) * ry * 0.9f);
			if (species == TREE_SYCAMORE_FIG && p.y > cc.y + ry * 0.35f) {
				p.y = cc.y + ry * 0.35f + (p.y - cc.y - ry * 0.35f) * 0.3f;
			}
			float r = rng->randf_range(S.r0, S.r1);
			canopy.push_back({ p, r });
			for (int j = 0; j < 3; j++) {
				float la = std::atan2(p.y - cc.y, p.x - cc.x) + rng->randf_range(-0.7f, 0.7f);
				leaves.push_back({ p + dirv(la) * (r * 0.85f), la + rng->randf_range(-0.4f, 0.4f), S.leaf_len * rng->randf_range(0.8f, 1.25f) });
			}
		}
	}

	// sinuous limbs reaching up through the foliage (not walkable)
	for (int k = 0; k < S.crown_limbs; k++) {
		float s = (k % 2 == 0) ? -1.0f : 1.0f;
		Vector2 a(s * rng->randf_range(0.0f, hw_top * 0.6f), -h + 8.0f);
		Vector2 b(s * rng->randf_range(60.0f, S.crown_w * 0.75f), -h - rng->randf_range(200.0f, Math::max(260.0f, -h - top_y)));
		Vector2 c((a.x + b.x) * 0.5f + s * rng->randf_range(-60.0f, 60.0f), (a.y + b.y) * 0.5f + rng->randf_range(-40.0f, 40.0f));
		limbs.push_back({ a, c, b, rng->randf_range(9.0f, 12.0f), 3.5f });
		for (int j = 0; j < 3; j++) {
			tufts.push_back({ b + Vector2(rng->randf_range(-20.0f, 20.0f), rng->randf_range(-18.0f, 10.0f)), rng->randf_range(15.0f, 24.0f) });
		}
	}

	// bark texture
	{
		const int pat = S.bark_pattern;
		if (pat == 0) { // smooth, with faint growth rings
			int n = 7 + (int)rng->randi_range(0, 4);
			for (int i = 0; i < n; i++) {
				float t = rng->randf_range(0.05f, 0.92f);
				float w = trunk_hw(t) * rng->randf_range(0.3f, 0.6f);
				float x = rng->randf_range(-trunk_hw(t) * 0.4f, trunk_hw(t) * 0.3f);
				float y = 22.0f + (-h + 14.0f - 22.0f) * t;
				PackedVector2Array l;
				for (int k = 0; k <= 4; k++) {
					float u = k / 4.0f;
					l.push_back(Vector2(x - w * 0.5f + w * u, y + 2.5f * std::sin(PI * u)));
				}
				bark_lines.push_back(l);
			}
		} else if (pat == 1) { // blocky, cracked
			int n = 34;
			for (int i = 0; i < n; i++) {
				float t = rng->randf_range(0.04f, 0.95f);
				float x = rng->randf_range(-0.75f, 0.75f) * trunk_hw(t);
				float y = 22.0f + (-h + 14.0f - 22.0f) * t;
				PackedVector2Array l;
				if (i % 2 == 0) {
					float len = rng->randf_range(12.0f, 24.0f);
					l.push_back(Vector2(x, y));
					l.push_back(Vector2(x + rng->randf_range(-1.5f, 1.5f), y - len));
				} else {
					float len = rng->randf_range(7.0f, 13.0f);
					l.push_back(Vector2(x, y));
					l.push_back(Vector2(x + len, y + rng->randf_range(-1.5f, 1.5f)));
				}
				bark_lines.push_back(l);
			}
		} else if (pat == 3) { // fluted: long ridges following the trunk up into the limbs
			int n = 6 + (int)rng->randi_range(0, 2);
			for (int i = 0; i < n; i++) {
				float f = -0.75f + 1.4f * (i + rng->randf_range(0.2f, 0.8f)) / n;
				PackedVector2Array l;
				for (int k = 0; k <= 10; k++) {
					float t = 0.02f + 0.93f * k / 10.0f;
					float y = 22.0f + (-h + 14.0f - 22.0f) * t;
					l.push_back(Vector2(f * trunk_hw(t) + 3.0f * std::sin(t * 7.0f + i), y));
				}
				bark_lines.push_back(l);
			}
		} else { // long fissures
			int n = 5 + (int)rng->randi_range(0, 2);
			for (int i = 0; i < n; i++) {
				float f = rng->randf_range(-0.65f, 0.6f);
				float t0 = rng->randf_range(0.02f, 0.2f), t1 = rng->randf_range(0.6f, 0.95f);
				PackedVector2Array l;
				for (int k = 0; k <= 8; k++) {
					float t = t0 + (t1 - t0) * k / 8.0f;
					float y = 22.0f + (-h + 14.0f - 22.0f) * t;
					l.push_back(Vector2(f * trunk_hw(t) + rng->randf_range(-2.0f, 2.0f), y));
				}
				bark_lines.push_back(l);
			}
		}
	}
	queue_redraw();
}

void FruitTree::_draw() {
	const Style &S = STYLES[species];
	const Color bark = hex(S.bark), bark_shade = hex(S.bark_shade), bark_line = hex(S.bark_line);
	const Color leaf = hex(S.leaf), leaf_shade = hex(S.leaf_shade), leaf_light = hex(S.leaf_light);
	const float leaf_w = species == TREE_TAMARIND ? 0.22f : (species == TREE_JACKALBERRY ? 0.32f : 0.42f);

	// --- canopy (behind the wood): outline, shade, lit, highlights ---
	for (const Blob &b : canopy) {
		draw_circle(b.c, b.r + 3.0f, C_OUTLINE, true, -1.0f, true);
	}
	for (const Leaf &l : leaves) {
		PackedVector2Array lp = leaf_poly(l.p, l.ang, l.len + 3.0f, l.len * leaf_w + 2.5f);
		if (fillable(lp)) {
			fill_poly(this, lp, C_OUTLINE);
		}
	}
	for (const Blob &b : canopy) {
		draw_circle(b.c, b.r, leaf_shade, true, -1.0f, true);
	}
	for (const Leaf &l : leaves) {
		PackedVector2Array lp = leaf_poly(l.p, l.ang, l.len, l.len * leaf_w);
		if (fillable(lp)) {
			fill_poly(this, lp, l.ang < -PI * 0.5f || l.ang > PI * 0.5f ? leaf : leaf_shade);
		}
	}
	for (const Blob &b : canopy) {
		draw_circle(b.c + Vector2(-0.16f, -0.2f) * b.r, b.r * 0.8f, leaf, true, -1.0f, true);
	}
	for (size_t i = 0; i < canopy.size(); i += 3) {
		const Blob &b = canopy[i];
		draw_circle(b.c + Vector2(-0.3f, -0.38f) * b.r, b.r * 0.34f, leaf_light, true, -1.0f, true);
	}

	// --- wood: outlines first so joints merge, then fills ---
	std::vector<PackedVector2Array> wood;
	wood.push_back(trunk_poly());
	for (const Limb &l : limbs) {
		wood.push_back(limb_poly(l, 0.0f));
	}
	for (const PackedVector2Array &p : wood) {
		PackedVector2Array g = grow_poly(p, 2.6f);
		if (fillable(g)) {
			fill_poly(this, g, C_OUTLINE);
		}
	}
	for (const PackedVector2Array &p : wood) {
		if (fillable(p)) {
			fill_poly(this, p, bark);
		}
	}
	// shading: underside of limbs, right flank of the trunk
	for (const Limb &l : limbs) {
		Limb s = l;
		Vector2 off(0.0f, 0.42f);
		s.a += off * l.wa;
		s.c += off * (l.wa + l.wb) * 0.5f;
		s.b += off * l.wb;
		s.wa *= 0.58f;
		s.wb *= 0.58f;
		PackedVector2Array sp = limb_poly(s, 0.0f);
		if (fillable(sp)) {
			fill_poly(this, sp, bark_shade);
		}
	}
	{
		PackedVector2Array sh;
		const int N = 18;
		for (int i = 0; i <= N; i++) {
			float t = (float)i / N;
			float y = 22.0f + (-h + 14.0f - 22.0f) * t;
			sh.push_back(Vector2(trunk_hw(t) * 0.3f, y));
		}
		for (int i = N; i >= 0; i--) {
			float t = (float)i / N;
			float y = 22.0f + (-h + 14.0f - 22.0f) * t;
			sh.push_back(Vector2(trunk_hw(t) + 2.5f * std::sin(t * 8.0f + wobble_b), y));
		}
		if (fillable(sh)) {
			fill_poly(this, sh, bark_shade);
		}
	}
	for (const PackedVector2Array &l : bark_lines) {
		draw_polyline(l, bark_line, 1.8f, true);
	}
	// walkable tops catch the light: makes the boughs read as paths
	const Vector2 o = get_position();
	const Color top_hl = bark.lerp(Color(1, 1, 0.9f), 0.35f);
	for (const TreePlatform &p : platforms) {
		PackedVector2Array l;
		l.push_back(Vector2(p.x0 - o.x + 4.0f, p.y - o.y + 2.5f));
		l.push_back(Vector2(p.x1 - o.x - 4.0f, p.y - o.y + 2.5f));
		draw_polyline(l, top_hl, 2.5f, true);
	}

	// --- foliage tufts over twig ends ---
	for (const Blob &b : tufts) {
		draw_circle(b.c, b.r + 3.0f, C_OUTLINE, true, -1.0f, true);
	}
	for (const Blob &b : tufts) {
		draw_circle(b.c, b.r, leaf_shade, true, -1.0f, true);
		draw_circle(b.c + Vector2(-0.16f, -0.2f) * b.r, b.r * 0.8f, leaf, true, -1.0f, true);
	}
}
