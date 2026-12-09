#include "mythic_godot/splitscreen.h"

#include "mythic_godot/hud.h"

#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/sub_viewport.hpp>
#include <godot_cpp/classes/sub_viewport_container.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

namespace {
/// Every render layer (Godot has 20).
constexpr uint32_t kAllLayers = (1u << 20) - 1;
} // namespace

void MythicSplitscreen::_bind_methods() {
	ClassDB::bind_method(D_METHOD("add_pane"), &MythicSplitscreen::add_pane);
	ClassDB::bind_method(D_METHOD("get_pane_count"), &MythicSplitscreen::get_pane_count);
	ClassDB::bind_method(D_METHOD("get_pane_rect", "index"), &MythicSplitscreen::get_pane_rect);
}

Rect2 MythicSplitscreen::split_rect(int index, int count) {
	if (count <= 1) {
		return Rect2(0.0f, 0.0f, 1.0f, 1.0f);
	}
	if (count == 2) {
		return Rect2(0.5f * static_cast<float>(index), 0.0f, 0.5f, 1.0f);
	}
	if (count == 3 && index == 2) {
		return Rect2(0.0f, 0.5f, 1.0f, 0.5f);
	}
	return Rect2(0.5f * static_cast<float>(index % 2), 0.5f * static_cast<float>(index / 2), 0.5f, 0.5f);
}

uint32_t MythicSplitscreen::view_model_layer_bit(int index) {
	return 1u << (kViewModelLayerFirst - 1 + index);
}

uint32_t MythicSplitscreen::self_layer_bit(int index) {
	return 1u << (kSelfLayerFirst - 1 + index);
}

void MythicSplitscreen::set_hud_scene(const Ref<PackedScene> &p_hud_scene) {
	hud_scene = p_hud_scene;
}

int64_t MythicSplitscreen::add_pane() {
	const int index = static_cast<int>(panes.size());
	if (index >= kMaxPanes) {
		UtilityFunctions::push_error("MythicSplitscreen: at most ", kMaxPanes, " panes.");
		return -1;
	}
	SubViewportContainer *container = memnew(SubViewportContainer);
	container->set_name(String("Pane") + String::num_int64(index + 1));
	container->set_stretch(true);
	// Input stays with MythicGlobal (root viewport): the panes must not swallow mouse events.
	container->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	SubViewport *viewport = memnew(SubViewport);
	viewport->set_name("SubViewport");
	// No own world: the pane renders the session's world (the root viewport's).
	viewport->set_handle_input_locally(false);
	// Each pane's current camera (following its player's body camera) hears the world.
	viewport->set_as_audio_listener_3d(true);
	container->add_child(viewport);

	Camera3D *camera = memnew(Camera3D);
	camera->set_name("Camera3D");
	uint32_t mask = kAllLayers;
	for (int other = 0; other < kMaxPanes; other++) {
		if (other != index) {
			mask &= ~view_model_layer_bit(other);
		}
	}
	camera->set_cull_mask(mask & ~self_layer_bit(index));
	viewport->add_child(camera);

	Pane pane;
	pane.container = container->get_instance_id();
	pane.camera = camera->get_instance_id();
	if (hud_scene.is_valid()) {
		Node *hud = hud_scene->instantiate();
		if (Object::cast_to<MythicHud>(hud) != nullptr) {
			hud->set_name("Hud");
			viewport->add_child(hud);
			pane.hud = hud->get_instance_id();
		} else {
			UtilityFunctions::push_error("MythicSplitscreen: HUD scene root must be MythicHud.");
			if (hud != nullptr) {
				memdelete(hud);
			}
		}
	}
	add_child(container);
	camera->make_current();
	panes.push_back(pane);
	layout();
	set_process(true);
	return index;
}

int64_t MythicSplitscreen::get_pane_count() const {
	return static_cast<int64_t>(panes.size());
}

Rect2 MythicSplitscreen::get_pane_rect(int64_t index) const {
	if (index < 0 || index >= static_cast<int64_t>(panes.size())) {
		return Rect2();
	}
	if (auto *container = Object::cast_to<Control>(ObjectDB::get_instance(panes[index].container))) {
		return Rect2(container->get_position(), container->get_size());
	}
	return Rect2();
}

MythicHud *MythicSplitscreen::get_hud(int64_t index) const {
	if (index < 0 || index >= static_cast<int64_t>(panes.size())) {
		return nullptr;
	}
	return Object::cast_to<MythicHud>(ObjectDB::get_instance(panes[index].hud));
}

Camera3D *MythicSplitscreen::get_pane_camera(int64_t index) const {
	if (index < 0 || index >= static_cast<int64_t>(panes.size())) {
		return nullptr;
	}
	return Object::cast_to<Camera3D>(ObjectDB::get_instance(panes[index].camera));
}

void MythicSplitscreen::set_follow(int64_t index, Camera3D *source) {
	if (index < 0 || index >= static_cast<int64_t>(panes.size()) || source == nullptr) {
		return;
	}
	Pane &pane = panes[index];
	pane.source = source->get_instance_id();
	follow_source(pane);
}

void MythicSplitscreen::follow_source(const Pane &pane) const {
	auto *source = Object::cast_to<Camera3D>(ObjectDB::get_instance(pane.source));
	auto *camera = Object::cast_to<Camera3D>(ObjectDB::get_instance(pane.camera));
	if (source == nullptr || camera == nullptr || !source->is_inside_tree()) {
		return;
	}
	camera->set_global_transform(source->get_global_transform());
	camera->set_fov(source->get_fov());
	camera->set_near(source->get_near());
	camera->set_far(source->get_far());
}

void MythicSplitscreen::layout() {
	Viewport *viewport = get_viewport();
	if (viewport == nullptr) {
		return;
	}
	const Vector2 size = viewport->get_visible_rect().size;
	laid_out_size = size;
	const int count = static_cast<int>(panes.size());
	for (int i = 0; i < count; i++) {
		if (auto *container = Object::cast_to<Control>(ObjectDB::get_instance(panes[i].container))) {
			const Rect2 share = split_rect(i, count);
			container->set_position(share.position * size);
			container->set_size(share.size * size);
		}
	}
}

void MythicSplitscreen::_process(double delta) {
	(void)delta;
	Viewport *viewport = get_viewport();
	if (viewport != nullptr && viewport->get_visible_rect().size != laid_out_size) {
		layout();
	}
	// Bodies move in physics steps; follow after them, every rendered frame.
	for (const Pane &pane : panes) {
		follow_source(pane);
	}
}
