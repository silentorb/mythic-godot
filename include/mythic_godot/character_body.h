#pragma once

#include "mythic.h"

#include <godot_cpp/classes/camera3d.hpp>
#include <godot_cpp/classes/character_body3d.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/core/class_db.hpp>

namespace godot {

/// Spatial presence of a sim Body. Holds only the link to its sim record
/// (`body_id`) and thin helpers to report physical state and apply sim commands.
/// It makes no decisions and does not know which controller drives it.
///
/// Expected children: `Head` (Node3D, carries pitch) with `Head/Camera3D`, the optional
/// `Head/Camera3D/ViewModel` (MythicViewModel), and the optional `MeshInstance3D` (a visible
/// capsule, tipped over on death). Other depictions react to the `became_corpse` and
/// `hidden_changed` signals; `landed(speed)` reports hard landings (sounds, dust).
class MythicCharacterBody : public CharacterBody3D {
	GDCLASS(MythicCharacterBody, CharacterBody3D);

	uint32_t body_id = 0;
	bool corpse = false;
	bool hidden = false;
	/// Downward speed (m/s) above which reaching the floor counts as a landing.
	float landing_speed = 4.0f;
	/// Downward speed of the last landing not yet taken (0 = none).
	float pending_landing_speed = 0.0f;

protected:
	static void _bind_methods();

public:
	MythicCharacterBody() = default;
	~MythicCharacterBody() override = default;

	void set_body_id(int64_t p_body_id);
	int64_t get_body_id() const;

	Node3D *get_head() const;
	Camera3D *get_camera() const;
	class MythicViewModel *get_view_model() const;

	/// Presentation of death: move to the corpse collision layer (no longer blocks bodies or
	/// attacks) and tip the capsule over.
	void become_corpse();
	bool is_corpse() const;
	/// Whether its character is hidden from enemies (from the body view, `sync_body_states`);
	/// emits `hidden_changed` on change.
	void set_hidden(bool p_hidden);
	bool is_hidden() const;

	void set_landing_speed(float p_speed);
	float get_landing_speed() const;
	/// Downward speed (m/s) of the last landing since the previous call, then forgotten; 0 when
	/// the body has not landed. A landing is reaching the floor from the air while falling
	/// faster than `landing_speed` (also signalled as `landed(speed)`).
	float take_landing_speed();

	/// Physical state after the last move_and_slide, in sim coordinates.
	MythicBodyReport make_report() const;
	/// Yaw rotates the body, pitch rotates `Head` (clamped). Radians; yaw CCW, pitch up.
	void apply_look(float yaw_delta, float pitch_delta);
	/// Apply look and velocity from the sim, then move_and_slide (collision stays in Godot);
	/// records a landing (see `take_landing_speed`).
	void apply_command(const MythicBodyCommand &command);
};

} // namespace godot
