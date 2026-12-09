#pragma once

#include "mythic.h"
#include "mythic_godot/session.h"

#include <godot_cpp/variant/vector3.hpp>

// Death camera: while a local player is dead, its first-person camera (the corpse's
// `Head/Camera3D`, which its splitscreen pane follows) sinks to the floor, rolls, and turns to
// where its killer stood when it died. Only `Head/Camera3D` moves; respawning brings a new
// body with its own camera, so nothing is reset. See docs/presentation.md (Death camera).
namespace mythic {

/// How the camera collapses. Rates are fractions of the remaining gap closed per 60 Hz step
/// (applied as `1 - (1 - rate)^(dt * 60)`, so they hold at any step length).
struct DeathCameraSettings {
	/// Camera height above the body's origin (its feet) it sinks to (m).
	float floor_height = 0.15f;
	float drop_rate = 0.05f;
	/// Yaw and pitch toward the killer.
	float turn_rate = 0.1f;
	float roll_rate = 0.05f;
	/// Roll (rad) it settles at, with and without a killer to face.
	float roll_toward_killer = 0.3f;
	float roll_without_killer = 0.5f;
};

/// Per local player: whether its death camera runs, and the point it turns toward.
struct DeathCameras {
	struct Entry {
		bool active = false;
		bool has_target = false;
		/// Godot global position: the killer's `Head` (or body origin + 1.6 m) at the death.
		godot::Vector3 target;
	};
	Entry players[kMaxLocalPlayers];
};

/// `MYTHIC_EVENT_DIED` of a local player's character: start its death camera, aimed at where
/// the killer (`other_id`, 0 = none) stands now. Other events and characters are ignored.
void present_death_camera(const Session &session, DeathCameras &cameras, const MythicEvent &event);

/// Each frame, after `update_player_presentation`: ease every dead local player's camera
/// toward the floor, its roll and its target; forget a player's entry once it lives again.
void update_death_cameras(Session &session, DeathCameras &cameras, const DeathCameraSettings &settings, double dt);

} // namespace mythic
