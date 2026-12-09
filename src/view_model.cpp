#include "mythic_godot/view_model.h"

#include <godot_cpp/classes/method_tweener.hpp>
#include <godot_cpp/classes/packed_scene.hpp>
#include <godot_cpp/classes/property_tweener.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/tween.hpp>
#include <godot_cpp/classes/visual_instance3d.hpp>

using namespace godot;

namespace {
constexpr double kSwingWindUp = 0.05;
constexpr double kSwingOut = 0.14;
constexpr double kSwingBack = 0.16;
/// Half the melee slash arc (120°): the swing covers a typical sword's hit sector.
constexpr float kSlashHalfArc = 1.0471976f;
/// Grip position for the slash, camera-local: centred, a little below and ahead of the eye.
const Vector3 kSlashGrip(0.0f, -0.18f, -0.3f);
/// Pitch the blade slightly down from straight ahead so it crosses the lower view.
constexpr float kSlashDip = 0.12f;
constexpr double kRecoilOut = 0.05;
constexpr double kRecoilBack = 0.12;

void apply_layers(Node *node, uint32_t layers) {
	if (auto *visual = Object::cast_to<VisualInstance3D>(node)) {
		visual->set_layer_mask(layers);
	}
	for (int64_t i = 0; i < node->get_child_count(); i++) {
		apply_layers(node->get_child(i), layers);
	}
}
} // namespace

void MythicViewModel::_bind_methods() {
	ClassDB::bind_method(D_METHOD("show_accessory", "id"), &MythicViewModel::show_accessory);
	ClassDB::bind_method(D_METHOD("get_accessory_id"), &MythicViewModel::get_accessory_id);
	ClassDB::bind_method(D_METHOD("play_activation", "kind"), &MythicViewModel::play_activation);
	ClassDB::bind_method(D_METHOD("set_cooldown", "fraction"), &MythicViewModel::set_cooldown);
	ClassDB::bind_method(D_METHOD("get_cooldown"), &MythicViewModel::get_cooldown);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "cooldown", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "set_cooldown",
			"get_cooldown");
	ClassDB::bind_method(D_METHOD("set_render_layers", "layers"), &MythicViewModel::set_render_layers);
	ClassDB::bind_method(D_METHOD("get_render_layers"), &MythicViewModel::get_render_layers);
	ClassDB::bind_method(D_METHOD("_set_slash_angle", "angle"), &MythicViewModel::set_slash_angle);
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "accessory_id", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_READ_ONLY | PROPERTY_USAGE_EDITOR),
			"", "get_accessory_id");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "render_layers", PROPERTY_HINT_LAYERS_3D_RENDER), "set_render_layers",
			"get_render_layers");
	ClassDB::bind_method(D_METHOD("set_scene_directory", "directory"), &MythicViewModel::set_scene_directory);
	ClassDB::bind_method(D_METHOD("get_scene_directory"), &MythicViewModel::get_scene_directory);
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "scene_directory", PROPERTY_HINT_DIR), "set_scene_directory",
			"get_scene_directory");
}

void MythicViewModel::set_scene_directory(const String &directory) {
	scene_directory = directory;
}

String MythicViewModel::get_scene_directory() const {
	return scene_directory;
}

void MythicViewModel::_ready() {
	rest = get_transform();
	rest_captured = true;
}

void MythicViewModel::show_accessory(const String &id) {
	if (id == accessory_id) {
		return;
	}
	accessory_id = id;
	for (int64_t i = get_child_count() - 1; i >= 0; i--) {
		Node *child = get_child(i);
		remove_child(child);
		child->queue_free();
	}
	if (rest_captured) {
		set_transform(rest);
	}
	if (id.is_empty()) {
		return;
	}
	const String path = scene_directory.path_join(id + String(".tscn"));
	ResourceLoader *loader = ResourceLoader::get_singleton();
	if (!loader->exists(path)) {
		return; // No view model for this accessory (e.g. abilities).
	}
	Ref<PackedScene> scene = loader->load(path);
	if (scene.is_null()) {
		return;
	}
	if (Node *instance = scene->instantiate()) {
		apply_layers(instance, render_layers);
		add_child(instance);
		if (instance->has_method("set_cooldown")) {
			instance->call("set_cooldown", cooldown);
		}
	}
}

Node *MythicViewModel::shown() const {
	return get_child_count() > 0 ? get_child(0) : nullptr;
}

void MythicViewModel::set_cooldown(double fraction) {
	cooldown = fraction;
	Node *scene = shown();
	if (scene != nullptr && scene->has_method("set_cooldown")) {
		scene->call("set_cooldown", fraction);
	}
}

double MythicViewModel::get_cooldown() const {
	return cooldown;
}

void MythicViewModel::set_render_layers(int64_t layers) {
	render_layers = static_cast<uint32_t>(layers);
	for (int64_t i = 0; i < get_child_count(); i++) {
		apply_layers(get_child(i), render_layers);
	}
}

int64_t MythicViewModel::get_render_layers() const {
	return render_layers;
}

String MythicViewModel::get_accessory_id() const {
	return accessory_id;
}

Transform3D MythicViewModel::slash_at(float angle) const {
	return Transform3D(Basis(Vector3(0.0f, 1.0f, 0.0f), angle), Vector3()) * slash_pose;
}

void MythicViewModel::set_slash_angle(float angle) {
	set_transform(slash_at(angle));
}

void MythicViewModel::play_activation(int kind) {
	if (!rest_captured || get_child_count() == 0 || !is_inside_tree()) {
		return;
	}
	if (Node *scene = shown(); scene->has_method("play_activation")) {
		scene->call("play_activation", kind);
		return;
	}
	set_transform(rest);
	Ref<Tween> tween = create_tween();
	if (kind == kActivationMelee) {
		// A horizontal slash orbiting the camera, right to left across the full arc. The
		// model's blade is its +Y; undo the scene's own tilt, then lay +Y flat pointing ahead
		// (-Z), so the blade points straight out from the eye throughout the sweep.
		Basis model;
		if (auto *child = Object::cast_to<Node3D>(get_child(0))) {
			model = child->get_transform().basis;
		}
		const Basis ahead = Basis(Vector3(1.0f, 0.0f, 0.0f), -Math_PI / 2.0f - kSlashDip);
		slash_pose = Transform3D(ahead * model.inverse(), kSlashGrip);
		tween->tween_property(this, "transform", slash_at(-kSlashHalfArc), kSwingWindUp);
		tween->tween_method(Callable(this, "_set_slash_angle"), -kSlashHalfArc, kSlashHalfArc, kSwingOut);
		tween->tween_property(this, "transform", rest, kSwingBack);
	} else if (kind == kActivationMissile) {
		tween->tween_property(this, "position", rest.origin + Vector3(0.0f, 0.02f, 0.08f), kRecoilOut);
		tween->tween_property(this, "position", rest.origin, kRecoilBack);
	}
}
