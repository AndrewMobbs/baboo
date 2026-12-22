#include "rock_art.h"
#include "canvas_mesh.h"

#include <godot_cpp/classes/geometry2d.hpp>
#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/classes/texture2d.hpp>
#include <godot_cpp/core/math.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>

using namespace godot;

namespace {

float area(const PackedVector2Array &p) {
	float a = 0.0f;
	for (int i = 0, n = p.size(); i < n; i++) {
		a += p[i].cross(p[(i + 1) % n]);
	}
	return std::abs(a) * 0.5f;
}

PackedVector2Array largest(const TypedArray<PackedVector2Array> &polys) {
	PackedVector2Array best;
	float best_a = -1.0f;
	for (int i = 0; i < polys.size(); i++) {
		PackedVector2Array p = polys[i];
		float a = area(p);
		if (a > best_a) {
			best_a = a;
			best = p;
		}
	}
	return best;
}

PackedVector2Array rect(float x, float y, float w, float h) {
	PackedVector2Array r;
	r.push_back(Vector2(x, y));
	r.push_back(Vector2(x + w, y));
	r.push_back(Vector2(x + w, y + h));
	r.push_back(Vector2(x, y + h));
	return r;
}

PackedVector2Array offset(const PackedVector2Array &p, float d) {
	return largest(Geometry2D::get_singleton()->offset_polygon(p, d, Geometry2D::JOIN_ROUND));
}

// Rounded convex corners of radius r (an opening: in by r, out by r).
PackedVector2Array rounded(const PackedVector2Array &p, float r) {
	PackedVector2Array in = offset(p, -r);
	if (in.size() < 3) {
		return p;
	}
	PackedVector2Array out = offset(in, r);
	return out.size() >= 3 ? out : p;
}

PackedVector2Array moved(const PackedVector2Array &p, Vector2 v) {
	PackedVector2Array r = p;
	for (int i = 0; i < r.size(); i++) {
		r.set(i, r[i] + v);
	}
	return r;
}

// Merge overlapping polygons into as few outlines as possible (holes dropped).
std::vector<PackedVector2Array> merge_all(std::vector<PackedVector2Array> polys) {
	Geometry2D *geo = Geometry2D::get_singleton();
	for (bool merged = true; merged;) {
		merged = false;
		for (size_t i = 0; i < polys.size() && !merged; i++) {
			for (size_t j = i + 1; j < polys.size() && !merged; j++) {
				TypedArray<PackedVector2Array> m = geo->merge_polygons(polys[i], polys[j]);
				int outer = 0;
				for (int q = 0; q < m.size(); q++) {
					outer += geo->is_polygon_clockwise(m[q]) ? 0 : 1;
				}
				if (outer == 1) {
					polys[i] = largest(m);
					polys.erase(polys.begin() + j);
					merged = true;
				}
			}
		}
	}
	return polys;
}

bool drawable(const PackedVector2Array &p) {
	return p.size() >= 3 && Geometry2D::get_singleton()->triangulate_polygon(p).size() > 0;
}

Rect2 bounds_of(const PackedVector2Array &p) {
	Rect2 r(p[0], Vector2());
	for (int i = 0; i < p.size(); i++) {
		r.expand_to(p[i]);
	}
	return r;
}

// Drop vertices less than `tol` off the line between their neighbours.
PackedVector2Array simplified(PackedVector2Array p, float tol) {
	for (bool cut = true; cut && p.size() > 3;) {
		cut = false;
		for (int i = 0; i < p.size() && p.size() > 3; i++) {
			const int n = p.size();
			const Vector2 a = p[(i + n - 1) % n], b = p[(i + 1) % n];
			const Vector2 ab = b - a;
			const float d = ab.length() < 0.01f ? 0.0f : std::abs(ab.cross(p[i] - a)) / ab.length();
			if (d < tol) {
				p.remove_at(i);
				cut = true;
			}
		}
	}
	return p;
}

// How a rock mass breaks along its joints.
struct Jointing {
	float w0, w1, h0, h1; // blocks wider / taller than a draw from these split again
};

// Cut a polygon in two along a line; the pieces share the cut exactly.
std::vector<PackedVector2Array> cut(const PackedVector2Array &p, const Vector2 &at, const Vector2 &dir) {
	Geometry2D *geo = Geometry2D::get_singleton();
	const Vector2 u = dir.normalized() * 6000.0f, n(-u.y, u.x);
	std::vector<PackedVector2Array> out;
	for (int side = -1; side <= 1; side += 2) {
		PackedVector2Array half;
		half.push_back(at - u);
		half.push_back(at + u);
		half.push_back(at + u + n * (float)side);
		half.push_back(at - u + n * (float)side);
		TypedArray<PackedVector2Array> in = geo->intersect_polygons(p, half);
		for (int i = 0; i < in.size(); i++) {
			out.push_back(in[i]);
		}
	}
	return out;
}

// Split a mass into blocks as granite does: along near-level beds and steep
// cross joints, each stopping at an older one. So every block sits squarely
// on the ones below it, and neighbours fit.
void split(RandomNumberGenerator *rng, const PackedVector2Array &p, const Jointing &j, std::vector<PackedVector2Array> &out) {
	if (area(p) < 500.0f) {
		return;
	}
	const Rect2 b = bounds_of(p);
	const bool wide = b.size.x > rng->randf_range(j.w0, j.w1);
	const bool tall = b.size.y > rng->randf_range(j.h0, j.h1);
	if (wide || tall) {
		// cross joints first, then beds column by column: beds at different
		// heights side by side, not the level courses of a wall
		const bool bed = tall && (!wide || b.size.y * rng->randf_range(0.7f, 1.2f) > b.size.x);
		for (int attempt = 0; attempt < 10; attempt++) {
			const Vector2 at = b.position + b.size * Vector2(rng->randf_range(0.2f, 0.8f), rng->randf_range(0.28f, 0.72f));
			const Vector2 dir = bed ? Vector2(1.0f, rng->randf_range(-0.24f, 0.24f)) : Vector2(rng->randf_range(-0.42f, 0.42f), 1.0f);
			std::vector<PackedVector2Array> parts = cut(p, at, dir);
			bool good = parts.size() >= 2;
			for (const PackedVector2Array &q : parts) {
				const Vector2 s = bounds_of(q).size;
				good = good && Math::min(s.x, s.y) > 48.0f && area(q) > 3000.0f && (!bed || s.x < s.y * 2.8f) &&
						area(q) > 0.66f * s.x * s.y; // no long slabs, no thin wedges
			}
			if (good) {
				for (const PackedVector2Array &q : parts) {
					split(rng, q, j, out);
				}
				return;
			}
		}
	}
	out.push_back(p);
}

// Weather a block: round its corners off, broadly at the crown, less at the
// foot (which stays flat on what it rests on).
PackedVector2Array weathered(RandomNumberGenerator *rng, const PackedVector2Array &block, float amount, const std::function<float(float)> &surface) {
	PackedVector2Array p = simplified(offset(block, -1.6f), 1.5f);
	if (p.size() < 3) {
		return p;
	}
	const Vector2 extent = bounds_of(p).size;
	const float size = Math::min(extent.x, extent.y);
	const int n = p.size();
	float winding = 0.0f;
	for (int i = 0; i < n; i++) {
		winding += p[i].cross(p[(i + 1) % n]);
	}
	PackedVector2Array out;
	for (int i = 0; i < n; i++) {
		const Vector2 c = p[i], to_a = p[(i + n - 1) % n] - c, to_b = p[(i + 1) % n] - c;
		const float la = to_a.length(), lb = to_b.length();
		const Vector2 da = to_a / la, db = to_b / lb;
		const bool convex = (-da).cross(db) * winding > 0.0f;
		const bool crown = (da + db).y > 0.0f;
		float along = size * (crown ? rng->randf_range(0.36f, 0.62f) : rng->randf_range(0.16f, 0.32f)); // on level edges
		float up = size * (crown ? rng->randf_range(0.26f, 0.48f) : rng->randf_range(0.14f, 0.28f)); // on steep ones
		if (crown && std::abs(c.y - surface(c.x)) < 12.0f) {
			up = Math::min(up, 34.0f); // underfoot: only a shallow dip at the joint
		}
		if (!convex) {
			along = up = 8.0f;
		}
		auto reach = [&](const Vector2 &d, float len) { return Math::min(len * 0.46f, amount * Math::lerp(up, along, std::abs(d.x))); };
		const Vector2 a = c + da * reach(da, la), b = c + db * reach(db, lb);
		for (int k = 0; k <= 8; k++) {
			const float t = k / 8.0f;
			out.push_back(a.lerp(c, t).lerp(c.lerp(b, t), t));
		}
	}
	// add points along the straights, for the warp to bend
	PackedVector2Array dense;
	for (int i = 0; i < out.size(); i++) {
		const Vector2 a = out[i], b = out[(i + 1) % out.size()];
		const int m = Math::max(1, (int)(a.distance_to(b) / 10.0f));
		for (int k = 0; k < m; k++) {
			dense.push_back(a.lerp(b, (float)k / m));
		}
	}
	return dense;
}

} // namespace

