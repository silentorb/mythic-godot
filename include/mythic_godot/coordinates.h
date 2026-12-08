#pragma once

#include <godot_cpp/variant/vector3.hpp>

// Sim (right-handed Z-up) <-> Godot (right-handed Y-up) conversions.
// See docs/coordinates.md.
//
// Position/vector: sim (x, y, z) -> Godot (x, z, -y). That map is a proper rotation
// (sim +Z -> Godot +Y), so yaw about sim +Z equals yaw about Godot +Y with the SAME
// sign, and pitch about the body's right axis is unchanged.
namespace mythic {

inline godot::Vector3 sim_to_godot(float x, float y, float z) {
	return godot::Vector3(x, z, -y);
}

inline void godot_to_sim(const godot::Vector3 &v, float &out_x, float &out_y, float &out_z) {
	out_x = v.x;
	out_y = -v.z;
	out_z = v.y;
}

} // namespace mythic
