#include "water.h"
#include "rig_util.h"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/packed_color_array.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>

#include <cmath>

using namespace godot;

namespace {
// a slow, silty savannah river: olive brown, darker with depth
const Color DEEP(0.20f, 0.19f, 0.10f, 0.86f);
const Color MID(0.33f, 0.31f, 0.17f, 0.70f);
const Color TOP(0.46f, 0.44f, 0.27f, 0.58f);
const Color SHINE(0.86f, 0.84f, 0.66f, 0.75f);
const Color FOAM(0.93f, 0.92f, 0.82f, 0.9f);
constexpr float STEP = 8.0f;      // wave line sample spacing
constexpr float RIPPLE_LIFE = 1.6f;
constexpr float RIPPLE_SPEED = 70.0f;
} // namespace

float WaterFx::rnd() {
	seed = seed * 1664525u + 1013904223u;
	return (seed >> 8) / 16777216.0f;
}

void WaterFx::add_span(float x0, float x1, float surface, float bottom) {
	spans.push_back({ x0, x1, surface, bottom });
	queue_redraw();
}

void WaterFx::splash(float x, float strength) {
	const Span *sp = nullptr;
	for (const Span &s : spans) {
		if (x >= s.x0 - 40.0f && x <= s.x1 + 40.0f) {
			sp = &s;
		}
	}
	if (!sp || strength <= 0.0f) {
		return;
	}
	x = Math::clamp(x, sp->x0 + 4.0f, sp->x1 - 4.0f);
	ripples.push_back({ x, sp->y, 0.0f, Math::min(strength, 1.5f), sp->x0, sp->x1 });
	if (ripples.size() > 24) {
		ripples.erase(ripples.begin());
	}
	const int n = strength > 0.3f ? (int)(strength * 16.0f) : 0; // ripples only when gentle
	for (int i = 0; i < n && drops.size() < 160; i++) {
		float a = Math::deg_to_rad(-90.0f + (rnd() - 0.5f) * 110.0f);
		float sp_ = (180.0f + rnd() * 320.0f) * Math::min(strength, 1.3f);
		drops.push_back({ Vector2(x + (rnd() - 0.5f) * 60.0f, sp->y - 2.0f), Vector2(std::cos(a), std::sin(a)) * sp_,
				0.4f + rnd() * 0.6f, 2.0f + rnd() * 2.8f });
	}
}

float WaterFx::wave_y(const Span &s, float x) const {
	float y = s.y + 2.0f * std::sin(x * 0.045f + time * 1.7f) + 1.2f * std::sin(x * 0.11f - time * 2.3f);
	for (const Ripple &r : ripples) {
		if (std::abs(r.y - s.y) > 1.0f) {
			continue;
		}
		const float d = std::abs(x - r.x);
		const float front = r.t * RIPPLE_SPEED + 6.0f;
		if (d > front + 30.0f) {
			continue;
		}
		const float fade = 1.0f - r.t / RIPPLE_LIFE;
		const float env = Math::clamp(1.0f - (front - d) / 60.0f, 0.0f, 1.0f) * Math::clamp((front + 30.0f - d) / 30.0f, 0.0f, 1.0f);
		y += r.strength * 6.0f * fade * fade * env * std::sin((d - front) * 0.25f);
	}
	return y;
}

void WaterFx::_process(double p_delta) {
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	const float dt = (float)p_delta;
	time += dt;
	for (size_t i = 0; i < ripples.size();) {
		ripples[i].t += dt;
		if (ripples[i].t > RIPPLE_LIFE) {
			ripples.erase(ripples.begin() + i);
		} else {
			i++;
		}
	}
	for (size_t i = 0; i < drops.size();) {
		Drop &d = drops[i];
		d.v.y += 1500.0f * dt;
		d.p += d.v * dt;
		d.life -= dt;
		bool gone = d.life <= 0.0f;
		if (d.v.y > 0.0f) { // falling back in
			for (const Span &s : spans) {
				if (d.p.x >= s.x0 && d.p.x <= s.x1 && d.p.y > s.y) {
					gone = true;
				}
			}
		}
		if (gone) {
			drops[i] = drops.back();
			drops.pop_back();
		} else {
			i++;
		}
	}
	queue_redraw();
}

