#include "baboon_rig.h"
#include "baboon.h"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/geometry2d.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include <cmath>

using namespace godot;

namespace {

constexpr float PI = 3.14159265358979f;
constexpr float TAU = 6.28318530717959f;
constexpr float RIG_SCALE = 1.3f;

Color hex(uint32_t c, float a = 1.0f) {
	return Color(((c >> 16) & 0xff) / 255.0f, ((c >> 8) & 0xff) / 255.0f, (c & 0xff) / 255.0f, a);
}

// Palette: olive baboon, cartoon-cel style.
const Color C_OUTLINE = hex(0x2a2316);
const Color C_FUR = hex(0x8f8656);
const Color C_FUR_SHADE = hex(0x6c6539);
const Color C_FUR_LIGHT = hex(0xb4ab78);
const Color C_FUR_FAR = hex(0x625b33);
const Color C_MANE = hex(0x7a7243);
const Color C_MANE_TIP = hex(0x9c935f);
const Color C_SKIN = hex(0x4a403d);
const Color C_SKIN_FAR = hex(0x2d2725);
const Color C_SKIN_LIGHT = hex(0x6c605b);
const Color C_LID = hex(0xd6c3b6);
const Color C_EYE = hex(0xf0e4c4);
const Color C_IRIS = hex(0xa86a1d);
const Color C_PUPIL = hex(0x16100a);
const Color C_MOUTH = hex(0x5b2324);
const Color C_EAR_IN = hex(0x6d5a55);
// Rump callosity pad. (Real adult males are dark grey here; the famous pink is
// females in oestrus and infants. Cartoon licence.)
const Color C_RUMP = hex(0xe0908c);
const Color C_RUMP_SHADE = hex(0xb96a6b);

float clamp01(float x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }
float smooth01(float x) {
	x = clamp01(x);
	return x * x * (3 - 2 * x);
}
float smoothstep(float a, float b, float x) { return smooth01((x - a) / (b - a)); }
float lerpf(float a, float b, float w) { return a + (b - a) * w; }
Vector2 lerpv(Vector2 a, Vector2 b, float w) { return a + (b - a) * w; }
float damp(float cur, float target, float rate, float dt) { return lerpf(cur, target, 1.0f - std::exp(-rate * dt)); }
float fract(float x) { return x - std::floor(x); }
Vector2 dir(float a) { return Vector2(std::cos(a), std::sin(a)); }
Vector2 rot(Vector2 v, float a) {
	float c = std::cos(a), s = std::sin(a);
	return Vector2(v.x * c - v.y * s, v.x * s + v.y * c);
}

// Semi-implicit damped spring. freq in Hz, zeta = damping ratio.
void spring(float &x, float &v, float target, float freq, float zeta, float dt) {
	float w = TAU * freq;
	v += (w * w * (target - x) - 2.0f * zeta * w * v) * dt;
	x += v * dt;
}
void spring2(Vector2 &x, Vector2 &v, Vector2 target, float freq, float zeta, float dt) {
	float w = TAU * freq;
	v += ((target - x) * (w * w) - v * (2.0f * zeta * w)) * dt;
	x += v * dt;
}

// Two-bone IK. bend = -1 puts the joint forward (+x) for a downward limb.
void ik(Vector2 root, Vector2 target, float l1, float l2, float bend, Vector2 &joint, Vector2 &end) {
	Vector2 d = target - root;
	float dist = d.length();
	float lo = std::abs(l1 - l2) + 0.01f, hi = l1 + l2 - 0.01f;
	float dc = Math::clamp(dist, lo, hi);
	float a = std::atan2(d.y, d.x);
	float c = Math::clamp((l1 * l1 + dc * dc - l2 * l2) / (2.0f * l1 * dc), -1.0f, 1.0f);
	float alpha = std::acos(c);
	joint = root + dir(a + bend * alpha) * l1;
	Vector2 jd = target - joint;
	float jl = jd.length();
	end = jl > 0.001f ? joint + jd / jl * l2 : joint + Vector2(0, l2);
}

// Keep an IK target at least `min_down` below its root, easing in smoothly
// (C1) over `soft` pixels. A target near the root makes the limb direction
// swing wildly and the limb appear to spin.
Vector2 keep_below(Vector2 root, Vector2 target, float min_down, float soft = 10.0f) {
	float ry = target.y - root.y;
	if (ry < min_down + soft) {
		ry = min_down + soft * std::exp((ry - min_down - soft) / soft);
		target.y = root.y + ry;
	}
	return target;
}

PackedVector2Array ellipse(Vector2 c, float rx, float ry, float rotation = 0.0f, int n = 28) {
	PackedVector2Array p;
	p.resize(n);
	for (int i = 0; i < n; i++) {
		float a = TAU * i / n;
		p.set(i, c + rot(Vector2(std::cos(a) * rx, std::sin(a) * ry), rotation));
	}
	return p;
}

PackedVector2Array capsule(Vector2 a, float ra, Vector2 b, float rb, int n = 16) {
	PackedVector2Array pts;
	for (int i = 0; i < n; i++) {
		float an = TAU * i / n;
		pts.push_back(a + dir(an) * ra);
		pts.push_back(b + dir(an) * rb);
	}
	PackedVector2Array hull = Geometry2D::get_singleton()->convex_hull(pts);
	if (hull.size() > 1) {
		hull.remove_at(hull.size() - 1); // convex_hull repeats the first point
	}
	return hull;
}

float poly_area(const PackedVector2Array &p);
} // namespace

static void safe_fill(CanvasItem *ci, const PackedVector2Array &poly, const Color &c) {
	if (poly.size() < 3 || poly_area(poly) < 0.5f) {
		return;
	}
	if (Geometry2D::get_singleton()->triangulate_polygon(poly).is_empty()) {
		return;
	}
	ci->draw_colored_polygon(poly, c);
}

namespace {
float poly_area(const PackedVector2Array &p) {
	float a = 0;
	int n = p.size();
	for (int i = 0; i < n; i++) {
		const Vector2 &u = p[i];
		const Vector2 &v = p[(i + 1) % n];
		a += u.x * v.y - v.x * u.y;
	}
	return std::abs(a) * 0.5f;
}

PackedVector2Array merge(const PackedVector2Array &a, const PackedVector2Array &b) {
	TypedArray<PackedVector2Array> r = Geometry2D::get_singleton()->merge_polygons(a, b);
	PackedVector2Array best;
	float best_area = -1;
	for (int i = 0; i < r.size(); i++) {
		PackedVector2Array p = r[i];
		float ar = poly_area(p);
		if (ar > best_area) {
			best_area = ar;
			best = p;
		}
	}
	return best;
}

} // namespace

