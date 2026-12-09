#include "mythic_godot/automation.h"

#include "mythic.h"
#include "mythic_godot/character_body.h"
#include "mythic_godot/session.h"
#include "mythic_godot/splitscreen.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/input_event_action.hpp>
#include <godot_cpp/classes/input_event_joypad_button.hpp>
#include <godot_cpp/classes/input_event_joypad_motion.hpp>
#include <godot_cpp/classes/input_event_key.hpp>
#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/classes/mesh.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/core/class_db.hpp>

using namespace godot;

namespace mythic {

namespace {

SceneTree *tree_of(AutomationContext *host) {
	return host != nullptr && host->host != nullptr ? host->host->get_tree() : nullptr;
}

void set_err(AutomationContext *host, const char *msg) {
	if (host) {
		host->last_error = msg ? msg : "";
	}
}

int32_t cb_last_error(void *userdata, char *buf, size_t buf_len) {
	auto *host = static_cast<AutomationContext *>(userdata);
	if (!host || !buf || buf_len == 0) {
		return -1;
	}
	const std::string &e = host->last_error;
	std::snprintf(buf, buf_len, "%s", e.c_str());
	return 0;
}

int32_t cb_load_scene(void *userdata, const char *path) {
	auto *host = static_cast<AutomationContext *>(userdata);
	if (!host || !path) {
		return -1;
	}
	SceneTree *tree = tree_of(host);
	if (!tree) {
		set_err(host, "no SceneTree");
		return -1;
	}
	Error err = tree->change_scene_to_file(String(path));
	if (err != OK) {
		set_err(host, "change_scene_to_file failed");
		return -1;
	}
	set_err(host, "");
	return 0;
}

int32_t cb_wait_frames(void *userdata, int32_t) {
	// Frame waits are handled in Rust across poll ticks; vtable unused.
	(void)userdata;
	return 0;
}

int32_t cb_class_exists(void *userdata, const char *name) {
	auto *host = static_cast<AutomationContext *>(userdata);
	if (!name) {
		set_err(host, "class name null");
		return -1;
	}
	const bool exists = ClassDB::class_exists(StringName(String(name)));
	set_err(host, "");
	return exists ? 1 : 0;
}

int32_t write_string(AutomationContext *host, const String &value, char *buf, size_t buf_len) {
	if (!buf || buf_len == 0) {
		set_err(host, "buffer null");
		return -1;
	}
	const CharString utf8 = value.utf8();
	std::snprintf(buf, buf_len, "%s", utf8.get_data());
	set_err(host, "");
	return 0;
}

int32_t cb_scene_path(void *userdata, char *buf, size_t buf_len) {
	auto *host = static_cast<AutomationContext *>(userdata);
	SceneTree *tree = tree_of(host);
	if (!tree) {
		set_err(host, "no SceneTree");
		return -1;
	}
	Node *scene = tree->get_current_scene();
	if (!scene) {
		return write_string(host, String(), buf, buf_len);
	}
	return write_string(host, scene->get_scene_file_path(), buf, buf_len);
}

int32_t cb_scene_root_name(void *userdata, char *buf, size_t buf_len) {
	auto *host = static_cast<AutomationContext *>(userdata);
	SceneTree *tree = tree_of(host);
	if (!tree) {
		set_err(host, "no SceneTree");
		return -1;
	}
	Node *scene = tree->get_current_scene();
	if (!scene) {
		return write_string(host, String(), buf, buf_len);
	}
	return write_string(host, scene->get_name(), buf, buf_len);
}

int32_t cb_feature_tags(void *userdata, char *buf, size_t buf_len) {
	auto *host = static_cast<AutomationContext *>(userdata);
	Dictionary info = Engine::get_singleton()->get_version_info();
	String version = String::num_int64(static_cast<int64_t>(info.get("major", 0))) + "." +
			String::num_int64(static_cast<int64_t>(info.get("minor", 0))) + "." +
			String::num_int64(static_cast<int64_t>(info.get("patch", 0)));
	String tags = String("godot=") + version;
	return write_string(host, tags, buf, buf_len);
}

int32_t cb_node_position(
		void *userdata,
		const char *node_path,
		int32_t *out_found,
		float *out_x,
		float *out_y,
		float *out_z) {
	auto *host = static_cast<AutomationContext *>(userdata);
	if (!out_found || !out_x || !out_y || !out_z) {
		set_err(host, "node_position out pointers null");
		return -1;
	}
	*out_found = 0;
	*out_x = *out_y = *out_z = 0.0f;
	SceneTree *tree = tree_of(host);
	Node *scene = tree ? tree->get_current_scene() : nullptr;
	if (!scene || !node_path) {
		set_err(host, "");
		return 0;
	}
	auto *node = Object::cast_to<Node3D>(scene->get_node_or_null(NodePath(String(node_path))));
	if (!node || !node->is_inside_tree()) {
		set_err(host, "");
		return 0;
	}
	const Vector3 pos = node->get_global_position();
	*out_found = 1;
	*out_x = pos.x;
	*out_y = pos.y;
	*out_z = pos.z;
	set_err(host, "");
	return 0;
}

int32_t cb_sim_tick(void *userdata, int64_t *out_tick) {
	auto *host = static_cast<AutomationContext *>(userdata);
	if (!out_tick) {
		set_err(host, "sim_tick out pointer null");
		return -1;
	}
	const Session *session = host != nullptr && host->session != nullptr ? host->session() : nullptr;
	*out_tick = session != nullptr ? static_cast<int64_t>(session_tick(*session)) : 0;
	set_err(host, "");
	return 0;
}

// ---- invoke: generic JSON ops for playbooks (docs/automation.md) ----
//
// Ops (request {"op": name, ...} -> reply object):
// - action {action, pressed}: inject an InputEventAction (as if the bound key/button was used)
// - joypad_button {button, pressed, device = 0}: inject a joypad button
// - joypad_axis {axis, value, device = 0}: inject a joypad axis position (-1..1)
// - key {keycode, pressed}: inject a physical key
// - aim_local_at {node}: turn the local body (yaw) and head (pitch) to look from its eye at the
//   middle of `node` (a Node3D under the current scene)
// - local_body {}: {body_id, name} of player 1's body
// - players {}: {players: [{index, player_id, character_id, body_id, body_name, joypad_device}]}
//   of the local players in join order
// - split_panes {}: {panes: [{x, y, width, height}]}, splitscreen pane rects in screen pixels
// - body_view {node}: {found, character_id, alive, corpse, health, health_max, hidden} of a body node
// - player_view {player = 0}: a local player's HUD view
// - debug_damage_player {amount, player = 0}: sourceless damage to a local player's character
//   next step
// - debug_add_accessory {id, duration = 0, player = 0}: give a local player's character the
//   accessory `id` (e.g. a status) next step, for `duration` s (0: until removed)
// - node_property {node, property}: {found, value}; `property` may be a sub-property path
//   such as "environment:adjustment_saturation" (null when a link in it is null)
// - find_nodes {pattern}: {paths} (relative to the current scene) of nodes under it whose name
//   matches the glob `pattern` (e.g. "BloodSpray*")
// - batch {requests: [...]}: {replies: [...]}, all in the same frame

constexpr float kEyeHeight = 1.6f;
constexpr float kTorsoHeight = 0.9f;

Node *current_scene(AutomationContext *host) {
	SceneTree *tree = tree_of(host);
	return tree ? tree->get_current_scene() : nullptr;
}

Dictionary error_reply(const String &message) {
	Dictionary reply;
	reply["error"] = message;
	return reply;
}

Dictionary run_op(AutomationContext *host, const Dictionary &request);

int64_t player_index(const Dictionary &request) {
	return static_cast<int64_t>(request.get("player", 0));
}

Dictionary player_view_reply(const Session &session, int64_t player) {
	Dictionary reply;
	const MythicPlayerView &view = session.players[static_cast<size_t>(player)].view;
	reply["character_id"] = static_cast<int64_t>(view.character_id);
	reply["alive"] = view.alive != 0;
	reply["health"] = view.health;
	reply["health_max"] = view.health_max;
	reply["stamina"] = view.stamina;
	reply["respawn_in"] = view.respawn_in;
	reply["wielded"] = accessory_id(session, view.wielded_definition);
	reply["hidden"] = view.hidden != 0;
	Array actions;
	for (uint32_t i = 0; i < view.category_count && i < MYTHIC_MAX_ACTION_CATEGORIES; i++) {
		Dictionary action;
		const char *category = mythic_sim_action_category_id(session.sim, i);
		action["category"] = String::utf8(category != nullptr ? category : "");
		action["accessory"] = accessory_id(session, view.categories[i].definition);
		action["cooldown"] = view.categories[i].cooldown;
		actions.push_back(action);
	}
	reply["actions"] = actions;
	return reply;
}

Dictionary run_op(AutomationContext *host, const Dictionary &request) {
	const String op = request.get("op", "");
	Input *input = Input::get_singleton();
	if (op == "batch") {
		const Array requests = request.get("requests", Array());
		Array replies;
		for (int64_t i = 0; i < requests.size(); i++) {
			replies.push_back(run_op(host, requests[i]));
		}
		Dictionary reply;
		reply["replies"] = replies;
		return reply;
	}
	if (op == "action") {
		Ref<InputEventAction> event;
		event.instantiate();
		event->set_action(request.get("action", ""));
		event->set_pressed(request.get("pressed", true));
		event->set_strength(1.0f);
		input->parse_input_event(event);
		return Dictionary();
	}
	if (op == "joypad_button") {
		Ref<InputEventJoypadButton> event;
		event.instantiate();
		event->set_device(static_cast<int32_t>(static_cast<int64_t>(request.get("device", 0))));
		event->set_button_index(static_cast<JoyButton>(static_cast<int64_t>(request.get("button", 0))));
		event->set_pressed(request.get("pressed", true));
		input->parse_input_event(event);
		return Dictionary();
	}
	if (op == "joypad_axis") {
		Ref<InputEventJoypadMotion> event;
		event.instantiate();
		event->set_device(static_cast<int32_t>(static_cast<int64_t>(request.get("device", 0))));
		event->set_axis(static_cast<JoyAxis>(static_cast<int64_t>(request.get("axis", 0))));
		event->set_axis_value(static_cast<float>(static_cast<double>(request.get("value", 0.0))));
		input->parse_input_event(event);
		return Dictionary();
	}
	if (op == "key") {
		Ref<InputEventKey> event;
		event.instantiate();
		event->set_physical_keycode(static_cast<Key>(static_cast<int64_t>(request.get("keycode", 0))));
		event->set_pressed(request.get("pressed", true));
		input->parse_input_event(event);
		return Dictionary();
	}
	Node *scene = current_scene(host);
	if (scene == nullptr) {
		return error_reply("no current scene");
	}
	const String node_path = request.get("node", "");
	Node *node = scene->get_node_or_null(NodePath(node_path));
	if (op == "find_nodes") {
		const TypedArray<Node> found = scene->find_children(String(request.get("pattern", "")), "", true, false);
		Array paths;
		for (int64_t i = 0; i < found.size(); i++) {
			if (Node *child = Object::cast_to<Node>(found[i])) {
				paths.push_back(String(scene->get_path_to(child)));
			}
		}
		Dictionary reply;
		reply["paths"] = paths;
		return reply;
	}
	if (op == "node_property") {
		Dictionary reply;
		reply["found"] = node != nullptr;
		if (node != nullptr) {
			// "a:b:c": each link read from the previous (objects and values such as Color); a
			// null object link, or a missing member, reads as null.
			const PackedStringArray names = String(request.get("property", "")).split(":");
			Variant value = node;
			for (int64_t i = 0; i < names.size(); i++) {
				if (value.get_type() == Variant::OBJECT) {
					Object *object = value;
					value = object != nullptr ? object->get(StringName(names[i])) : Variant();
				} else {
					bool valid = false;
					value = value.get_named(StringName(names[i]), valid);
					if (!valid) {
						value = Variant();
					}
				}
				if (value.get_type() == Variant::NIL) {
					break;
				}
			}
			reply["value"] = value;
		}
		return reply;
	}
	const Session *session = host->session != nullptr ? host->session() : nullptr;
	if (session == nullptr || !session_running(*session)) {
		return error_reply("no world session");
	}
	const int64_t player_count = static_cast<int64_t>(session->players.size());
	if (op == "local_body") {
		Dictionary reply;
		reply["body_id"] = static_cast<int64_t>(local_body_id(*session, 0));
		MythicCharacterBody *body = local_body_node(*session, 0);
		reply["name"] = body ? String(body->get_name()) : String();
		return reply;
	}
	if (op == "players") {
		Array players;
		for (int64_t i = 0; i < player_count; i++) {
			const LocalPlayer &local = session->players[static_cast<size_t>(i)];
			const LocalPlayerIds &ids = local.ids;
			const uint32_t body_id = local_body_id(*session, static_cast<size_t>(i));
			MythicCharacterBody *body = find_body_node(*session, body_id);
			Dictionary player;
			player["index"] = i;
			player["player_id"] = static_cast<int64_t>(ids.player_id);
			player["character_id"] = static_cast<int64_t>(ids.character_id);
			player["body_id"] = static_cast<int64_t>(body_id);
			player["body_name"] = body ? String(body->get_name()) : String();
			player["joypad_device"] = static_cast<int64_t>(local.input.joypad_device);
			players.push_back(player);
		}
		Dictionary reply;
		reply["players"] = players;
		return reply;
	}
	if (op == "split_panes") {
		Array panes;
		if (MythicSplitscreen *splitscreen = host->splitscreen != nullptr ? host->splitscreen() : nullptr) {
			for (int64_t i = 0; i < splitscreen->get_pane_count(); i++) {
				const Rect2 rect = splitscreen->get_pane_rect(i);
				Dictionary pane;
				pane["x"] = rect.position.x;
				pane["y"] = rect.position.y;
				pane["width"] = rect.size.x;
				pane["height"] = rect.size.y;
				panes.push_back(pane);
			}
		}
		Dictionary reply;
		reply["panes"] = panes;
		return reply;
	}
	if (op == "player_view") {
		const int64_t player = player_index(request);
		if (player < 0 || player >= player_count) {
			return error_reply("player_view: no such local player");
		}
		return player_view_reply(*session, player);
	}
	if (op == "debug_damage_player") {
		const int64_t player = player_index(request);
		if (player < 0 || player >= player_count) {
			return error_reply("debug_damage_player: no such local player");
		}
		const uint32_t character = session->players[static_cast<size_t>(player)].ids.character_id;
		const float amount = static_cast<float>(static_cast<double>(request.get("amount", 0.0)));
		if (mythic_sim_debug_damage(session->sim, character, amount) != MYTHIC_OK) {
			return error_reply(String("debug_damage failed: ") + mythic_last_error());
		}
		return Dictionary();
	}
	if (op == "debug_add_accessory") {
		const int64_t player = player_index(request);
		if (player < 0 || player >= player_count) {
			return error_reply("debug_add_accessory: no such local player");
		}
		const uint32_t character = session->players[static_cast<size_t>(player)].ids.character_id;
		const CharString id = String(request.get("id", "")).utf8();
		const float duration = static_cast<float>(static_cast<double>(request.get("duration", 0.0)));
		if (mythic_sim_debug_add_accessory(session->sim, character, id.get_data(), duration) != MYTHIC_OK) {
			return error_reply(String("debug_add_accessory failed: ") + mythic_last_error());
		}
		return Dictionary();
	}
	if (op == "body_view") {
		Dictionary reply;
		auto *body = Object::cast_to<MythicCharacterBody>(node);
		MythicBodyView view{};
		const bool found = body != nullptr &&
				mythic_sim_body_view(session->sim, static_cast<uint32_t>(body->get_body_id()), &view) ==
						MYTHIC_OK;
		reply["found"] = found;
		if (found) {
			reply["character_id"] = static_cast<int64_t>(view.character_id);
			reply["alive"] = view.alive != 0;
			reply["corpse"] = view.corpse != 0;
			reply["health"] = view.health;
			reply["health_max"] = view.health_max;
			reply["hidden"] = view.hidden != 0;
		}
		return reply;
	}
	if (op == "aim_local_at") {
		auto *target = Object::cast_to<Node3D>(node);
		MythicCharacterBody *body = local_body_node(*session, 0);
		Node3D *head = body ? body->get_head() : nullptr;
		if (target == nullptr || head == nullptr) {
			return error_reply("aim_local_at: no target node or local body");
		}
		const Vector3 eye = body->get_global_position() + Vector3(0.0f, kEyeHeight, 0.0f);
		const Vector3 aim = target->get_global_position() + Vector3(0.0f, kTorsoHeight, 0.0f) - eye;
		// A body at yaw θ faces (-sin θ, 0, -cos θ).
		const float yaw = std::atan2(-aim.x, -aim.z);
		const float pitch = std::atan2(aim.y, Vector2(aim.x, aim.z).length());
		Vector3 rotation = body->get_rotation();
		rotation.y = yaw;
		body->set_rotation(rotation);
		Vector3 head_rotation = head->get_rotation();
		head_rotation.x = pitch;
		head->set_rotation(head_rotation);
		return Dictionary();
	}
	return error_reply(String("unknown op '") + op + "'");
}

int32_t cb_invoke(void *userdata, const char *request_json, char *out, size_t out_len) {
	auto *host = static_cast<AutomationContext *>(userdata);
	if (!host || !request_json || !out || out_len == 0) {
		set_err(host, "invoke: null argument");
		return -1;
	}
	const Variant parsed = JSON::parse_string(String::utf8(request_json));
	if (parsed.get_type() != Variant::DICTIONARY) {
		set_err(host, "invoke: request is not a JSON object");
		return -1;
	}
	const Dictionary reply = run_op(host, parsed);
	if (reply.has("error")) {
		set_err(host, String(reply["error"]).utf8().get_data());
		return -1;
	}
	const CharString text = JSON::stringify(reply).utf8();
	if (static_cast<size_t>(text.length()) + 1 > out_len) {
		set_err(host, "invoke: reply too large");
		return -1;
	}
	std::memcpy(out, text.get_data(), static_cast<size_t>(text.length()) + 1);
	set_err(host, "");
	return 0;
}

int32_t cb_mesh_info(
		void *userdata,
		const char *node_path,
		int32_t *out_found,
		int32_t *out_has_mesh,
		int32_t *out_surface_count,
		int32_t *out_vertex_count) {
	auto *host = static_cast<AutomationContext *>(userdata);
	if (!out_found || !out_has_mesh || !out_surface_count || !out_vertex_count) {
		set_err(host, "mesh out pointers null");
		return -1;
	}
	*out_found = 0;
	*out_has_mesh = 0;
	*out_surface_count = 0;
	*out_vertex_count = 0;
	SceneTree *tree = tree_of(host);
	Node *scene = tree ? tree->get_current_scene() : nullptr;
	if (!scene || !node_path) {
		set_err(host, "no current scene");
		return 0;
	}
	Node *node = scene->get_node_or_null(NodePath(String(node_path)));
	if (!node) {
		set_err(host, "");
		return 0;
	}
	*out_found = 1;
	auto *mi = Object::cast_to<MeshInstance3D>(node);
	if (!mi) {
		set_err(host, "");
		return 0;
	}
	Ref<Mesh> mesh = mi->get_mesh();
	if (mesh.is_null()) {
		set_err(host, "");
		return 0;
	}
	*out_has_mesh = 1;
	const int surfaces = mesh->get_surface_count();
	*out_surface_count = surfaces;
	int verts = 0;
	for (int s = 0; s < surfaces; s++) {
		Array arrays = mesh->surface_get_arrays(s);
		if (arrays.size() > Mesh::ARRAY_VERTEX) {
			PackedVector3Array v = arrays[Mesh::ARRAY_VERTEX];
			verts += static_cast<int>(v.size());
		}
	}
	*out_vertex_count = verts;
	set_err(host, "");
	return 0;
}

int32_t cb_request_shutdown(void *userdata) {
	auto *host = static_cast<AutomationContext *>(userdata);
	SceneTree *tree = tree_of(host);
	if (!tree) {
		return -1;
	}
	tree->quit();
	set_err(host, "");
	return 0;
}

} // namespace

bool env_truthy(const char *name) {
	const char *v = std::getenv(name);
	if (!v || !*v) {
		return false;
	}
	return std::strcmp(v, "1") == 0 || std::strcmp(v, "true") == 0 || std::strcmp(v, "TRUE") == 0 ||
			std::strcmp(v, "yes") == 0 || std::strcmp(v, "YES") == 0;
}

MythicGodotOpsVtable make_ops_vtable(AutomationContext &context) {
	MythicGodotOpsVtable vt{};
	vt.userdata = &context;
	vt.load_scene = cb_load_scene;
	vt.wait_frames = cb_wait_frames;
	vt.class_exists = cb_class_exists;
	vt.scene_path = cb_scene_path;
	vt.scene_root_name = cb_scene_root_name;
	vt.feature_tags = cb_feature_tags;
	vt.mesh_info = cb_mesh_info;
	vt.request_shutdown = cb_request_shutdown;
	vt.last_error = cb_last_error;
	vt.node_position = cb_node_position;
	vt.sim_tick = cb_sim_tick;
	vt.invoke = cb_invoke;
	return vt;
}

} // namespace mythic
