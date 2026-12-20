#pragma once

#include "big_cat.h"

namespace godot {

// A mature male lion. Body, physics and helpers come from BigCat; this adds
// the lion's behaviour (hunting, or the showcase / pacing demos) and its rig.
//
// Scale: ~1.2 m at the shoulder, ~2.2 m head and body (about 120 px per metre),
// so he stands roughly twice the baboon's height and three times its length.
class Lion : public BigCat {
	GDCLASS(Lion, BigCat)

public:
	Lion() {
		walk_speed = 115.0f;
		trot_speed = 290.0f;
		run_speed = 600.0f; // the baboon's gallop speed (design: can't be outpaced)
	}

	// Showcase: a scripted loop of every gait and pose, for capture and review.
	bool showcase = false;
	// Pacing: walk back and forth over `pace_range` px either side of where it
	// was placed, pausing at each end (sometimes yawning). Ignores the baboon.
	bool pacing = false;
	float pace_range = 360.0f;

	// Hunting (design: docs/design/enemies.md). Fast, can't climb, can't be
	// scared; a burst of speed then tires; waits under a tree, then gives up.
	enum AiState {
		AI_IDLE = 0,   // pacing or resting in its home range, not interested
		AI_NOTICE = 1, // stops and stares
		AI_STALK = 2,  // low and slow, closing in
		AI_CHARGE = 3, // full speed, limited by stamina
		AI_POUNCE = 4, // in the air (or just landed) with claws out
		AI_RECOVER = 5, // after a strike or a missed pounce
		AI_TIRED = 6,  // panting, walks
		AI_WAIT = 7,   // prey out of reach: watches, paces, lies down, yawns
		AI_LEAVE = 8,  // gives up: walks home and ignores the baboon for a while
	};
	float notice_range = 820.0f;
	float charge_range = 520.0f; // stalking switches to a charge this close
	float pounce_range = 240.0f;
	float stalk_speed = 95.0f;
	float charge_time = 3.6f;    // seconds of full speed before tiring
	float reach_height = 150.0f; // a baboon higher than this above its feet is out of reach
	float hit_damage = 0.3f;
	float give_up_time = 10.0f;  // waiting below an unreachable baboon
	float ignore_time = 22.0f;   // after giving up
	int ai = AI_IDLE;
	bool log_ai = false;         // print state changes (--lion-log)


protected:
	static void _bind_methods() {}
	CatRig *make_rig() override;
	void think(float dt) override;

private:
	float showcase_t = 0.0f;
	int showcase_step = -1;
	int pace_dir = 1;
	float pace_pause = 0.0f;
	int pace_count = 0;

	// hunting
	float ai_t = 0.0f;       // time in the current state
	float stamina = 1.0f;    // 0..1, drained by charging
	float ignore_t = 0.0f;   // > 0: not interested
	float out_of_reach_t = 0.0f;
	bool hit_this_pounce = false;
	int seen_respawns = 0;
	int wait_side = 1;
	int wait_events = 0;

	void step_showcase(float dt);
	void step_pace(float dt);
	void step_hunt(float dt);
	void set_ai(int s);
	bool target_reachable() const;
	bool strike();
};

} // namespace godot
