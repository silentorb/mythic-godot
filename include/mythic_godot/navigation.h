#pragma once

#include "mythic.h"

#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/core/object_id.hpp>

// Level navigation: Godot parses the level's static colliders (no Godot navmesh baking or
// pathing); the sim builds and owns the Recast navmesh (mythic-rs docs/features/navigation.md).
namespace mythic {

struct Session;

/// Collect the static-collider triangles under `scene_root` and build the sim's navmesh from
/// them. Returns false (logged) when there is no geometry or the build fails; the session
/// still runs, but AI characters idle.
bool build_level_navigation(MythicSim *sim, godot::Node *scene_root);

/// Debug: show the sim's navmesh over the level (a MeshInstance3D under the session's scene
/// root, stored in `overlay`), or free it when shown.
void toggle_navmesh_overlay(const Session &session, godot::ObjectID &overlay);
void free_navmesh_overlay(godot::ObjectID &overlay);

} // namespace mythic
