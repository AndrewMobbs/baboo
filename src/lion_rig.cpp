#include "lion_rig.h"
#include "baboon_rig.h" // DustFx
#include "lion.h"
#include "rig_util.h"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/geometry2d.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/packed_color_array.hpp>

#include <cmath>

using namespace godot;
using namespace godot::rig;

namespace {

// Palette: tawny male lion with a dark Serengeti mane, cartoon-cel style.
const Color C_OUTLINE = hex(0x2b1c10);
const Color C_FUR = hex(0xc99a5a);
const Color C_FUR_SHADE = hex(0xa2763f);
const Color C_FUR_LIGHT = hex(0xe3c08a);
const Color C_FUR_FAR = hex(0xa67b44);
const Color C_FUR_FAR_SHADE = hex(0x85602f);
const Color C_BELLY = hex(0xe8cf9f);
const Color C_MANE_IN = hex(0xb57c3a);  // golden near the face
const Color C_MANE_MID = hex(0x7d4b22); // rich brown
const Color C_MANE_OUT = hex(0x3a2313); // near-black tips (darker manes: older, fitter males)
const Color C_RUFF = hex(0xd5a45e);     // lighter fringe framing the face
const Color C_MUZZLE = hex(0xf1e5c8);   // whisker pads, chin, under the eyes
const Color C_NOSE = hex(0x9a5446);
const Color C_NOSE_DARK = hex(0x3d2320);
const Color C_IRIS = hex(0xc8902a);
const Color C_PUPIL = hex(0x140c06);
const Color C_TEAR = hex(0x3c2717);     // dark line from the inner eye down the nose
const Color C_MOUTH = hex(0x4e1a1a);
const Color C_TONGUE = hex(0xc26b68);
const Color C_TOOTH = hex(0xf5eedc);
const Color C_TUFT = hex(0x2c1b0f);     // tail tuft, ear backs
const Color C_EAR_IN = hex(0xe2cba0);

float hash1(float x) { return fract(std::sin(x * 12.9898f) * 43758.5453f); }

// smooth rump(a) -> waist(b) -> chest(c), with the waist at `mid`
float profile3(float s, float a, float b, float c, float mid) {
	if (s < mid) {
		return lerpf(a, b, smooth01(s / mid));
	}
	return lerpf(b, c, smooth01((s - mid) / (1.0f - mid)));
}

} // namespace

void LionRig::_ready() {
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	// Footfall offsets per gait. Order: near hind, far hind, near fore, far fore.
	// walk: lateral sequence (LH, LF, RH, RF); trot: diagonal pairs;
	// gallop: rotary (LH, RH, RF, LF), as cats gallop.
	legs[0] = { false, true, 0.00f, 0.00f, 0.00f };
	legs[1] = { false, false, 0.50f, 0.50f, 0.10f };
	legs[2] = { true, true, 0.25f, 0.50f, 0.62f };
	legs[3] = { true, false, 0.75f, 1.00f, 0.52f };

	dust = memnew(DustFx);
	dust->set_as_top_level(true);
	dust->set_z_index(1);
	add_child(dust);
	tail_pts.resize(TAIL_N + 1);
}

