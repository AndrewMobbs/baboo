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
	project_pose();
	if (rig::view_rect(this, 600.0f).has_point(body->get_global_position())) {
		queue_redraw();
	}
}

void CatRig::update_pose(float dt) {
	const Vector2 vel = body->get_velocity();
	const bool ground = body->grounded;
	const float speed = (body->climbing ? std::abs(vel.y) : std::abs(vel.x)) / shape.scale;

	// --- turnaround ---
	update_turn(dt);
	set_scale(Vector2(facing_vis < 0.0f ? -1.0f : 1.0f, 1.0f) * shape.scale);
	const float fsign = facing_vis >= 0 ? 1.0f : -1.0f;
	// climbing: turned head-up against the trunk, which becomes its ground
	// (facing the trunk; the local frame's +x points up, +y into the trunk)
	// (it's round to face the trunk before it swings up it)
	const bool round = fsign * body->facing > 0.0f;
	climb = damp(climb, body->climbing && round ? 1.0f : 0.0f, 12.0f, dt);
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
	if (turn_face > 0.0f && leg.fore == leg.near_side) {
		// turning on the spot: steps round, one diagonal pair and then the other
		// (they change places as the drawing is mirrored, half way)
		g.y -= 13.0f * std::abs(std::sin(PI * facing_vis)) * (1.0f - amp);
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

// Turn each part toward `facing`, the head first and the rest after it.
void CatRig::update_turn(float dt) {
	const float tgt = (float)body->facing;
	const float hurry = body->climbing ? 2.0f : 1.0f; // onto a trunk: quickly round, then up it
	yaw_head.a = Math::move_toward(yaw_head.a, tgt, dt * hurry * 2.0f / shape.turn_time);
	yaw_sh.a = damp(yaw_sh.a, yaw_head.a, 30.0f * hurry, dt);
	yaw_hip.a = damp(yaw_hip.a, yaw_sh.a, 30.0f * hurry, dt);
	yaw_tail.a = damp(yaw_tail.a, yaw_hip.a, 16.0f, dt);
	const float before = facing_vis;
	Yaw *parts[] = { &yaw_head, &yaw_sh, &yaw_hip, &yaw_tail };
	for (Yaw *y : parts) {
		if (std::abs(y->a - tgt) < 0.004f) {
			y->a = tgt;
		}
		y->c = std::sin(y->a * PI * 0.5f);
		y->s = std::abs(y->a) >= 1.0f ? 0.0f : std::cos(y->a * PI * 0.5f);
	}
	// The drawing is mirrored as the body passes the middle. It's symmetrical
	// then, and the near and far legs change places, so it doesn't show.
	const float mid = (yaw_sh.c + yaw_hip.c) * 0.5f;
	facing_vis = mid != 0.0f ? Math::clamp((yaw_sh.a + yaw_hip.a) * 0.5f, -1.0f, 1.0f) : before;
	if ((mid < 0.0f) != (facing_vis < 0.0f)) {
		facing_vis = mid < 0.0f ? -0.0001f : 0.0001f;
	}
	if ((before < 0.0f) != (facing_vis < 0.0f)) {
		phase = fract(phase + 0.5f * (1.0f - gallop)); // each foot carries on with its own step
	}
	turn_face = std::sqrt(Math::max(0.0f, 1.0f - mid * mid));
	if (yaw_sh.a == tgt && yaw_hip.a == tgt) {
		turn_face = 0.0f;
	}
	const float sign = facing_vis < 0.0f ? -1.0f : 1.0f;
	for (Yaw *y : parts) {
		y->c *= sign;
	}
}

// The pose is worked out side on. Part way round, seen from above, distances
// along the body shorten and the left and right legs move apart, but limbs,
// ribcage and head keep their thickness: they're round, not flat.
void CatRig::project_pose() {
	hip0 = hip;
	ctrl0 = spine_ctrl;
	shoulder0 = shoulder;
	head_at = head_pos;
	if (turn_face <= 0.0f && yaw_head.s <= 0.0f && yaw_tail.s <= 0.0f) {
		return;
	}
	const float mid = (yaw_sh.c + yaw_hip.c) * 0.5f;
	hip.x = hip0.x * yaw_hip.c;
	shoulder.x = shoulder0.x * yaw_sh.c;
	const float cx = (hip.x + shoulder.x) * 0.5f;
	hip.x = Math::min(hip.x, cx - 5.0f);
	shoulder.x = Math::max(shoulder.x, cx + 5.0f);
	spine_ctrl.x = cx + (ctrl0.x - (hip0.x + shoulder0.x) * 0.5f) * mid;
	head_at.x = shoulder.x + (head_pos.x - shoulder0.x) * (yaw_sh.c + yaw_head.c) * 0.5f;
	pitch *= mid;

	for (Leg &leg : legs) {
		const Yaw &y = leg.fore ? yaw_sh : yaw_hip;
		const float from = leg.fore ? shoulder0.x : hip0.x, to = leg.fore ? shoulder.x : hip.x;
		const float side = (leg.near_side ? -1.0f : 1.0f) * shape.stance_w * y.s;
		for (Vector2 *p : { &leg.root, &leg.joint, &leg.ankle, &leg.contact, &leg.tip }) {
			p->x = to + (p->x - from) * y.c + side;
		}
	}

	Vector2 prev = tail_pts[0];
	tail_pts[0].x = hip.x + (prev.x - hip0.x) * yaw_hip.c;
	for (int i = 1; i <= TAIL_N; i++) {
		const Vector2 cur = tail_pts[i];
		tail_pts[i].x = tail_pts[i - 1].x + (cur.x - prev.x) * lerpf(yaw_hip.c, yaw_tail.c, Math::min(1.0f, i / 6.0f));
		prev = cur;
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
	Vector2 tg = ((ctrl0 - hip0) * (2.0f * u) + (shoulder0 - ctrl0) * (2.0f * s)).normalized();
	return Vector2(tg.y * lerpf(yaw_hip.c, yaw_sh.c, s), -tg.x);
}

Transform2D CatRig::head_xform() const {
	if (yaw_head.s <= 0.0f && yaw_head.c > 0.0f) {
		return Transform2D(head_ang, head_at);
	}
	// past the middle ahead of the body: mirrored
	const Transform2D h(head_ang * std::abs(yaw_head.c), Vector2());
	const float m = yaw_head.c < 0.0f ? -1.0f : 1.0f;
	return Transform2D(Vector2(h.columns[0].x * m, h.columns[0].y), Vector2(h.columns[1].x * m, h.columns[1].y), head_at);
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
	const float blades = shape.scap * (1.0f - turn_face); // shortened, they'd be spikes
	const float pouch_sag = shape.pouch * (1.0f + (pouch - hip.y) * 0.16f);
	for (int i = 0; i <= N; i++) {
		float s = (float)i / N;
		Vector2 c = spine_at(s), n = spine_normal(s);
		float rt = profile3(s, shape.top_rump, shape.top_waist, shape.top_chest, shape.top_mid);
		// shoulder blades: two bumps on the back line, near one behind the far one
		rt += scap_near * 7.0f * blades * std::exp(-std::pow((s - 0.86f) / 0.06f, 2.0f));
		rt += scap_far * 4.0f * blades * std::exp(-std::pow((s - 0.93f) / 0.05f, 2.0f));
		float rb = profile3(s, shape.bot_rump, shape.bot_waist, shape.bot_chest, shape.bot_mid);
		if (s > 0.85f) {
			rb = lerpf(rb, shape.bot_end, smoothstep(0.85f, 1.0f, s));
		}
		rb += pouch_sag * std::exp(-std::pow((s - 0.26f) / 0.11f, 2.0f)); // primordial pouch
		top[i] = c + n * rt;
		bot[i] = c - n * (rb + (breathe * 1.5f) * smoothstep(0.5f, 0.9f, s));
		bot[i].y = Math::min(bot[i].y, -2.0f); // lying: belly on the ground
	}
	// face on, a cat is narrower than it is deep
	const float side_on = 1.0f - turn_face, cap = lerpf(1.0f, 0.72f, turn_face);
	PackedVector2Array poly;
	for (int i = 0; i <= N; i++) {
		poly.push_back(top[i]);
	}
	{ // chest
		Vector2 a = top[N], b = bot[N], c = (a + b) * 0.5f, r = a - c;
		for (int k = 1; k < 10; k++) {
			poly.push_back(c + rot(r, PI * k / 10.0f) * Vector2(cap, 1.0f) + rot(Vector2(6.0f * side_on, 0), pitch) * std::sin(PI * k / 10.0f));
		}
	}
	for (int i = N; i >= 0; i--) {
		poly.push_back(bot[i]);
	}
	{ // rump: fuller round over the haunches
		Vector2 a = bot[0], b = top[0], c = (a + b) * 0.5f, r = a - c;
		for (int k = 1; k < 10; k++) {
			poly.push_back(c + rot(r, PI * k / 10.0f) * Vector2(1.08f * cap, 1.08f) - rot(Vector2(6.0f * side_on, 0), pitch) * std::sin(PI * k / 10.0f));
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
		draw_polyline(arc, Color(look_c.fur_shade, 1.0f - smoothstep(0.2f, 0.6f, turn_face)), 2.0f, true);
	}
	PackedVector2Array closed = poly;
	closed.push_back(poly[0]);
	draw_polyline(closed, look_c.outline, 2.4f, true);
}

void CatRig::draw_leg(const Leg &leg) {
	const bool fore = leg.fore;
	// facing the viewer, both forelegs are near and both hind legs far
	const float face = fore ? yaw_sh.s : yaw_hip.s;
	const float far = leg.near_side ? (fore ? 0.0f : smoothstep(0.75f, 1.0f, face)) : (fore ? 1.0f - face * face : 1.0f);
	const Color fur = look_c.fur.lerp(look_c.fur_far, far);
	const Color shade = look_c.fur_shade.lerp(look_c.fur_far_shade, far);
	const float k = lerpf(1.0f, 0.93f, far) * shape.limb_w, pk = lerpf(1.0f, 0.93f, far) * shape.paw_k;
	const float upper_k = k * lerpf(1.0f, 0.76f, face); // shoulder and thigh are deep, not wide
	PackedVector2Array limb;
	PackedVector2Array paw;
	if (fore) {
		PackedVector2Array upper = seg_poly(leg.root, 25.0f * upper_k, leg.joint, 14.5f * k, 4.0f * k, 3.5f * k);
		PackedVector2Array lower = seg_poly(leg.joint, 13.5f * k, leg.ankle, 10.5f * k, 1.5f * k, 3.0f * k, 0.6f);
		limb = merge(upper, lower);
		paw = capsule(leg.contact + Vector2(-1.0f, -11.0f) * shape.paw_k, 13.0f * pk, leg.tip + Vector2(-3.0f, -9.5f) * shape.paw_k, 10.5f * pk, 14);
		paw = merge(paw, capsule(leg.ankle, 10.5f * k, leg.contact + Vector2(0, -11.0f) * shape.paw_k, 11.5f * pk, 10));
	} else {
		PackedVector2Array thigh = seg_poly(leg.root, 32.0f * upper_k, leg.joint, 15.0f * k, 7.0f * k * (1.0f - face), 4.0f * k * (1.0f - face));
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
		Vector2 a = tp + Vector2(lerpf(-5.0f - i * 7.0f, 6.5f - i * 7.0f, face) * shape.paw_k, 8.0f * pk);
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
	if (turn_face > 0.6f) { // facing the viewer: hindquarters, body, forelegs
		draw_tail();
		draw_leg(legs[1]);
		draw_leg(legs[0]);
		draw_torso();
		draw_leg_coat(legs[0], torso_poly); // the thigh's markings, on the haunch in front of it
		draw_leg(legs[3]);
		draw_leg(legs[2]);
		draw_front();
		draw_head();
		return;
	}
	draw_leg(legs[1]); // far hind
	draw_leg(legs[3]); // far fore
	draw_tail();
	draw_torso();
	draw_leg(legs[0]); // near hind
	draw_leg(legs[2]); // near fore
	draw_front();
	draw_head();
}

float CatRig::body_len() const {
	return clamp01((shoulder.x - hip.x) / Math::max(1.0f, shoulder0.x - hip0.x));
}

float CatRig::coat_keep(float h) const {
	return turn_face <= 0.0f ? 1.0f : smoothstep(h * 0.85f, h * 0.85f + 0.15f, body_len());
}

// The neck (round `at`) and chest from in front: a pale bib down the middle,
// spotted either side.
void CatRig::draw_chest_front(float face, const PackedVector2Array &neck, Vector2 at, float neck_r, Vector2 size, const Color &bib, const Color &ink, float r) {
	if (face <= 0.0f || torso_poly.size() < 3) {
		return;
	}
	Geometry2D *geo = Geometry2D::get_singleton();
	// on the front of the chest, coming round into view with it
	const Vector2 c = shoulder + Vector2(size.y * yaw_sh.c, size.y * 0.75f);
	const TypedArray<PackedVector2Array> parts = geo->intersect_polygons(ellipse(c, size.x * lerpf(0.6f, 1.0f, yaw_sh.s), size.y), merge(torso_inner, neck));
	for (int i = 0; i < parts.size(); i++) {
		safe_fill(this, (PackedVector2Array)parts[i], Color(bib, face));
	}
	for (int i = 0; i < 7; i++) {
		for (float d : { -1.0f, 1.0f }) {
			for (int k = 0; k < 2; k++) {
				const float h = hash1(i * 5.1f + k * 13.7f + d);
				const Vector2 p = c + Vector2(d * (size.x + 4.5f + k * 7.5f + 2.0f * h), (i - 3.2f + 0.5f * k + 0.4f * h) * 7.5f);
				if (geo->is_point_in_polygon(p, torso_inner) && !geo->is_point_in_polygon(p, neck)) {
					spot(p, r * (0.8f + 0.4f * h) * face, ink);
				}
			}
		}
	}
	for (int i = 0; i < 6; i++) { // round the neck, clear of the throat
		for (float d : { -1.0f, 1.0f }) {
			const float h = hash1(i * 9.1f + d);
			const float a = (-75.0f + 22.0f * i) * PI / 180.0f;
			const Vector2 p = at + Vector2(d * std::cos(a), std::sin(a)) * neck_r * ((i % 2) ? 0.55f : 0.82f);
			if (std::abs(p.x - c.x) > size.x || p.y < c.y - size.y) {
				spot(p, r * (0.75f + 0.4f * h) * face, ink);
			}
		}
	}
}

// A head from in front (c = 0, s = 1) or part way round to it. Points are
// placed in depth (n: toward the viewer's side when seen side on) on the same
// skull as the profile, so the features slide round it as it turns.
void CatRig::draw_face_front(const CatFace &f, float jaw, float c, float s) {
	draw_set_transform_matrix(head_xform());
	auto F = [c, s](float x, float y, float n) { return Vector2(x * c - n * s, y); };
	auto hull = [](std::initializer_list<Vector2> pts) {
		PackedVector2Array p;
		for (const Vector2 &v : pts) {
			p.push_back(v);
		}
		p = Geometry2D::get_singleton()->convex_hull(p);
		if (p.size() > 1) {
			p.remove_at(p.size() - 1); // convex_hull repeats the first point
		}
		return p;
	};
	auto line = [&](std::initializer_list<Vector2> pts, const Color &col, float w) {
		PackedVector2Array p;
		for (const Vector2 &v : pts) {
			p.push_back(v);
		}
		draw_polyline(p, col, w, true);
	};
	// how far a feature on side d of the face is turned to the viewer
	auto seen = [c, s](float d) { return clamp01(s * 0.9f + d * c * 0.6f); };
	const Color &out = look_c.outline, &fur = look_c.fur;
	const float W = f.skull_w, T = f.skull_top, B = f.skull_bot;
	const float nx = f.nose_x, ny = f.nose_y, ly = f.lip_y, mw = f.muzzle_w, bw = f.muzzle_base_w;

	// ears: the far one first
	for (float d : { -1.0f, 1.0f }) {
		const float flat = Math::min(1.0f, yawn * 0.4f + snarl * 0.6f + fear * 0.7f + startle * 0.4f + crouch * 0.2f);
		const Vector2 ec = F(f.ear.x, f.ear.y + 5.0f * flat, d * (f.ear_w + 2.0f * flat));
		const float tilt = -d * (0.45f + 0.7f * flat) * s - 0.4f * c;
		draw_shape(ellipse(ec, f.ear_r, f.ear_r * 1.08f, tilt, 16), f.ear_back, 1.8f);
		safe_fill(this, ellipse(ec + Vector2(d * s + 1.5f * c, 1.5f), f.ear_r * 0.62f, f.ear_r * 0.72f, tilt, 12), f.ear_in);
	}

	// mouth and lower jaw
	const float drop = f.jaw_gape * std::sin(jaw);
	const float jx = nx - 10.0f, jw = mw * 0.8f;
	if (jaw > 0.02f) {
		draw_shape(hull({ F(jx, ly - 3, mw * 0.9f), F(jx, ly - 3, -mw * 0.9f), F(9, ly - 1, bw * 0.85f), F(9, ly - 1, -bw * 0.85f), F(jx - 2, ly + 2 + drop, jw * 0.8f),
						F(jx - 2, ly + 2 + drop, -jw * 0.8f) }), f.mouth, 1.5f);
		safe_fill(this, ellipse(F(jx - 6, ly + 1.0f + drop * 0.8f, 0), mw * 0.5f, 1.5f + drop * 0.28f, 0.0f, 14), f.tongue);
		for (float d : { -1.0f, 1.0f }) {
			const Vector2 b = F(jx, ly + 2.0f + drop, d * jw * 0.6f);
			PackedVector2Array tooth;
			tooth.push_back(b + Vector2(-1.6f, 0.0f));
			tooth.push_back(b + Vector2(0.0f, -5.0f * Math::min(1.0f, jaw * 2.5f)));
			tooth.push_back(b + Vector2(1.6f, 0.0f));
			draw_shape(tooth, f.tooth, 1.0f);
		}
	}
	draw_shape(catmull_closed({ F(jx - 6, ly - 2 + drop, -jw), F(jx - 3, ly + f.chin * 0.55f + drop, -jw * 0.85f), F(jx, ly + f.chin + drop, -jw * 0.35f),
					   F(jx, ly + f.chin + drop, jw * 0.35f), F(jx - 3, ly + f.chin * 0.55f + drop, jw * 0.85f), F(jx - 6, ly - 2 + drop, jw) }, 3),
			f.white, 1.8f);

	// skull and muzzle
	std::vector<Vector2> sk;
	const Vector2 half[] = { { 0.4f, T }, { 0.82f, T * 0.76f }, { 1.0f, T * 0.3f }, { 0.95f, B * 0.25f }, { 0.68f, B * 0.8f }, { 0.28f, B } };
	for (int i = 0; i < 6; i++) {
		sk.push_back(Vector2(half[i].x * W, half[i].y));
	}
	for (int i = 5; i >= 0; i--) {
		sk.push_back(Vector2(-half[i].x * W, half[i].y));
	}
	const PackedVector2Array skull = catmull_closed(sk, 4);
	const PackedVector2Array snout = hull({ F(12, T * 0.75f, 5), F(12, T * 0.75f, -5), F(nx - 5, ny - 4, f.nose_w), F(nx - 5, ny - 4, -f.nose_w), F(nx, ny, f.nose_w), F(nx, ny, -f.nose_w),
			F(nx - 1, ly - 5, mw), F(nx - 1, ly - 5, -mw), F(nx - 6, ly, mw * 0.85f), F(nx - 6, ly, -mw * 0.85f), F(12, ly, bw), F(12, ly, -bw), F(13, ny + 3, bw), F(13, ny + 3, -bw) });
	const PackedVector2Array face = merge(skull, snout);
	safe_fill(this, face, fur);
	draw_cel(this, face, look_c.fur_shade, Vector2(-2.0f * c, -6.0f));
	safe_fill(this, hull({ F(11, T * 0.7f, 3), F(11, T * 0.7f, -3), F(nx - 4, ny - 3, f.nose_w * 0.8f), F(nx - 4, ny - 3, -f.nose_w * 0.8f) }), look_c.fur_light.lerp(fur, 0.4f));

	// face spots
	for (size_t i = 0; i < f.spots.size(); i++) {
		const Vector3 &v = f.spots[i];
		for (float d : { -1.0f, 1.0f }) {
			if (v.z == 0.0f && d > 0.0f) {
				continue; // on the middle line
			}
			const Vector2 p = F(v.x, v.y, d * v.z);
			const float w = v.z == 0.0f ? 1.0f : seen(d);
			if (w > 0.2f && Geometry2D::get_singleton()->is_point_in_polygon(p, face)) {
				spot(p, (1.4f + 0.5f * hash1(i * 7.1f)) * Math::min(1.0f, 0.4f + w), f.spot);
			}
		}
	}

	// white muzzle, whiskers
	for (float d : { -1.0f, 1.0f }) {
		const float w = seen(d);
		if (w < 0.1f) {
			continue;
		}
		const Vector2 pc = F(nx - 5.0f, ly - 4.6f, d * mw * 0.5f);
		safe_fill(this, ellipse(pc, mw * (0.3f + 0.38f * w), 5.4f, 0.0f, 18), f.white);
		for (int i = 0; i < 4; i++) {
			spot(pc + Vector2(-d * (1.0f + (i % 2) * 2.4f) * w, -1.2f + (i / 2) * 2.4f), 0.65f, look_c.fur_shade);
		}
		for (int i = 0; i < 3; i++) {
			const Vector2 b = pc + Vector2(-d * 3.0f * w, i * 1.5f - 0.5f);
			line({ b, b + Vector2(-d * 17.0f * w, -2.0f + i * 3.2f) }, Color(1, 1, 1, 0.6f), 0.9f);
		}
	}
	{
		PackedVector2Array closed = face;
		closed.push_back(face[0]);
		draw_polyline(closed, out, 2.0f, true);
	}

	// eyes
	for (float d : { -1.0f, 1.0f }) {
		const float w = seen(d);
		if (w < 0.4f) {
			continue; // round the far side of the nose
		}
		const Vector2 ec = F(f.eye.x, f.eye.y, d * f.eye_w);
		// x: toward the nose
		auto E = [&](float x, float y) { return ec + Vector2(x * d * w, y); };
		safe_fill(this, catmull_closed({ E(-5, 2), E(0, 3.5f), E(5, 3), E(3, 6), E(-3, 5.5f) }, 3), f.pale);
		const PackedVector2Array eye = catmull_closed({ E(-5.0f, -1.3f), E(-0.5f, -3.8f), E(4.8f, 1.0f), E(0.5f, 2.9f) }, 5);
		safe_fill(this, eye, f.iris);
		const Vector2 ic = ec + Vector2((eye_look.x * 0.5f + 1.6f) * c, eye_look.y * 0.4f);
		spot(ic, 1.9f, hex(0x130c06));
		spot(ic + Vector2(0.8f, -0.8f), 0.65f, Color(1, 1, 1, 0.9f));
		const float lid = Math::clamp(f.lid + (blink > 0 ? std::sin(blink * PI) : 0.0f) * 0.9f + yawn * 0.9f + snarl * 0.25f, 0.0f, 1.0f);
		auto lid_y = [&](float x) { return ec.y - 3.8f + lid * 6.6f + (x - ec.x) * d * 0.25f; };
		PackedVector2Array lp;
		for (int i = 0; i < eye.size(); i++) {
			lp.push_back(Vector2(eye[i].x, Math::min(eye[i].y, lid_y(eye[i].x))));
		}
		safe_fill(this, lp, fur);
		PackedVector2Array ol = eye;
		ol.push_back(eye[0]);
		draw_polyline(ol, out, 1.8f, true);
		if (f.tear_mark) {
			line({ E(4.4f, 1.2f), F(20, -4, d * bw * 0.6f), F(23, 1, d * mw * 0.98f), F(19, ly - 1, d * bw * 0.92f) }, f.spot, 2.6f);
		} else {
			line({ E(4.4f, 1.2f), F(20, -5, d * bw * 0.52f) }, out, 1.4f);
		}
		const float bl = snarl * 1.6f;
		line({ E(-5.5f, -4.2f), E(0, -5.8f + bl), E(6, -2.6f + bl) }, out, 1.6f);
	}

	// nose, and the lip below it
	const float nw = f.nose_w;
	draw_shape(catmull_closed({ F(nx - 4, ny - 3, nw), F(nx - 4, ny - 3, -nw), F(nx, ny, -nw * 0.8f), F(nx + 1, ny + 3.5f, -1), F(nx + 1, ny + 3.5f, 1), F(nx, ny, nw * 0.8f) }, 3), f.nose, 1.4f);
	line({ F(nx, ny + 3.5f, 0), F(nx - 1, ly - 3.5f, 0) }, out, 1.4f);
	for (float d : { -1.0f, 1.0f }) {
		if (seen(d) > 0.3f) {
			line({ F(nx - 1, ly - 3.5f, 0), F(nx - 3, ly - 0.3f, d * mw * 0.4f), F(nx - 8, ly, d * mw * 0.85f), F(14, ly - 1.0f, d * bw * 0.9f) }, out, 1.6f);
			if (jaw > 0.02f) {
				const Vector2 b = F(nx - 7, ly - 0.5f, d * mw * 0.6f);
				PackedVector2Array tooth;
				tooth.push_back(b + Vector2(-1.7f, 0.0f));
				tooth.push_back(b + Vector2(0.0f, 6.5f * Math::min(1.0f, jaw * 2.5f)));
				tooth.push_back(b + Vector2(1.7f, 0.0f));
				draw_shape(tooth, f.tooth, 1.0f);
			}
		}
	}
	draw_set_transform_matrix(Transform2D());
}
