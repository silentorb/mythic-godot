#pragma once

#include "mythic.h"
#include "mythic_godot/accessory_scenes.h"

#include <cstdint>
#include <string>
#include <unordered_map>

#include <godot_cpp/classes/packed_scene.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/core/object_id.hpp>

// Obstacles: the sim's timed obstacles (mythic-rs docs/features/summons.md) stood in the world
// as solid boxes, so bodies collide with them and physics queries hit them as world.
// See docs/physics-services.md.
namespace mythic {

struct Session;

/// Obstacle id -> its node.
using ObstacleNodes = std::unordered_map<uint32_t, godot::ObjectID>;

/// Stand a `StaticBody3D` (named `Obstacle<id>`, under the session's scene root, on the world
/// collision layer) with a box shape of the obstacle's size, its base on the ground, facing the
/// obstacle's yaw, for every new obstacle; free those that are gone. When the placing
/// accessory has an `obstacle` scene (`AccessoryScenes`), an instance of it is added under the
/// body, named `Looks`, for its looks (the box stays the collider).
void sync_obstacles(const Session &session, AccessoryScenes &scenes, ObstacleNodes &nodes);
void free_obstacles(ObstacleNodes &nodes);

} // namespace mythic
