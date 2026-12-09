#pragma once

#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/core/class_db.hpp>

namespace godot {

/// Root for a one-shot effect scene that has no end of its own (a sprite, a mesh): it emits
/// `finished` after `lifetime` seconds, which Mythic's effect spawners connect to `queue_free`.
/// Particle scenes use their own `finished` instead.
class MythicTransientEffect : public Node3D {
	GDCLASS(MythicTransientEffect, Node3D);

	double lifetime = 0.3;
	double elapsed = 0.0;
	bool done = false;

protected:
	static void _bind_methods();

public:
	void _process(double delta) override;

	void set_lifetime(double seconds);
	double get_lifetime() const;
};

} // namespace godot