void WaterFx::_draw() {
	const Rect2 view = rig::view_rect(this, 120.0f);
	for (const Span &s : spans) {
		if (s.x1 < view.position.x || s.x0 > view.get_end().x) {
			continue;
		}
		// wavy surface line
		PackedVector2Array top;
		const int n = Math::max(2, (int)std::ceil((s.x1 - s.x0) / STEP) + 1);
		for (int i = 0; i < n; i++) {
			float x = Math::min(s.x1, s.x0 + i * STEP);
			top.push_back(Vector2(x, wave_y(s, x)));
		}
		// body: a gradient from the surface band down into the murk
		const float band = 26.0f, mid = 120.0f;
		{
			PackedVector2Array poly = top;
			poly.push_back(Vector2(s.x1, s.y + band));
			poly.push_back(Vector2(s.x0, s.y + band));
			PackedColorArray cols;
			for (int i = 0; i < n; i++) {
				cols.push_back(TOP);
			}
			cols.push_back(MID);
			cols.push_back(MID);
			draw_polygon(poly, cols);
		}
		{
			PackedVector2Array poly;
			poly.push_back(Vector2(s.x0, s.y + band));
			poly.push_back(Vector2(s.x1, s.y + band));
			poly.push_back(Vector2(s.x1, s.y + mid));
			poly.push_back(Vector2(s.x0, s.y + mid));
			draw_polygon(poly, PackedColorArray({ MID, MID, DEEP, DEEP }));
			PackedVector2Array deep;
			deep.push_back(Vector2(s.x0, s.y + mid));
			deep.push_back(Vector2(s.x1, s.y + mid));
			deep.push_back(Vector2(s.x1, s.bottom));
			deep.push_back(Vector2(s.x0, s.bottom));
			draw_polygon(deep, PackedColorArray({ DEEP, DEEP, DEEP, DEEP }));
		}
		// a few slow glints drifting just under the surface
		for (int k = 0; k < (int)((s.x1 - s.x0) / 70.0f); k++) {
			float ph = time * 0.35f + k * 1.7f;
			float u = ph - std::floor(ph);
			float x = s.x0 + 20.0f + std::fmod(k * 83.0f + time * 9.0f, Math::max(1.0f, s.x1 - s.x0 - 40.0f));
			float a = std::sin(u * (float)Math::PI);
			Color c = SHINE;
			c.a *= 0.35f * a;
			float y = wave_y(s, x) + 9.0f + (k % 3) * 5.0f;
			draw_line(Vector2(x - 10.0f, y), Vector2(x + 10.0f, y), c, 2.0f);
		}
		// the surface itself: a bright line
		draw_polyline(top, SHINE, 2.5f, true);
	}
	// ripples: rings spreading on the surface, seen at a shallow angle
	for (const Ripple &r : ripples) {
		const float fade = 1.0f - r.t / RIPPLE_LIFE;
		const float rad = r.t * RIPPLE_SPEED + 6.0f;
		Color c = FOAM;
		c.a *= fade * Math::min(1.0f, r.strength * 1.5f) * 0.8f;
		for (int ring = 0; ring < 2; ring++) {
			float rr = rad * (ring ? 0.6f : 1.0f);
			PackedVector2Array pts;
			for (int i = 0; i <= 24; i++) {
				float a = (float)Math::PI * 2.0f * i / 24.0f;
				pts.push_back(Vector2(Math::clamp(r.x + std::cos(a) * rr, r.x0, r.x1), r.y + 3.0f + std::sin(a) * rr * 0.14f));
			}
			draw_polyline(pts, c, ring ? 1.5f : 2.0f, true);
		}
	}
	for (const Drop &d : drops) {
		Color c = FOAM;
		c.a *= Math::min(1.0f, d.life * 3.0f);
		draw_circle(d.p, d.r, c);
	}
}