void LionRig::_process(double p_delta) {
	if (!body || Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	float dt = Math::min((float)p_delta, 1.0f / 30.0f);
	t += dt;
	update_pose(dt);
	update_tail(dt);
	queue_redraw();
}

void LionRig::update_pose(float dt) {
	const Vector2 vel = body->get_velocity();
	const bool ground = body->grounded;
	const float speed = std::abs(vel.x);

	// --- turnaround: squash through zero width (heavier and slower than the baboon) ---
	{
		float tgt = (float)body->facing;
		float step = dt / 0.16f * 2.0f;
		facing_vis = tgt > facing_vis ? Math::min(facing_vis + step, tgt) : Math::max(facing_vis - step, tgt);
	}
	float fv = Math::clamp(facing_vis, -1.0f, 1.0f);
	float turn_k = 1.0f - std::abs(fv);
	set_scale(Vector2((fv < 0 ? -1.0f : 1.0f) * (0.3f + 0.7f * std::abs(fv)), 1.0f + 0.05f * turn_k));
	const float fsign = facing_vis >= 0 ? 1.0f : -1.0f;

	Vector2 lvel(vel.x * fsign, vel.y);
	Vector2 acc = (vel - prev_vel) / dt;
	prev_vel = vel;
	acc.x *= fsign;
	accel_s = lerpv(accel_s, acc, 1.0f - std::exp(-12.0f * dt));

	// --- events ---
	Vector2 gp = get_global_position();
	if (body->jump_count != seen_jumps) {
		seen_jumps = body->jump_count;
		squash_v -= 3.5f;
		for (int i = 0; i < 6; i++) {
			float s = (i - 2.5f) * 0.4f;
			dust->emit(gp + Vector2(s * 30.0f - fsign * 40.0f, -4), Vector2(s * 70.0f, -25.0f), 10.0f, 0.55f);
		}
	}
	if (body->land_count != seen_lands) {
		seen_lands = body->land_count;
		float impact = clamp01(body->last_land_speed / 1200.0f);
		squash_v += 1.5f + 6.0f * impact;
		int n = 5 + (int)(impact * 9);
		for (int i = 0; i < n; i++) {
			float s = (float)i / (n - 1) * 2.0f - 1.0f;
			dust->emit(gp + Vector2(s * 70.0f, -4), Vector2(s * (100.0f + 160.0f * impact), -15.0f - 35.0f * impact), 9.0f + 7.0f * impact, 0.6f);
		}
	}
	if (body->yawn_count != seen_yawns) {
		seen_yawns = body->yawn_count;
		yawn_t = 0.0f;
	}
	yawn_t += dt;
	// open over ~0.7 s, hold, close by 2.4 s
	yawn = smoothstep(0.0f, 0.7f, yawn_t) * (1.0f - smoothstep(1.6f, 2.4f, yawn_t));

	// --- blends ---
	const float fwd = Math::max(lvel.x, 0.0f);
	walk_trot = damp(walk_trot, smoothstep(150.0f, 270.0f, fwd), 5.0f, dt);
	gallop = damp(gallop, smoothstep(330.0f, 520.0f, fwd), 5.0f, dt);
	amp = damp(amp, ground ? clamp01(speed / 40.0f) : 0.0f, ground ? 8.0f : 4.0f, dt);
	air = damp(air, ground ? 0.0f : 1.0f, ground ? 20.0f : 8.0f, dt);
	vy_n = damp(vy_n, Math::clamp(vel.y / 1000.0f, -1.0f, 1.0f), 10.0f, dt);
	skid = damp(skid, body->skidding ? 1.0f : 0.0f, 12.0f, dt);
	lean = damp(lean, Math::clamp(accel_s.x / 2200.0f, -1.0f, 1.0f), 6.0f, dt);
	const bool idle = ground && speed < 4.0f;
	idle_time = idle ? idle_time + dt : 0.0f;
	const bool lying = body->want_lie && speed < 10.0f && ground;
	lie = damp(lie, lying ? 1.0f : 0.0f, lying ? 2.0f : 3.5f, dt);
	crouch = damp(crouch, body->crouch * (1.0f - lie), 4.0f, dt);
	snarl = damp(snarl, body->snarl, 10.0f, dt);
	pant = damp(pant, body->panting ? 1.0f : 0.0f, 3.0f, dt);

	spring(squash, squash_v, 0.0f, 2.2f, 0.35f, dt);
	const float sq = Math::clamp(squash, -0.6f, 1.0f);

	// --- gait cycle ---
	stride_cur = lerpf(lerpf(150.0f, 250.0f, walk_trot), 380.0f, gallop);
	duty_cur = lerpf(lerpf(0.68f, 0.45f, walk_trot), 0.28f, gallop);
	lift_cur = lerpf(lerpf(16.0f, 26.0f, walk_trot), 44.0f, gallop);
	if (ground) {
		phase = fract(phase + lvel.x * dt / stride_cur);
	}
	const float P = phase * TAU;
	const float wa = amp * (1.0f - walk_trot) * (1.0f - gallop); // walk weight
	const float tr = amp * walk_trot * (1.0f - gallop);          // trot weight
	const float ga = amp * gallop;                               // gallop weight

	float hip_y = -112.0f, sh_y = -116.0f, half_len = 88.0f;
	{
		float bob = std::cos(2.0f * (P - PI * duty_cur));
		hip_y += (wa * 2.0f + tr * 5.0f) * bob;
		sh_y += (wa * 2.5f + tr * 5.0f) * bob;
		sh_y += wa * 3.0f; // walking: shoulders and head carried a little low
	}
	// gallop: hinds down near .06, fores near .56; extended flight ~.30,
	// gathered flight ~.80, with the spine stretching and flexing between them
	{
		hip_y += ga * 10.0f * std::cos(P - TAU * 0.06f);
		sh_y += ga * 12.0f * std::cos(P - TAU * 0.56f);
		float bounce = std::cos(2.0f * TAU * (phase - 0.06f));
		hip_y += ga * 5.0f * bounce;
		sh_y += ga * 5.0f * bounce;
		half_len += ga * (7.0f * std::cos(P - TAU * 0.30f) + 2.0f); // gentle: a big stretch reads as rubbery
		hip_y += ga * 6.0f; // running crouch
		sh_y += ga * 10.0f;
	}
	sh_y += lean * 8.0f;
	breathe = std::sin(t * 1.6f) * (1.0f - amp);
	sh_y += breathe * 1.2f;
	sh_y += pant * 2.0f * std::sin(t * 9.0f); // flanks heaving
	// stalking: belly low, shoulder blades up through the back line
	hip_y += crouch * 18.0f;
	sh_y += crouch * 24.0f;
	hip_y += sq * 16.0f;
	sh_y += sq * 14.0f;
	half_len -= sq * 3.0f;
	hip_y += skid * 12.0f; // brake: haunches drop, forelegs brace
	sh_y -= skid * 4.0f;

	Vector2 g_hip(-half_len, hip_y), g_sh(half_len, sh_y);
	// leap: body stretched, pitched with vertical velocity
	Vector2 a_c(0.0f, -118.0f);
	float a_pitch = vy_n * 0.25f;
	Vector2 a_hip = a_c + rot(Vector2(-91.0f, 2.0f), a_pitch);
	Vector2 a_sh = a_c + rot(Vector2(91.0f, -4.0f), a_pitch);
	// sphinx: haunches folded, chest low, forelegs out in front
	Vector2 l_hip(-82.0f, -46.0f), l_sh(74.0f, -70.0f + breathe * 1.5f);

	hip = lerpv(lerpv(g_hip, a_hip, air), l_hip, lie);
	shoulder = lerpv(lerpv(g_sh, a_sh, air), l_sh, lie);
	Vector2 sp = shoulder - hip;
	pitch = std::atan2(sp.y, sp.x);
	Vector2 n = Vector2(sp.y, -sp.x).normalized();
	float arch = 3.0f + ga * 7.0f * std::cos(P - TAU * 0.80f) - wa * 2.0f + air * vy_n * 4.0f + lie * 2.0f;
	spine_ctrl = (hip + shoulder) * 0.5f + n * arch;
	tail_base = hip + rot(Vector2(-30.0f, -14.0f), pitch);

	for (Leg &leg : legs) {
		solve_leg(leg);
	}
	// shoulder blades ride up through the back line while their leg bears weight
	float roll = Math::max(Math::max(wa, tr * 0.6f), crouch * amp * 1.3f) * (1.0f - lie);
	scap_near = damp(scap_near, legs[2].stance * roll, 12.0f, dt);
	scap_far = damp(scap_far, legs[3].stance * roll, 12.0f, dt);

	// belly pouch: the loose skin lags the hips' vertical motion
	spring(pouch, pouch_v, hip.y, 3.0f, 0.25f, dt);
	pouch = Math::clamp(pouch, hip.y - 8.0f, hip.y + 8.0f);

	// --- dust ---
	if (ground && ga > 0.6f) {
		float pf = fract(phase);
		bool hit = (step_dust_phase < 0.06f && pf >= 0.06f) || (step_dust_phase < 0.56f && pf >= 0.56f);
		if (hit) {
			dust->emit(gp + Vector2(-fsign * 50.0f, -4), Vector2(-fsign * 80.0f, -30.0f), 8.0f, 0.5f);
		}
		step_dust_phase = pf;
	}
	if (skid > 0.5f && std::fmod(t, 0.05f) < dt) {
		dust->emit(gp + Vector2(fsign * 90.0f, -4), Vector2(fsign * 90.0f, -45.0f), 11.0f, 0.6f);
	}

	// --- head ---
	Vector2 neck_base = shoulder + rot(Vector2(24.0f, -20.0f), pitch);
	Vector2 off = Vector2(44.0f, 0.0f);
	off += Vector2(0.0f, 14.0f) * wa;                 // walking: head low, level with the back
	off += Vector2(14.0f, 14.0f) * ga;                // galloping: head stretched forward and down
	off += Vector2(-6.0f, -20.0f) * lie;              // lying: head up
	off += Vector2(-4.0f, -6.0f) * yawn;
	off += Vector2(12.0f, 22.0f) * crouch;            // stalking: head low, level, forward
	off += Vector2(-10.0f, -16.0f) * look_up;         // raised to look up into a tree
	Vector2 head_target = neck_base + rot(off, pitch * 0.4f);
	if (!head_init) {
		head_pos = head_target;
		head_init = true;
	}
	spring2(head_pos, head_pos_v, head_target, 4.0f, 0.55f, dt);
	Vector2 hd = head_pos - head_target;
	if (hd.length() > 8.0f) {
		head_pos = head_target + hd.normalized() * 8.0f;
	}

	// look toward the target (only turns the head when not running)
	float look_tgt = 0.0f;
	Vector2 eye_tgt;
	if (body->has_look) {
		Vector2 L = get_global_transform().affine_inverse().xform(body->look_at);
		Vector2 d = L - head_pos;
		if (d.x > -20.0f) { // in front, or straight above
			look_tgt = Math::clamp(std::atan2(d.y, Math::max(d.x, 60.0f)) * 0.6f, -0.75f, 0.4f);
		}
		eye_tgt = Vector2(Math::clamp(d.x * 0.01f, -1.0f, 1.0f), Math::clamp(d.y * 0.01f, -1.0f, 1.0f)) * 1.6f;
	}
	look = damp(look, look_tgt * (1.0f - amp) * (1.0f - crouch), 3.0f, dt);
	look_up = clamp01((-look - 0.3f) / 0.45f);
	eye_look = lerpv(eye_look, eye_tgt, 1.0f - std::exp(-6.0f * dt));

	float head_target_ang = pitch * 0.3f + ga * 0.12f + wa * 0.10f + look - yawn * 0.6f - lie * 0.04f + lean * 0.06f - air * vy_n * 0.12f + crouch * 0.06f;
	spring(head_ang, head_ang_v, head_target_ang, 2.6f, 0.6f, dt);

	// mane trails the head and streams back at speed
	Vector2 mane_tgt = -head_pos_v * 0.03f + Vector2(-lvel.x * 0.014f, 0.0f);
	mane_tgt.x = Math::clamp(mane_tgt.x, -12.0f, 6.0f);
	mane_tgt.y = Math::clamp(mane_tgt.y, -6.0f, 6.0f);
	spring2(mane_lag, mane_lag_v, mane_tgt, 2.2f, 0.4f, dt);

	// --- face and tail timers ---
	blink_timer -= dt;
	if (blink_timer <= 0.0f) {
		blink_timer = 2.5f + hash1(t) * 4.0f;
		blink = 1.0f;
	}
	blink = Math::max(0.0f, blink - dt * 6.0f);
	ear_timer -= dt;
	if (ear_timer <= 0.0f) {
		ear_timer = 2.0f + hash1(t + 3.1f) * 4.0f;
		ear_flick = idle ? 1.0f : 0.0f;
	}
	ear_flick = Math::max(0.0f, ear_flick - dt * 5.0f);
	flick_timer -= dt;
	if (flick_timer <= 0.0f) {
		flick_timer = 1.5f + hash1(t + 7.7f) * 3.0f;
		flick = 1.0f;
	}
	flick = Math::max(0.0f, flick - dt * 1.2f);
}

void LionRig::solve_leg(Leg &leg) {
	const float d = duty_cur;
	const float reach = stride_cur * d * amp;
	const float lift = lift_cur * amp;
	const float off = lerpf(lerpf(leg.off_walk, leg.off_trot, walk_trot), leg.off_gallop, gallop);
	const float q = fract(phase + off);
	const float depth = leg.near_side ? 0.0f : 5.0f;

	leg.root = leg.fore ? shoulder + rot(Vector2(4.0f, 22.0f), pitch) : hip + rot(Vector2(6.0f, 16.0f), pitch);

	float neutral = (leg.fore ? 82.0f : -66.0f) + depth;
	Vector2 g;
	float heel; // 0 planted .. 1 paw curled / hock flexed
	if (q < d) {
		float s = q / d;
		g = Vector2(neutral + reach * (0.5f - s), 0.0f);
		heel = smoothstep(0.55f, 1.0f, s) * 0.8f;
		leg.stance = std::sin(PI * s);
	} else {
		float s = (q - d) / (1.0f - d);
		float e = s * s * (3.0f - 2.0f * s);
		g = Vector2(neutral + reach * (e - 0.5f), -lift * std::pow(std::sin(PI * s), 0.8f));
		heel = 0.8f + 0.2f * std::sin(PI * s) - 0.8f * s;
		leg.stance = 0.0f;
	}
	if (skid > 0.01f) {
		g = lerpv(g, Vector2(leg.fore ? neutral + 40.0f : neutral + 18.0f, 0.0f), skid);
		heel = lerpf(heel, 0.1f, skid);
	}
	// airborne: rising -> hinds trail, fores tuck; falling -> fores reach forward
	Vector2 a;
	float rising = clamp01(-vy_n), falling = clamp01(vy_n);
	if (leg.fore) {
		Vector2 tuck = leg.root + Vector2(34.0f, 44.0f), reach_f = leg.root + Vector2(60.0f, 56.0f);
		a = lerpv(lerpv(tuck, reach_f, falling), leg.root + Vector2(46.0f, 52.0f), 1.0f - Math::max(rising, falling));
	} else {
		Vector2 trail = leg.root + Vector2(-64.0f, 52.0f), tuck = leg.root + Vector2(16.0f, 60.0f);
		a = lerpv(lerpv(trail, tuck, falling), leg.root + Vector2(-20.0f, 60.0f), 1.0f - Math::max(rising, falling));
	}
	a += Vector2(depth * 2.0f, depth);
	// sphinx: forepaws out in front, hind feet folded flat alongside
	Vector2 l = leg.fore ? Vector2(neutral + 56.0f, 0.0f) : Vector2(-34.0f + depth * 2.0f, 0.0f);

	Vector2 contact = lerpv(lerpv(g, a, air), l, lie);
	heel = lerpf(lerpf(heel, 0.6f, air), leg.fore ? 0.0f : -1.0f, lie);

	if (leg.fore) {
		// digitigrade: toes down, wrist above and a little behind them
		float l1 = 42.0f, l2 = 44.0f;
		Vector2 wrist_t = contact + Vector2(-6.0f + heel * 4.0f, -16.0f + heel * 3.0f);
		wrist_t = lerpv(wrist_t, contact + Vector2(-26.0f, -7.0f), lie); // forearm along the ground
		wrist_t = keep_below(leg.root, wrist_t, 30.0f * (1.0f - lie));
		ik(leg.root, wrist_t, l1, l2, 1.0f, leg.joint, leg.ankle);
		leg.contact = leg.ankle + (contact - wrist_t);
		leg.tip = leg.contact + Vector2(14.0f - heel * 10.0f, heel * 5.0f);
	} else {
		// long metatarsus with a high hock; flat on the ground when lying
		float ha = heel >= 0.0f ? lerpf(1.15f, 1.45f, heel) : lerpf(1.15f, 0.06f, -heel);
		Vector2 ankle_t = contact + Vector2(-4.0f - 40.0f * std::cos(ha), -6.0f - 40.0f * std::sin(ha));
		ankle_t = keep_below(leg.root, ankle_t, 30.0f * (1.0f - lie));
		ik(leg.root, ankle_t, 40.0f, 44.0f, -1.0f, leg.joint, leg.ankle);
		leg.contact = leg.ankle + (contact - ankle_t);
		leg.tip = leg.contact + Vector2(15.0f, 0.0f);
	}
}

void LionRig::update_tail(float dt) {
	// Rest shapes (absolute angles, degrees: 0 forward, 90 down, 180 back).
	// Standing: hangs in a loose J, the tufted tip curling back and up.
	static const float stand_deg[TAIL_N] = { 150, 138, 124, 112, 104, 98, 95, 94, 96, 101, 110, 124, 140, 156, 170 };
	// Running: carried out behind, the tip lifted (counterbalance).
	static const float run_deg[TAIL_N] = { 168, 171, 173, 175, 177, 179, 181, 183, 187, 192, 199, 207, 215, 223, 230 };
	// Lying: down to the ground, then along it.
	static const float lie_deg[TAIL_N] = { 118, 104, 96, 112, 140, 164, 176, 182, 186, 188, 188, 186, 182, 178, 172 };
	float rest[TAIL_N];
	float run_k = clamp01(gallop * amp + air * 0.6f);
	for (int i = 0; i < TAIL_N; i++) {
		float a = lerpf(lerpf(stand_deg[i], run_deg[i], run_k), lie_deg[i], lie) * PI / 180.0f;
		// idle tip flicks
		float w = smoothstep(8.0f, 14.0f, (float)i);
		a += flick * w * 0.5f * std::sin(flick * 14.0f) * (1.0f - run_k);
		rest[i] = a;
	}
	if (!tail_init) {
		for (int i = 0; i < TAIL_N; i++) {
			tail_a[i] = rest[i];
			tail_w[i] = 0.0f;
		}
		tail_init = true;
	}
	Vector2 acc = accel_s;
	acc.y += squash_v * 60.0f;
	for (int i = 0; i < TAIL_N; i++) {
		float target = (i == 0) ? rest[0] + pitch * 0.8f : tail_a[i - 1] + (rest[i] - rest[i - 1]);
		float k = 700.0f * (1.0f - 0.5f * i / TAIL_N);
		float c = 2.0f * std::sqrt(k) * 0.3f;
		Vector2 dv = dir(tail_a[i]);
		float torque = (acc.x * dv.y - acc.y * dv.x) * 0.010f * (0.4f + (float)i / TAIL_N);
		float sway = std::sin(t * 1.3f - i * 0.4f) * 4.0f * (1.0f - amp * 0.7f);
		tail_w[i] += (k * (target - tail_a[i]) - c * tail_w[i] + torque + sway) * dt;
	}
	for (int i = 0; i < TAIL_N; i++) {
		tail_a[i] += tail_w[i] * dt;
	}
	tail_pts[0] = tail_base;
	for (int i = 0; i < TAIL_N; i++) {
		Vector2 p = tail_pts[i] + dir(tail_a[i]) * 9.0f;
		p.y = Math::min(p.y, -4.0f); // rests on the ground rather than through it
		tail_pts[i + 1] = p;
	}
}

// ---------------------------------------------------------------- drawing

Vector2 LionRig::spine_at(float s) const {
	float u = 1.0f - s;
	return hip * (u * u) + spine_ctrl * (2.0f * u * s) + shoulder * (s * s);
}

Vector2 LionRig::spine_normal(float s) const {
	float u = 1.0f - s;
	Vector2 tg = ((spine_ctrl - hip) * (2.0f * u) + (shoulder - spine_ctrl) * (2.0f * s)).normalized();
	return Vector2(tg.y, -tg.x);
}

Transform2D LionRig::head_xform() const {
	return Transform2D(head_ang, head_pos);
}

void LionRig::draw_shape(const PackedVector2Array &poly, const Color &fill, float outline) {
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

void LionRig::draw_torso() {
	const int N = 26;
	std::vector<Vector2> top(N + 1), bot(N + 1);
	const float pouch_sag = 5.0f + (pouch - hip.y) * 0.8f;
	for (int i = 0; i <= N; i++) {
		float s = (float)i / N;
		Vector2 c = spine_at(s), n = spine_normal(s);
		float rt = profile3(s, 36.0f, 29.0f, 37.0f, 0.5f);
		// shoulder blades: two bumps on the back line, near one behind the far one
		rt += scap_near * 7.0f * std::exp(-std::pow((s - 0.86f) / 0.06f, 2.0f));
		rt += scap_far * 4.0f * std::exp(-std::pow((s - 0.93f) / 0.05f, 2.0f));
		float rb = profile3(s, 38.0f, 31.0f, 56.0f, 0.42f);
		if (s > 0.85f) {
			rb = lerpf(rb, 54.0f, smoothstep(0.85f, 1.0f, s));
		}
		rb += pouch_sag * std::exp(-std::pow((s - 0.26f) / 0.11f, 2.0f)); // primordial pouch
		top[i] = c + n * rt;
		bot[i] = c - n * (rb + (breathe * 1.5f) * smoothstep(0.5f, 0.9f, s));
		bot[i].y = Math::min(bot[i].y, -2.0f); // lying: belly on the ground
	}
	PackedVector2Array poly;
	for (int i = 0; i <= N; i++) {
		poly.push_back(top[i]);
	}
	{ // chest
		Vector2 a = top[N], b = bot[N], c = (a + b) * 0.5f, r = a - c;
		for (int k = 1; k < 10; k++) {
			poly.push_back(c + rot(r, PI * k / 10.0f) * Vector2(1.0f, 1.0f) + rot(Vector2(6.0f, 0), pitch) * std::sin(PI * k / 10.0f));
		}
	}
	for (int i = N; i >= 0; i--) {
		poly.push_back(bot[i]);
	}
	{ // rump: fuller round over the haunches
		Vector2 a = bot[0], b = top[0], c = (a + b) * 0.5f, r = a - c;
		for (int k = 1; k < 10; k++) {
			poly.push_back(c + rot(r, PI * k / 10.0f) * 1.08f - rot(Vector2(6.0f, 0), pitch) * std::sin(PI * k / 10.0f));
		}
	}
	torso_poly = poly;
	safe_fill(this, poly, C_FUR);
	// pale belly along the underside
	{
		PackedVector2Array belly;
		for (int i = 2; i <= N - 4; i++) {
			belly.push_back(bot[i]);
		}
		for (int i = N - 4; i >= 2; i--) {
			float s = (float)i / N;
			belly.push_back(bot[i] + spine_normal(s) * (7.0f + 3.0f * std::sin(PI * s)) * (1.0f - lie));
		}
		TypedArray<PackedVector2Array> r = Geometry2D::get_singleton()->intersect_polygons(belly, poly);
		for (int i = 0; i < r.size(); i++) {
			safe_fill(this, (PackedVector2Array)r[i], C_BELLY.lerp(C_FUR, 0.35f));
		}
	}
	draw_cel(this, poly, C_FUR_SHADE, Vector2(-4.0f, -11.0f));
	torso_inner = shrink(poly, 5.0f);
	// highlight along the back
	PackedVector2Array hl;
	for (int i = 3; i <= N - 7; i++) {
		hl.push_back(top[i] - spine_normal((float)i / N) * 4.0f);
	}
	draw_polyline(hl, C_FUR_LIGHT, 3.0f, true);
	// haunch: the line of the thigh muscle over the hip
	{
		PackedVector2Array arc;
		for (int k = 0; k <= 8; k++) {
			float a = -0.3f + 1.6f * k / 8.0f;
			arc.push_back(hip + rot(Vector2(std::cos(a) * 26.0f + 6.0f, std::sin(a) * 30.0f - 4.0f), pitch));
		}
		draw_polyline(arc, C_FUR_SHADE, 2.0f, true);
	}
	PackedVector2Array closed = poly;
	closed.push_back(poly[0]);
	draw_polyline(closed, C_OUTLINE, 2.4f, true);
}

void LionRig::draw_leg(const Leg &leg) {
	const bool fore = leg.fore;
	Color fur = leg.near_side ? C_FUR : C_FUR_FAR;
	Color shade = leg.near_side ? C_FUR_SHADE : C_FUR_FAR_SHADE;
	float k = leg.near_side ? 1.0f : 0.93f;
	PackedVector2Array limb;
	PackedVector2Array paw;
	if (fore) {
		PackedVector2Array upper = seg_poly(leg.root, 25.0f * k, leg.joint, 14.5f * k, 4.0f * k, 3.5f * k);
		PackedVector2Array lower = seg_poly(leg.joint, 13.5f * k, leg.ankle, 10.5f * k, 1.5f * k, 3.0f * k, 0.6f);
		limb = merge(upper, lower);
		paw = capsule(leg.contact + Vector2(-1.0f, -11.0f), 13.0f * k, leg.tip + Vector2(-3.0f, -9.5f), 10.5f * k, 14);
		paw = merge(paw, capsule(leg.ankle, 10.5f * k, leg.contact + Vector2(0, -11.0f), 11.5f * k, 10));
	} else {
		PackedVector2Array thigh = seg_poly(leg.root, 32.0f * k, leg.joint, 15.0f * k, 7.0f * k, 4.0f * k);
		PackedVector2Array shin = seg_poly(leg.joint, 14.5f * k, leg.ankle, 10.0f * k, 4.5f * k, 1.5f * k, 0.7f);
		PackedVector2Array meta = seg_poly(leg.ankle, 10.0f * k, leg.contact + Vector2(-2.0f, -10.0f), 10.0f * k, 0.0f, 0.0f);
		limb = merge(merge(thigh, shin), meta);
		paw = capsule(leg.contact + Vector2(0.0f, -10.0f), 12.0f * k, leg.tip + Vector2(-3.0f, -8.5f), 9.5f * k, 14);
	}
	limb = merge(limb, paw);
	safe_fill(this, limb, fur);
	draw_cel(this, limb, shade, Vector2(-4.0f, -5.0f));
	PackedVector2Array closed = limb;
	if (closed.size() > 2) {
		closed.push_back(limb[0]);
		if (leg.near_side && torso_inner.size() > 2) {
			TypedArray<PackedVector2Array> parts = Geometry2D::get_singleton()->clip_polyline_with_polygon(closed, torso_inner);
			for (int i = 0; i < parts.size(); i++) {
				PackedVector2Array seg = parts[i];
				if (seg.size() > 1) {
					draw_polyline(seg, C_OUTLINE, 2.2f, true);
				}
			}
		} else {
			draw_polyline(closed, C_OUTLINE, 2.2f, true);
		}
	}
	// toes
	Vector2 tp = leg.tip + Vector2(-3.0f, -9.0f);
	for (int i = 0; i < 2; i++) {
		Vector2 a = tp + Vector2(-5.0f - i * 7.0f, 8.0f * k);
		PackedVector2Array tl;
		tl.push_back(a);
		tl.push_back(a + Vector2(1.0f, -7.0f * k));
		draw_polyline(tl, shade, 1.6f, true);
	}
}

void LionRig::draw_tail() {
	const int n = (int)tail_pts.size();
	auto width = [&](int i) { return lerpf(8.5f, 3.6f, (float)i / (n - 1)); };
	PackedVector2Array poly = capsule(tail_pts[0], width(0), tail_pts[1], width(1), 12);
	for (int i = 1; i < n - 1; i++) {
		PackedVector2Array m = merge(poly, capsule(tail_pts[i], width(i), tail_pts[i + 1], width(i + 1), 12));
		if (m.size() > 2) {
			poly = m;
		}
	}
	draw_shape(poly, C_FUR, 2.2f);
	// black tuft (hides the "spur" of fused end vertebrae)
	Vector2 tip = tail_pts[n - 1];
	Vector2 tg = (tail_pts[n - 1] - tail_pts[n - 3]).normalized();
	Vector2 nn(-tg.y, tg.x);
	PackedVector2Array tuft = catmull_closed({ tail_pts[n - 3] + nn * 4.5f, tip + nn * 9.0f, tip + tg * 16.0f + nn * 3.0f,
			tip + tg * 20.0f, tip + tg * 14.0f - nn * 6.0f, tip - nn * 8.0f, tail_pts[n - 3] - nn * 4.5f }, 3);
	draw_shape(tuft, C_TUFT, 1.8f);
	PackedVector2Array hl;
	hl.push_back(tip + nn * 4.0f);
	hl.push_back(tip + tg * 12.0f + nn * 2.0f);
	draw_polyline(hl, C_MANE_MID, 1.6f, true);
}

void LionRig::draw_mane() {
	const Transform2D H = head_xform();
	// Blob control points: head-anchored around the crown and throat, shoulder-
	// anchored over the withers and chest; head-anchored ones carry the lag.
	auto Hp = [&](float x, float y, float lag) { return H.xform(Vector2(x, y)) + mane_lag * lag; };
	const float sw = 0.88f;
	Vector2 bn = spine_normal(sw);
	std::vector<Vector2> ctrl = {
		Hp(22, -30, 0.2f),                                           // forehead
		Hp(2, -46, 0.6f),                                            // crown
		Hp(-28, -46, 1.0f),                                          // behind the ears
		Hp(-50, -24, 1.2f),                                          // back of the head
		spine_at(sw - 0.06f) + bn * 32.0f + mane_lag * 0.8f,         // over the withers
		spine_at(sw - 0.08f) - bn * 8.0f + mane_lag * 0.5f,          // down the side of the shoulder
		shoulder + rot(Vector2(-8.0f, 42.0f), pitch) + mane_lag * 0.4f, // behind the top of the foreleg
		shoulder + rot(Vector2(34.0f, 58.0f), pitch) + mane_lag * 0.5f, // brisket fringe
		Hp(8, 54, 0.8f),                                             // throat
		Hp(32, 32, 0.4f),                                            // under the jaw
		Hp(34, 6, 0.0f),                                             // (behind the face)
		Hp(30, -14, 0.0f),
	};
	PackedVector2Array base = catmull_closed(ctrl, 4);
	Vector2 centroid;
	for (int i = 0; i < base.size(); i++) {
		centroid += base[i];
	}
	centroid /= (float)base.size();
	const Transform2D Hinv = H.affine_inverse();
	const float run = gallop * amp;

	PackedVector2Array mane = base;
	std::vector<Vector2> tips;
	const int nb = base.size();
	for (int i = 0; i < nb; i++) {
		Vector2 p = base[i];
		Vector2 hl = Hinv.xform(p);
		if (hl.x > 18.0f && hl.y < 36.0f) {
			continue; // the face front: no tufts
		}
		Vector2 tg = (base[(i + 1) % nb] - base[(i - 1 + nb) % nb]).normalized();
		Vector2 nr(tg.y, -tg.x);
		if (nr.dot(p - centroid) < 0) {
			nr = -nr;
		}
		// locks hang back and down (and stream back at speed) rather than bristling out
		Vector2 fall = Vector2(-0.55f - run * 0.6f, 0.65f).normalized();
		Vector2 dn = (nr + fall * 0.9f).normalized();
		Vector2 side(-dn.y, dn.x);
		float len = 12.0f + 7.0f * hash1((float)i + 0.5f);
		len *= 0.8f + 0.5f * smoothstep(-10.0f, 40.0f, (p - H.get_origin()).y); // longer lower down
		Vector2 flow = mane_lag * 0.8f + Vector2(-run * 9.0f, 2.0f) + side * std::sin(t * 2.2f + i * 0.7f) * 1.2f;
		Vector2 tip = p + dn * len + flow + side * 2.5f; // a slight curl
		PackedVector2Array tf;
		tf.push_back(p - side * 6.0f - dn * 4.0f);
		tf.push_back(p - side * 6.5f + dn * (len * 0.5f));
		tf.push_back(tip);
		tf.push_back(p + side * 5.0f + dn * (len * 0.62f));
		tf.push_back(p + side * 6.0f - dn * 4.0f);
		PackedVector2Array m = merge(mane, tf);
		if (m.size() > 2) {
			mane = m;
			tips.push_back(tip);
		}
	}
	// fill: golden near the face, rich brown, near-black at the outer tips
	const Vector2 face_c = H.xform(Vector2(20.0f, 2.0f));
	if (mane.size() > 2 && !Geometry2D::get_singleton()->triangulate_polygon(mane).is_empty()) {
		PackedColorArray cols;
		cols.resize(mane.size());
		for (int i = 0; i < mane.size(); i++) {
			float dd = mane[i].distance_to(face_c);
			Color c = C_MANE_IN.lerp(C_MANE_MID, smoothstep(30.0f, 75.0f, dd));
			c = c.lerp(C_MANE_OUT, smoothstep(65.0f, 115.0f, dd) * 0.85f);
			cols.set(i, c);
		}
		draw_polygon(mane, cols);
	}
	draw_cel(this, mane, Color(0.12f, 0.06f, 0.02f, 0.30f), Vector2(-4.0f, -10.0f));
	// strands following the flow
	for (size_t i = 0; i < tips.size(); i += 2) {
		Vector2 tp = tips[i];
		Vector2 d = (tp - centroid).normalized();
		PackedVector2Array l;
		l.push_back(tp - d * 26.0f);
		l.push_back(tp - d * 8.0f + Vector2(-run * 3.0f, 0));
		draw_polyline(l, Color(C_MANE_OUT, 0.55f), 1.8f, true);
	}
	PackedVector2Array closed = mane;
	if (closed.size() > 2) {
		closed.push_back(mane[0]);
		draw_polyline(closed, C_OUTLINE, 2.4f, true);
	}
}

void LionRig::draw_head() {
	draw_set_transform_matrix(head_xform());
	auto P = [](float x, float y) { return Vector2(x, y); };
	auto line = [&](std::initializer_list<Vector2> pts, const Color &c, float w) {
		PackedVector2Array p;
		for (const Vector2 &v : pts) {
			p.push_back(v);
		}
		draw_polyline(p, c, w, true);
	};
	const Vector2 LIGHT(-2.0f, -6.0f);

	// Head-local: +x forward, origin mid-cranium. Long straight nose bridge to a
	// broad nose at x ~ 60; deep, square muzzle; small round ears in the mane.

	// face ruff: lighter fringe framing the face
	{
		std::vector<Vector2> rp = { P(28, -33), P(14, -40), P(-6, -38), P(-20, -24), P(-24, -2), P(-18, 22),
			P(-4, 38), P(14, 46), P(32, 40), P(40, 22), P(42, 0) };
		PackedVector2Array ruff = catmull_closed(rp, 4);
		PackedVector2Array tufted = ruff;
		for (int i = 0; i < ruff.size(); i += 3) {
			Vector2 p = ruff[i];
			if (p.x > 30.0f) {
				continue;
			}
			Vector2 nr = (p - P(10, 2)).normalized();
			Vector2 tg(-nr.y, nr.x);
			PackedVector2Array tf;
			tf.push_back(p - tg * 6.0f - nr * 3.0f);
			tf.push_back(p - tg * 3.0f + nr * 4.0f);
			tf.push_back(p + nr * (5.0f + 3.0f * hash1((float)i)) + Vector2(-2.5f, 1.5f));
			tf.push_back(p + tg * 6.0f - nr * 3.0f);
			PackedVector2Array m = merge(tufted, tf);
			if (m.size() > 2) {
				tufted = m;
			}
		}
		safe_fill(this, tufted, C_RUFF);
		draw_cel(this, tufted, C_MANE_IN, LIGHT);
		PackedVector2Array c = tufted;
		c.push_back(tufted[0]);
		draw_polyline(c, Color(C_OUTLINE, 0.7f), 1.6f, true);
	}

	// ears: small and round, dark-backed, half buried in the mane
	{
		float ef = ear_flick * std::sin(ear_flick * 18.0f) * 0.35f - yawn * 0.4f - snarl * 0.55f - crouch * 0.2f;
		Vector2 ec = P(-6, -36);
		draw_shape(ellipse(ec, 9.5f, 11.5f, -0.35f + ef, 18), C_TUFT, 2.0f);
		safe_fill(this, ellipse(ec + rot(P(2.5f, 1.5f), ef), 6.0f, 8.0f, -0.35f + ef, 14), C_EAR_IN);
	}

	// jaw: hinge behind the mouth corner; opens for the yawn
	const float jaw = Math::max(Math::max(yawn * 0.95f, snarl * 0.45f), pant * (0.17f + 0.06f * std::sin(t * 18.0f)));
	const Vector2 hinge = P(10, 12);
	auto J = [&](float x, float y) { return hinge + rot(P(x, y) - hinge, jaw); };
	const Color chin_col = C_MUZZLE.lerp(C_FUR, 0.35f);
	if (jaw > 0.02f) {
		// mouth interior, tongue, lower canines
		safe_fill(this, catmull_closed({ P(14, 10), P(44, 12), P(60, 9), J(56, 20), J(40, 23), J(16, 18) }, 3), C_MOUTH);
		safe_fill(this, catmull_closed({ J(18, 17), J(36, 16), J(50, 18), J(44, 23), J(26, 22) }, 3), C_TONGUE);
		for (int i = 0; i < 2; i++) {
			Vector2 b = J(52.0f - i * 6.0f, 18.5f);
			Vector2 u = rot(P(0, -1), jaw);
			PackedVector2Array tooth;
			tooth.push_back(b - rot(P(1, 0), jaw) * 2.6f);
			tooth.push_back(b + u * (9.0f - i * 3.0f) + rot(P(1, 0), jaw) * 0.6f);
			tooth.push_back(b + rot(P(1, 0), jaw) * 2.6f);
			draw_shape(tooth, C_TOOTH, 1.2f);
		}
	}
	// chin: a rounded, slightly paler lower jaw
	PackedVector2Array chin = catmull_closed({ J(8, 13), J(32, 16), J(52, 16), J(57, 20), J(51, 27), J(34, 29), J(14, 24) }, 3);
	draw_shape(chin, chin_col, 2.0f);

	// skull and face, in profile: crown, slight stop between the eyes, then a long
	// straight bridge to a broad nose; deep, square muzzle; heavy jowls
	PackedVector2Array face = catmull_closed({ P(-20, -18), P(-4, -31), P(14, -31), P(24, -27), P(36, -23), P(50, -19),
			P(60, -16), P(66, -10), P(66, -2), P(63, 6), P(57, 13), P(44, 16), P(30, 16), P(18, 18), P(2, 21), P(-14, 14), P(-23, 0) }, 4);
	safe_fill(this, face, C_FUR);
	draw_cel(this, face, C_FUR_SHADE, LIGHT);
	// whisker pad and the pale patch under the eye
	const Color pad_col = C_MUZZLE.lerp(C_FUR, 0.25f);
	PackedVector2Array pad = catmull_closed({ P(42, -6), P(56, -6), P(64, 0), P(61, 9), P(54, 14), P(42, 15), P(35, 8) }, 3);
	safe_fill(this, pad, pad_col);
	safe_fill(this, catmull_closed({ P(9, -14), P(19, -14), P(28, -11), P(21, -8), P(11, -9) }, 3), C_MUZZLE);
	// whisker spots and whiskers
	for (int r = 0; r < 3; r++) {
		for (int c = 0; c < 4; c++) {
			draw_circle(P(44.0f + c * 4.2f + r * 1.5f, 1.0f + r * 3.4f), 0.95f, C_FUR_SHADE, true, -1.0f, true);
		}
	}
	for (int i = 0; i < 4; i++) {
		float a = 0.15f - 0.18f * i;
		Vector2 b = P(53.0f + i * 2.0f, 3.0f + i * 2.2f);
		line({ b, b + rot(P(28, 0), -a) + P(0, 4.0f + i * 2.0f) }, Color(1, 1, 1, 0.55f), 1.0f);
	}
	draw_outline_masked(this, face, {}, 2.2f, C_OUTLINE);
	// the long nose bridge
	line({ P(24, -26), P(38, -21.5f), P(52, -17.5f) }, C_FUR_LIGHT, 2.8f);
	// nose: broad pad with a darker leather edge
	PackedVector2Array nose = catmull_closed({ P(55, -17), P(63, -15), P(68, -9), P(66, -3), P(60, -4), P(56, -10) }, 3);
	draw_shape(nose, C_NOSE, 1.8f);
	line({ P(61, -4), P(66, -6) }, C_NOSE_DARK, 2.2f);
	line({ P(65, -2), P(64, 5), P(60, 10) }, C_OUTLINE, 1.6f); // philtrum to the lip
	if (jaw <= 0.02f) {
		line({ P(62, 8), P(56, 14), P(44, 16.5f), P(32, 15.5f) }, C_OUTLINE, 1.8f); // closed mouth
	} else {
		// upper canines, hanging from the lip
		for (int i = 0; i < 2; i++) {
			Vector2 b = P(54.0f - i * 6.0f, 13.5f);
			PackedVector2Array tooth;
			tooth.push_back(b + P(-2.6f, 0));
			tooth.push_back(b + P(0.4f, 10.0f - i * 3.0f) * Math::min(1.0f, jaw * 2.5f));
			tooth.push_back(b + P(2.6f, 0));
			draw_shape(tooth, C_TOOTH, 1.2f);
		}
	}

	// eye: almond, slanting down toward the nose; amber with a round pupil;
	// hooded by the brow; squeezed shut in a yawn
	{
		Vector2 ec = P(16, -19);
		PackedVector2Array eye = catmull_closed({ ec + P(-6.5f, -1.5f), ec + P(-1.5f, -4.8f), ec + P(6.5f, 1.0f), ec + P(1.0f, 3.6f) }, 5);
		safe_fill(this, eye, C_IRIS);
		// pupil forward and clear of the lid: looking ahead, not up
		Vector2 ic = ec + eye_look * 0.6f + P(2.4f, 1.3f);
		draw_circle(ic, 2.5f, C_PUPIL, true, -1.0f, true);
		draw_circle(ic + P(1.1f, -1.0f), 0.85f, Color(1, 1, 1, 0.9f), true, -1.0f, true);
		float lid = Math::clamp(0.32f + (blink > 0 ? std::sin(blink * PI) : 0.0f) * 0.9f + yawn * 0.9f + lie * 0.12f + snarl * 0.2f - look_up * 0.2f, 0.0f, 1.0f);
		// the lid line follows the eye's slant
		float l0 = ec.y - 4.8f + lid * 8.4f;
		auto lid_y = [&](float x) { return l0 + (x - ec.x) * 0.22f; };
		PackedVector2Array lp;
		for (int i = 0; i < eye.size(); i++) {
			lp.push_back(Vector2(eye[i].x, Math::min(eye[i].y, lid_y(eye[i].x))));
		}
		safe_fill(this, lp, C_FUR);
		line({ Vector2(ec.x - 6.5f, lid_y(ec.x - 6.5f)), Vector2(ec.x + 6.5f, lid_y(ec.x + 6.5f)) }, C_OUTLINE, 1.7f);
		PackedVector2Array ol = eye;
		ol.push_back(eye[0]);
		draw_polyline(ol, C_OUTLINE, 2.0f, true);
		// tear line from the inner corner down the side of the nose
		line({ ec + P(6.0f, 1.5f), ec + P(11.0f, 7.0f), ec + P(17.0f, 14.0f) }, C_TEAR, 1.8f);
		// heavy brow
		const float bl = snarl * 1.8f; // frown: the brow comes down
		PackedVector2Array brow = catmull_closed({ ec + P(-9, -6), ec + P(-2, -10.0f - yawn * 2.0f + bl), ec + P(8, -7.5f + bl),
				ec + P(10, -3.5f), ec + P(2, -5.5f), ec + P(-7, -3.5f) }, 3);
		safe_fill(this, brow, C_FUR_SHADE);
		line({ ec + P(-8, -4.0f), ec + P(2, -5.8f), ec + P(10, -3.0f) }, C_OUTLINE, 1.8f);
	}
	draw_set_transform_matrix(Transform2D());
}

void LionRig::_draw() {
	if (!body) {
		return;
	}
	// back to front
	draw_leg(legs[1]); // far hind
	draw_leg(legs[3]); // far fore
	draw_tail();
	draw_torso();
	draw_leg(legs[0]); // near hind
	draw_leg(legs[2]); // near fore
	draw_mane();
	draw_head();
}
