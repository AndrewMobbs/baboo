#pragma once

#include <godot_cpp/classes/node2d.hpp>

#include <vector>

namespace godot {

// Draws the level's water: murky river fill, a lighter band and moving wave
// line at the surface, ripples and droplets from splashes. Purely visual; the
// Level answers the physics questions (water_surface).
class WaterFx : public Node2D {
	GDCLASS(WaterFx, Node2D)

public:
	void add_span(float x0, float x1, float surface, float bottom);
	// A disturbance at x: a ripple; droplets too when strong (0..1+).
	void splash(float x, float strength);

	void _process(double p_delta) override;
	void _draw() override;

protected:
	static void _bind_methods() {}

private:
	struct Span {
		float x0, x1, y, bottom;
	};
	struct Ripple {
		float x, y, t, strength, x0, x1;
	};
	struct Drop {
		Vector2 p, v;
		float life, r;
	};
	std::vector<Span> spans;
	std::vector<Ripple> ripples;
	std::vector<Drop> drops;
	float time = 0.0f;
	uint32_t seed = 12345;

	float rnd(); // 0..1
	float wave_y(const Span &s, float x) const;
};

} // namespace godot
