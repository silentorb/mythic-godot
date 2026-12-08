#pragma once

#include "mythic.h"

#include <cstdint>
#include <unordered_map>

#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/packed_scene.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/core/object_id.hpp>

namespace godot {
class MythicSplitscreen;
}

// Presentation systems: each reads one slice of the sim's views or events and updates nodes.
// The game picks which to use, with which scenes, and in what order (docs/session.md).
namespace mythic {

struct Session;

/// Missile id -> presentation node.
using MissileNodes = std::unordered_map<uint32_t, godot::ObjectID>;

/// Place an instance of `missile_scene` (named `Missile<id>`, under the session's scene root)
/// at every missile in flight; free nodes of missiles that are gone. A null scene shows none.
void sync_missiles(const Session &session, const godot::Ref<godot::PackedScene> &missile_scene, MissileNodes &nodes);
void free_missiles(MissileNodes &nodes);

/// One-shot effect: instance `scene` named `name` under `root` at `pose` (sim position, with
/// yaw/pitch as a look direction) facing along its -Z, freed on its `finished` signal.
godot::Node3D *spawn_oriented_effect(
		godot::Node *root, const godot::Ref<godot::PackedScene> &scene, const MythicPose &pose, const godot::String &name);

/// The root viewport's 3D, turned off while splitscreen panes render the world.
struct Root3dOverride {
	bool active = false;
	bool was_disabled = false;
};

/// A `MythicSplitscreen` (named `Splitscreen`) under the session's scene root with one pane per
/// local player, each with an instance of `hud_scene` (null = no HUD), and the root viewport's
/// 3D turned off (it would only draw the world again underneath).
godot::MythicSplitscreen *spawn_splitscreen(const Session &session, const godot::Ref<godot::PackedScene> &hud_scene,
		godot::Viewport *root_viewport, Root3dOverride &root_3d);
/// Free the splitscreen and restore the root viewport's 3D (also after the scene freed it).
void free_splitscreen(godot::ObjectID &splitscreen, godot::Viewport *root_viewport, Root3dOverride &root_3d);

/// Per local player: HUD from its view, its own body's view model (on its pane's layer,
/// showing the equipped accessory), and its pane's camera following its body.
void update_player_presentation(Session &session, godot::MythicSplitscreen *splitscreen);

/// `MYTHIC_EVENT_DIED`: the body becomes a corpse.
void present_death(const Session &session, const MythicEvent &event);
/// `MYTHIC_EVENT_ACTIVATED` by a local player's character: its view model swings or recoils.
void present_activation(const Session &session, const MythicEvent &event);
/// `MYTHIC_EVENT_DAMAGED` to a local player's character: its HUD flashes.
void present_damage(const Session &session, godot::MythicSplitscreen *splitscreen, const MythicEvent &event);

} // namespace mythic
