#include "mythic_godot/character_body.h"

#include "mythic_godot/view_model.h"
#include "mythic_godot/physics_services.h"
#include "mythic_godot/coordinates.h"

#include <godot_cpp/classes/mesh_instance3d.hpp>

#include <algorithm>

using namespace godot;

namespace {
constexpr float kPitchLimit = 1.3962634f; // ~80 deg
constexpr const char *kHeadPath = "Head";
constexpr const char *kCameraPath = "Head/Camera3D";
constexpr const char *kViewModelPath = "Head/Camera3D/ViewModel";
constexpr const char *kMeshPath = "MeshInstance3D";
constexpr float kCapsuleRadius = 0.35f;
} // namespace

void MythicCharacterBody::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_body_id", "body_id"), &MythicCharacterBody::set_body_id);
	ClassDB::bind_method(D_METHOD("get_body_id"), &MythicCharacterBody::get_body_id);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "body_id"), "set_body_id", "get_body_id");
	ClassDB::bind_method(D_METHOD("is_corpse"), &MythicCharacterBody::is_corpse);
	ClassDB::bind_method(D_METHOD("set_hidden", "hidden"), &MythicCharacterBody::set_hidden);
	ClassDB::bind_method(D_METHOD("is_hidden"), &MythicCharacterBody::is_hidden);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "hidden"), "set_hidden", "is_hidden");
	ADD_SIGNAL(MethodInfo("became_corpse"));
	ADD_SIGNAL(MethodInfo("hidden_changed", PropertyInfo(Variant::BOOL, "hidden")));
}

void MythicCharacterBody::set_body_id(int64_t p_body_id) {
	body_id = static_cast<uint32_t>(p_body_id);
}

int64_t MythicCharacterBody::get_body_id() const {
	return body_id;
}

Node3D *MythicCharacterBody::get_head() const {
	return Object::cast_to<Node3D>(get_node_or_null(NodePath(kHeadPath)));
}

Camera3D *MythicCharacterBody::get_camera() const {
	return Object::cast_to<Camera3D>(get_node_or_null(NodePath(kCameraPath)));
}

MythicViewModel *MythicCharacterBody::get_view_model() const {
	return Object::cast_to<MythicViewModel>(get_node_or_null(NodePath(kViewModelPath)));
}

void MythicCharacterBody::become_corpse() {
	if (corpse) {
		return;
	}
	corpse = true;
	// Corpses rest on the world but no longer collide with bodies or attacks.
	set_collision_layer(mythic::kLayerCorpses);
	set_collision_mask(mythic::kLayerWorld);
	if (auto *mesh = Object::cast_to<MeshInstance3D>(get_node_or_null(NodePath(kMeshPath)))) {
		mesh->set_rotation(Vector3(Math_PI / 2.0f, 0.0f, 0.0f));
		mesh->set_position(Vector3(0.0f, kCapsuleRadius, 0.0f));
	}
	if (MythicViewModel *view_model = get_view_model()) {
		view_model->show_accessory(String());
	}
	emit_signal("became_corpse");
}

bool MythicCharacterBody::is_corpse() const {
	return corpse;
}

void MythicCharacterBody::set_hidden(bool p_hidden) {
	if (hidden == p_hidden) {
		return;
	}
	hidden = p_hidden;
	emit_signal("hidden_changed", hidden);
}

bool MythicCharacterBody::is_hidden() const {
	return hidden;
}

MythicBodyReport MythicCharacterBody::make_report() const {
	MythicBodyReport report{};
	report.body_id = body_id;
	mythic::godot_to_sim(get_global_position(), report.pose.x, report.pose.y, report.pose.z);
	report.pose.yaw = get_global_rotation().y;
	const Node3D *head = get_head();
	report.pose.pitch = head ? head->get_rotation().x : 0.0f;
	mythic::godot_to_sim(get_velocity(), report.vel_x, report.vel_y, report.vel_z);
	mythic::godot_to_sim(get_gravity(), report.gravity_x, report.gravity_y, report.gravity_z);
	report.flags = is_on_floor() ? MYTHIC_BODY_ON_FLOOR : 0u;
	return report;
}

void MythicCharacterBody::apply_look(float yaw_delta, float pitch_delta) {
	if (yaw_delta != 0.0f) {
		rotate_y(yaw_delta);
	}
	if (pitch_delta != 0.0f) {
		if (Node3D *head = get_head()) {
			Vector3 rotation = head->get_rotation();
			rotation.x = std::clamp(rotation.x + pitch_delta, -kPitchLimit, kPitchLimit);
			head->set_rotation(rotation);
		}
	}
}

void MythicCharacterBody::apply_command(const MythicBodyCommand &command) {
	apply_look(command.look_yaw_delta, command.look_pitch_delta);
	set_velocity(mythic::sim_to_godot(command.vel_x, command.vel_y, command.vel_z));
	move_and_slide();
}