void RockArt::fill(const PackedVector2Array &p_pts, const Color &p_color) {
	if (drawable(p_pts)) {
		shapes.push_back({ p_pts, p_color, 0.0f, true });
	}
}

void RockArt::line(const PackedVector2Array &p_pts, const Color &p_color, float p_width, bool p_closed) {
	if (p_pts.size() >= 2) {
		shapes.push_back({ p_pts, p_color, p_width, p_closed });
	}
}

void RockArt::dot(const Vector2 &p_at, float p_radius, const Color &p_color) {
	PackedVector2Array c;
	c.push_back(p_at);
	shapes.push_back({ c, p_color, p_radius, true });
}

// One block's paint. Flat tones by plane, sun from the upper left: a lit crown
// where it's open to the sky, a shaded right side and foot, and where other
// blocks sit on it their contact shadow instead (that's what carries them).
// Then streaks run down from the crown, a crack, speckle and lichen.
void RockArt::paint(const Block &b, const std::vector<Block> &layer, const Palette &pal, RandomNumberGenerator *rng) {
	Geometry2D *geo = Geometry2D::get_singleton();
	const PackedVector2Array &p = b.poly;
	const Rect2 &bb = b.box;
	std::vector<const Block *> above;
	for (const Block &u : layer) {
		if (&u != &b && u.box.get_center().y < bb.get_center().y - 10.0f && u.box.grow(26.0f).intersects(bb)) {
			above.push_back(&u);
		}
	}
	auto fill_all = [&](const TypedArray<PackedVector2Array> &polys, const Color &c) {
		for (int i = 0; i < polys.size(); i++) {
			if (!geo->is_polygon_clockwise(polys[i]) && area(polys[i]) > 6.0f) {
				fill(polys[i], c);
			}
		}
	};
	// the part of the crown nothing sits on
	auto open_crown = [&](Vector2 v) {
		TypedArray<PackedVector2Array> lit = geo->clip_polygons(p, moved(p, v));
		for (const Block *u : above) {
			TypedArray<PackedVector2Array> rest;
			const PackedVector2Array cover = moved(offset(u->poly, 3.0f), v);
			for (int i = 0; i < lit.size(); i++) {
				if (!geo->is_polygon_clockwise(lit[i])) {
					rest.append_array(geo->clip_polygons(lit[i], cover));
				}
			}
			lit = rest;
		}
		return lit;
	};

	const Color base = pal.base.lerp(rng->randf() < 0.5f ? pal.warm : pal.cool, rng->randf_range(0.0f, 0.8f));
	fill(p, base);
	const float crown = Math::clamp(bb.size.y * 0.17f, 8.0f, 20.0f);
	fill_all(open_crown(Vector2(5.0f, crown)), base.lerp(pal.light, 0.75f));

	// streaks: rain carries dark lichen, rust and salts down the face
	const int n_streaks = bb.size.y < 44.0f ? 0 : rng->randi_range(1, 2 + (int)(bb.size.x / 60.0f));
	for (int s = 0; s < n_streaks; s++) {
		const float x = bb.position.x + rng->randf_range(0.12f, 0.88f) * bb.size.x;
		const float w = rng->randf_range(4.0f, 13.0f), y = bb.position.y + crown * rng->randf_range(0.5f, 1.3f);
		const float len = bb.size.y * rng->randf_range(0.35f, 0.85f), lean = rng->randf_range(-4.0f, 4.0f);
		PackedVector2Array st;
		st.push_back(Vector2(x - w * 0.3f, y));
		st.push_back(Vector2(x + w * 0.3f, y - 2.0f));
		st.push_back(Vector2(x + w * 0.5f + lean * 0.3f, y + len * 0.3f));
		st.push_back(Vector2(x + w * 0.3f + lean * 0.7f, y + len * 0.7f));
		st.push_back(Vector2(x + lean, y + len));
		st.push_back(Vector2(x - w * 0.35f + lean * 0.6f, y + len * 0.6f));
		st.push_back(Vector2(x - w * 0.5f + lean * 0.2f, y + len * 0.2f));
		const float u = rng->randf();
		fill_all(geo->intersect_polygons(st, p), u < 0.55f ? Color(pal.joint, 0.2f) : u < 0.8f ? Color(0.66f, 0.38f, 0.20f, 0.22f) : Color(pal.light, 0.4f));
	}

	const float d = Math::clamp(Math::min(bb.size.x, bb.size.y) * 0.13f, 5.0f, 13.0f);
	fill_all(geo->clip_polygons(p, moved(p, Vector2(-d, -d * 0.9f))), Color(pal.shade, 0.9f));
	fill_all(open_crown(Vector2(2.0f, 3.5f)), pal.light);
	for (const Block *u : above) {
		fill_all(geo->intersect_polygons(moved(u->poly, Vector2(5.0f, 11.0f)), p), Color(0.16f, 0.12f, 0.09f, 0.42f));
	}

	if (bb.size.y > 60.0f && rng->randf() < 0.35f) { // a joint just opening, from the foot up
		Vector2 a(bb.position.x + rng->randf_range(0.25f, 0.75f) * bb.size.x, bb.get_end().y - 5.0f);
		PackedVector2Array cr;
		for (int i = 0; i < 5; i++) {
			if (geo->is_point_in_polygon(a, p)) {
				cr.push_back(a);
			}
			a += Vector2(rng->randf_range(-6.0f, 6.0f), -bb.size.y * rng->randf_range(0.07f, 0.13f));
		}
		line(cr, Color(pal.joint, 0.75f), 1.8f, false);
	}
	const int n_sp = (int)(bb.size.x * bb.size.y / 330.0f);
	for (int i = 0; i < n_sp; i++) {
		Vector2 q(bb.position.x + rng->randf() * bb.size.x, bb.position.y + rng->randf() * bb.size.y);
		if (!geo->is_point_in_polygon(q, p)) {
			continue;
		}
		float u = rng->randf();
		dot(q, rng->randf_range(0.8f, 1.7f), u < 0.5f ? Color(0.33f, 0.28f, 0.24f, 0.3f) : u < 0.8f ? Color(0.92f, 0.87f, 0.78f, 0.35f) : Color(0.78f, 0.52f, 0.40f, 0.35f));
	}
	for (int l = rng->randi_range(-1, 2); l > 0; l--) {
		Vector2 q(bb.position.x + rng->randf_range(0.15f, 0.85f) * bb.size.x, bb.position.y + rng->randf_range(0.12f, 0.5f) * bb.size.y);
		float u = rng->randf();
		Color c = u < 0.45f ? pal.lichen1 : u < 0.75f ? pal.lichen2 : pal.lichen3;
		float r = rng->randf_range(3.0f, 6.5f);
		PackedVector2Array bl;
		float ph = rng->randf_range(0.0f, 6.28f);
		for (int i = 0; i < 9; i++) {
			float a = i * 6.2831853f / 9.0f;
			float rr = r * (0.75f + 0.35f * std::sin(a * 3.0f + ph));
			bl.push_back(q + Vector2(std::cos(a) * rr * 1.3f, std::sin(a) * rr * 0.8f));
		}
		fill_all(geo->intersect_polygons(bl, p), c);
	}
	line(p, pal.joint, 2.0f, true);
}

