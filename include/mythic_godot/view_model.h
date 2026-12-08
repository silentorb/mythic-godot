#pragma once

#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/core/class_db.hpp>

namespace godot {

/// First-person view of the wielded accessory, under the body's camera. Shows the scene
/// `<scene_directory>/<accessory id>.tscn` (nothing when there is none) and plays a short
/// horizontal slash or recoil when the accessory is used. Presentation only.
class MythicViewModel : public Node3D {
	GDCLASS(MythicViewModel, Node3D);

	String accessory_id;
	/// Where `<accessory id>.tscn` view-model scenes live.
	String scene_directory = "res://scenes/view_models";
	Transform3D rest;
	bool rest_captured = false;
	/// The slash's pose before its orbit about the camera: blade flat, pointing straight ahead.
	Transform3D slash_pose;
	/// Render layers of the shown accessory's visuals (1 = the default layer).
	uint32_t render_layers = 1;

	/// The slash pose orbited `angle` radians about the camera's up axis (CCW = left).
	Transform3D slash_at(float angle) const;
	void set_slash_angle(float angle);

protected:
	static void _bind_methods();

public:
	/// Activation kinds (MYTHIC_ACTIVATION_*).
	static constexpr int kActivationMelee = 1;
	static constexpr int kActivationMissile = 2;

	void _ready() override;

	/// Show the view model for `id` (empty = none). No-op when already shown.
	void show_accessory(const String &id);
	String get_accessory_id() const;
	void set_scene_directory(const String &directory);
	String get_scene_directory() const;
	/// Draw the accessory on `layers` (a render-layer mask), now and for later accessories;
	/// splitscreen gives each player's view model its own layer.
	void set_render_layers(int64_t layers);
	int64_t get_render_layers() const;
	/// Horizontal slash (melee) or recoil (missile); other kinds do nothing.
	void play_activation(int kind);
};

} // namespace godot
