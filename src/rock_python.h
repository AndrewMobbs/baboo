#pragma once

#include <godot_cpp/classes/node2d.hpp>

#include <vector>

namespace godot {

class Baboon;
class Level;
class PythonRig;

// African rock python: lies up along a bough of a fruit tree, the rest of its
// body draped off the end of the bough in a hanging loop. It never chases and
// can't be scared: it waits, raises its forebody into a striking S when the
// baboon comes near (the tell), and strikes at a baboon in reach, biting and
// knocking it off the bough. After a strike it needs a moment to draw back and
// gather itself, the window to slip past. It is hard to see, but never
// invisible: a tongue flick, a coil shifting, the leaves over it stirring; and
// the baboon spots it first, stopping to stare and bark (design:
// docs/design/enemies.md).
//
// Local frame (the rig draws in it): facing +x (toward the bough's far end,
// where the head lies), y down, origin on the bough top where the striking
// forebody leaves the draped body. The spine runs from the tail tip to the
// back of the head.
class RockPython : public Node2D {
	GDCLASS(RockPython, Node2D)

public:
	enum AI {
		AI_REST = 0, // stretched along the bough, still
		AI_WATCH,    // forebody raised in the striking S, head tracking the baboon
		AI_DRAW,     // the tell: the S drawn tighter, head pulled back, just before the strike
		AI_STRIKE,   // the lunge, jaws wide
		AI_HOLD,     // fully out, jaws snapped shut
		AI_RECOIL,   // drawing back into the S
	};

	static constexpr int NECK_N = 14;      // segments of the striking forebody
	static constexpr float SEG = 12.5f;    // their length
	static constexpr float NECK = NECK_N * SEG;
	static constexpr float HEAD_SCALE = 1.45f; // the rig's head drawing (32 units long) to px
	static constexpr float HEAD_LEN = 32.0f * HEAD_SCALE;
	static constexpr float BODY_R = 15.0f; // half the girth at its thickest: as deep as the baboon's body
	static constexpr float NECK_R = 10.5f; // behind the head

	// --- tuning ---
	// Distances from the base to the baboon's chest. The jaws go out `reach`
	// from the base (~201), and bite within hit_radius of the body line (+-24
	// along it): ~245 in all, about where it's drawn to strike from. So a
	// baboon that backs off at the tell gets clear; one that stops dead, or
	// comes on, mostly doesn't. Tuned with the bot (python_bot.h) for ordinary
	// reactions (0.3 s): a trotting baboon goes ~100 px on before it even
	// starts back, and the window after a miss has to cover a moment's
	// hesitation, the jump up, a fruit, and getting out again.
	float notice_range = 520.0f; // the baboon spots it
	float watch_range = 380.0f;  // it rises into the S
	float strike_range = 240.0f; // it strikes
	float reach = NECK + HEAD_LEN * 0.65f - 4.0f; // how far from the base a lunge goes
	float hit_radius = 22.0f;
	float damage = 0.3f;
	float draw_time = 0.6f;    // the tell before each strike: long enough to skip back out of reach
	float strike_time = 0.13f, hold_time = 0.2f, recoil_time = 0.85f;
	float strike_cool = 1.1f;   // gathered in the S again, before the next strike
	float cock_time = 0.35f;    // raised at least this long before the first strike

	// --- state read by the rig ---
	int facing = 1;
	int ai = AI_REST;
	float ai_t = 0.0f;
	float cock = 0.0f;   // 0 lying flat .. 1 raised in the S
	float aim = 0.0f;    // head direction in the S (local radians, 0 = forward, - = up)
	float draw = 0.0f;   // the S drawn tighter before a strike 0..1
	float ext = 0.0f;    // the lunge: 1 while out, easing back into the S as it recoils
	float gape = 0.0f;   // 0 shut .. 1 wide
	float tongue = -1.0f; // time into a tongue flick, < 0 when in
	float stir = 0.0f;   // how much the body is moving (the leaves over it stir)
	float t = 0.0f;
	int species = 0;     // the tree's (its leaves are drawn over the python)
	float bough_x0 = 0.0f, bough_x1 = 0.0f; // the bough it lies on (world)
	bool showcase = false; // loop through its behaviours, ignoring the baboon
	bool log_ai = false;

	// the spine (local), tail tip first, ending at the back of the head
	std::vector<Vector2> spine;
	float back_len = 0.0f; // arc length of the draped body (the neck follows)
	Vector2 head_dir = Vector2(1.0f, 0.0f);
	Vector2 head_pos() const { return spine.empty() ? Vector2() : spine.back(); }

	void set_level(Level *p_level) { level = p_level; }
	void set_target(Baboon *p_target) { target = p_target; }
	Vector2 to_world(Vector2 l) const { return get_position() + Vector2(l.x * facing, l.y); }
	Vector2 to_local(Vector2 w) const {
		Vector2 d = w - get_position();
		return Vector2(d.x * facing, d.y);
	}

	void reset(); // back to rest (for the bot's trials)

	void _ready() override;
	void _physics_process(double p_delta) override;

protected:
	static void _bind_methods() {}

private:
	Level *level = nullptr;
	Baboon *target = nullptr;
	PythonRig *rig = nullptr;
	float drape_d = 50.0f; // bough behind the base, to its end
	float bough_y = 0.0f;
	float cool = 0.0f;
	float notice_t = 0.0f;
	float far_t = 0.0f;
	float tongue_wait = 2.0f;
	float prev_cock = 0.0f, prev_ext = 0.0f;
	Vector2 prev_jaw; // (world) the bite is checked along the jaws' path each step
	bool struck = false;
	std::vector<Vector2> drape; // the draped body (local), tail tip first
	// the strike: the jaws go straight from where they were in the S to the
	// mark, the forebody pulled after them
	Vector2 strike_from, strike_to;
	std::vector<Vector2> lunge; // the forebody in the lunge (local), base first

	void set_ai(int s);
	void build_drape();
	void pose_neck();
	float neck_angle(float u) const;
	Vector2 chest() const; // the baboon's chest (local)
	void lunge_to(Vector2 head); // the forebody pulled after the head (FABRIK), base fixed
	Vector2 jaw_world() const;
	bool jaws_on_baboon(Vector2 from, Vector2 to) const;
	bool neck_through_baboon() const;
};

} // namespace godot
