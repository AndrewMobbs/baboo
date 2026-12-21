#pragma once

#include "big_cat.h"
#include "fruit_tree.h"

namespace godot {

// A leopard: the olive baboon's main real predator. Stocky, low and strong,
// quicker than a trotting baboon but slower than its gallop, and a climber:
// it lies up in a tree (its tail hanging down is the tell), and follows the
// baboon up a trunk to the fork. It can't follow out onto the thin boughs,
// and the fierce display only makes it pause, a window to get away (design:
// docs/design/enemies.md). Body, physics and helpers come from BigCat; in a
// tree it places itself (BigCat::kinematic).
//
// Scale: ~0.65 m at the shoulder, ~1.3 m head and body (the lion's 120 px
// per metre): about half the lion's height, long in the body, short legs.
class Leopard : public BigCat {
	GDCLASS(Leopard, BigCat)

public:
	Leopard();

	enum AiState {
		AI_REST = 0,     // lying up on the fork of its tree, tail hanging (or on the ground)
		AI_NOTICE = 1,   // up, staring
		AI_DESCEND = 2,  // leaping down out of the tree
		AI_STALK = 3,    // low and slow
		AI_CHARGE = 4,   // a short rush
		AI_POUNCE = 5,   // the leap at the end of it
		AI_RECOVER = 6,  // after a strike or a miss
		AI_TIRED = 7,    // after the rush: walks, panting
		AI_TO_TREE = 8,  // the baboon went up a tree: to the trunk
		AI_CLIMB = 9,    // up the trunk to the fork
		AI_PERCH = 10,   // on the fork, after the baboon in the crown
		AI_PAUSE = 11,   // a display landed: it stops short, ears back
		AI_WAIT = 12,    // the baboon is somewhere it can't go: watches, then gives up
		AI_HOME = 13,    // back to its tree to lie up again
	};
	float notice_range = 800.0f;
	float charge_range = 380.0f;
	float pounce_range = 250.0f;
	float stalk_speed = 90.0f;
	float charge_time = 3.5f;   // seconds of running before it tires
	float climb_speed = 230.0f; // up a trunk (the baboon climbs at 170)
	float fork_room = 15.0f;    // how far from the trunk's centre it goes on the fork: the thick wood
	float hit_damage = 0.3f;
	float reach_height = 165.0f; // above its feet: from the ground this covers a baboon on a low bough
	float pause_time = 2.5f;    // a display stops it this long
	float pause_immune = 4.0f;  // then it presses on regardless for this long
	float perch_give_up = 12.0f; // up the tree with the baboon out of reach
	float ignore_time = 12.0f;  // after giving up
	int ai = AI_REST;
	bool showcase = false;
	bool log_ai = false;

protected:
	static void _bind_methods() {}
	CatRig *make_rig() override;
	void think(float dt) override;

private:
	float ai_t = 0.0f;
	float stamina = 1.0f;
	float ignore_t = 0.0f;
	float immune_t = 0.0f;
	float unreach_t = 0.0f;
	float perch_t = 0.0f;   // time up the tree this visit
	float strike_cool = 0.0f;
	float tree_vx = 0.0f;   // along the fork
	int resume = AI_STALK;  // where a pause goes back to
	int seen_respawns = 0;
	bool hit_this_pounce = false;
	bool has_home_tree = false;
	TreeTrunk home_tree{};
	TreeTrunk tree{};       // the tree it's in, or heading for
	float showcase_t = 0.0f;

	void step_hunt(float dt);
	void step_showcase(float dt);
	void set_ai(int s);
	bool strike();
	// where the baboon is: up a tree in its range (r_tree), on its ground, or neither
	bool baboon_in_tree(TreeTrunk &r_tree) const;
	bool baboon_on_ground() const;
	void enter_tree_rest(const TreeTrunk &t); // placed lying up on the fork
	void start_climb(const TreeTrunk &t);
	void on_fork(const TreeTrunk &t);
	void leap_down(int dir);
	void perch_move(float goal_x, float dt);
	float ground_below(float x, float y) const; // world y of the ground under (x, y)
	void cling(int side);                       // from the fork onto the trunk face toward `side`
	float tree_cx(const TreeTrunk &t) const { return (t.x0 + t.x1) * 0.5f; }
};

} // namespace godot
