#pragma once

#include "mythic.h"

#include <cstdint>
#include <string>
#include <unordered_map>

#include <godot_cpp/classes/packed_scene.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/string.hpp>

// Per-accessory presentation scenes, chosen by file name (docs/presentation.md): an
// accessory's scene for a role is `<directory>/<accessory id>/<role>.tscn`. A game adds art by
// adding files; a missing file means the role shows nothing (or the caller's fallback).
namespace mythic {

/// Roles an accessory scene plays.
namespace accessory_role {
inline constexpr const char *kMissile = "missile"; ///< a missile it fired, in flight
inline constexpr const char *kActivation = "activation"; ///< its use, at the user's eye
inline constexpr const char *kImpact = "impact"; ///< its missile hitting something
inline constexpr const char *kExplosion = "explosion"; ///< its blast missile detonating
inline constexpr const char *kAffected = "affected"; ///< its effect landing on a recipient
inline constexpr const char *kZone = "zone"; ///< a hazard zone it placed
inline constexpr const char *kObstacle = "obstacle"; ///< the looks of an obstacle it placed
} // namespace accessory_role

/// Loads `<directory>/<accessory id>/<role>.tscn` once per (accessory, role), caching misses.
class AccessoryScenes {
public:
	godot::String directory = "res://scenes/accessories";

	/// The scene for accessory id `accessory_id` in `role`; null when there is none.
	godot::Ref<godot::PackedScene> get(const char *accessory_id, const char *role);
	/// The same, for an accessory definition index from a view or event (-1 / out of range: null).
	godot::Ref<godot::PackedScene> get(const MythicSim *sim, int64_t accessory_index, const char *role);
	void clear();

private:
	std::unordered_map<std::string, godot::Ref<godot::PackedScene>> cache;
};

} // namespace mythic
