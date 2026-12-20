#pragma once

#include <godot_cpp/classes/camera2d.hpp>
#include <godot_cpp/classes/node2d.hpp>

namespace godot {

class Baboon;

// Platformer camera: horizontal look-ahead in the facing direction,
// lazy vertical follow that re-centres when the player lands.
class FollowCamera : public Camera2D {
	GDCLASS(FollowCamera, Camera2D)

public:
	bool closeup = false; // debug: zoomed, centred on the player
	Node2D *watch = nullptr; // debug: centre on this node instead (e.g. an enemy, for captures)
	void set_target(Baboon *p_target);
	void snap();
	void _physics_process(double p_delta) override;

protected:
	static void _bind_methods() {}

private:
	Baboon *target = nullptr;
	float lookahead = 0.0f;
	float lookup = 0.0f;
	float focus_y = 0.0f;
};

} // namespace godot
