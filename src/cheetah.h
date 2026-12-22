#pragma once

#include "big_cat.h"

namespace godot {

// A cheetah: lean, leggy, faster than the baboon's gallop over a short burst,
// can't climb, timid. On open ground running away fails; the answer is the
// fierce display, timed to land as it gathers itself to sprint (design:
// docs/design/enemies.md). Body, physics and helpers come from BigCat.
//
// Scale: ~0.8 m at the shoulder, ~1.2 m head and body (the lion's 120 px per
// metre): about two thirds of the lion's height, with longer legs for its size.
class Cheetah : public BigCat {
	GDCLASS(Cheetah, BigCat)

public:
	Cheetah();

	enum AiState {
		AI_IDLE = 0,     // lying up on watch in its range
		AI_NOTICE = 1,   // gets up and stares
		AI_STALK = 2,    // low and slow, closing in
		AI_SET = 3,      // stops and gathers itself: the tell, and the moment to display
		AI_SPRINT = 4,   // full speed for a short burst; swipes when it reaches the baboon
		AI_RECOVER = 5,  // after a swipe or a miss
		AI_TIRED = 6,    // lies panting after the chase
		AI_BACK_OFF = 7, // walks away to stalk again from a distance
		AI_HESITATE = 8, // a display while it was only stalking: it pauses, then carries on
		AI_FLEE = 9,     // scared off: bolts to the far end of its range and leaves (it may come back: see `gone`)
		AI_WAIT = 10,    // the baboon left its range: watches the edge, then goes home
		AI_HOME = 11,    // walking back to its lying-up spot
	};
	float notice_range = 1250.0f;
	float set_range = 850.0f;    // stalking stops and it gathers to sprint from this far
	float stalk_speed = 80.0f;
	float scare_range = 560.0f;  // a display scares it from this near: the baboon has to walk into the danger
	float set_time = 1.5f;       // the tell: how long it holds the gathered crouch if the baboon keeps its distance
	float waver_time = 0.6f;     // once the baboon is in scare range: how long before it springs regardless
	float reset_time = 0.9f;     // set_time when gathering itself again after a swipe
	float set_time_fleeing = 0.3f; // shorter when the baboon runs
	float scare_grace = 0.15f;   // the first moments of the sprint still count as the set
	float hesitate_time = 0.7f;  // the pause when displayed at too early: over before the baboon can move again
	float sprint_time = 4.0f;    // seconds of full speed in a burst
	float hit_damage = 0.25f;
	float reach_height = 150.0f;
	int ai = AI_IDLE;
	bool wavering = false;       // gathered, but the baboon is near enough to scare it (it shows)
	// Scared off: out of the level, until the baboon respawns, or until it has had
	// time to trot clear of the plain, and then only out of its sight.
	bool gone = false;
	float return_min = 30.0f;    // seconds away, at least ..
	float return_slack = 1.5f;   // .. and this many times the trot across its range
	bool showcase = false;       // a scripted loop of its gaits and poses
	bool log_ai = false;

	void reset(); // back at its spot, on watch (testing)

protected:
	static void _bind_methods() {}
	CatRig *make_rig() override;
	void think(float dt) override;

private:
	float ai_t = 0.0f;
	float stamina = 1.0f;
	float ignore_t = 0.0f;
	float unreach_t = 0.0f;
	float set_len = 0.8f;
	float waver_t = 0.0f;        // time the baboon has been in scare range, this set
	float fade = 1.0f;
	int flee_dir = 1;
	Vector2 home_pos;
	float gone_t = 0.0f;
	int seen_respawns = 0;
	float showcase_t = 0.0f;

	void step_hunt(float dt);
	void step_showcase(float dt);
	void set_ai(int s);
	void leave();
	void come_back(const char *p_why);
	void step_gone(float dt);
	bool reachable() const;
	bool scare_landed(float dist) const; // the baboon's display is at its fiercest now
};

} // namespace godot