// Closed Catmull-Rom curve through the given points.
static PackedVector2Array catmull_closed(std::initializer_list<Vector2> pts, int sub = 4) {
	std::vector<Vector2> v(pts);
	PackedVector2Array p;
	int n = (int)v.size();
	for (int i = 0; i < n; i++) {
		Vector2 p0 = v[(i - 1 + n) % n], p1 = v[i], p2 = v[(i + 1) % n], p3 = v[(i + 2) % n];
		for (int k = 0; k < sub; k++) {
			float u = (float)k / sub, u2 = u * u, u3 = u2 * u;
			p.push_back((p1 * 2.0f + (p2 - p0) * u + (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * u2 + (p1 * 3.0f - p0 - p2 * 3.0f + p3) * u3) * 0.5f);
		}
	}
	return p;
}

// Fur of skull and cheeks (head-local), with swept-back tufts at the nape.
static PackedVector2Array hood_shape() {
	// Crown fur comes forward over the brow; the skull is full at the back.
	return catmull_closed({ Vector2(-17, -6), Vector2(-14, -18), Vector2(-4, -24.5f), Vector2(8, -26), Vector2(19, -23.5f),
			Vector2(27, -19.5f), Vector2(20, -17.5f), Vector2(17, -8), Vector2(16, 6), Vector2(8, 11), Vector2(-2, 14),
			Vector2(-10, 12), Vector2(-20, 14), Vector2(-16, 6), Vector2(-24, 1) });
}

static PackedVector2Array shrink(const PackedVector2Array &poly, float by) {
	if (poly.size() < 3) {
		return PackedVector2Array();
	}
	TypedArray<PackedVector2Array> r = Geometry2D::get_singleton()->offset_polygon(poly, -by);
	return r.size() > 0 ? (PackedVector2Array)r[0] : PackedVector2Array();
}

// ---------------------------------------------------------------- DustFx

void DustFx::emit(Vector2 pos, Vector2 vel, float size, float life) {
	if (puffs.size() > 200) {
		return;
	}
	puffs.push_back({ pos, vel, life, life, size });
}

void DustFx::_process(double p_delta) {
	float dt = (float)p_delta;
	for (auto &p : puffs) {
		p.life -= dt;
		p.pos += p.vel * dt;
		p.vel *= std::exp(-4.0f * dt);
		p.vel.y -= 12.0f * dt;
	}
	for (size_t i = 0; i < puffs.size();) {
		if (puffs[i].life <= 0) {
			puffs[i] = puffs.back();
			puffs.pop_back();
		} else {
			i++;
		}
	}
	queue_redraw();
}

void DustFx::_draw() {
	for (const auto &p : puffs) {
		float k = p.life / p.max_life;
		float r = p.size * (1.6f - 0.8f * k);
		Color c = color;
		c.a *= k * k;
		draw_circle(p.pos, r, c, true, -1.0f, true);
	}
}

// ---------------------------------------------------------------- BaboonRig

void BaboonRig::_ready() {
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	// Trot (diagonal pairs move together, as baboons do at their normal pace)
	// blending into a transverse gallop.
	// Order: near hind, far hind, near fore, far fore.
	legs[0] = { false, true, 0.00f, 0.00f };
	legs[1] = { false, false, 0.50f, 0.10f };
	legs[2] = { true, true, 0.50f, 0.58f };
	legs[3] = { true, false, 0.00f, 0.48f };

	dust = memnew(DustFx);
	dust->set_as_top_level(true);
	dust->set_z_index(1);
	add_child(dust);
	tail_pts.resize(TAIL_N + 1);
}

void BaboonRig::_process(double p_delta) {
	if (!body || Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	float dt = Math::min((float)p_delta, 1.0f / 30.0f);
	t += dt;
	update_pose(dt);
	update_tail(dt);
	queue_redraw();
}

void BaboonRig::update_pose(float dt) {
	const Vector2 vel = body->get_velocity();
	const bool climbing = body->move_state == Baboon::MOVE_CLIMB;
	const bool mantling = body->move_state == Baboon::MOVE_MANTLE;
	const bool ground = body->grounded || climbing || mantling;
	const float speed = climbing ? std::abs(vel.y) : std::abs(vel.x);
	if (climbing) {
		wall_side = body->climb_side;
	}
	wallk = damp(wallk, climbing ? 1.0f : 0.0f, climbing ? 10.0f : 14.0f, dt);
	if (wallk < 0.001f) {
		wallk = 0.0f;
	}
	mantle_w = damp(mantle_w, mantling ? 1.0f - smoothstep(0.80f, 1.0f, body->mantle_t) : 0.0f, mantling ? 30.0f : 20.0f, dt);

	// --- facing turn: squash through zero width like a cartoon turnaround ---
	// Quick pivot: width collapses to ~35% and flips (about 0.1 s), with a little
	// vertical stretch so the turn reads as a lively spin rather than a squash.
	{
		float tgt = (float)body->facing;
		float step = dt / 0.10f * 2.0f;
		facing_vis = tgt > facing_vis ? Math::min(facing_vis + step, tgt) : Math::max(facing_vis - step, tgt);
	}
	float fv = Math::clamp(facing_vis, -1.0f, 1.0f);
	float turn_k = 1.0f - std::abs(fv);
	float sx = (fv < 0 ? -1.0f : 1.0f) * (0.35f + 0.65f * std::abs(fv));
	set_scale(Vector2(sx * RIG_SCALE, (1.0f + 0.06f * turn_k) * RIG_SCALE));
	// on a wall: rotate so local "down" points into the wall and "forward" is up;
	// the rig's ground line sits on the wall face
	set_rotation(-PI * 0.5f * wall_side * wallk);
	set_position(Vector2(wall_side * 46.0f, -60.0f) * wallk);
	const float fsign = facing_vis >= 0 ? 1.0f : -1.0f;

	// local (facing-relative) velocity & smoothed acceleration
	Vector2 lvel = climbing ? Vector2(-vel.y, 0.0f) : Vector2(vel.x * fsign, vel.y);
	Vector2 acc = (vel - prev_vel) / dt;
	prev_vel = vel;
	acc.x *= fsign;
	acc *= (1.0f - wallk);
	accel_s = lerpv(accel_s, acc, 1.0f - std::exp(-12.0f * dt));

	// --- events ---
	if (body->jump_count != seen_jumps) {
		seen_jumps = body->jump_count;
		squash_v -= 4.5f; // stretch on takeoff
		mouth = 0.6f;
		Vector2 gp = get_global_position();
		for (int i = 0; i < 5; i++) {
			float s = (i - 2) * 0.5f;
			dust->emit(gp + Vector2(s * 20.0f - lvel.x * fsign * 0.03f, -4), Vector2(s * 60.0f, -20.0f), 7.0f, 0.45f);
		}
	}
	if (body->land_count != seen_lands) {
		seen_lands = body->land_count;
		float impact = clamp01(body->last_land_speed / 1300.0f);
		squash_v += 2.0f + 7.0f * impact;
		Vector2 gp = get_global_position();
		int n = 4 + (int)(impact * 8);
		for (int i = 0; i < n; i++) {
			float s = (float)i / (n - 1) * 2.0f - 1.0f;
			dust->emit(gp + Vector2(s * 30.0f, -3), Vector2(s * (90.0f + 140.0f * impact), -10.0f - 30.0f * impact), 6.0f + 6.0f * impact, 0.5f);
		}
		if (impact > 0.5f) {
			mouth = 0.5f;
		}
	}

	// --- blends ---
	const float fwd = Math::max(lvel.x, 0.0f);
	gait = damp(gait, smoothstep(340.0f, 540.0f, fwd), 5.0f, dt);
	trot_k = damp(trot_k, smoothstep(40.0f, 320.0f, speed), 6.0f, dt);
	amp = damp(amp, ground ? clamp01(speed / 45.0f) : 0.0f, ground ? 9.0f : 4.0f, dt);
	air = damp(air, ground ? 0.0f : 1.0f, ground ? 22.0f : 9.0f, dt);
	vy_n = damp(vy_n, Math::clamp(vel.y / 900.0f, -1.0f, 1.0f), 10.0f, dt);
	skid = damp(skid, body->skidding ? 1.0f : 0.0f, 14.0f, dt);
	lean = damp(lean, Math::clamp(accel_s.x / 2500.0f, -1.0f, 1.0f) * (1.0f - wallk), 6.0f, dt);

	const bool idle = ground && speed < 4.0f && body->move_input == 0.0f && !climbing && !mantling;
	idle_time = idle ? idle_time + dt : 0.0f;
	sit = damp(sit, idle_time > 2.2f ? 1.0f : 0.0f, idle_time > 2.2f ? 2.6f : 14.0f, dt);

	// --- squash spring (positive = compressed) ---
	spring(squash, squash_v, 0.0f, 2.6f, 0.32f, dt);
	float sq = Math::clamp(squash, -0.6f, 1.0f);

	// --- gait cycle ---
	// Stride length, duty factor and foot lift: trot scales with speed, gallop is
	// long, low-duty and bounding (two short suspensions per stride).
	stride_cur = lerpf(lerpf(90.0f, 150.0f, trot_k), 320.0f, gait);
	duty_cur = lerpf(lerpf(0.66f, 0.46f, trot_k), 0.32f, gait);
	lift_cur = lerpf(lerpf(10.0f, 22.0f, trot_k), 38.0f, gait);
	if (climbing) {
		phase = fract(phase + lvel.x * dt / stride_cur); // climbing down runs the cycle backwards
	} else if (ground) {
		phase = fract(phase + lvel.x * dt / stride_cur); // stepping backwards runs the cycle backwards
	}
	const float P = phase * TAU;
	const float tr = amp * (1.0f - gait); // trot weight
	const float ga = amp * gait;          // gallop weight

	// spine
	float hip_y = -55.0f, sh_y = -61.0f;
	float half_len = 31.0f;
	// trot: a level bounce twice per stride, lowest at mid-stance of each diagonal pair
	{
		float bob = std::cos(2.0f * (P - PI * duty_cur));
		float a = lerpf(1.5f, 4.5f, trot_k);
		hip_y += tr * a * bob;
		sh_y += tr * a * bob;
		sh_y += tr * trot_k * 2.0f; // slight forward lean at speed
	}
	// gallop: hinds land around phase .11, fores around .63; suspensions at
	// ~.37 (extended) and ~.87 (gathered). Each end dips when its pair is down,
	// the whole body pops up in the suspensions, and the spine flexes.
	{
		hip_y += ga * 8.0f * std::cos(P - TAU * 0.13f);
		sh_y += ga * 9.0f * std::cos(P - TAU * 0.63f);
		float bounce = std::cos(2.0f * TAU * (phase - 0.12f));
		hip_y += ga * 5.0f * bounce;
		sh_y += ga * 5.0f * bounce;
		half_len += ga * 8.0f * std::cos(P - TAU * 0.37f) + ga * 2.0f;
		hip_y += ga * 3.0f; // running crouch
		sh_y += ga * 5.0f;
	}
	sh_y += lean * 6.0f; // acceleration lean (head down when pushing off)
	// hug the wall when climbing
	hip_y += wallk * 16.0f;
	sh_y += wallk * 14.0f;
	// breathing when idle
	breathe = std::sin(t * 2.4f) * (1.0f - amp);
	sh_y += breathe * 0.8f;

	// landing squash / takeoff stretch
	hip_y += sq * 14.0f;
	sh_y += sq * 11.0f;
	half_len += -sq * 2.0f;

	// skid: lean back, brace
	hip_y += skid * 6.0f;
	sh_y -= skid * 7.0f;

	Vector2 g_hip(-half_len, hip_y), g_sh(half_len, sh_y);

	// air pose: rotate the body with vertical velocity, legs reach / tuck
	Vector2 a_center(0, -50.0f);
	float a_pitch = vy_n * 0.32f;
	Vector2 a_hip = a_center + rot(Vector2(-33.0f, 1.0f), a_pitch);
	Vector2 a_sh = a_center + rot(Vector2(33.0f, -4.0f), a_pitch);

	// sitting pose
	Vector2 s_hip(-16.0f, -20.0f), s_sh(14.0f, -70.0f + breathe * 1.2f);

	hip = lerpv(lerpv(g_hip, a_hip, air), s_hip, sit);
	shoulder = lerpv(lerpv(g_sh, a_sh, air), s_sh, sit);

	// ledge pull-up: hands fixed on the edge; the body rises beside it (arms
	// bent -> pressing straight), then rolls forward over it into a stand
	if (mantle_w > 0.0f) {
		mantle_inv = get_global_transform().affine_inverse();
		const Vector2 C = body->mantle_corner, B = body->get_global_position();
		const float f = (float)body->mantle_dir;
		mk_up = 1.0f - clamp01((B.y - C.y) / 90.0f);
		mk_fwd = clamp01(((B.x - C.x) * f + 47.0f) / 99.0f);
		Vector2 sh_w(C.x + f * (-12.0f + 104.0f * mk_fwd), B.y - 66.0f - 13.0f * mk_fwd);
		Vector2 hip_w(C.x + f * (-40.0f + 52.0f * mk_fwd), B.y - 4.0f - 67.0f * smooth01(mk_fwd));
		shoulder = lerpv(shoulder, mantle_inv.xform(sh_w), mantle_w);
		hip = lerpv(hip, mantle_inv.xform(hip_w), mantle_w);
	}
	Vector2 sp = shoulder - hip;
	pitch = std::atan2(sp.y, sp.x);
	Vector2 n = Vector2(sp.y, -sp.x).normalized(); // "up" normal of the spine
	float arch = 4.0f + amp * gait * 8.0f * std::cos(P - TAU * 0.87f) + air * (vy_n * 3.0f) - sit * 2.0f;
	spine_ctrl = (hip + shoulder) * 0.5f + n * arch;
	tail_base = hip + rot(Vector2(-8.0f, -12.0f), pitch);

	// --- legs ---
	for (Leg &leg : legs) {
		solve_leg(leg, dt);
	}

	// footfall dust when galloping
	if (ground && gait > 0.6f && amp > 0.8f) {
		float pf = fract(phase - 0.05f);
		if ((pf < step_dust_phase) || (step_dust_phase < 0.55f && pf >= 0.55f)) {
			Vector2 gp = get_global_position();
			dust->emit(gp + Vector2(-fsign * 30.0f, -4), Vector2(-fsign * 60.0f, -25.0f), 5.0f, 0.4f);
		}
		step_dust_phase = pf;
	}
	if (skid > 0.5f && std::fmod(t, 0.05f) < dt) {
		Vector2 gp = get_global_position();
		dust->emit(gp + Vector2(fsign * 40.0f, -4), Vector2(fsign * 80.0f, -40.0f), 8.0f, 0.5f);
	}

	// --- head ---
	neck = shoulder + rot(Vector2(13.0f, -9.0f), pitch);
	if (!head_init) {
		head_pos = neck;
		head_init = true;
	}
	spring2(head_pos, head_pos_v, neck, 5.5f, 0.55f, dt);
	// keep the lag bounded so the head never detaches
	Vector2 hd = head_pos - neck;
	if (hd.length() > 6.0f) {
		head_pos = neck + hd.normalized() * 6.0f;
	}

	// look-around while idle
	look_timer -= dt;
	if (look_timer <= 0.0f) {
		look_timer = 1.5f + fract(std::sin(t * 12.9898f) * 43758.5f) * 3.0f;
		look_target = sit > 0.5f ? (fract(std::sin(t * 78.233f) * 12345.6f) - 0.5f) * 0.7f : 0.0f;
	}
	look = damp(look, idle ? look_target : 0.0f, 3.0f, dt);

	float head_target = pitch * 0.35f * (1.0f - sit) // partial stabilisation against body pitch
			+ 0.05f + gait * amp * 0.14f      // head lower when running
			- air * (vy_n < 0 ? 0.25f : -0.15f) * std::abs(vy_n)
			- sit * 0.12f + look - skid * 0.25f + lean * 0.10f
			+ wallk * 1.0f; // on a wall, look up the trunk rather than at the sky
	head_target = lerpf(head_target, -0.25f, mantle_w); // look over the edge
	spring(head_ang, head_ang_v, head_target, 3.0f, 0.6f, dt);

	// --- face ---
	blink_timer -= dt;
	if (blink_timer <= 0.0f) {
		blink_timer = 1.8f + fract(std::sin(t * 4.123f) * 9876.5f) * 3.5f;
		blink = 1.0f;
	}
	blink = Math::max(0.0f, blink - dt * 7.0f);
	mouth = Math::max(0.0f, mouth - dt * 1.4f);
	effort = damp(effort, Math::max(gait * amp, Math::max(mantle_w * 0.9f, wallk * amp * 0.5f)), 4.0f, dt);
	brow = damp(brow, air * (vy_n < 0 ? 1.0f : 0.4f) + skid * 0.6f + mantle_w * 0.5f, 8.0f, dt);
	ear_twitch = Math::max(0.0f, ear_twitch - dt * 6.0f);
	if (idle && std::fmod(t, 3.7f) < dt) {
		ear_twitch = 1.0f;
	}
}

void BaboonRig::solve_leg(Leg &leg, float dt) {
	(void)dt;
	const float d = duty_cur;
	const float reach = stride_cur * d * amp;
	const float lift = lift_cur * amp;
	const float off = lerpf(leg.off_trot, leg.off_gallop, gait);
	const float q = fract(phase + off);

	leg.root = leg.fore ? shoulder + rot(Vector2(2.0f, 6.0f), pitch) : hip + rot(Vector2(2.0f, 4.0f), pitch);
	const float depth = leg.near_side ? 0.0f : 3.0f; // far legs slightly offset

	// ground-locomotion contact point
	float neutral = leg.fore ? 33.0f : -27.0f;
	neutral += depth;
	Vector2 g_contact;
	float heel = 0.0f; // 0 flat .. 1 fully raised / curled
	if (q < d) {
		float s = q / d;
		g_contact = Vector2(neutral + reach * (0.5f - s), 0.0f);
		heel = smoothstep(0.6f, 1.0f, s) * 0.7f;
	} else {
		float s = (q - d) / (1.0f - d);
		float e = s * s * (3.0f - 2.0f * s);
		g_contact = Vector2(neutral + reach * (e - 0.5f), -lift * std::pow(std::sin(PI * s), 0.8f) * (1.0f + 0.3f * (1.0f - s)));
		heel = 0.7f + 0.3f * std::sin(PI * s) - 0.6f * s;
	}
	leg.lift = -g_contact.y;

	// skid: fore legs braced forward, hind under
	if (skid > 0.01f) {
		Vector2 brace(leg.fore ? 58.0f + depth : -12.0f + depth, 0.0f);
		g_contact = lerpv(g_contact, brace, skid);
		heel = lerpf(heel, leg.fore ? 0.0f : 0.3f, skid);
	}

	// airborne: rising -> hinds trail back, fores tuck; falling -> fores reach down/forward
	Vector2 a_contact;
	float rising = clamp01(-vy_n), falling = clamp01(vy_n);
	if (leg.fore) {
		Vector2 tuck = leg.root + Vector2(20.0f, 26.0f);
		Vector2 reach_dn = leg.root + Vector2(26.0f, 50.0f);
		a_contact = lerpv(lerpv(tuck, reach_dn, falling), leg.root + Vector2(16.0f, 36.0f), 1.0f - Math::max(rising, falling));
	} else {
		Vector2 trail = leg.root + Vector2(-34.0f, 40.0f);
		Vector2 tuck = leg.root + Vector2(16.0f, 36.0f);
		a_contact = lerpv(lerpv(trail, tuck, falling), leg.root + Vector2(-6.0f, 42.0f), 1.0f - Math::max(rising, falling));
	}
	a_contact.x += depth * 2.0f;
	a_contact.y += depth;

	// sitting: hind feet forward under the body, arms straight down in front
	Vector2 s_contact = leg.fore ? Vector2(24.0f + depth, 0.0f) : Vector2(6.0f + depth, 0.0f);

	Vector2 contact = lerpv(lerpv(g_contact, a_contact, air), s_contact, sit);
	heel = lerpf(lerpf(heel, leg.fore ? 0.5f : 0.9f, air), leg.fore ? 0.0f : 0.1f, sit);

	// ledge pull-up (world space): hands grip the edge and walk on once over it;
	// feet scrabble on the wall face (or kick below a platform), then step up
	if (mantle_w > 0.0f) {
		const Vector2 C = body->mantle_corner, B = body->get_global_position();
		const float f = (float)body->mantle_dir;
		const float dpt = leg.near_side ? 0.0f : 6.0f;
		Vector2 cw;
		if (leg.fore) {
			float walk_on = smoothstep(0.35f, 1.0f, mk_fwd);
			cw = C + Vector2(f * (8.0f + dpt + 70.0f * walk_on), 0.0f);
		} else {
			float ph = leg.near_side ? 0.0f : PI;
			Vector2 low;
			if (body->mantle_wall) {
				float kick = 0.5f + 0.5f * std::sin(t * 17.0f + ph);
				low = Vector2(C.x - f * 1.0f, Math::max(B.y - 4.0f - 22.0f * kick, C.y + 10.0f));
			} else {
				low = B + Vector2(f * (-14.0f + 8.0f * std::sin(t * 11.0f + ph)), 8.0f + 6.0f * std::cos(t * 11.0f + ph));
			}
			Vector2 top = C + Vector2(f * (6.0f + dpt + 60.0f * smoothstep(0.3f, 1.0f, mk_fwd)), 0.0f);
			cw = lerpv(low, top, smoothstep(0.65f, 0.95f, mk_up));
		}
		contact = lerpv(contact, mantle_inv.xform(cw), mantle_w);
		heel = lerpf(heel, leg.fore ? 0.0f : 0.4f, mantle_w);
	}

	if (leg.fore) {
		// digitigrade hand: fingers on the ground, wrist above.
		float l1 = 30.0f, l2 = 29.0f;
		Vector2 wrist_target = contact + Vector2(-4.0f + heel * 3.0f, -9.0f + heel * 2.0f);
		wrist_target = lerpv(keep_below(leg.root, wrist_target, 22.0f * (1.0f - sit)), wrist_target, mantle_w);
		ik(leg.root, wrist_target, l1, l2, 1.0f, leg.joint, leg.wrist);
		leg.contact = leg.wrist + (contact - wrist_target);
		leg.tip = leg.contact + Vector2(6.0f - heel * 5.0f, heel * 3.0f);
	} else {
		// semi-plantigrade foot: heel lifts through push-off.
		float l1 = 30.0f, l2 = 29.0f;
		float ha = heel * 1.1f;
		Vector2 ankle_target = contact + Vector2(-13.0f * std::cos(ha), -5.0f - 13.0f * std::sin(ha));
		ankle_target = lerpv(keep_below(leg.root, ankle_target, 22.0f * (1.0f - sit)), ankle_target, mantle_w);
		ik(leg.root, ankle_target, l1, l2, -1.0f, leg.joint, leg.wrist);
		leg.contact = leg.wrist + (contact - ankle_target);
		leg.tip = leg.contact + Vector2(7.0f * std::cos(ha * 0.6f), 7.0f * std::sin(ha * 0.6f));
	}
}

void BaboonRig::update_tail(float dt) {
	// Rest shape (absolute angles, radians): base arches up and back, then the
	// characteristic "broken" kink drops the rest of the tail down.
	static const float rest_deg[TAIL_N] = { -118, -136, -150, -246, -258, -265, -269, -270, -268, -263, -255, -246, -238 };
	float rest[TAIL_N];
	for (int i = 0; i < TAIL_N; i++) {
		rest[i] = rest_deg[i] * PI / 180.0f;
	}
	// galloping streams the tail back; falling lifts it; sitting drapes it
	float stream = gait * amp * 0.55f + air * clamp01(vy_n) * 0.6f - air * clamp01(-vy_n) * 0.2f;
	for (int i = 3; i < TAIL_N; i++) {
		rest[i] += stream * (i == 3 ? 1.0f : 0.25f);
	}
	// keep the drooping part hanging downwards when the body is upright
	for (int i = 3; i < TAIL_N; i++) {
		rest[i] += wallk * PI * 0.5f - mantle_w * pitch * 0.8f;
	}
	static const float sit_deg[TAIL_N] = { -200, -192, -184, -180, -178, -177, -176, -174, -170, -163, -152, -140, -128 };
	for (int i = 0; i < TAIL_N; i++) {
		rest[i] = lerpf(rest[i], sit_deg[i] * PI / 180.0f, sit);
	}

	if (!tail_init) {
		for (int i = 0; i < TAIL_N; i++) {
			tail_a[i] = rest[i] + pitch;
			tail_w[i] = 0.0f;
		}
		tail_init = true;
	}

	Vector2 acc = accel_s;
	acc.y += squash_v * 60.0f;
	for (int i = 0; i < TAIL_N; i++) {
		float target = (i == 0) ? rest[0] + pitch * 0.8f * (1.0f - sit) : tail_a[i - 1] + (rest[i] - rest[i - 1]);
		float k = 900.0f * (1.0f - 0.55f * i / TAIL_N);
		float c = 2.0f * std::sqrt(k) * 0.32f;
		Vector2 dv = dir(tail_a[i]);
		float torque = (acc.x * dv.y - acc.y * dv.x) * 0.012f * (0.4f + (float)i / TAIL_N);
		float sway = std::sin(t * 1.7f - i * 0.45f) * 6.0f * (1.0f - amp * 0.7f);
		tail_w[i] += (k * (target - tail_a[i]) - c * tail_w[i] + torque + sway) * dt;
	}
	for (int i = 0; i < TAIL_N; i++) {
		tail_a[i] += tail_w[i] * dt;
	}
	tail_pts[0] = tail_base;
	for (int i = 0; i < TAIL_N; i++) {
		tail_pts[i + 1] = tail_pts[i] + dir(tail_a[i]) * 6.2f;
	}
}

// ---------------------------------------------------------------- drawing

void BaboonRig::draw_shape(const PackedVector2Array &poly, const Color &fill, float outline) {
	if (poly.size() < 3) {
		return;
	}
	safe_fill(this, poly, fill);
	if (outline > 0.0f) {
		PackedVector2Array closed = poly;
		closed.push_back(poly[0]);
		draw_polyline(closed, C_OUTLINE, outline, true);
	}
}

Vector2 BaboonRig::spine_at(float s) const {
	float u = 1.0f - s;
	return hip * (u * u) + spine_ctrl * (2.0f * u * s) + shoulder * (s * s);
}

Vector2 BaboonRig::spine_normal(float s) const {
	float u = 1.0f - s;
	Vector2 tg = (spine_ctrl - hip) * (2.0f * u) + (shoulder - spine_ctrl) * (2.0f * s);
	tg = tg.normalized();
	return Vector2(tg.y, -tg.x);
}

static float profile(float s, float a, float b, float c) {
	// smooth rump(a) -> waist(b) -> chest(c)
	if (s < 0.5f) {
		return lerpf(a, b, smooth01(s / 0.5f));
	}
	return lerpf(b, c, smooth01((s - 0.5f) / 0.5f));
}

// Cel shade: the part of `poly` not covered by a copy shifted toward the light.
void BaboonRig::draw_cel(const PackedVector2Array &poly, const Color &shade, Vector2 light) {
	if (poly.size() < 3) {
		return;
	}
	PackedVector2Array moved = poly;
	for (int i = 0; i < moved.size(); i++) {
		moved.set(i, moved[i] + light);
	}
	TypedArray<PackedVector2Array> r = Geometry2D::get_singleton()->clip_polygons(poly, moved);
	for (int i = 0; i < r.size(); i++) {
		PackedVector2Array p = r[i];
		if (!Geometry2D::get_singleton()->is_polygon_clockwise(p) || true) {
			safe_fill(this, p, shade);
		}
	}
}

void BaboonRig::draw_outline_masked(const PackedVector2Array &poly, std::initializer_list<const PackedVector2Array *> masks, float width) {
	if (poly.size() < 3) {
		return;
	}
	std::vector<PackedVector2Array> parts;
	PackedVector2Array closed = poly;
	closed.push_back(poly[0]);
	parts.push_back(closed);
	for (const PackedVector2Array *m : masks) {
		if (!m || m->size() < 3) {
			continue;
		}
		std::vector<PackedVector2Array> next;
		for (const PackedVector2Array &pl : parts) {
			TypedArray<PackedVector2Array> r = Geometry2D::get_singleton()->clip_polyline_with_polygon(pl, *m);
			for (int i = 0; i < r.size(); i++) {
				PackedVector2Array seg = r[i];
				if (seg.size() > 1) {
					next.push_back(seg);
				}
			}
		}
		parts.swap(next);
	}
	for (const PackedVector2Array &pl : parts) {
		draw_polyline(pl, C_OUTLINE, width, true);
	}
}

Transform2D BaboonRig::head_xform() const {
	return Transform2D(head_ang, head_pos);
}

void BaboonRig::draw_torso() {
	const int N = 22;
	float chest_breath = 1.0f + breathe * 0.03f;
	PackedVector2Array poly;
	std::vector<Vector2> top(N + 1), bot(N + 1);
	for (int i = 0; i <= N; i++) {
		float s = (float)i / N;
		Vector2 c = spine_at(s), n = spine_normal(s);
		float rt = profile(s, 18.0f, 13.0f, 18.0f);
		float rb = profile(s, 17.0f, 15.0f, 22.0f * chest_breath);
		top[i] = c + n * rt;
		float fringe = (s > 0.2f && s < 0.85f) ? ((i % 2) ? 3.0f : 0.0f) : 0.0f;
		bot[i] = c - n * (rb + fringe);
	}
	for (int i = 0; i <= N; i++) {
		poly.push_back(top[i]);
	}
	{
		Vector2 a = top[N], b = bot[N];
		Vector2 c = (a + b) * 0.5f, r = a - c;
		for (int k = 1; k < 10; k++) {
			poly.push_back(c + rot(r, PI * k / 10.0f));
		}
	}
	for (int i = N; i >= 0; i--) {
		poly.push_back(bot[i]);
	}
	{
		Vector2 a = bot[0], b = top[0];
		Vector2 c = (a + b) * 0.5f, r = a - c;
		for (int k = 1; k < 10; k++) {
			poly.push_back(c + rot(r, PI * k / 10.0f) * 1.06f);
		}
	}
	safe_fill(this, poly, C_FUR);
	draw_cel(poly, C_FUR_SHADE, rot(Vector2(-3.0f, -9.0f), 0.0f));
	// pink rump pad at the back of the hips, clipped to the body outline
	{
		Vector2 c = hip + rot(Vector2(-17.0f, 4.0f), pitch);
		PackedVector2Array pad = ellipse(c, 9.5f, 12.5f, pitch + 0.25f, 24);
		TypedArray<PackedVector2Array> r = Geometry2D::get_singleton()->intersect_polygons(pad, poly);
		for (int i = 0; i < r.size(); i++) {
			PackedVector2Array p = r[i];
			safe_fill(this, p, C_RUMP);
			draw_cel(p, C_RUMP_SHADE, rot(Vector2(2.5f, -3.5f), pitch));
			PackedVector2Array inner = p;
			inner.push_back(p[0]);
			// soft inner edge against the fur
			TypedArray<PackedVector2Array> in_parts = Geometry2D::get_singleton()->intersect_polyline_with_polygon(inner, shrink(poly, 1.5f));
			for (int k = 0; k < in_parts.size(); k++) {
				PackedVector2Array seg = in_parts[k];
				if (seg.size() > 1) {
					draw_polyline(seg, C_RUMP_SHADE, 1.4f, true);
				}
			}
		}
	}
	{
		TypedArray<PackedVector2Array> sh = Geometry2D::get_singleton()->offset_polygon(poly, -5.0f);
		torso_inner = sh.size() > 0 ? (PackedVector2Array)sh[0] : PackedVector2Array();
	}
	// highlight along the back
	PackedVector2Array hl;
	for (int i = 3; i <= N - 6; i++) {
		hl.push_back(top[i] - spine_normal((float)i / N) * 3.0f);
	}
	draw_polyline(hl, C_FUR_LIGHT, 2.5f, true);
	// a few fur flicks on the flank
	for (int k = 0; k < 4; k++) {
		float s = 0.2f + 0.15f * k;
		Vector2 c = spine_at(s) - spine_normal(s) * 4.0f;
		Vector2 tg(-spine_normal(s).y, spine_normal(s).x);
		PackedVector2Array l;
		l.push_back(c + tg * 3.0f);
		l.push_back(c - tg * 3.0f - spine_normal(s) * 4.0f);
		draw_polyline(l, C_FUR_SHADE, 1.5f, true);
	}
	PackedVector2Array closed = poly;
	closed.push_back(poly[0]);
	draw_polyline(closed, C_OUTLINE, 2.2f, true);
}

// A tapered limb segment with muscle swell on each side (left = +normal side).
static PackedVector2Array seg_poly(Vector2 a, float ra, Vector2 b, float rb, float swell_l, float swell_r, float skew = 1.0f) {
	PackedVector2Array p;
	Vector2 d = b - a;
	float len = d.length();
	if (len < 0.01f) {
		d = Vector2(0, 1);
		len = 0.01f;
	} else {
		d /= len;
	}
	Vector2 nrm(-d.y, d.x);
	const int M = 8;
	for (int i = 0; i <= M; i++) {
		float t = (float)i / M;
		float w = lerpf(ra, rb, t) + swell_l * std::sin(PI * std::pow(t, skew));
		p.push_back(a + d * (len * t) + nrm * w);
	}
	for (int k = 1; k < 7; k++) { // cap at b
		p.push_back(b + rot(nrm, -PI * k / 7.0f) * rb);
	}
	for (int i = M; i >= 0; i--) {
		float t = (float)i / M;
		float w = lerpf(ra, rb, t) + swell_r * std::sin(PI * std::pow(t, skew));
		p.push_back(a + d * (len * t) - nrm * w);
	}
	for (int k = 1; k < 7; k++) { // cap at a
		p.push_back(a + rot(-nrm, -PI * k / 7.0f) * ra);
	}
	return p;
}

void BaboonRig::draw_leg(const Leg &leg) {
	const bool fore = leg.fore;
	Color fur = leg.near_side ? C_FUR : C_FUR_FAR;
	Color shade = leg.near_side ? C_FUR_SHADE : C_SKIN_FAR;
	Color skin = leg.near_side ? C_SKIN : C_SKIN_FAR;
	float k = leg.near_side ? 1.0f : 0.92f;
	PackedVector2Array upper, lower;
	// left side (+normal) of a downward limb is its back (-x); right side is its front.
	if (fore) {
		upper = seg_poly(leg.root, 11.5f * k, leg.joint, 7.5f * k, 2.5f * k, 2.5f * k);
		lower = seg_poly(leg.joint, 7.5f * k, leg.wrist, 5.0f * k, 1.0f * k, 2.5f * k, 0.6f);
	} else {
		upper = seg_poly(leg.root, 13.0f * k, leg.joint, 8.0f * k, 3.0f * k, 2.5f * k);
		lower = seg_poly(leg.joint, 8.0f * k, leg.wrist, 5.0f * k, 3.5f * k, 0.5f * k, 0.7f);
	}
	PackedVector2Array limb = merge(upper, lower);
	// hand / foot
	PackedVector2Array paw = capsule(leg.wrist, 5.0f * k, leg.tip, fore ? 3.8f : 4.0f, 12);
	paw = merge(paw, capsule(leg.contact + Vector2(0, -2.8f), 3.8f, leg.tip, 3.4f, 10));
	draw_shape(paw, skin, 1.8f);
	safe_fill(this, limb, fur);
	draw_cel(limb, shade, Vector2(-3.5f, -4.0f));
	PackedVector2Array closed = limb;
	if (closed.size() > 0) {
		closed.push_back(limb[0]);
		if (leg.near_side && torso_inner.size() > 2) {
			TypedArray<PackedVector2Array> parts = Geometry2D::get_singleton()->clip_polyline_with_polygon(closed, torso_inner);
			for (int i = 0; i < parts.size(); i++) {
				PackedVector2Array seg = parts[i];
				if (seg.size() > 1) {
					draw_polyline(seg, C_OUTLINE, 2.0f, true);
				}
			}
		} else {
			draw_polyline(closed, C_OUTLINE, 2.0f, true);
		}
	}
}

void BaboonRig::draw_mane() {
	// Shoulder cape: broad flame-shaped tufts swept back over withers and neck.
	PackedVector2Array band;
	const int K = 12;
	std::vector<PackedVector2Array> tufts;
	Vector2 neck_top = head_pos + rot(Vector2(-4.0f, -10.0f), head_ang);
	for (int k = 0; k <= K; k++) {
		float u = (float)k / K;
		Vector2 base, n;
		if (u < 0.8f) {
			float s = 0.40f + 0.6f * (u / 0.8f);
			n = spine_normal(s);
			base = spine_at(s) + n * (profile(s, 18.0f, 13.0f, 18.0f) - 2.0f);
		} else {
			float w = (u - 0.8f) / 0.2f;
			Vector2 st = spine_at(1.0f) + spine_normal(1.0f) * 16.0f;
			base = lerpv(st, neck_top, w);
			n = lerpv(spine_normal(1.0f), dir(head_ang - PI * 0.5f), w).normalized();
		}
		band.push_back(base - n * 7.0f);
		Vector2 back(n.y, -n.x); // towards the tail
		float len = 7.0f + 11.0f * std::sin(PI * Math::min(u * 1.1f, 1.0f)) + (k % 2) * 3.0f;
		float wav = std::sin(t * 4.0f + k * 0.8f) * amp * gait * 2.5f + std::sin(t * 1.3f + k) * 0.6f;
		Vector2 tip = base + n * (len * 0.6f + wav) + back * (len * (0.9f + 0.4f * gait * amp));
		PackedVector2Array tf;
		Vector2 b0 = base - back * 5.5f, b1 = base + back * 5.5f;
		tf.push_back(b0);
		tf.push_back(lerpv(b0, tip, 0.5f) + n * 3.0f);
		tf.push_back(tip);
		tf.push_back(lerpv(b1, tip, 0.6f) + n * 1.0f);
		tf.push_back(b1);
		tf.push_back(base - n * 6.0f);
		tufts.push_back(tf);
	}
	for (int k = K; k >= 0; k--) {
		float u = (float)k / K;
		Vector2 p = band[k];
		band.push_back(p + Vector2(0, 0.01f) * u);
	}
	// band: offset outline of the bases
	PackedVector2Array base_poly;
	for (int k = 0; k <= K; k++) {
		base_poly.push_back(band[k]);
	}
	for (int k = K; k >= 0; k--) {
		Vector2 tp = tufts[k][0] * 0.5f + tufts[k][4] * 0.5f;
		base_poly.push_back(tp);
	}
	PackedVector2Array mane = tufts[0];
	for (size_t i = 1; i < tufts.size(); i++) {
		PackedVector2Array m = merge(mane, tufts[i]);
		if (m.size() > 2) {
			mane = m;
		}
	}
	// cape hanging over the top of the near fore leg
	Vector2 shp = shoulder + rot(Vector2(4.0f, 8.0f), pitch);
	for (int k = 0; k < 4; k++) {
		float a = pitch + PI * 0.5f + 0.35f - k * 0.38f;
		Vector2 d = dir(a);
		Vector2 side(-d.y, d.x);
		PackedVector2Array tf;
		tf.push_back(shp - side * 7.0f - d * 4.0f);
		tf.push_back(shp + d * (15.0f + (k % 2) * 4.0f) - side * 3.0f + Vector2(-3.0f, 0));
		tf.push_back(shp + side * 7.0f - d * 4.0f);
		PackedVector2Array m = merge(mane, tf);
		if (m.size() > 2) {
			mane = m;
		}
	}
	// Fill: body fur at the roots grading to grizzled olive at the tips, so the
	// mane grows out of the body rather than sitting on it.
	if (mane.size() > 2 && !Geometry2D::get_singleton()->triangulate_polygon(mane).is_empty()) {
		PackedColorArray cols;
		cols.resize(mane.size());
		for (int i = 0; i < mane.size(); i++) {
			float dmin = 1e9f;
			for (int k = 0; k <= K; k++) {
				dmin = Math::min(dmin, mane[i].distance_to(band[k]));
			}
			float w = smoothstep(6.0f, 20.0f, dmin);
			cols.set(i, C_FUR.lerp(C_MANE_TIP, w));
		}
		draw_polygon(mane, cols);
	}
	draw_cel(mane, C_FUR.lerp(C_FUR_SHADE, 0.55f), Vector2(-2.0f, -6.0f));
	mane_inner = shrink(mane, 3.0f);
	// outline only the free silhouette: not where it overlaps torso, neck or head
	PackedVector2Array hood_w = shrink(head_xform().xform(hood_shape()), 2.0f);
	draw_outline_masked(mane, { &torso_inner, &neck_inner, &hood_w }, 2.0f);
	// lighter strands
	for (int k = 2; k < K; k += 2) {
		const PackedVector2Array &tf = tufts[k];
		PackedVector2Array l;
		l.push_back(lerpv(tf[5], tf[2], 0.35f));
		l.push_back(lerpv(tf[5], tf[2], 0.8f));
		draw_polyline(l, C_MANE_TIP, 1.6f, true);
	}
}

void BaboonRig::draw_tail() {
	const int n = (int)tail_pts.size();
	// Union of tapered capsules, one per segment. A single ribbon polygon
	// self-intersects when the tail curls tightly (e.g. at a gallop), and then
	// cannot be filled.
	auto width = [&](int i) { return lerpf(6.0f, 3.0f, (float)i / (n - 1)); };
	PackedVector2Array poly = capsule(tail_pts[0], width(0), tail_pts[1], width(1), 12);
	for (int i = 1; i < n - 1; i++) {
		PackedVector2Array m = merge(poly, capsule(tail_pts[i], width(i), tail_pts[i + 1], width(i + 1), 12));
		if (m.size() > 2) {
			poly = m;
		}
	}
	draw_shape(poly, C_FUR, 2.0f);
	// tip tuft
	Vector2 tip = tail_pts[n - 1];
	Vector2 tg = (tail_pts[n - 1] - tail_pts[n - 2]).normalized();
	PackedVector2Array tuft;
	Vector2 nn(-tg.y, tg.x);
	tuft.push_back(tail_pts[n - 3] + nn * 3.5f);
	tuft.push_back(tip + tg * 7.0f + nn * 2.0f);
	tuft.push_back(tip + tg * 4.0f);
	tuft.push_back(tip + tg * 6.0f - nn * 3.0f);
	tuft.push_back(tail_pts[n - 3] - nn * 3.5f);
	draw_shape(tuft, C_FUR_SHADE, 1.6f);
}

void BaboonRig::draw_head() {
	Transform2D xf = head_xform();
	draw_set_transform_matrix(xf);
	auto P = [](float x, float y) { return Vector2(x, y); };
	auto poly = [&](std::initializer_list<Vector2> pts) {
		PackedVector2Array p;
		for (const Vector2 &v : pts) {
			p.push_back(v);
		}
		return p;
	};
	auto smooth = [](std::initializer_list<Vector2> pts, int sub = 4) { return catmull_closed(pts, sub); };
	const Vector2 LIGHT(-2.0f, -5.0f);

	// Head-local frame: +x forward. The eye sits at x = 18; the bare muzzle runs
	// ahead of it to the nose at x ~ 47, about half the depth of the furred head
	// behind the eye (as in real olive baboons).

	// ear: small, sitting high at the back of the crown fur
	float et = ear_twitch * std::sin(ear_twitch * 20.0f) * 0.4f + effort * 0.3f;
	draw_shape(ellipse(P(-6, -20), 4.2f, 5.8f, -0.5f - et, 14), C_SKIN, 1.6f);
	safe_fill(this, ellipse(P(-5.6f, -19.6f), 1.9f, 3.3f, -0.5f - et, 10), C_EAR_IN);

	// hood (skull & crown fur)
	PackedVector2Array hood = hood_shape();
	safe_fill(this, hood, C_FUR);
	draw_cel(hood, C_FUR_SHADE, LIGHT);
	// the back of the hood melts into the mane: no outline where they overlap
	PackedVector2Array mane_local = mane_inner.size() > 2 ? xf.affine_inverse().xform(mane_inner) : PackedVector2Array();
	draw_outline_masked(hood, { &mane_local }, 2.0f);

	// lower jaw (rotates open)
	float jaw = mouth * 0.4f + effort * 0.07f;
	Vector2 hinge = P(14, 6);
	auto J = [&](float x, float y) { return hinge + rot(P(x, y) - hinge, jaw); };
	if (jaw > 0.02f) {
		safe_fill(this, poly({ P(14, 5), P(38, 4.5f), J(37, 8), J(14, 9) }), C_MOUTH);
	}
	PackedVector2Array jw = smooth({ J(12, 5), J(26, 6), J(37, 5), J(36, 8.5f), J(29, 11.0f), J(18, 11.5f) }, 3);
	draw_shape(jw, C_SKIN, 1.8f);

	// face & muzzle: bare dark skin from the eye forward; deep, blunt nose
	PackedVector2Array face = smooth({ P(12, -11), P(17, -16.5f), P(25, -15.5f), P(33, -13.0f), P(41, -11.0f),
			P(46, -9.0f), P(48.5f, -4.5f), P(47, 1.0f), P(42, 4.0f), P(34, 5.5f), P(22, 6.5f), P(13, 5) }, 4);
	safe_fill(this, face, C_SKIN);
	draw_cel(face, C_SKIN_FAR, Vector2(-1.5f, -5.0f));
	// muzzle-top highlight
	draw_polyline(poly({ P(27, -13.0f), P(35, -11.2f), P(43, -9.2f) }), C_SKIN_LIGHT, 2.4f, true);
	// paranasal ridges along the muzzle side
	draw_polyline(poly({ P(27, -7.5f), P(34, -6.5f), P(41, -5.0f) }), C_SKIN_LIGHT, 1.3f, true);
	draw_polyline(poly({ P(28, -3.0f), P(34, -2.0f), P(39, -1.0f) }), C_SKIN_LIGHT, 1.0f, true);
	// nose pad
	safe_fill(this, smooth({ P(43.5f, -8.5f), P(47.5f, -7.5f), P(49, -3.0f), P(47, 1.0f), P(43.5f, 0.0f) }, 3), C_SKIN_FAR);
	PackedVector2Array fc = face;
	fc.push_back(face[0]);
	draw_polyline(fc, C_OUTLINE, 2.0f, true);
	// nostril
	safe_fill(this, ellipse(P(47.0f, -1.8f), 1.8f, 1.3f, 0.5f, 10), C_PUPIL);
	// mouth line
	if (jaw <= 0.02f) {
		draw_polyline(poly({ P(16, 6.0f), P(27, 6.3f), P(39, 4.6f) }), C_OUTLINE, 1.6f, true);
	}

	// cheek fur (lighter), sweeping forward under the eye onto the side of the
	// muzzle and back to the jaw: frames the face
	PackedVector2Array cheek = smooth({ P(24, -2.0f), P(18, -4.5f), P(9, -3.5f), P(-4, 1), P(-15, 8), P(-7, 9.5f),
			P(-13, 14.5f), P(0, 13.0f), P(10, 8.5f), P(18, 3.5f) }, 3);
	safe_fill(this, cheek, C_FUR.lerp(C_FUR_LIGHT, 0.45f));
	// soft edge over the face; outlined only where it meets the background
	draw_outline_masked(cheek, { &hood, &face }, 1.6f);
	// fur flicks on the cheek
	draw_polyline(poly({ P(3, 3), P(12, -0.5f), P(20, -2.0f) }), C_FUR_SHADE, 1.1f, true);
	draw_polyline(poly({ P(-5, 8), P(5, 6.0f) }), C_FUR_SHADE, 1.1f, true);

	// eye: close-set under the heavy brow, amber iris, pale baboon eyelid
	Vector2 ec = P(18.0f, -10.5f);
	float erx = 5.2f, ery = 4.2f;
	safe_fill(this, ellipse(ec, erx, ery, 0.0f, 20), C_EYE);
	float look_x = 0.8f + gait * amp * 0.4f;
	float look_y = -0.8f * air * clamp01(-vy_n) + 0.6f * air * clamp01(vy_n) - look * 1.4f;
	Vector2 ic = ec + Vector2(look_x, look_y);
	draw_circle(ic, 3.2f, C_IRIS, true, -1.0f, true);
	draw_circle(ic + Vector2(0.4f, 0), 1.8f, C_PUPIL, true, -1.0f, true);
	draw_circle(ic + Vector2(1.1f, -1.2f), 0.9f, Color(1, 1, 1, 0.95f), true, -1.0f, true);
	float lid = Math::clamp(0.30f - brow * 0.25f + effort * 0.10f + (blink > 0 ? std::sin(blink * PI) : 0.0f) * 0.9f, 0.0f, 1.0f);
	if (lid > 0.02f) {
		float ly = ec.y - ery + lid * 2.0f * ery;
		PackedVector2Array lp;
		const int M = 14;
		for (int i = 0; i <= M; i++) {
			float a = PI + PI * i / M;
			Vector2 p = ec + Vector2(std::cos(a) * (erx + 0.6f), std::sin(a) * (ery + 0.6f));
			lp.push_back(Vector2(p.x, Math::min(p.y, ly)));
		}
		lp.push_back(Vector2(ec.x + erx + 0.6f, ly + 0.5f));
		lp.push_back(Vector2(ec.x - erx - 0.6f, ly + 0.5f));
		safe_fill(this, lp, C_LID);
		draw_polyline(poly({ Vector2(ec.x - erx, ly), Vector2(ec.x + erx, ly) }), C_OUTLINE, 1.3f, true);
	}
	PackedVector2Array eye_ol = ellipse(ec, erx, ery, 0.0f, 20);
	eye_ol.push_back(eye_ol[0]);
	draw_polyline(eye_ol, C_OUTLINE, 1.5f, true);

	// heavy brow ridge (raises with surprise / effort), tucked under the crown fur
	float br = brow * 3.0f;
	PackedVector2Array brow_p = smooth({ P(10, -15 - br * 0.5f), P(14, -19.5f - br), P(23, -19.0f - br * 0.7f), P(28, -15.5f), P(22, -15.0f - br * 0.4f), P(13, -14.5f - br * 0.5f) }, 3);
	draw_shape(brow_p, C_SKIN, 1.6f);
	draw_polyline(poly({ P(13, -18.0f - br), P(22, -17.8f - br * 0.7f) }), C_SKIN_LIGHT, 1.2f, true);
	// forehead fringe overlapping the top of the brow
	PackedVector2Array fringe = smooth({ P(6, -24), P(18, -24.5f), P(28, -20.0f), P(21, -19.5f - br), P(12, -20.0f - br), P(5, -18) }, 3);
	safe_fill(this, fringe, C_FUR);
	draw_outline_masked(fringe, { &hood }, 1.8f);

	draw_set_transform_matrix(Transform2D());
}

void BaboonRig::draw_neck() {
	Vector2 a = shoulder + rot(Vector2(6.0f, -4.0f), pitch);
	PackedVector2Array neckp = seg_poly(a, 15.0f, head_pos + rot(Vector2(-2.0f, 2.0f), head_ang), 13.0f, 0.0f, 0.0f);
	safe_fill(this, neckp, C_FUR);
	draw_cel(neckp, C_FUR_SHADE, Vector2(-2.0f, -6.0f));
	neck_inner = shrink(neckp, 3.0f);
	PackedVector2Array c = neckp;
	c.push_back(neckp[0]);
	draw_polyline(c, C_OUTLINE, 2.0f, true);
}

void BaboonRig::_draw() {
	if (!body) {
		return;
	}
	// back to front
	draw_leg(legs[1]); // far hind
	draw_leg(legs[3]); // far fore
	draw_tail();
	draw_neck();
	draw_torso();
	draw_leg(legs[0]); // near hind
	draw_leg(legs[2]); // near fore
	draw_mane();
	draw_head();
}
