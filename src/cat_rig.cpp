#include "cat_rig.h"
#include "baboon_rig.h" // DustFx
#include "big_cat.h"
#include "rig_util.h"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/geometry2d.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/packed_color_array.hpp>

#include <cmath>

using namespace godot;
using namespace godot::rig;
using catrig::hash1;
using catrig::profile3;

float catrig::hash1(float x) { return fract(std::sin(x * 12.9898f) * 43758.5453f); }

float catrig::profile3(float s, float a, float b, float c, float mid) {
	if (s < mid) {
		return lerpf(a, b, smooth01(s / mid));
	}
	return lerpf(b, c, smooth01((s - mid) / (1.0f - mid)));
}

void CatRig::_ready() {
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

void CatRig::_process(double p_delta) {
	if (!body || Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	float dt = Math::min((float)p_delta, 1.0f / 30.0f);
	t += dt;
	update_pose(dt);
	update_tail(dt);
	if (rig::view_rect(this, 600.0f).has_point(body->get_global_position())) {
		queue_redraw();
	}
}

void CatRig::update_pose(float dt) {
	const Vector2 vel = body->get_velocity();
	const bool ground = body->grounded;
	const float speed = (body->climbing ? std::abs(vel.y) : std::abs(vel.x)) / shape.scale;

	// --- turnaround: squash through zero width (heavier and slower than the baboon) ---
	{
		float tgt = (float)body->facing;
		float step = dt / 0.16f * 2.0f;
		facing_vis = tgt > facing_vis ? Math::min(facing_vis + step, tgt) : Math::max(facing_vis - step, tgt);
	}
	float fv = Math::clamp(facing_vis, -1.0f, 1.0f);
	float turn_k = 1.0f - std::abs(fv);
	set_scale(Vector2((fv < 0 ? -1.0f : 1.0f) * (0.3f + 0.7f * std::abs(fv)), 1.0f + 0.05f * turn_k) * shape.scale);
	const float fsign = facing_vis >= 0 ? 1.0f : -1.0f;
	// climbing: turned head-up against the trunk, which becomes its ground
	// (facing the trunk; the local frame's +x points up, +y into the trunk)
	climb = damp(climb, body->climbing ? 1.0f : 0.0f, 12.0f, dt);
	set_rotation(-fsign * climb * PI * 0.5f);
	hang = damp(hang, body->tail_hang ? 1.0f : 0.0f, 3.0f, dt);

	Vector2 lvel = Vector2(vel.x * fsign, vel.y) / shape.scale; // in rig units
	if (body->climbing) {
		lvel = Vector2(-vel.y, 0.0f) / shape.scale; // up the trunk is forward
	}
	Vector2 acc = (vel - prev_vel) / dt / shape.scale;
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
	if (body->stomp_count != seen_stomps) {
		seen_stomps = body->stomp_count;
		for (int i = 0; i < 9; i++) {
			const float s = i / 8.0f * 2.0f - 1.0f;
			dust->emit(gp + Vector2(fsign * 60.0f + s * 34.0f, -4), Vector2(s * 190.0f + fsign * 40.0f, -70.0f + 30.0f * std::abs(s)), 13.0f, 0.6f);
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
	startle = damp(startle, body->startle, body->startle > startle ? 24.0f : 6.0f, dt);
	crouch = damp(crouch, body->crouch * (1.0f - lie), 4.0f + 20.0f * body->startle, dt);
	snarl = damp(snarl, body->snarl, 10.0f, dt);
	pant = damp(pant, body->panting ? 1.0f : 0.0f, 3.0f, dt);
	coil = damp(coil, body->coil * (1.0f - lie), 6.0f, dt);
	fear = damp(fear, body->fear, 6.0f, dt);

	spring(squash, squash_v, 0.0f, 2.2f, 0.35f, dt);
	const float sq = Math::clamp(squash, -0.6f, 1.0f);

	// --- gait cycle ---
	stride_cur = lerpf(lerpf(shape.stride_walk, shape.stride_trot, walk_trot), shape.stride_gallop, gallop);
	duty_cur = lerpf(lerpf(0.68f, 0.45f, walk_trot), 0.28f, gallop);
	lift_cur = lerpf(lerpf(shape.lift_walk, shape.lift_trot, walk_trot), shape.lift_gallop, gallop);
	if (ground) {
		phase = fract(phase + lvel.x * dt / stride_cur);
	}
	const float P = phase * TAU;
	const float wa = amp * (1.0f - walk_trot) * (1.0f - gallop); // walk weight
	const float tr = amp * walk_trot * (1.0f - gallop);          // trot weight
	const float ga = amp * gallop;                               // gallop weight

	float hip_y = shape.hip_y, sh_y = shape.sh_y, half_len = shape.half_len;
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
		half_len += ga * (shape.gallop_stretch * std::cos(P - TAU * 0.30f) + 2.0f); // gentle: a big stretch reads as rubbery
		hip_y += ga * 6.0f; // running crouch
		sh_y += ga * 10.0f;
	}
	sh_y += lean * 8.0f;
	breathe = std::sin(t * 1.6f) * (1.0f - amp);
	sh_y += breathe * 1.2f;
	sh_y += pant * 2.0f * std::sin(t * 9.0f); // flanks heaving
	// stalking: belly low, shoulder blades up through the back line
	hip_y += crouch * 18.0f;
	sh_y += crouch * 24.0f - startle * 26.0f;
	hip_y += startle * 8.0f;
	// coiled: haunches gathered under, a little lower still
	hip_y += coil * 10.0f;
	sh_y += coil * 4.0f;
	half_len -= coil * 10.0f;
	hip_y += sq * 16.0f;
	sh_y += sq * 14.0f;
	half_len -= sq * 3.0f;
	hip_y += skid * 12.0f; // brake: haunches drop, forelegs brace
	sh_y -= skid * 4.0f;

	Vector2 g_hip(-half_len, hip_y), g_sh(half_len, sh_y);
	// leap: body stretched, pitched with vertical velocity
	Vector2 a_c(0.0f, shape.leap_y);
	float a_pitch = vy_n * 0.25f;
	Vector2 a_hip = a_c + rot(Vector2(-shape.leap_half, 2.0f), a_pitch);
	Vector2 a_sh = a_c + rot(Vector2(shape.leap_half, -4.0f), a_pitch);
	// sphinx: haunches folded, chest low, forelegs out in front
	Vector2 l_hip = shape.lie_hip, l_sh = shape.lie_sh + Vector2(0.0f, breathe * 1.5f);

	hip = lerpv(lerpv(g_hip, a_hip, air), l_hip, lie);
	shoulder = lerpv(lerpv(g_sh, a_sh, air), l_sh, lie);
	Vector2 sp = shoulder - hip;
	pitch = std::atan2(sp.y, sp.x);
	Vector2 n = Vector2(sp.y, -sp.x).normalized();
	float arch = 3.0f + ga * shape.gallop_arch * std::cos(P - TAU * 0.80f) - wa * 2.0f + air * vy_n * 4.0f + lie * 2.0f;
	spine_ctrl = (hip + shoulder) * 0.5f + n * arch;
	tail_base = hip + rot(shape.tail_off, pitch);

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
	Vector2 neck_base = shoulder + rot(shape.neck_off, pitch);
	Vector2 off = shape.head_off;
	off += Vector2(0.0f, 14.0f) * wa;                 // walking: head low, level with the back
	off += Vector2(14.0f, 14.0f) * ga;                // galloping: head stretched forward and down
	off += Vector2(-6.0f, -20.0f) * lie;              // lying: head up
	off += Vector2(-4.0f, -6.0f) * yawn;
	off += Vector2(12.0f, 22.0f) * crouch;            // stalking: head low, level, forward
	off += Vector2(-10.0f, -16.0f) * look_up;         // raised to look up into a tree
	off += Vector2(4.0f, 6.0f) * coil;                // coiled: head low, eyes on the prey
	off += Vector2(-22.0f, -16.0f) * startle;         // startled: head thrown back and up
	off += Vector2(-6.0f, 12.0f) * fear;              // bolting: head down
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

	float head_target_ang = pitch * 0.3f + ga * 0.12f + wa * 0.10f + look - yawn * 0.6f - lie * 0.04f + lean * 0.06f - air * vy_n * 0.12f + crouch * 0.06f + fear * 0.15f;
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

void CatRig::solve_leg(Leg &leg) {
	const float d = duty_cur;
	const float reach = stride_cur * d * amp;
	const float lift = lift_cur * amp;
	const float off = lerpf(lerpf(leg.off_walk, leg.off_trot, walk_trot), leg.off_gallop, gallop);
	const float q = fract(phase + off);
	const float depth = leg.near_side ? 0.0f : 5.0f;

	leg.root = leg.fore ? shoulder + rot(Vector2(4.0f, 22.0f), pitch) : hip + rot(Vector2(6.0f, 16.0f), pitch);

	float neutral = (leg.fore ? shape.fore_neutral : shape.hind_neutral) + depth;
	const float K = shape.leg_k;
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
	if (coil > 0.01f) { // hind feet drawn up under the body, ready to drive
		g = lerpv(g, Vector2(leg.fore ? neutral - 4.0f : neutral + 30.0f, 0.0f), coil * (1.0f - amp * 0.5f));
		heel = lerpf(heel, leg.fore ? 0.1f : 0.5f, coil);
	}
	// airborne: rising -> hinds trail, fores tuck; falling -> fores reach forward
	Vector2 a;
	float rising = clamp01(-vy_n), falling = clamp01(vy_n);
	if (leg.fore) {
		Vector2 tuck = leg.root + Vector2(34.0f, 44.0f) * K, reach_f = leg.root + Vector2(60.0f, 56.0f) * K;
		a = lerpv(lerpv(tuck, reach_f, falling), leg.root + Vector2(46.0f, 52.0f) * K, 1.0f - Math::max(rising, falling));
	} else {
		Vector2 trail = leg.root + Vector2(-64.0f, 52.0f) * K, tuck = leg.root + Vector2(16.0f, 60.0f) * K;
		a = lerpv(lerpv(trail, tuck, falling), leg.root + Vector2(-20.0f, 60.0f) * K, 1.0f - Math::max(rising, falling));
	}
	a += Vector2(depth * 2.0f, depth);
	// sphinx: forepaws out in front, hind feet folded flat alongside
	Vector2 l = leg.fore ? Vector2(neutral + 56.0f, 0.0f) : Vector2(-34.0f + depth * 2.0f, 0.0f);

	Vector2 contact = lerpv(lerpv(g, a, air), l, lie);
	heel = lerpf(lerpf(heel, 0.6f, air), leg.fore ? 0.0f : -1.0f, lie);

	if (leg.fore) {
		// digitigrade: toes down, wrist above and a little behind them
		float l1 = 42.0f * K, l2 = 44.0f * K;
		Vector2 wrist_t = contact + Vector2(-6.0f + heel * 4.0f, (-16.0f + heel * 3.0f) * K);
		wrist_t = lerpv(wrist_t, contact + Vector2(-26.0f, -7.0f), lie); // forearm along the ground
		wrist_t = keep_below(leg.root, wrist_t, 30.0f * K * (1.0f - lie));
		ik(leg.root, wrist_t, l1, l2, 1.0f, leg.joint, leg.ankle);
		leg.contact = leg.ankle + (contact - wrist_t);
		leg.tip = leg.contact + Vector2(14.0f - heel * 10.0f, heel * 5.0f) * shape.paw_k;
	} else {
		// long metatarsus with a high hock; flat on the ground when lying
		float ha = heel >= 0.0f ? lerpf(1.15f, 1.45f, heel) : lerpf(1.15f, 0.06f, -heel);
		Vector2 ankle_t = contact + Vector2(-4.0f - 40.0f * K * std::cos(ha), -6.0f - 40.0f * K * std::sin(ha));
		ankle_t = keep_below(leg.root, ankle_t, 30.0f * K * (1.0f - lie));
		ik(leg.root, ankle_t, 40.0f * K, 44.0f * K, -1.0f, leg.joint, leg.ankle);
		leg.contact = leg.ankle + (contact - ankle_t);
		leg.tip = leg.contact + Vector2(15.0f * shape.paw_k, 0.0f);
	}
}

void CatRig::update_tail(float dt) {
	// Rest shapes (absolute angles, degrees: 0 forward, 90 down, 180 back).
	// Standing: hangs in a loose J, the tufted tip curling back and up.
	static const float stand_deg[TAIL_N] = { 150, 138, 124, 112, 104, 98, 95, 94, 96, 101, 110, 124, 140, 156, 170 };
	// Running: carried out behind, the tip lifted (counterbalance).
	static const float run_deg[TAIL_N] = { 168, 171, 173, 175, 177, 179, 181, 183, 187, 192, 199, 207, 215, 223, 230 };
	// Lying: down to the ground, then along it.
	static const float lie_deg[TAIL_N] = { 118, 104, 96, 112, 140, 164, 176, 182, 186, 188, 188, 186, 182, 178, 172 };
	float rest[TAIL_N];
	float run_k = Math::max(clamp01(gallop * amp + air * 0.6f), climb); // climbing: out behind (down the trunk)
	for (int i = 0; i < TAIL_N; i++) {
		float a = lerpf(lerpf(stand_deg[i], run_deg[i], run_k), lie_deg[i], lie) * PI / 180.0f;
		// idle tip flicks
		float w = smoothstep(8.0f, 14.0f, (float)i);
		a += flick * w * 0.5f * std::sin(flick * 14.0f) * (1.0f - run_k);
		a += coil * w * 0.3f * std::sin(t * 15.0f);                  // coiled: the tip twitches
		a = lerpf(a, 100.0f * PI / 180.0f, fear * 0.55f * (1.0f - w * 0.5f)); // fear: held low
		// lying up in a tree: straight down off the bough, the tip curling a little
		a = lerpf(a, (i < 2 ? 130.0f - i * 25.0f : 88.0f + (i > 11 ? (i - 11) * 9.0f : 0.0f)) * PI / 180.0f, hang);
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
		Vector2 p = tail_pts[i] + dir(tail_a[i]) * shape.tail_seg;
		if (hang < 0.5f) {
			p.y = Math::min(p.y, -4.0f); // rests on the ground rather than through it
		}
		tail_pts[i + 1] = p;
	}
}

// ---------------------------------------------------------------- drawing

Vector2 CatRig::spine_at(float s) const {
	float u = 1.0f - s;
	return hip * (u * u) + spine_ctrl * (2.0f * u * s) + shoulder * (s * s);
}

Vector2 CatRig::spine_normal(float s) const {
	float u = 1.0f - s;
	Vector2 tg = ((spine_ctrl - hip) * (2.0f * u) + (shoulder - spine_ctrl) * (2.0f * s)).normalized();
	return Vector2(tg.y, -tg.x);
}

Transform2D CatRig::head_xform() const {
	return Transform2D(head_ang, head_pos);
}

// A soft-edged dot. The coats have hundreds, so they're all one small texture:
// the renderer batches those, where circles are a draw call or two each.
void CatRig::spot(Vector2 p_c, float p_r, const Color &p_color) {
	constexpr int N = 16;
	constexpr float R = 7.0f;
	if (dot.is_null()) {
		Ref<Image> img = Image::create_empty(N, N, false, Image::FORMAT_RGBA8);
		for (int y = 0; y < N; y++) {
			for (int x = 0; x < N; x++) {
				const float d = Vector2(x + 0.5f - N * 0.5f, y + 0.5f - N * 0.5f).length();
				img->set_pixel(x, y, Color(1.0f, 1.0f, 1.0f, Math::clamp(R + 0.5f - d, 0.0f, 1.0f)));
			}
		}
		dot = ImageTexture::create_from_image(img);
	}
	const float half = p_r * N * 0.5f / R;
	draw_texture_rect(dot, Rect2(p_c - Vector2(half, half), Vector2(half, half) * 2.0f), false, p_color);
}

void CatRig::draw_shape(const PackedVector2Array &poly, const Color &fill, float outline) {
	if (poly.size() < 3) {
		return;
	}
	safe_fill(this, poly, fill);
	if (outline > 0.0f) {
		PackedVector2Array closed = poly;
		closed.push_back(poly[0]);
		draw_polyline(closed, look_c.outline, outline, true);
	}
}

void CatRig::draw_torso() {
	const int N = 26;
	std::vector<Vector2> top(N + 1), bot(N + 1);
	const float pouch_sag = shape.pouch * (1.0f + (pouch - hip.y) * 0.16f);
	for (int i = 0; i <= N; i++) {
		float s = (float)i / N;
		Vector2 c = spine_at(s), n = spine_normal(s);
		float rt = profile3(s, shape.top_rump, shape.top_waist, shape.top_chest, shape.top_mid);
		// shoulder blades: two bumps on the back line, near one behind the far one
		rt += scap_near * 7.0f * shape.scap * std::exp(-std::pow((s - 0.86f) / 0.06f, 2.0f));
		rt += scap_far * 4.0f * shape.scap * std::exp(-std::pow((s - 0.93f) / 0.05f, 2.0f));
		float rb = profile3(s, shape.bot_rump, shape.bot_waist, shape.bot_chest, shape.bot_mid);
		if (s > 0.85f) {
			rb = lerpf(rb, shape.bot_end, smoothstep(0.85f, 1.0f, s));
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
	safe_fill(this, poly, look_c.fur);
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
			safe_fill(this, (PackedVector2Array)r[i], look_c.belly.lerp(look_c.fur, look_c.belly_mix));
		}
	}
	draw_cel(this, poly, look_c.fur_shade, Vector2(-4.0f, -11.0f));
	draw_torso_coat(poly, top, bot);
	torso_inner = shrink(poly, 5.0f);
	// highlight along the back
	PackedVector2Array hl;
	for (int i = 3; i <= N - 7; i++) {
		hl.push_back(top[i] - spine_normal((float)i / N) * 4.0f);
	}
	draw_polyline(hl, look_c.fur_light, 3.0f, true);
	// haunch: the line of the thigh muscle over the hip
	{
		PackedVector2Array arc;
		for (int k = 0; k <= 8; k++) {
			float a = -0.3f + 1.6f * k / 8.0f;
			arc.push_back(hip + rot(Vector2(std::cos(a) * 26.0f + 6.0f, std::sin(a) * 30.0f - 4.0f), pitch));
		}
		draw_polyline(arc, look_c.fur_shade, 2.0f, true);
	}
	PackedVector2Array closed = poly;
	closed.push_back(poly[0]);
	draw_polyline(closed, look_c.outline, 2.4f, true);
}

void CatRig::draw_leg(const Leg &leg) {
	const bool fore = leg.fore;
	Color fur = leg.near_side ? look_c.fur : look_c.fur_far;
	Color shade = leg.near_side ? look_c.fur_shade : look_c.fur_far_shade;
	const float k = (leg.near_side ? 1.0f : 0.93f) * shape.limb_w, pk = (leg.near_side ? 1.0f : 0.93f) * shape.paw_k;
	PackedVector2Array limb;
	PackedVector2Array paw;
	if (fore) {
		PackedVector2Array upper = seg_poly(leg.root, 25.0f * k, leg.joint, 14.5f * k, 4.0f * k, 3.5f * k);
		PackedVector2Array lower = seg_poly(leg.joint, 13.5f * k, leg.ankle, 10.5f * k, 1.5f * k, 3.0f * k, 0.6f);
		limb = merge(upper, lower);
		paw = capsule(leg.contact + Vector2(-1.0f, -11.0f) * shape.paw_k, 13.0f * pk, leg.tip + Vector2(-3.0f, -9.5f) * shape.paw_k, 10.5f * pk, 14);
		paw = merge(paw, capsule(leg.ankle, 10.5f * k, leg.contact + Vector2(0, -11.0f) * shape.paw_k, 11.5f * pk, 10));
	} else {
		PackedVector2Array thigh = seg_poly(leg.root, 32.0f * k, leg.joint, 15.0f * k, 7.0f * k, 4.0f * k);
		PackedVector2Array shin = seg_poly(leg.joint, 14.5f * k, leg.ankle, 10.0f * k, 4.5f * k, 1.5f * k, 0.7f);
		PackedVector2Array meta = seg_poly(leg.ankle, 10.0f * k, leg.contact + Vector2(-2.0f, -10.0f) * shape.paw_k, 10.0f * pk, 0.0f, 0.0f);
		limb = merge(merge(thigh, shin), meta);
		paw = capsule(leg.contact + Vector2(0.0f, -10.0f) * shape.paw_k, 12.0f * pk, leg.tip + Vector2(-3.0f, -8.5f) * shape.paw_k, 9.5f * pk, 14);
	}
	limb = merge(limb, paw);
	safe_fill(this, limb, fur);
	draw_cel(this, limb, shade, Vector2(-4.0f, -5.0f));
	draw_leg_coat(leg, limb);
	PackedVector2Array closed = limb;
	if (closed.size() > 2) {
		closed.push_back(limb[0]);
		if (leg.near_side && torso_inner.size() > 2) {
			TypedArray<PackedVector2Array> parts = Geometry2D::get_singleton()->clip_polyline_with_polygon(closed, torso_inner);
			for (int i = 0; i < parts.size(); i++) {
				PackedVector2Array seg = parts[i];
				if (seg.size() > 1) {
					draw_polyline(seg, look_c.outline, 2.2f, true);
				}
			}
		} else {
			draw_polyline(closed, look_c.outline, 2.2f, true);
		}
	}
	// toes
	Vector2 tp = leg.tip + Vector2(-3.0f, -9.0f) * shape.paw_k;
	for (int i = 0; i < 2; i++) {
		Vector2 a = tp + Vector2((-5.0f - i * 7.0f) * shape.paw_k, 8.0f * pk);
		PackedVector2Array tl;
		tl.push_back(a);
		tl.push_back(a + Vector2(1.0f * shape.paw_k, -7.0f * pk));
		draw_polyline(tl, shade, 1.6f, true);
	}
}

void CatRig::draw_tail() {
	const int n = (int)tail_pts.size();
	auto width = [&](int i) { return lerpf(shape.tail_w0, shape.tail_w1, (float)i / (n - 1)); };
	PackedVector2Array poly = capsule(tail_pts[0], width(0), tail_pts[1], width(1), 12);
	for (int i = 1; i < n - 1; i++) {
		PackedVector2Array m = merge(poly, capsule(tail_pts[i], width(i), tail_pts[i + 1], width(i + 1), 12));
		if (m.size() > 2) {
			poly = m;
		}
	}
	draw_shape(poly, look_c.fur, 2.2f);
	draw_tail_end(poly);
}

void CatRig::_draw() {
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
	draw_front();
	draw_head();
}
