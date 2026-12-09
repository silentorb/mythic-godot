#include "mythic_godot/presentation.h"

#include "mythic_godot/character_body.h"
#include "mythic_godot/coordinates.h"
#include "mythic_godot/hud.h"
#include "mythic_godot/session.h"
#include "mythic_godot/splitscreen.h"
#include "mythic_godot/view_model.h"

#include <cmath>

#include <godot_cpp/classes/visual_instance3d.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

namespace mythic {

namespace {

/// Put every VisualInstance3D under `node` (not under `skip`) on render layers `layers`.
void set_body_layers(Node *node, const Node *skip, uint32_t layers) {
	if (node == nullptr || node == skip) {
		return;
	}
	if (auto *visual = Object::cast_to<VisualInstance3D>(node)) {
		visual->set_layer_mask(layers);
	}
	for (int64_t i = 0; i < node->get_child_count(); i++) {
		set_body_layers(node->get_child(i), skip, layers);
	}
}

/// Default render layer of body visuals that are not a player's own.
constexpr uint32_t kBodyLayer = 1u;

/// An up vector not parallel to `direction`.
Vector3 up_for(const Vector3 &direction) {
	const float vertical = std::abs(direction.normalized().y);
	return vertical > 0.99f ? Vector3(1.0f, 0.0f, 0.0f) : Vector3(0.0f, 1.0f, 0.0f);
}

/// Instance `scene` named `name` under `parent`, freed on its `finished` signal (at once, with a
/// warning, when its root has none). The caller places it.
Node3D *start_effect(Node *parent, const Ref<PackedScene> &scene, const String &name) {
	if (parent == nullptr || scene.is_null()) {
		return nullptr;
	}
	auto *effect = Object::cast_to<Node3D>(scene->instantiate());
	if (effect == nullptr) {
		return nullptr;
	}
	effect->set_name(name);
	parent->add_child(effect, true);
	if (effect->has_signal("finished")) {
		effect->connect("finished", Callable(effect, "queue_free"));
	} else {
		UtilityFunctions::push_warning("mythic presentation: effect scene root has no 'finished' signal; freeing it now");
		effect->queue_free();
	}
	return effect;
}

/// The body node of `character`'s body, if it has one.
MythicCharacterBody *body_of_character(const Session &session, uint32_t character_id) {
	for (const BodyLink &link : session.bodies) {
		MythicBodyView view{};
		if (mythic_sim_body_view(session.sim, link.body_id, &view) == MYTHIC_OK && view.character_id == character_id) {
			return Object::cast_to<MythicCharacterBody>(ObjectDB::get_instance(link.node));
		}
	}
	return nullptr;
}

} // namespace

void sync_missiles(const Session &session, AccessoryScenes &scenes, const Ref<PackedScene> &fallback, MissileNodes &nodes) {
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
		} else if (root != nullptr) {
			Ref<PackedScene> scene = scenes.get(session.sim, missile.accessory_index, accessory_role::kMissile);
			if (scene.is_null()) {
				scene = fallback;
			}
			node = scene.is_valid() ? Object::cast_to<Node3D>(scene->instantiate()) : nullptr;
			if (node != nullptr) {
				node->set_name(String("Missile") + String::num_uint64(missile.missile_id));
				root->add_child(node);
			}
		}
		if (node != nullptr) {
			const Vector3 velocity = sim_to_godot(missile.vel_x, missile.vel_y, missile.vel_z);
			if (velocity.length_squared() > 1e-6f) {
				node->set_global_transform(Transform3D(Basis::looking_at(velocity, up_for(velocity)), position));
			} else {
				node->set_global_position(position);
			}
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
	Node3D *effect = start_effect(root, scene, name);
	if (effect == nullptr) {
		return nullptr;
	}
	// The scene points along its -Z; aim that along the pose's look (sim yaw/pitch).
	const float cp = std::cos(pose.pitch);
	const Vector3 direction = sim_to_godot(-std::sin(pose.yaw) * cp, std::cos(pose.yaw) * cp, std::sin(pose.pitch));
	const Vector3 at = sim_to_godot(pose.x, pose.y, pose.z);
	effect->set_global_transform(Transform3D(Basis::looking_at(direction, up_for(direction)), at));
	return effect;
}

void sync_zones(const Session &session, AccessoryScenes &scenes, ZoneNodes &nodes) {
	if (session.sim == nullptr) {
		return;
	}
	const MythicZoneView *zones = nullptr;
	size_t count = 0;
	if (mythic_sim_zones(session.sim, &zones, &count) != MYTHIC_OK) {
		UtilityFunctions::push_error("mythic presentation: zones failed: ", mythic_last_error());
		return;
	}
	Node *root = session_scene_root(session);
	ZoneNodes live;
	for (size_t i = 0; i < count; i++) {
		const MythicZoneView &zone = zones[i];
		Node3D *node = nullptr;
		auto it = nodes.find(zone.zone_id);
		if (it != nodes.end()) {
			node = Object::cast_to<Node3D>(ObjectDB::get_instance(it->second));
		} else if (root != nullptr) {
			const Ref<PackedScene> scene = scenes.get(session.sim, zone.accessory_index, accessory_role::kZone);
			node = scene.is_valid() ? Object::cast_to<Node3D>(scene->instantiate()) : nullptr;
			if (node != nullptr) {
				node->set_name(String("Zone") + String::num_uint64(zone.zone_id));
				root->add_child(node);
			}
		}
		if (node != nullptr) {
			const float r = zone.radius;
			node->set_global_transform(
					Transform3D(Basis().scaled(Vector3(r, r, r)), sim_to_godot(zone.x, zone.y, zone.z)));
			live[zone.zone_id] = node->get_instance_id();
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

void free_zones(ZoneNodes &nodes) {
	for (const auto &[id, node_id] : nodes) {
		if (Node *node = Object::cast_to<Node>(ObjectDB::get_instance(node_id))) {
			node->queue_free();
		}
	}
	nodes.clear();
}

void present_accessory_effects(const Session &session, AccessoryScenes &scenes, const MythicEvent &event, uint64_t &serial) {
	Node *root = session_scene_root(session);
	if (root == nullptr || session.sim == nullptr) {
		return;
	}
	auto name = [&serial](const char *prefix) { return String(prefix) + String::num_uint64(++serial); };
	switch (event.kind) {
		case MYTHIC_EVENT_ACTIVATED: {
			MythicCharacterBody *body = find_body_node(session, event.body_id);
			const Ref<PackedScene> scene = scenes.get(session.sim, event.other_id, accessory_role::kActivation);
			if (body == nullptr || scene.is_null()) {
				return;
			}
			auto *head = Object::cast_to<Node3D>(body->get_node_or_null("Head"));
			if (Node3D *effect = start_effect(root, scene, name("Activation"))) {
				effect->set_global_transform(head != nullptr ? head->get_global_transform() : body->get_global_transform());
			}
			return;
		}
		case MYTHIC_EVENT_MISSILE_IMPACT:
		case MYTHIC_EVENT_EXPLODED: {
			if (event.detail == MYTHIC_NO_DEFINITION) {
				return;
			}
			const bool explosion = event.kind == MYTHIC_EVENT_EXPLODED;
			const Ref<PackedScene> scene = scenes.get(
					session.sim, event.detail, explosion ? accessory_role::kExplosion : accessory_role::kImpact);
			if (Node3D *effect = start_effect(root, scene, name(explosion ? "Explosion" : "Impact"))) {
				const float scale = explosion ? event.amount : 1.0f;
				effect->set_global_transform(Transform3D(
						Basis().scaled(Vector3(scale, scale, scale)), sim_to_godot(event.pose.x, event.pose.y, event.pose.z)));
			}
			return;
		}
		case MYTHIC_EVENT_AFFECTED: {
			const Ref<PackedScene> scene = scenes.get(session.sim, event.detail, accessory_role::kAffected);
			if (scene.is_valid()) {
				start_effect(body_of_character(session, event.character_id), scene, name("Affected"));
			}
			return;
		}
		default:
			return;
	}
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
		root_3d.was_audio_listener = root_viewport->is_audio_listener_3d();
		root_3d.active = true;
		root_viewport->set_disable_3d(true);
		// The bodies' own cameras live in the root viewport: it must not listen through them.
		root_viewport->set_as_audio_listener_3d(false);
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
			root_viewport->set_as_audio_listener_3d(root_3d.was_audio_listener);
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
				set_body_layers(previous, previous->get_view_model(), kBodyLayer);
			}
			player.view_model_body_id = body_id;
		}
		MythicCharacterBody *body = find_body_node(session, body_id);
		if (body == nullptr) {
			continue;
		}
		// The player's own body is drawn for everyone but the player (first person).
		const uint32_t self_layer = MythicSplitscreen::self_layer_bit(static_cast<int>(i));
		set_body_layers(body, body->get_view_model(), self_layer);
		if (Camera3D *camera = body->get_camera()) {
			camera->set_cull_mask(camera->get_cull_mask() & ~self_layer);
		}
		if (MythicViewModel *view_model = body->get_view_model()) {
			view_model->set_render_layers(MythicSplitscreen::view_model_layer_bit(static_cast<int>(i)));
			view_model->show_accessory(body->is_corpse() ? String() : accessory_id(session, player.view.wielded_definition));
			float cooldown = 0.0f;
			for (uint32_t c = 0; c < player.view.category_count && c < MYTHIC_MAX_ACTION_CATEGORIES; c++) {
				if (player.view.categories[c].definition == player.view.wielded_definition) {
					cooldown = player.view.categories[c].cooldown;
					break;
				}
			}
			view_model->set_cooldown(cooldown);
		}
		if (splitscreen != nullptr) {
			splitscreen->set_follow(index, body->get_camera());
		}
	}
}

void sync_body_states(const Session &session) {
	if (session.sim == nullptr) {
		return;
	}
	for (const BodyLink &link : session.bodies) {
		auto *body = Object::cast_to<MythicCharacterBody>(ObjectDB::get_instance(link.node));
		MythicBodyView view{};
		if (body != nullptr && mythic_sim_body_view(session.sim, link.body_id, &view) == MYTHIC_OK) {
			body->set_hidden(view.hidden != 0);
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
