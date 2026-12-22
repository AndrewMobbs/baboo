#pragma once

#include <godot_cpp/classes/character_body2d.hpp>

#include <cmath>

namespace godot {

class Baboon;
class CatRig;
class Level;

// Shared body of the big cats: ground physics, a small command interface
// (desired speed, lie down, crouch, yawn, leap, look at ...) and the helpers
// their behaviour needs (home range, step hops, the claw strike). Each species
// drives the commands from think() and supplies its rig; all visuals live in
// the rig child, which reads this node's state.
class BigCat : public CharacterBody2D {
	GDCLASS(BigCat, CharacterBody2D)

public:
	// --- tuning (pixels, seconds) ---
	float walk_speed = 115.0f;
	float trot_speed = 290.0f;
	float run_speed = 600.0f;
	float accel = 700.0f;
	float run_accel = 1300.0f;
	float decel = 1400.0f;
	float gravity = 2300.0f;
	float max_fall = 1400.0f;
	float turn_speed = 40.0f; // turns round only below this speed
	float skid_speed = 380.0f;
	Vector2 box_size = Vector2(210, 118); // collision box, from the feet up
	float half_body = 105.0f;             // half the box: how near an edge the feet may go

	// --- commands ---
	float want_speed = 0.0f; // signed px/s along x
	bool want_lie = false;   // lie down (sphinx) once stopped
	bool has_look = false;   // turn the head / eyes toward look_at (world)
	Vector2 look_at;
	float crouch = 0.0f;     // 0..1 stalking crouch (the rig eases toward it)
	float coil = 0.0f;       // 0..1 gathered to spring (hind feet under, tail tip twitching)
	float snarl = 0.0f;      // 0..1 mouth open, lips back, ears flat
	float fear = 0.0f;       // 0..1 ears flat, tail low, head down (bolting)
	bool panting = false;    // tired after a chase
	float startle = 0.0f;    // 0..1 forequarters thrown up, back on its haunches (a bluff, eased in fast)
	bool tail_hang = false;  // lying up in a tree: the tail hangs straight down
	// In a tree (the leopard): think() places the body itself, no physics. The
	// rig shows it clinging to a trunk while `climbing` (head up, the trunk face
	// as its ground, facing the trunk) and reads the velocity it sets.
	bool kinematic = false;
	bool climbing = false;
	// Turning over and over, on the spot and walking, to look at the turn
	// (--lion-turn and so on), instead of think().
	bool turning = false;
	void yawn() { yawn_count++; }
	void stomp() { stomp_count++; } // forepaws slammed down: dust
	void leap(float p_vy, float p_vx);

	// --- state read by the rig ---
	int facing = 1;
	bool grounded = true;
	bool skidding = false;
	int yawn_count = 0;
	int stomp_count = 0;
	int jump_count = 0;
	int land_count = 0;
	int strike_count = 0;
	float last_land_speed = 0.0f;

	void set_level(Level *p_level) { level = p_level; }
	void set_target(Baboon *p_target) { target = p_target; }
	void _ready() override;
	void _physics_process(double p_delta) override;

protected:
	static void _bind_methods() {}

	CatRig *rig = nullptr;
	Level *level = nullptr;
	Baboon *target = nullptr;
	float terr_min = 0.0f, terr_max = 0.0f; // home range (feet x), found at start
	float home_x = 0.0f;
	bool home_set = false;

	virtual CatRig *make_rig() { return nullptr; }
	virtual void think(float dt) {}

	void set_home(); // home_x and the range around it
	int ground_row(int col) const;
	bool in_range(float x, float margin) const { return x >= terr_min - margin && x <= terr_max + margin; }
	// speed limited so it can still stop before the edge of its range
	float edge_limited(float speed) const;
	void hop_steps(); // leap up a low (1-2 tile) step in the way
	// Claws: the baboon from just behind the chest to `reach` beyond the nose,
	// up to `height` above the feet. Hurts and knocks it away; true on a hit.
	bool try_strike(float damage, Vector2 knock, float reach, float height = 190.0f);

private:
	float turning_t = 0.0f;
	void step_turning(float dt);
	float prev_vy = 0.0f;
	bool leaping = false; // in the air from leap(): keeps its run-up speed against a wall it is rising past
	float leap_vx = 0.0f;
};

namespace cat {
float damp_to(float v, float target, float dt, float rate = 10.0f);
float smoothstep(float a, float b, float x);
float approach(float v, float target, float step);

// Where a looping list of timed steps (each with a `dur`) has got to.
struct StepClock {
	int i = 0;
	float local = 0.0f, before = 0.0f; // time into the step, now and a frame ago
	bool reached(float at) const { return local >= at && before < at; } // true once
};
template <typename S, int N>
StepClock step_clock(const S (&steps)[N], float &t, float dt) {
	float total = 0.0f, start = 0.0f;
	for (const S &s : steps) {
		total += s.dur;
	}
	const float prev = std::fmod(t, total);
	t += dt;
	const float now = std::fmod(t, total);
	StepClock c;
	while (c.i < N - 1 && now >= start + steps[c.i].dur) {
		start += steps[c.i++].dur;
	}
	c.local = now - start;
	c.before = prev - start;
	return c;
}
} // namespace cat

} // namespace godot
