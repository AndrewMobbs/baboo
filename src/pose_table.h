#pragma once

// Movements described as a table instead of code. Each row says: while in this
// state, move this part by this much, steadily or in time with the stride:
//
//	{ Crouch, HipY, 18 }                  crouching, the hips drop 18
//	{ Gallop, HipY, 10, beat(0.06f) }     galloping, they rise and fall 10 either
//	                                      way each stride, lowest at 0.06 of it (y is down)
//
// States are weights, mostly 0..1, so rows blend as states do, and a part's
// rows add up. What a state or a part is belongs to the animal: it numbers its
// own (enums), gives the states' weights and uses the parts' totals.
//
// This is for the shape of a pose. Things with memory or feedback (springs,
// leg IK, turning round) are still code.

#include <cmath>
#include <vector>

namespace godot {
namespace pose {

struct Wave {
	int beats = 0;         // peaks per stride; 0: steady
	float at = 0.0f;       // where in the stride the (first) peak is, 0..1
	bool stance = false;   // `at` counts from the first foot's mid-stance, which moves with the gait
};
inline Wave beat(float at) { return { 1, at, false }; }
inline Wave twice(float at) { return { 2, at, false }; }
inline Wave each_step() { return { 2, 0.0f, true }; } // twice a stride, as each foot (or pair) takes the weight

struct Row {
	int when;  // state
	int part;
	float amount;
	Wave wave;
};

class Table {
public:
	Table(std::initializer_list<Row> p_rows) : rows(p_rows) {}

	// Change one animal's version of a row: the one with the same state, part and
	// number of beats, or a new one.
	void set(const Row &r) {
		for (Row &o : rows) {
			if (o.when == r.when && o.part == r.part && o.wave.beats == r.wave.beats) {
				o = r;
				return;
			}
		}
		rows.push_back(r);
	}

	// Add every row to `part`. phase: 0..1 through the stride; duty: the part of
	// it a foot is on the ground.
	void apply(const float *state, float phase, float duty, float *part) const {
		for (const Row &r : rows) {
			const float w = state[r.when];
			if (w == 0.0f) {
				continue;
			}
			const float at = r.wave.at + (r.wave.stance ? duty * 0.5f : 0.0f);
			const float k = r.wave.beats ? std::cos(6.28318530717959f * r.wave.beats * (phase - at)) : 1.0f;
			part[r.part] += w * r.amount * k;
		}
	}

private:
	std::vector<Row> rows;
};

} // namespace pose
} // namespace godot
