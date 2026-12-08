#include "mythic_godot/presentation.h"

#include "mythic_godot/character_body.h"
#include "mythic_godot/coordinates.h"
#include "mythic_godot/hud.h"
#include "mythic_godot/session.h"
#include "mythic_godot/splitscreen.h"
#include "mythic_godot/view_model.h"

#include <cmath>

#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

namespace mythic {

void sync_missiles(const Session &session, const Ref<PackedScene> &missile_scene, MissileNodes &nodes) {
	if (session.sim == nullptr) {
		return;
	}
	const MythicMissileView *missiles = nullptr;
	size_t count = 0;
	if (mythic_sim_missiles(session.sim, &missiles, &count) != MYTHIC_OK) {
		UtilityFunctions::push_error("mythic presentation: missiles failed: ", mythic_last_error());
		return;
	}
	Node *root = session_scene_root(session);
	MissileNodes live;
	for (size_t i = 0; i < count; i++) {
		const MythicMissileView &missile = missiles[i];
		const Vector3 position = sim_to_godot(missile.x, missile.y, missile.z);
		Node3D *node = nullptr;
		auto it = nodes.find(missile.missile_id);
		if (it != nodes.end()) {
			node = Object::cast_to<Node3D>(ObjectDB::get_instance(it->second));
		} else if (root != nullptr && missile_scene.is_valid()) {
			node = Object::cast_to<Node3D>(missile_scene->instantiate());
			if (node != nullptr) {
				node->set_name(String("Missile") + String::num_uint64(missile.missile_id));
				root->add_child(node);
			}
		}
		if (node != nullptr) {
			node->set_global_position(position);
			live[missile.missile_id] = node->get_instance_id();
		}
	}
	for (const auto &[id, node_id] : nodes) {
		if (live.find(id) == live.end()) {
			if (Node *node = Object::cast_to<Node>(ObjectDB::get_instance(node_id))) {
				node->queue_free();
			}
		}
	}
	nodes = std::move(live);
}

void free_missiles(MissileNodes &nodes) {
	for (const auto &[id, node_id] : nodes) {
		if (Node *node = Object::cast_to<Node>(ObjectDB::get_instance(node_id))) {
			node->queue_free();
		}
	}
	nodes.clear();
}

Node3D *spawn_oriented_effect(Node *root, const Ref<PackedScene> &scene, const MythicPose &pose, const String &name) {
	if (root == nullptr || scene.is_null()) {
		return nullptr;
	}
	auto *effect = Object::cast_to<Node3D>(scene->instantiate());
	if (effect == nullptr) {
		return nullptr;
	}
	effect->set_name(name);
	root->add_child(effect, true);
	// The scene points along its -Z; aim that along the pose's look (sim yaw/pitch).
	const float cp = std::cos(pose.pitch);
	const Vector3 direction = sim_to_godot(-std::sin(pose.yaw) * cp, std::cos(pose.yaw) * cp, std::sin(pose.pitch));
	const Vector3 at = sim_to_godot(pose.x, pose.y, pose.z);
	const Vector3 up = std::abs(direction.y) > 0.99f ? Vector3(1.0f, 0.0f, 0.0f) : Vector3(0.0f, 1.0f, 0.0f);
	effect->look_at_from_position(at, at + direction, up);
	// One-shot effects free themselves when done.
	if (effect->has_signal("finished")) {
		effect->connect("finished", Callable(effect, "queue_free"));
	} else {
		UtilityFunctions::push_warning("mythic presentation: effect scene root has no 'finished' signal; freeing it now");
		effect->queue_free();
	}
	return effect;
}

MythicSplitscreen *spawn_splitscreen(
		const Session &session, const Ref<PackedScene> &hud_scene, Viewport *root_viewport, Root3dOverride &root_3d) {
	Node *root = session_scene_root(session);
	if (root == nullptr) {
		return nullptr;
	}
	MythicSplitscreen *splitscreen = memnew(MythicSplitscreen);
	splitscreen->set_name("Splitscreen");
	splitscreen->set_hud_scene(hud_scene);
	root->add_child(splitscreen);
	for (size_t i = 0; i < session.players.size(); i++) {
		splitscreen->add_pane();
	}
	if (root_viewport != nullptr) {
		root_3d.was_disabled = root_viewport->is_3d_disabled();
		root_3d.active = true;
		root_viewport->set_disable_3d(true);
	}
	return splitscreen;
}

void free_splitscreen(ObjectID &splitscreen, Viewport *root_viewport, Root3dOverride &root_3d) {
	if (auto *node = Object::cast_to<MythicSplitscreen>(ObjectDB::get_instance(splitscreen))) {
		node->queue_free();
	}
	splitscreen = ObjectID();
	if (root_3d.active) {
		if (root_viewport != nullptr) {
			root_viewport->set_disable_3d(root_3d.was_disabled);
		}
		root_3d.active = false;
	}
}

void update_player_presentation(Session &session, MythicSplitscreen *splitscreen) {
	for (size_t i = 0; i < session.players.size(); i++) {
		LocalPlayer &player = session.players[i];
		const int64_t index = static_cast<int64_t>(i);
		if (splitscreen != nullptr) {
			if (MythicHud *hud = splitscreen->get_hud(index)) {
				hud->show_view(player.view, session.sim);
			}
		}
		// Only a player's own body shows its wielded accessory, on that player's view-model
		// layer; move it when the player's body changes.
		const uint32_t body_id = local_body_id(session, i);
		if (player.view_model_body_id != body_id) {
			if (MythicCharacterBody *previous = find_body_node(session, player.view_model_body_id)) {
				if (MythicViewModel *view_model = previous->get_view_model()) {
					view_model->show_accessory(String());
				}
			}
			player.view_model_body_id = body_id;
		}
		MythicCharacterBody *body = find_body_node(session, body_id);
		if (body == nullptr) {
			continue;
		}
		if (MythicViewModel *view_model = body->get_view_model()) {
			view_model->set_render_layers(MythicSplitscreen::view_model_layer_bit(static_cast<int>(i)));
			view_model->show_accessory(body->is_corpse() ? String() : accessory_id(session, player.view.equipped_definition));
		}
		if (splitscreen != nullptr) {
			splitscreen->set_follow(index, body->get_camera());
		}
	}
}

void present_death(const Session &session, const MythicEvent &event) {
	if (MythicCharacterBody *body = find_body_node(session, event.body_id)) {
		body->become_corpse();
	}
}

void present_activation(const Session &session, const MythicEvent &event) {
	const int64_t player = local_player_of_character(session, event.character_id);
	if (player < 0) {
		return;
	}
	if (MythicCharacterBody *body = local_body_node(session, static_cast<size_t>(player))) {
		if (MythicViewModel *view_model = body->get_view_model()) {
			view_model->play_activation(static_cast<int>(event.detail));
		}
	}
}

void present_damage(const Session &session, MythicSplitscreen *splitscreen, const MythicEvent &event) {
	const int64_t player = local_player_of_character(session, event.character_id);
	if (player < 0 || splitscreen == nullptr) {
		return;
	}
	const MythicPlayerView &view = session.players[static_cast<size_t>(player)].view;
	MythicHud *hud = splitscreen->get_hud(player);
	if (hud != nullptr && view.health_max > 0.0f) {
		hud->flash_damage(event.amount / view.health_max);
	}
}

} // namespace mythic
