#include "rock_python.h"
#include "baboon.h"
#include "level.h"
#include "python_rig.h"
#include "rig_util.h"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/geometry2d.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <cmath>

using namespace godot;
using namespace godot::rig;

namespace {

// Smoothly interpolated keyframes (u, value), u ascending.
float keys(float u, std::initializer_list<Vector2> ks) {
	const Vector2 *k = ks.begin();
	const int n = (int)ks.size();
	if (u <= k[0].x) {
		return k[0].y;
	}
	for (int i = 0; i < n - 1; i++) {
		if (u <= k[i + 1].x) {
			return lerpf(k[i].y, k[i + 1].y, smooth01((u - k[i].x) / (k[i + 1].x - k[i].x)));
		}
	}
	return k[n - 1].y;
}

// Open Catmull-Rom through pts, resampled to (about) even steps.
std::vector<Vector2> spline(const std::vector<Vector2> &pts, float step) {
	std::vector<Vector2> dense;
	const int n = (int)pts.size();
	for (int i = 0; i < n - 1; i++) {
		Vector2 p0 = pts[Math::max(i - 1, 0)], p1 = pts[i], p2 = pts[i + 1], p3 = pts[Math::min(i + 2, n - 1)];
		for (int k = 0; k < 8; k++) {
			float t = k / 8.0f, t2 = t * t, t3 = t2 * t;
			dense.push_back((p1 * 2.0f + (p2 - p0) * t + (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * t2 + (p1 * 3.0f - p0 - p2 * 3.0f + p3) * t3) * 0.5f);
		}
	}
	dense.push_back(pts[n - 1]);
	std::vector<Vector2> out{ dense[0] };
	float carry = 0.0f;
	for (size_t i = 1; i < dense.size(); i++) {
		Vector2 a = dense[i - 1], b = dense[i];
		float l = a.distance_to(b);
		while (carry + l >= step && l > 0.0f) {
			float w = (step - carry) / l;
			a = a.lerp(b, w);
			out.push_back(a);
			l = a.distance_to(b);
			carry = 0.0f;
		}
		carry += l;
	}
	if (out.back().distance_to(pts[n - 1]) > step * 0.3f) {
		out.push_back(pts[n - 1]);
	} else {
		out.back() = pts[n - 1];
	}
	return out;
}

float wrap_aim(float a) {
	// angles measured from forward; up-and-over-the-back is the way round
	if (a > 1.7f) {
		a -= TAU;
	}
	return Math::clamp(a, -3.4f, 1.3f);
}

} // namespace

void RockPython::_ready() {
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	// lie up on the bough nearest the marker, the body draped off its nearer end
	const Vector2 p = get_position();
	const TreePlatform *best = nullptr;
	float best_d = 1e18f;
	if (level) {
		for (const TreePlatform &q : level->get_tree_platforms()) {
			const float dx = Math::max(0.0f, Math::max(q.x0 - p.x, p.x - q.x1));
			const float dy = q.y - p.y;
			float d = dx * dx + dy * dy;
			if (q.x1 - q.x0 < 150.0f) {
				d += 200.0f * 200.0f; // too short to lie along: only if nothing else is near
			}
			if (d < best_d) {
				best_d = d;
				best = &q;
			}
		}
	}
	if (best) {
		const bool left_end = std::abs(p.x - best->x0) < std::abs(p.x - best->x1);
		facing = left_end ? 1 : -1;
		const float end = left_end ? best->x0 : best->x1;
		drape_d = Math::clamp(best->x1 - best->x0 - NECK - HEAD_LEN - 8.0f, 12.0f, 90.0f);
		bough_y = best->y;
		bough_x0 = best->x0;
		bough_x1 = best->x1;
		species = level->tree_species(best->tree);
		set_position(Vector2(end + facing * drape_d, best->y));
	} else {
		UtilityFunctions::push_warning("RockPython: no tree bough near ", p);
		bough_y = p.y;
	}
	tongue_wait = 1.0f + std::abs(std::sin(p.x * 0.013f)) * 2.0f;
	build_drape();
	pose_neck();
	rig = memnew(PythonRig);
	rig->set_name("Rig");
	add_child(rig);
	rig->set_body(this);
}

// ---------------------------------------------------------------- body

// The draped body: along the bough top to its end, over it, down in a hanging
// loop and back up, the tail tucked round under the bough. The loop shifts
// slowly now and then (a coil settling).
void RockPython::build_drape() {
	const float d = drape_d, r = BODY_R;
	// slow sway, and every so often a bigger shift of the loop
	const float shift = std::sin(t * 0.55f) * 5.0f + 9.0f * smoothstep(0.7f, 1.0f, std::sin(t * 0.21f + 1.3f));
	const Vector2 sw(shift, 0.6f * std::sin(t * 0.43f) * 4.0f + std::abs(shift) * 0.3f);
	std::vector<Vector2> k{
		Vector2(-d + 38.0f, 24.0f),
		Vector2(-d + 50.0f, 62.0f),
		Vector2(-d + 34.0f, 112.0f) + sw * 0.6f,
		Vector2(-d + 2.0f, 134.0f) + sw,
		Vector2(-d - 30.0f, 110.0f) + sw * 0.6f,
		Vector2(-d - 36.0f, 54.0f),
		Vector2(-d - 18.0f, 0.0f - r * 0.3f),
		Vector2(-d + 8.0f, -r),
	};
	for (float x = -d + 30.0f; x < -4.0f; x += 26.0f) {
		k.push_back(Vector2(x, -r));
	}
	k.push_back(Vector2(0.0f, -r));
	drape = spline(k, 10.0f);
	back_len = 0.0f;
	for (size_t i = 1; i < drape.size(); i++) {
		back_len += drape[i].distance_to(drape[i - 1]);
	}
}

// Direction of the forebody at u (0 at the base .. 1 at the head): lying flat,
// or raised in the striking S (drawn tighter before a strike) with the head
// turned to `aim`.
float RockPython::neck_angle(float u) const {
	const float rest = -0.12f * smoothstep(0.8f, 1.0f, u) + 0.05f * smoothstep(0.0f, 0.3f, u) * (1.0f - smoothstep(0.6f, 0.9f, u)) + 0.03f * std::sin(t * 0.8f + u * 5.0f);
	const float s = keys(u, { Vector2(0.0f, 0.1f), Vector2(0.25f, -0.6f), Vector2(0.5f, -2.4f), Vector2(1.0f, 0.0f) }) * (1.0f + 0.28f * draw)
			+ aim * smoothstep(0.5f, 1.0f, u);
	return lerpf(rest, s, cock);
}

// The forebody from the angles; in a strike, blended (segment by segment) into
// the lunge.
void RockPython::pose_neck() {
	spine = drape;
	const bool lunging = ext > 0.0f && lunge.size() == (size_t)NECK_N + 1;
	Vector2 p = spine.back();
	Vector2 d(1.0f, 0.0f);
	for (int i = 0; i < NECK_N; i++) {
		float a = neck_angle((i + 0.5f) / NECK_N);
		if (lunging) {
			const float l = (lunge[i + 1] - lunge[i]).angle();
			a += std::remainder(l - a, TAU) * ext;
		}
		d = dir(a);
		p += d * SEG;
		spine.push_back(p);
	}
	head_dir = d;
	if (lunging) {
		// the head points along the line of the strike
		const Vector2 sd = (strike_to - strike_from).normalized();
		if (sd.length() > 0.5f) {
			head_dir = d.lerp(sd, ext).normalized();
		}
	}
}

// FABRIK: the head end of the forebody to `head` (or as near as it reaches),
// the base staying put, each segment keeping its length.
void RockPython::lunge_to(Vector2 head) {
	const int n = NECK_N;
	const Vector2 base = drape.back();
	for (int it = 0; it < 8; it++) {
		lunge[n] = head;
		for (int i = n - 1; i >= 0; i--) {
			Vector2 v = lunge[i] - lunge[i + 1];
			lunge[i] = lunge[i + 1] + (v.length() > 1e-4f ? v.normalized() : Vector2(-1.0f, 0.0f)) * SEG;
		}
		lunge[0] = base;
		for (int i = 1; i <= n; i++) {
			Vector2 v = lunge[i] - lunge[i - 1];
			lunge[i] = lunge[i - 1] + (v.length() > 1e-4f ? v.normalized() : Vector2(1.0f, 0.0f)) * SEG;
		}
	}
}

// ---------------------------------------------------------------- senses

Vector2 RockPython::chest() const {
	if (!target) {
		return Vector2(1e6f, 1e6f);
	}
	return to_local(target->get_position() + Vector2(0.0f, -45.0f));
}

Vector2 RockPython::jaw_world() const {
	return to_world(head_pos() + head_dir * HEAD_LEN * 0.65f);
}

// Did the jaws (just behind the snout), moving from `from` to `to` this step,
// pass within hit_radius of the baboon's body line?
bool RockPython::jaws_on_baboon(Vector2 from, Vector2 to) const {
	if (!target) {
		return false;
	}
	const Vector2 b = target->get_position() + Vector2(0.0f, -45.0f);
	for (int k = 0; k <= 6; k++) {
		const Vector2 jaw = from.lerp(to, k / 6.0f);
		const float dx = Math::max(0.0f, std::abs(jaw.x - b.x) - 24.0f);
		const float dy = jaw.y - b.y;
		if (dx * dx + dy * dy < hit_radius * hit_radius) {
			return true;
		}
	}
	return false;
}

// Fully out, the forebody lies straight along the strike: a baboon it passed
// through (nearer than the jaws' full reach) was bitten on the way.
bool RockPython::neck_through_baboon() const {
	if (!target || spine.size() < (size_t)NECK_N + 2) {
		return false;
	}
	// the front half of the forebody, and the head to the jaws
	std::vector<Vector2> line;
	for (size_t i = spine.size() - NECK_N / 2 - 1; i < spine.size(); i++) {
		line.push_back(to_world(spine[i]));
	}
	line.push_back(jaw_world());
	const Vector2 b = target->get_position() + Vector2(0.0f, -45.0f);
	for (size_t i = 1; i < line.size(); i++) {
		for (int k = -2; k <= 2; k++) { // along the baboon's body line
			const Vector2 p = b + Vector2(k * 12.0f, 0.0f);
			const Vector2 q = Geometry2D::get_singleton()->get_closest_point_to_segment(p, line[i - 1], line[i]);
			if (p.distance_squared_to(q) < hit_radius * hit_radius) {
				return true;
			}
		}
	}
	return false;
}

// ---------------------------------------------------------------- behaviour

void RockPython::set_ai(int s) {
	if (log_ai) {
		static const char *names[] = { "rest", "watch", "draw", "strike", "hold", "recoil" };
		UtilityFunctions::print("python ", names[ai], " -> ", names[s], " after ", ai_t, "s  base ", get_position(), "  baboon ",
				target ? target->get_position() : Vector2(), "  health ", target ? target->health : 0.0f);
	}
	ai = s;
	ai_t = 0.0f;
	struck = false;
}

void RockPython::reset() {
	ai = AI_REST;
	ai_t = cool = cock = aim = draw = ext = gape = notice_t = far_t = 0.0f;
	struck = false;
}

void RockPython::_physics_process(double p_delta) {
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	const float dt = (float)p_delta;
	t += dt;
	ai_t += dt;
	cool = Math::max(0.0f, cool - dt);

	const Vector2 base = drape.empty() ? Vector2() : drape.back();
	const bool can_see = !showcase && target && !target->is_swimming();
	const Vector2 c = chest();
	const float dist = can_see ? c.distance_to(base) : 1e9f;

	// the baboon spots it first
	if (can_see && dist < notice_range) {
		notice_t += dt;
		if (notice_t > 0.3f) {
			target->alarm(to_world(head_pos()));
		}
	} else {
		notice_t = 0.0f;
	}

	float cock_t = 0.0f, gape_t = 0.0f;
	switch (ai) {
		case AI_REST:
			if (can_see ? dist < watch_range : (showcase && ai_t > 2.5f)) {
				set_ai(AI_WATCH);
			}
			break;
		case AI_WATCH: {
			cock_t = 1.0f;
			// the head turns to follow
			Vector2 goal = showcase ? Vector2(150.0f, -40.0f + 60.0f * std::sin(t * 1.3f)) : c;
			aim = damp(aim, wrap_aim((goal - head_pos()).angle()), 5.0f, dt);
			if (showcase) {
				if (ai_t > 2.6f) {
					set_ai(AI_DRAW);
				}
				break;
			}
			far_t = dist > watch_range + 60.0f ? far_t + dt : 0.0f;
			if (far_t > 1.5f || !can_see) {
				set_ai(AI_REST);
				break;
			}
			if (cool <= 0.0f && ai_t >= cock_time && cock > 0.8f && c.distance_to(base) < strike_range && target->hurt_timer <= 0.0f) {
				set_ai(AI_DRAW);
			}
			break;
		}
		case AI_DRAW: {
			// the tell: drawn back, still tracking; then it's committed, and
			// strikes where the baboon will be as the head arrives (in reach or not)
			cock_t = 1.0f;
			Vector2 goal = showcase ? Vector2(150.0f, -40.0f) : c;
			aim = damp(aim, wrap_aim((goal - head_pos()).angle()), 5.0f, dt);
			if (ai_t >= draw_time) {
				if (!showcase) {
					// at the near end of the baboon (its face, if it's facing it)
					goal.x -= (goal.x > base.x ? 1.0f : -1.0f) * 28.0f;
				}
				if (target && !showcase) {
					Vector2 v = target->get_velocity();
					goal += Vector2(v.x * facing, v.y) * strike_time * 0.6f;
				}
				// the jaws go from where they are straight to the mark, as far as they reach
				if (goal.distance_to(base) > reach) {
					goal = base + (goal - base).normalized() * reach;
				}
				strike_from = head_pos() + head_dir * HEAD_LEN * 0.65f;
				strike_to = goal;
				lunge.assign(spine.end() - (NECK_N + 1), spine.end());
				ext = 1.0f;
				set_ai(AI_STRIKE);
			}
			break;
		}
		case AI_STRIKE: {
			cock_t = 1.0f;
			gape_t = 1.0f;
			const float u = Math::min(ai_t / strike_time, 1.0f);
			const Vector2 jaw = strike_from.lerp(strike_to, 1.0f - (1.0f - u) * (1.0f - u));
			const Vector2 sd = (strike_to - strike_from).normalized();
			lunge_to(jaw - (sd.length() > 0.5f ? sd : head_dir) * HEAD_LEN * 0.65f);
			ext = 1.0f;
			if (ai_t >= strike_time) {
				set_ai(AI_HOLD);
			}
			break;
		}
		case AI_HOLD:
			cock_t = 1.0f;
			ext = 1.0f;
			if (ai_t >= hold_time) {
				set_ai(AI_RECOIL);
			}
			break;
		case AI_RECOIL:
			cock_t = 1.0f;
			ext = 1.0f - smooth01(ai_t / recoil_time);
			if (ai_t >= recoil_time) {
				ext = 0.0f;
				cool = strike_cool;
				set_ai(showcase ? AI_REST : AI_WATCH);
			}
			break;
	}
	if (ai != AI_STRIKE && ai != AI_HOLD && ai != AI_RECOIL) {
		ext = 0.0f;
	}
	cock = damp(cock, cock_t, cock_t > cock ? 3.5f : 1.6f, dt);
	draw = damp(draw, ai == AI_DRAW ? 1.0f : 0.0f, ai == AI_DRAW ? 12.0f : 20.0f, dt);
	if (ai == AI_REST) {
		aim = damp(aim, 0.0f, 2.0f, dt);
	}
	gape = damp(gape, gape_t, gape_t > gape ? 30.0f : 25.0f, dt);

	build_drape();
	pose_neck();
	// raised, it's in front of the baboon (the bite is seen); lying along the
	// bough, behind it
	set_z_index(cock > 0.3f || ai != AI_REST ? 3 : 1);

	// the bite: jaws on the baboon at any point of the lunge
	const Vector2 jaw = jaw_world();
	const bool lunging = ai == AI_STRIKE || (ai == AI_HOLD && ai_t <= dt * 1.5f); // (to the end of the lunge)
	const bool bit = lunging && !struck && !showcase && target
			&& (jaws_on_baboon(prev_jaw, jaw) || (ai == AI_HOLD && neck_through_baboon()));
	prev_jaw = jaw;
	if (bit) {
		struck = true;
		if (target->hurt(damage)) {
			// bitten and torn loose: off the bough (or the trunk), away from the python
			const float sx = target->get_position().x >= to_world(base).x ? 1.0f : -1.0f;
			target->knock_off_bough();
			target->knockback(Vector2(sx * 300.0f, -150.0f));
		}
	}

	// tongue flicks: rarely at rest, often when it has something to taste
	if (tongue >= 0.0f) {
		tongue += dt;
		if (tongue > 0.6f) {
			tongue = -1.0f;
			tongue_wait = ai == AI_WATCH ? 0.6f + 0.4f * std::abs(std::sin(t * 7.1f)) : 2.8f + 3.0f * std::abs(std::sin(t * 3.7f));
		}
	} else if (ai == AI_REST || ai == AI_WATCH) {
		tongue_wait -= dt;
		if (tongue_wait <= 0.0f) {
			tongue = 0.0f;
		}
	}
	if (ai == AI_STRIKE || ai == AI_HOLD) {
		tongue = -1.0f;
	}

	// the leaves over it stir when it moves
	const float motion = std::abs(cock - prev_cock) * 1.5f + std::abs(ext - prev_ext) * 0.4f;
	prev_cock = cock;
	prev_ext = ext;
	stir = Math::max(stir - dt * 1.2f, Math::min(1.0f, motion / Math::max(dt, 1e-4f) * 0.25f));
}
