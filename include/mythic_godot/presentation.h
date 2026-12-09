#pragma once

#include "mythic.h"
#include "mythic_godot/accessory_scenes.h"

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

/// Place a node (named `Missile<id>`, under the session's scene root) at every missile in
/// flight, its -Z along its velocity: an instance of the firing accessory's `missile` scene
/// (`scenes`), else of `fallback`; free nodes of missiles that are gone. No scene shows none.
void sync_missiles(const Session &session, AccessoryScenes &scenes, const godot::Ref<godot::PackedScene> &fallback,
		MissileNodes &nodes);
void free_missiles(MissileNodes &nodes);

/// Zone id -> presentation node.
using ZoneNodes = std::unordered_map<uint32_t, godot::ObjectID>;

/// Place an instance of the placing accessory's `zone` scene (named `Zone<id>`, under the
/// session's scene root; authored for radius 1 m, scaled by the zone's radius) at every hazard
/// zone; free nodes of zones that are gone. Zones of accessories without one show nothing.
void sync_zones(const Session &session, AccessoryScenes &scenes, ZoneNodes &nodes);
void free_zones(ZoneNodes &nodes);

/// One-shot accessory effects from step events, by the accessory's scenes (`scenes`), named
/// `<Role><n>` (`n` from `serial`, counting up) and freed on their `finished` signal:
/// - `ACTIVATED`: `activation` at the user's `Head` (its eye and look)
/// - `MISSILE_IMPACT`: `impact` at the hit point
/// - `EXPLODED`: `explosion` at the blast point, scaled by its radius (authored for 1 m)
/// - `AFFECTED`: `affected` on the recipient's body (a child of it, following it)
/// Other events, and accessories without the role's scene, show nothing.
void present_accessory_effects(
		const Session &session, AccessoryScenes &scenes, const MythicEvent &event, uint64_t &serial);

/// One-shot effect: instance `scene` named `name` under `root` at `pose` (sim position, with
/// yaw/pitch as a look direction) facing along its -Z, freed on its `finished` signal.
godot::Node3D *spawn_oriented_effect(
		godot::Node *root, const godot::Ref<godot::PackedScene> &scene, const MythicPose &pose, const godot::String &name);

/// The root viewport's 3D and 3D audio listening, turned off while splitscreen panes render
/// and hear the world.
struct Root3dOverride {
	bool active = false;
	bool was_disabled = false;
	bool was_audio_listener = false;
};

/// A `MythicSplitscreen` (named `Splitscreen`) under the session's scene root with one pane per
/// local player, each with an instance of `hud_scene` (null = no HUD), and the root viewport's
/// 3D turned off (it would only draw the world again underneath) and its 3D audio listener too
/// (each pane listens at its own camera).
godot::MythicSplitscreen *spawn_splitscreen(const Session &session, const godot::Ref<godot::PackedScene> &hud_scene,
		godot::Viewport *root_viewport, Root3dOverride &root_3d);
/// Free the splitscreen and restore the root viewport's 3D (also after the scene freed it).
void free_splitscreen(godot::ObjectID &splitscreen, godot::Viewport *root_viewport, Root3dOverride &root_3d);

/// Per local player: HUD from its view, its own body's view model (on its pane's layer,
/// showing the equipped accessory), its own body's visuals on its self layer (not drawn in its
/// own pane; restored to layer 1 when it leaves the body), and its pane's camera following its
/// body.
void update_player_presentation(Session &session, godot::MythicSplitscreen *splitscreen);

/// Every body node learns its character's state from the sim's body view (whether it is
/// hidden), so depictions can react (`MythicCharacterBody::hidden_changed`).
void sync_body_states(const Session &session);

/// `MYTHIC_EVENT_DIED`: the body becomes a corpse.
void present_death(const Session &session, const MythicEvent &event);
/// `MYTHIC_EVENT_ACTIVATED` by a local player's character: its view model swings or recoils.
void present_activation(const Session &session, const MythicEvent &event);
/// `MYTHIC_EVENT_DAMAGED` to a local player's character: its HUD flashes.
void present_damage(const Session &session, godot::MythicSplitscreen *splitscreen, const MythicEvent &event);

} // namespace mythic