void RockArt::build(const std::vector<std::string> &p_rows, int T, int p_forest_col, uint32_t p_seed) {
	shapes.clear();
	art.clear();
	plants.clear();
	Geometry2D *geo = Geometry2D::get_singleton();
	const int H = (int)p_rows.size();
	int W = 0;
	for (const std::string &r : p_rows) {
		W = Math::max(W, (int)r.size());
	}
	auto at = [&](int x, int y) -> char {
		if (y < 0 || y >= H || x < 0 || x >= (int)p_rows[y].size()) {
			return '.';
		}
		return p_rows[y][x];
	};
	auto ground_y = [&](int col) -> float { // top of the first soil or rock in the column
		for (int r = 0; r < H; r++) {
			char c = at(col, r);
			if (c == '#' || c == 'g') {
				return r * (float)T;
			}
		}
		return H * (float)T;
	};
	auto soil_y = [&](int col) -> float { // top of the soil (under any rock)
		for (int r = 0; r < H; r++) {
			if (at(col, r) == '#') {
				return r * (float)T;
			}
		}
		return H * (float)T;
	};
	Ref<RandomNumberGenerator> rng;
	rng.instantiate();
	rng->set_seed(p_seed);

	const Color OUTLINE(0.169f, 0.133f, 0.086f);
	std::vector<std::vector<int>> region(H, std::vector<int>(W, -1));
	int n_regions = 0;
	for (int y0 = 0; y0 < H; y0++) {
		for (int x0 = 0; x0 < W; x0++) {
			if (at(x0, y0) != 'g' || region[y0][x0] >= 0) {
				continue;
			}
			// --- one outcrop: flood fill its cells ---
			const int id = n_regions++;
			std::vector<Vector2i> cells, stack = { Vector2i(x0, y0) };
			region[y0][x0] = id;
			int cmin = x0, cmax = x0;
			while (!stack.empty()) {
				Vector2i c = stack.back();
				stack.pop_back();
				cells.push_back(c);
				cmin = Math::min(cmin, c.x);
				cmax = Math::max(cmax, c.x);
				const Vector2i nb[4] = { Vector2i(1, 0), Vector2i(-1, 0), Vector2i(0, 1), Vector2i(0, -1) };
				for (const Vector2i &d : nb) {
					Vector2i q = c + d;
					if (at(q.x, q.y) == 'g' && region[q.y][q.x] < 0) {
						region[q.y][q.x] = id;
						stack.push_back(q);
					}
				}
			}
			const bool forest = x0 >= p_forest_col;

			// --- the solid rock: the cells, run on down into the soil (and cut
			// off at its surface when drawn, so the rock comes out of the ground) ---
			const float BURIED = 40.0f;
			std::vector<PackedVector2Array> parts;
			std::map<int, float> top_y; // per column: the walking surface
			for (const Vector2i &c : cells) {
				float x = c.x * (float)T, y = c.y * (float)T, w = (float)T, h = (float)T;
				if (at(c.x, c.y + 1) == '#') {
					h += BURIED;
				}
				parts.push_back(rect(x - 1.0f, y, w + 2.0f, h + 1.0f));
				auto it = top_y.find(c.x);
				if (it == top_y.end() || y < it->second) {
					top_y[c.x] = y;
				}
			}
			std::vector<PackedVector2Array> merged = merge_all(parts);
			PackedVector2Array mass;
			for (const PackedVector2Array &m : merged) {
				if (area(m) > area(mass)) {
					mass = m;
				}
			}
			auto surface_at = [&](float x) {
				auto it = top_y.find((int)Math::floor(x / T));
				return it == top_y.end() ? -1e9f : it->second;
			};

			// --- the profile behind it, hiding the grid: from every walking
			// surface the rock falls away no steeper than SLOPE, so step
			// corners fill and the sides become flanks running down to the
			// ground. Drawn behind the baboon, as rock further back. ---
			const float SLOPE = 1.5f, DX = 4.0f;
			const float px0 = (cmin - 4) * (float)T, px1 = (cmax + 5) * (float)T;
			const int N = (int)((px1 - px0) / DX) + 1;
			std::vector<float> xs(N), gy(N), sv(N), v(N);
			// over the outcrop it domes up above the walking surface: boulders
			// piled further back, highest toward the middle
			const float rx0 = cmin * (float)T, rx1 = (cmax + 1) * (float)T;
			const float dome = Math::min(115.0f, 0.2f * (rx1 - rx0));
			const float dph1 = rng->randf_range(0.0f, 6.28f), dph2 = rng->randf_range(0.0f, 6.28f);
			for (int i = 0; i < N; i++) {
				xs[i] = px0 + i * DX;
				int col = (int)Math::floor(xs[i] / T);
				gy[i] = ground_y(col);
				auto it = top_y.find(col);
				sv[i] = it == top_y.end() ? 1e9f : it->second;
				v[i] = sv[i];
				if (sv[i] < 1e8f) {
					float u = Math::clamp((xs[i] - rx0) / (rx1 - rx0), 0.0f, 1.0f);
					float lump = 0.78f + 0.22f * std::sin(xs[i] * 0.017f + dph1) * std::sin(xs[i] * 0.031f + dph2);
					v[i] -= dome * std::pow(std::sin(3.14159265f * u), 0.7f) * lump;
				}
			}
			for (int i = 1; i < N; i++) {
				v[i] = Math::min(v[i], v[i - 1] + SLOPE * DX);
			}
			for (int i = N - 2; i >= 0; i--) {
				v[i] = Math::min(v[i], v[i + 1] + SLOPE * DX);
			}
			// a lumpy, rounded profile rather than straight ramps
			const float ph1 = rng->randf_range(0.0f, 6.28f), ph2 = rng->randf_range(0.0f, 6.28f);
			for (int i = 0; i < N; i++) {
				if (v[i] < sv[i] - 1.0f) {
					v[i] += 10.0f * std::sin(xs[i] * 0.021f + ph1) + 6.0f * std::sin(xs[i] * 0.053f + ph2) - 6.0f;
				}
			}
			std::vector<float> vs = v;
			for (int i = 0; i < N; i++) {
				float s = 0.0f;
				int n = 0;
				for (int k = -3; k <= 3; k++) {
					int j = Math::clamp(i + k, 0, N - 1);
					s += v[j];
					n++;
				}
				vs[i] = Math::min(s / n, gy[i]);
			}
			// a flank stops at a river bank rather than running down into the pit
			for (int side = -1; side <= 1; side += 2) {
				const int edge = side < 0 ? cmin : cmax;
				const float foot = soil_y(edge);
				bool pit = false;
				for (int c = edge + side; c >= cmin - 4 && c <= cmax + 5; c += side) {
					pit = pit || soil_y(c) > foot + 1.0f;
					for (int i = 0; pit && i < N; i++) {
						if ((int)Math::floor(xs[i] / T) == c) {
							vs[i] = gy[i];
						}
					}
				}
			}
			// the flank outline: the profile where it stands above the ground
			int i0 = -1, i1 = -1;
			for (int i = 0; i < N; i++) {
				if (vs[i] < gy[i] - 2.0f) {
					if (i0 < 0) {
						i0 = i;
					}
					i1 = i;
				}
			}
			PackedVector2Array flank;
			if (i0 >= 0) {
				for (int i = i0; i <= i1; i++) {
					flank.push_back(Vector2(xs[i], vs[i]));
				}
				for (int i = i1; i >= i0; i--) {
					flank.push_back(Vector2(xs[i], gy[i] + BURIED));
				}
			}
			flank = flank.size() >= 3 ? largest(geo->merge_polygons(simplified(flank, 4.0f), mass)) : mass;

			Palette front;
			front.base = forest ? Color(0.56f, 0.53f, 0.47f) : Color(0.69f, 0.62f, 0.54f);
			front.warm = forest ? Color(0.58f, 0.52f, 0.46f) : Color(0.74f, 0.62f, 0.54f);
			front.cool = forest ? Color(0.52f, 0.52f, 0.48f) : Color(0.64f, 0.61f, 0.56f);
			front.shade = forest ? Color(0.43f, 0.41f, 0.37f) : Color(0.55f, 0.49f, 0.43f);
			front.light = forest ? Color(0.68f, 0.66f, 0.58f) : Color(0.82f, 0.77f, 0.68f);
			front.joint = forest ? Color(0.22f, 0.20f, 0.16f) : Color(0.31f, 0.26f, 0.21f);
			front.lichen1 = forest ? Color(0.37f, 0.49f, 0.20f, 0.85f) : Color(0.82f, 0.54f, 0.23f, 0.8f);
			front.lichen2 = forest ? Color(0.49f, 0.60f, 0.27f, 0.8f) : Color(0.70f, 0.69f, 0.43f, 0.7f);
			front.lichen3 = forest ? Color(0.30f, 0.42f, 0.18f, 0.8f) : Color(0.76f, 0.78f, 0.68f, 0.75f);
			// further back: darker, a touch hazier
			const Color haze(0.92f, 0.82f, 0.64f);
			auto back_c = [&](const Color &c) { return Color(c.r * 0.8f, c.g * 0.8f, c.b * 0.8f, c.a).lerp(Color(haze, c.a), 0.12f); };
			Palette back = front;
			back.base = back_c(front.base);
			back.warm = back_c(front.warm);
			back.cool = back_c(front.cool);
			back.shade = back_c(front.shade);
			back.light = back_c(front.light);
			const Color crevice = forest ? Color(0.20f, 0.19f, 0.15f) : Color(0.27f, 0.23f, 0.19f);

			// everything above the soil's surface
			PackedVector2Array open_air;
			for (int i = 0; i < N; i++) {
				open_air.push_back(Vector2(xs[i], soil_y((int)Math::floor(xs[i] / T)) + 6.0f));
			}
			open_air.push_back(Vector2(px1 + DX, -4000.0f));
			open_air.push_back(Vector2(px0, -4000.0f));

			// One smooth warp for the whole outcrop bends the joints, and
			// neighbours alike, so they still fit. It fades out toward the
			// walking surfaces, which stay level.
			float wp[4];
			for (float &w : wp) {
				w = rng->randf_range(0.0f, 6.28f);
			}
			auto warp = [&](const Vector2 &q) {
				const float up = Math::clamp(std::abs(q.y - surface_at(q.x)) / 45.0f, 0.12f, 1.0f);
				return q + Vector2(4.5f * std::sin(q.y * 0.041f + q.x * 0.012f + wp[0]) + 2.5f * std::sin(q.y * 0.093f - q.x * 0.027f + wp[1]),
								   up * (4.5f * std::sin(q.x * 0.036f + q.y * 0.011f + wp[2]) + 2.5f * std::sin(q.x * 0.083f - q.y * 0.023f + wp[3])));
			};
			auto finish = [&](const std::vector<PackedVector2Array> &blocks, float amount) {
				std::vector<Block> out;
				for (const PackedVector2Array &q : blocks) {
					PackedVector2Array p = weathered(rng.ptr(), q, amount, surface_at);
					for (int i = 0; i < p.size(); i++) {
						p.set(i, warp(p[i]));
					}
					p = largest(geo->intersect_polygons(p, open_air));
					if (area(p) < 260.0f || !drawable(p)) {
						continue;
					}
					const Rect2 box = bounds_of(p);
					out.push_back({ p, box, std::abs(box.position.y - surface_at(box.get_center().x)) < 14.0f });
				}
				return out;
			};
			auto draw_layer = [&](const std::vector<Block> &blocks, const Palette &pal) {
				for (const Block &b : blocks) {
					line(b.poly, OUTLINE, 6.0f, true);
				}
				for (const Block &b : blocks) {
					paint(b, blocks, pal, rng.ptr());
				}
			};

			// --- tors ('K' on the rock): stacks of two or three blocks, each
			// lying on the bed the one below ends at, standing up from behind
			// the mound's crest ---
			for (const Vector2i &c : cells) {
				if (at(c.x, c.y - 1) != 'K') {
					continue;
				}
				const float x = (c.x + 0.5f) * T;
				const int i = Math::clamp((int)((x - px0) / DX), 0, N - 1);
				float y = vs[i] + 34.0f, half = rng->randf_range(80.0f, 108.0f), cx = x, slope = rng->randf_range(-0.06f, 0.06f);
				std::vector<PackedVector2Array> stack_blocks;
				const int n = rng->randi_range(2, 3);
				for (int k = 0; k < n; k++) {
					const float h = (k == 0 ? 116.0f : k == 1 ? 84.0f : 60.0f) * rng->randf_range(0.88f, 1.12f);
					const float next = rng->randf_range(-0.12f, 0.12f), top = half * rng->randf_range(0.8f, 0.94f);
					PackedVector2Array q;
					q.push_back(Vector2(cx - half, y - slope * half));
					q.push_back(Vector2(cx - top, y - h - next * top));
					q.push_back(Vector2(cx + top, y - h + next * top));
					q.push_back(Vector2(cx + half, y + slope * half));
					if (k == 0) { // the lowest is often split down the middle
						for (const PackedVector2Array &part : cut(q, Vector2(cx + rng->randf_range(-0.3f, 0.3f) * half, y - h * 0.5f), Vector2(rng->randf_range(-0.2f, 0.2f), 1.0f))) {
							stack_blocks.push_back(part);
						}
					} else {
						stack_blocks.push_back(q);
					}
					y -= h;
					slope = next;
					const float under = top;
					half = under * rng->randf_range(0.62f, 0.98f);
					cx += rng->randf_range(-1.0f, 1.0f) * (under - half * 0.75f) * 0.6f; // its middle stays well over the one below
				}
				draw_layer(finish(stack_blocks, 0.8f), back);
			}

			// --- the mound behind ---
			std::vector<Block> bb;
			{
				std::vector<PackedVector2Array> blocks, seen;
				split(rng.ptr(), flank, { 150.0f, 330.0f, 110.0f, 220.0f }, blocks);
				for (const PackedVector2Array &q : blocks) {
					float a = 0.0f;
					TypedArray<PackedVector2Array> vis = geo->clip_polygons(q, mass);
					for (int i = 0; i < vis.size(); i++) {
						a += area(vis[i]);
					}
					if (a > 200.0f) {
						seen.push_back(q);
					}
				}
				bb = finish(seen, 1.0f);
				PackedVector2Array plug = largest(geo->intersect_polygons(rounded(offset(flank, -9.0f), 30.0f), open_air));
				fill(plug, crevice);
				draw_layer(bb, back);
			}

			// --- the solid rock in front, its crowns on the walking surfaces ---
			std::vector<Block> fb;
			{
				// a step up is always a joint, running down from the step's corner
				std::vector<PackedVector2Array> pieces = { mass };
				for (int c = cmin; c < cmax; c++) {
					if (top_y.count(c) && top_y.count(c + 1) && top_y[c] != top_y[c + 1]) {
						std::vector<PackedVector2Array> next;
						for (const PackedVector2Array &q : pieces) {
							for (const PackedVector2Array &part : cut(q, Vector2((c + 1) * (float)T, 0.0f), Vector2(0.0f, 1.0f))) {
								next.push_back(part);
							}
						}
						pieces = next;
					}
				}
				std::vector<PackedVector2Array> blocks;
				for (const PackedVector2Array &q : pieces) {
					split(rng.ptr(), simplified(q, 1.5f), { 190.0f, 430.0f, 150.0f, 330.0f }, blocks);
				}
				fb = finish(blocks, 1.0f);
				// the mound is darkest where the rock in front meets it
				for (const Block &f : fb) {
					const PackedVector2Array near = offset(f.poly, 12.0f);
					for (const Block &b : bb) {
						if (!b.box.grow(14.0f).intersects(f.box)) {
							continue;
						}
						TypedArray<PackedVector2Array> in = geo->intersect_polygons(near, b.poly);
						for (int i = 0; i < in.size(); i++) {
							fill(in[i], Color(0.16f, 0.12f, 0.09f, 0.32f));
						}
					}
				}
				fill(largest(geo->intersect_polygons(rounded(offset(mass, -8.0f), 24.0f), open_air)), crevice);
				draw_layer(fb, front);
			}

			// --- plants, as on real kopjes: thicket at the foot of the flanks,
			// something in each step's corner, tufts and aloes in the cracks ---
			if (i0 >= 0) {
				// the feet of the flanks
				for (int side = -1; side <= 1; side += 2) {
					const int fi = side < 0 ? i0 : i1;
					const float fx = xs[fi], fyy = gy[fi];
					const float in = -side; // toward the rock
					if (soil_y((int)Math::floor(fx / T)) > fyy + 1.0f) {
						continue; // it ends in a cliff, not a slope: nothing gathers there
					}
					if (rng->randf() < 0.55f) {
						plants.push_back({ Vector2(fx + in * rng->randf_range(40.0f, 90.0f), fyy + 4.0f), PLANT_EUPHORBIA, rng->randf_range(0.7f, 0.95f), rng->randf() < 0.5f });
					}
					plants.push_back({ Vector2(fx + in * rng->randf_range(10.0f, 40.0f), fyy + 6.0f), PLANT_BUSH, rng->randf_range(0.55f, 0.8f), rng->randf() < 0.5f });
					plants.push_back({ Vector2(fx + in * rng->randf_range(50.0f, 80.0f), fyy + 6.0f), PLANT_BUSH, rng->randf_range(0.45f, 0.65f), rng->randf() < 0.5f });
					for (int g = 0; g < 3; g++) {
						plants.push_back({ Vector2(fx + in * rng->randf_range(-30.0f, 110.0f), fyy + 8.0f), PLANT_GRASS, rng->randf_range(0.6f, 1.0f), rng->randf() < 0.5f });
					}
				}
				// grass grows up around the whole foot of the rock
				for (float x = xs[i0] + rng->randf_range(10.0f, 40.0f); x < xs[i1] - 10.0f; x += rng->randf_range(30.0f, 120.0f)) {
					plants.push_back({ Vector2(x, soil_y((int)Math::floor(x / T)) + 8.0f), PLANT_GRASS, rng->randf_range(0.6f, 1.05f), rng->randf() < 0.5f });
				}
				// step corners: on the lower side of every step up, against its face
				for (int i = i0; i < i1; i++) {
					if (sv[i] > 1e8f || sv[i + 1] > 1e8f || std::abs(sv[i] - sv[i + 1]) < 1.0f) {
						continue;
					}
					const bool up_right = sv[i + 1] < sv[i];
					const float lower = Math::max(sv[i], sv[i + 1]);
					const float cx = up_right ? xs[i] - 24.0f : xs[i + 1] + 24.0f;
					const float dir = up_right ? -1.0f : 1.0f;
					plants.push_back({ Vector2(cx, lower + 6.0f), rng->randf() < 0.5f ? PLANT_BUSH : PLANT_ALOE, rng->randf_range(0.45f, 0.65f), rng->randf() < 0.5f });
					plants.push_back({ Vector2(cx + dir * 34.0f, lower + 8.0f), PLANT_GRASS, rng->randf_range(0.6f, 0.9f), rng->randf() < 0.5f });
				}
				// on the flanks' slopes, rooted in cracks
				for (float x = xs[i0] + 40.0f; x < xs[i1] - 40.0f; x += rng->randf_range(90.0f, 170.0f)) {
					int i = Math::clamp((int)((x - px0) / DX), 0, N - 1);
					if (sv[i] < 1e8f && vs[i] > sv[i] - 30.0f) {
						continue; // a walking surface: that's the crevices' job
					}
					plants.push_back({ Vector2(x, vs[i] + 10.0f), rng->randf() < 0.35f ? PLANT_ALOE_SMALL : PLANT_GRASS, rng->randf_range(0.45f, 0.75f), rng->randf() < 0.5f });
				}
			}
			// cracks between the crowns on top
			{
				std::vector<const Block *> tops;
				for (const Block &b : fb) {
					if (b.on_top) {
						tops.push_back(&b);
					}
				}
				std::sort(tops.begin(), tops.end(), [](const Block *a, const Block *b) { return a->box.get_center().x < b->box.get_center().x; });
				for (size_t k = 0; k + 1 < tops.size(); k++) {
					const float jx = (tops[k]->box.get_end().x + tops[k + 1]->box.position.x) * 0.5f;
					const float sy = surface_at(jx);
					if (sy < -1e8f || rng->randf() > 0.7f) {
						continue;
					}
					float u = rng->randf();
					plants.push_back({ Vector2(jx, sy + 8.0f), u < 0.25f ? PLANT_ALOE_SMALL : PLANT_GRASS, rng->randf_range(0.5f, 0.8f), rng->randf() < 0.5f });
				}
			}
		}
	}
	bake();
	queue_redraw();
}

// All the shapes into one mesh.
void RockArt::bake() {
	CanvasMesh m;
	for (const Shape &s : shapes) {
		if (s.pts.size() == 1) {
			m.circle(s.pts[0], s.width, s.color, false);
		} else if (s.width <= 0.0f) {
			m.polygon(s.pts, s.color);
		} else {
			m.line(s.pts, s.color, s.width, s.closed);
		}
	}
	shapes.clear();
	const Ref<ArrayMesh> mesh = m.build();
	if (mesh.is_valid()) {
		art.push_back(mesh);
	}
}

void RockArt::_draw() {
	for (const Ref<ArrayMesh> &a : art) {
		draw_mesh(a, Ref<Texture2D>());
	}
}
