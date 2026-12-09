#include "mythic_godot/death_camera.h"

#include "mythic_godot/character_body.h"

#include <cmath>

#include <godot_cpp/classes/camera3d.hpp>

using namespace godot;

namespace mythic {

namespace {

/// Where the killer's eye is when it has no `Head`: above its body origin (m).
constexpr float kEyeHeightFallback = 1.6f;
constexpr float kTau = 6.28318530718f;

/// `character`'s living body (not one of its corpses), if it has one.
MythicCharacterBody *live_body_of_character(const Session &session, uint32_t character_id) {
	for (const BodyLink &link : session.bodies) {
		MythicBodyView view{};
		if (mythic_sim_body_view(session.sim, link.body_id, &view) == MYTHIC_OK && view.character_id == character_id &&
				view.corpse == 0) {
			return Object::cast_to<MythicCharacterBody>(ObjectDB::get_instance(link.node));
		}
	}
	return nullptr;
}

/// Fraction of the remaining gap closed over `dt`, for a per-60-Hz-step `rate`.
float ease_fraction(float rate, double dt) {
	return 1.0f - static_cast<float>(std::pow(1.0 - static_cast<double>(rate), dt * 60.0));
}

/// `from` moved by `fraction` of the shortest turn toward `to` (radians).
float ease_angle(float from, float to, float fraction) {
	return from + std::remainder(to - from, kTau) * fraction;
}

} // namespace

void present_death_camera(const Session &session, DeathCameras &cameras, const MythicEvent &event) {
	if (event.kind != MYTHIC_EVENT_DIED || session.sim == nullptr) {
		return;
	}
	const int64_t player = local_player_of_character(session, event.character_id);
	if (player < 0 || static_cast<size_t>(player) >= kMaxLocalPlayers) {
		return;
	}
	DeathCameras::Entry &entry = cameras.players[player];
	entry = DeathCameras::Entry{};
	entry.active = true;
	if (event.other_id == 0) {
		return;
	}
	if (MythicCharacterBody *killer = live_body_of_character(session, event.other_id)) {
		Node3D *head = killer->get_head();
		entry.target = head != nullptr ? head->get_global_position()
										: killer->get_global_position() + Vector3(0.0f, kEyeHeightFallback, 0.0f);
		entry.has_target = true;
	}
}

void update_death_cameras(Session &session, DeathCameras &cameras, const DeathCameraSettings &settings, double dt) {
	const size_t count = session.players.size() < kMaxLocalPlayers ? session.players.size() : kMaxLocalPlayers;
	for (size_t i = 0; i < kMaxLocalPlayers; i++) {
		DeathCameras::Entry &entry = cameras.players[i];
		if (!entry.active) {
			continue;
		}
		if (i >= count || !local_player_dead(session, i)) {
			entry = DeathCameras::Entry{};
			continue;
		}
		MythicCharacterBody *body = local_body_node(session, i);
		Camera3D *camera = body != nullptr && body->is_corpse() ? body->get_camera() : nullptr;
		if (camera == nullptr) {
			continue;
		}
		// Sink toward the floor under the corpse.
		Vector3 position = camera->get_global_position();
		const float floor = body->get_global_position().y + settings.floor_height;
		position.y += (floor - position.y) * ease_fraction(settings.drop_rate, dt);
		camera->set_global_position(position);
		// Turn toward the killer's last place, and roll. Global Euler (YXZ: yaw, pitch, roll), so
		// the corpse's own yaw and head pitch need no unpicking.
		Vector3 rotation = camera->get_global_rotation();
		const float turn = ease_fraction(settings.turn_rate, dt);
		float roll_target = settings.roll_without_killer;
		if (entry.has_target) {
			roll_target = settings.roll_toward_killer;
			const Vector3 to = entry.target - position;
			const float across = std::sqrt(to.x * to.x + to.z * to.z);
			if (across > 1e-3f) {
				// Godot looks along -Z: yaw 0 faces -Z, positive yaw turns toward -X.
				rotation.y = ease_angle(rotation.y, std::atan2(-to.x, -to.z), turn);
			}
			rotation.x = ease_angle(rotation.x, std::atan2(to.y, across), turn);
		}
		rotation.z = ease_angle(rotation.z, roll_target, ease_fraction(settings.roll_rate, dt));
		camera->set_global_rotation(rotation);
	}
}

} // namespace mythic
