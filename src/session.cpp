#include "mythic_godot/session.h"

#include "mythic_godot/character_body.h"
#include "mythic_godot/coordinates.h"
#include "mythic_godot/navigation.h"
#include "mythic_godot/physics_services.h"

#include <algorithm>

#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

namespace mythic {

namespace {

bool is_descendant_of(Node *node, Node *ancestor) {
	while (node != nullptr) {
		if (node == ancestor) {
			return true;
		}
		node = node->get_parent();
	}
	return false;
}

MythicPose pose_from_marker(const Node3D *marker) {
	MythicPose pose{};
	godot_to_sim(marker->get_global_position(), pose.x, pose.y, pose.z);
	pose.yaw = marker->get_global_rotation().y;
	pose.pitch = 0.0f;
	return pose;
}

bool sim_ok(MythicStatus status, const char *what) {
	if (status == MYTHIC_OK) {
		return true;
	}
	UtilityFunctions::push_error("mythic session: ", what, " failed: ", mythic_last_error());
	return false;
}

void free_node(ObjectID id) {
	if (Node *node = Object::cast_to<Node>(ObjectDB::get_instance(id))) {
		node->queue_free();
	}
}

void free_bodies(std::vector<BodyLink> &bodies) {
	for (const BodyLink &link : bodies) {
		free_node(link.node);
	}
	bodies.clear();
}

/// New character (from `definition_id`) + body at `marker`, presented by an instance of `body_scene`.
bool spawn_character_body(
		MythicSim *sim,
		Node *scene_root,
		const Ref<PackedScene> &body_scene,
		const Node3D *marker,
		const String &definition_id,
		uint32_t &out_character_id,
		BodyLink &out_link) {
	const CharString definition_utf8 = definition_id.utf8();
	if (!sim_ok(mythic_sim_create_character(sim, definition_utf8.get_data(), &out_character_id),
				"create_character")) {
		return false;
	}
	const MythicPose pose = pose_from_marker(marker);
	uint32_t body_id = 0;
	if (!sim_ok(mythic_sim_spawn_body(sim, out_character_id, &pose, &body_id), "spawn_body")) {
		return false;
	}
	return spawn_body_node(scene_root, body_scene, body_id, pose, out_link);
}


String ai_definition_for(const Node3D *marker, const SessionConfig &config) {
	if (marker->has_meta(kCharacterDefinitionMeta)) {
		return String(marker->get_meta(kCharacterDefinitionMeta));
	}
	return config.default_ai_definition;
}

bool load_definitions(MythicSim *sim, const std::vector<DataFile> &files) {
	// Keep file bytes and names alive until the sim has parsed them.
	std::vector<PackedByteArray> contents;
	std::vector<CharString> names;
	std::vector<MythicDataDocument> documents;
	contents.reserve(files.size());
	names.reserve(files.size());
	for (const DataFile &file : files) {
		PackedByteArray bytes = FileAccess::get_file_as_bytes(file.path);
		if (bytes.is_empty()) {
			UtilityFunctions::push_error("mythic session: could not read definitions file ", file.path, " (error ",
					FileAccess::get_open_error(), ").");
			return false;
		}
		contents.push_back(bytes);
		names.push_back(file.name.utf8());
	}
	for (size_t i = 0; i < contents.size(); i++) {
		documents.push_back(MythicDataDocument{ names[i].get_data(), contents[i].ptr(),
				static_cast<size_t>(contents[i].size()) });
	}
	return sim_ok(mythic_sim_load_definitions(sim, documents.data(), documents.size()), "load_definitions");
}

/// Physical state of every linked body; bodies whose nodes were freed outside the session are
/// despawned in the sim (their characters persist).
void gather_reports(Session &session) {
	std::vector<MythicBodyReport> &reports = session.scratch.reports;
	reports.clear();
	auto dead = std::remove_if(session.bodies.begin(), session.bodies.end(), [&session](const BodyLink &link) {
		if (Object::cast_to<MythicCharacterBody>(ObjectDB::get_instance(link.node)) != nullptr) {
			return false;
		}
		if (mythic_sim_despawn_body(session.sim, link.body_id) != MYTHIC_OK) {
			UtilityFunctions::push_error("mythic session: despawn_body failed: ", mythic_last_error());
		}
		return true;
	});
	session.bodies.erase(dead, session.bodies.end());
	for (const BodyLink &link : session.bodies) {
		if (auto *body = Object::cast_to<MythicCharacterBody>(ObjectDB::get_instance(link.node))) {
			reports.push_back(body->make_report());
		}
	}
}

void answer_queries(Session &session, const Ref<World3D> &world) {
	answer_physics_queries(world, session.pending_queries, session.bodies, session.scratch.results);
	session.pending_queries.clear();
	if (mythic_sim_apply_service_reply(session.sim, session.scratch.results.data(), session.scratch.results.size()) !=
			MYTHIC_OK) {
		UtilityFunctions::push_error("mythic session: apply_service_reply failed: ", mythic_last_error());
	}
}

} // namespace

MythicSim *create_sim(const std::vector<DataFile> &files) {
	MythicSim *sim = nullptr;
	if (mythic_sim_create(&sim) != MYTHIC_OK || sim == nullptr) {
		UtilityFunctions::push_error("mythic session: mythic_sim_create failed: ", mythic_last_error());
		return nullptr;
	}
	// A sim without definitions cannot create characters; discard it (explicit failure).
	if (!load_definitions(sim, files)) {
		mythic_sim_destroy(sim);
		return nullptr;
	}
	return sim;
}

bool start_session(Node *scene_root, const SessionConfig &config, Session &out) {
	out = Session{};
	if (scene_root == nullptr || config.body_scene.is_null()) {
		UtilityFunctions::push_error("mythic session: scene_root or body_scene is null.");
		return false;
	}
	const std::vector<Node3D *> player_spawns = find_spawns(scene_root, kPlayerSpawnGroup);
	if (player_spawns.empty()) {
		UtilityFunctions::push_error("mythic session: no '", kPlayerSpawnGroup,
				"' group member under scene root; cannot start the local player.");
		return false;
	}

	Session session;
	session.sim = create_sim(config.definition_files);
	if (session.sim == nullptr) {
		return false;
	}
	session.scene_root = scene_root->get_instance_id();
	// The records may be partial on failure: discard the whole sim (no half-initialized session).
	const auto fail = [&session]() {
		end_session(session);
		return false;
	};

	// Every action category needs its input action, or a player could never use it.
	String binding_error;
	if (!build_action_bindings(session.sim, session.actions, binding_error)) {
		UtilityFunctions::push_error("mythic session: ", binding_error, "; add it to the input map.");
		return fail();
	}

	// Level navigation first, from static geometry only (bodies do not exist yet).
	build_level_navigation(session.sim, scene_root);

	for (const Node3D *marker : player_spawns) {
		session.player_spawns.push_back(pose_from_marker(marker));
	}
	// Player 1; others join later (drop-in).
	if (add_local_player(session, config, -1) < 0) {
		return fail();
	}
	if (!sim_ok(mythic_sim_create_ai_controller(session.sim, &session.standby_ai_controller_id),
				"create_ai_controller")) {
		return fail();
	}

	// AI characters: one AI controller per ai_spawn marker.
	for (Node3D *marker : find_spawns(scene_root, kAiSpawnGroup)) {
		uint32_t character = 0;
		BodyLink link;
		const String definition = ai_definition_for(marker, config);
		if (!spawn_character_body(session.sim, scene_root, body_scene_for(config, definition), marker, definition,
					character, link)) {
			return fail();
		}
		session.bodies.push_back(link);
		uint32_t controller = 0;
		if (!sim_ok(mythic_sim_create_ai_controller(session.sim, &controller), "create_ai_controller") ||
				!sim_ok(mythic_sim_possess(session.sim, controller, link.body_id), "possess")) {
			return fail();
		}
	}

	out = std::move(session);
	return true;
}

void end_session(Session &session) {
	free_bodies(session.bodies);
	if (session.sim != nullptr) {
		mythic_sim_destroy(session.sim);
	}
	session = Session{};
}

bool session_running(const Session &session) {
	return session.sim != nullptr;
}

Node *session_scene_root(const Session &session) {
	return Object::cast_to<Node>(ObjectDB::get_instance(session.scene_root));
}

bool scene_root_alive(const Session &session) {
	Node *root = session_scene_root(session);
	return root != nullptr && root->is_inside_tree();
}

int64_t add_local_player(Session &session, const SessionConfig &config, int32_t joypad_device) {
	const size_t index = session.players.size();
	Node *scene_root = session_scene_root(session);
	if (session.sim == nullptr || scene_root == nullptr) {
		return -1;
	}
	if (index >= kMaxLocalPlayers) {
		UtilityFunctions::push_warning("mythic session: already ", static_cast<int64_t>(kMaxLocalPlayers),
				" local players; no one else can join.");
		return -1;
	}
	if (index >= session.player_spawns.size()) {
		UtilityFunctions::push_warning("mythic session: no free '", kPlayerSpawnGroup, "' marker for player ",
				static_cast<int64_t>(index + 1), " (the scene has ",
				static_cast<int64_t>(session.player_spawns.size()), ").");
		return -1;
	}
	MythicSim *sim = session.sim;
	const MythicPose &spawn = session.player_spawns[index];
	LocalPlayerIds ids;
	if (!sim_ok(mythic_sim_create_player(sim, &ids.player_id, &ids.controller_id), "create_player")) {
		return -1;
	}
	const CharString definition = config.player_definition.utf8();
	if (!sim_ok(mythic_sim_create_character(sim, definition.get_data(), &ids.character_id), "create_character")) {
		return -1;
	}
	uint32_t body_id = 0;
	if (!sim_ok(mythic_sim_spawn_body(sim, ids.character_id, &spawn, &body_id), "spawn_body")) {
		return -1;
	}
	BodyLink link;
	if (!spawn_body_node(scene_root, body_scene_for(config, config.player_definition), body_id, spawn, link)) {
		return -1;
	}
	if (!sim_ok(mythic_sim_assign_character(sim, ids.player_id, ids.character_id), "assign_character") ||
			!sim_ok(mythic_sim_set_player_spawn(sim, ids.player_id, &spawn), "set_player_spawn") ||
			!sim_ok(mythic_sim_possess(sim, ids.controller_id, body_id), "possess")) {
		free_node(link.node);
		return -1;
	}
	session.bodies.push_back(link);
	LocalPlayer player;
	player.ids = ids;
	player.input.joypad_device = joypad_device;
	session.players.push_back(player);
	return static_cast<int64_t>(index);
}

std::vector<Node3D *> find_spawns(Node *scene_root, const char *group) {
	std::vector<Node3D *> result;
	if (scene_root == nullptr) {
		return result;
	}
	SceneTree *tree = scene_root->get_tree();
	if (tree == nullptr) {
		return result;
	}
	TypedArray<Node> nodes = tree->get_nodes_in_group(group);
	for (int64_t i = 0; i < nodes.size(); i++) {
		Node *candidate = Object::cast_to<Node>(nodes[i]);
		if (candidate == nullptr || !is_descendant_of(candidate, scene_root)) {
			continue;
		}
		if (Node3D *spawn = Object::cast_to<Node3D>(candidate)) {
			result.push_back(spawn);
		}
	}
	return result;
}

String body_node_name(uint32_t body_id) {
	return String("Body") + String::num_uint64(body_id);
}

bool spawn_body_node(
		Node *scene_root,
		const Ref<PackedScene> &body_scene,
		uint32_t body_id,
		const MythicPose &pose,
		BodyLink &out_link) {
	if (scene_root == nullptr || body_scene.is_null()) {
		UtilityFunctions::push_error("mythic session: spawn_body_node needs a scene root and a body scene.");
		return false;
	}
	Node *instance = body_scene->instantiate();
	MythicCharacterBody *body = Object::cast_to<MythicCharacterBody>(instance);
	if (body == nullptr) {
		UtilityFunctions::push_error("mythic session: body scene root must be MythicCharacterBody.");
		if (instance != nullptr) {
			instance->queue_free();
		}
		return false;
	}
	body->set_name(body_node_name(body_id));
	body->set_body_id(body_id);
	body->add_to_group(kCharacterBodyGroup);
	// Place the body before it enters the tree. Moving it after add_child leaves it at the
	// origin in the physics space until the next step, where other bodies' first
	// move_and_slide would collide with (and be pushed out of) it.
	Transform3D world_xform(Basis(Vector3(0.0f, 1.0f, 0.0f), pose.yaw), sim_to_godot(pose.x, pose.y, pose.z));
	if (const Node3D *root3d = Object::cast_to<Node3D>(scene_root)) {
		world_xform = root3d->get_global_transform().affine_inverse() * world_xform;
	}
	body->set_transform(world_xform);
	scene_root->add_child(body);
	out_link.body_id = body_id;
	out_link.node = body->get_instance_id();
	return true;
}

Ref<PackedScene> body_scene_for(const SessionConfig &config, const String &definition_id) {
	if (!config.body_scene_directory.is_empty() && !definition_id.is_empty()) {
		const String path = config.body_scene_directory.path_join(definition_id + String(".tscn"));
		if (ResourceLoader::get_singleton()->exists(path)) {
			Ref<PackedScene> scene = ResourceLoader::get_singleton()->load(path);
			if (scene.is_valid()) {
				return scene;
			}
			UtilityFunctions::push_warning("mythic session: '", path, "' is not a scene; using the default body.");
		}
	}
	return config.body_scene;
}

bool spawn_linked_body(
		Session &session, const SessionConfig &config, uint32_t definition_index, uint32_t body_id, const MythicPose &pose) {
	const String definition = definition_index == MYTHIC_NO_DEFINITION
			? String()
			: character_id(session, static_cast<int32_t>(definition_index));
	BodyLink link;
	if (!spawn_body_node(session_scene_root(session), body_scene_for(config, definition), body_id, pose, link)) {
		return false;
	}
	session.bodies.push_back(link);
	return true;
}

void remove_linked_body(Session &session, uint32_t body_id) {
	auto it = std::find_if(session.bodies.begin(), session.bodies.end(),
			[body_id](const BodyLink &link) { return link.body_id == body_id; });
	if (it == session.bodies.end()) {
		return;
	}
	free_node(it->node);
	// Unlinked first, so the next step does not despawn it a second time.
	session.bodies.erase(it);
}

MythicCharacterBody *find_body_node(const Session &session, uint32_t body_id) {
	if (body_id == 0) {
		return nullptr;
	}
	for (const BodyLink &link : session.bodies) {
		if (link.body_id == body_id) {
			return Object::cast_to<MythicCharacterBody>(ObjectDB::get_instance(link.node));
		}
	}
	return nullptr;
}

uint32_t local_body_id(const Session &session, size_t index) {
	if (session.sim == nullptr || index >= session.players.size()) {
		return 0;
	}
	uint32_t body_id = 0;
	if (mythic_sim_controller_body(session.sim, session.players[index].ids.controller_id, &body_id) != MYTHIC_OK) {
		return 0;
	}
	return body_id;
}

MythicCharacterBody *local_body_node(const Session &session, size_t index) {
	return find_body_node(session, local_body_id(session, index));
}

int64_t local_player_of_character(const Session &session, uint32_t character_id) {
	for (size_t i = 0; i < session.players.size(); i++) {
		if (session.players[i].ids.character_id == character_id) {
			return static_cast<int64_t>(i);
		}
	}
	return -1;
}

uint64_t session_tick(const Session &session) {
	uint64_t tick = 0;
	if (session.sim == nullptr || mythic_sim_tick(session.sim, &tick) != MYTHIC_OK) {
		return 0;
	}
	return tick;
}

bool local_player_dead(const Session &session, size_t index) {
	if (index >= session.players.size()) {
		return false;
	}
	const MythicPlayerView &view = session.players[index].view;
	return view.character_id != 0 && view.alive == 0;
}

void apply_look(const Session &session, size_t index, float yaw_delta, float pitch_delta) {
	if (local_player_dead(session, index)) {
		return;
	}
	if (MythicCharacterBody *body = local_body_node(session, index)) {
		body->apply_look(yaw_delta, pitch_delta);
	}
}

void apply_stick_look(const Session &session, float speed_radians_per_second, double dt) {
	for (size_t i = 0; i < session.players.size(); i++) {
		const Vector2 look = sample_stick_look(session.players[i].input, speed_radians_per_second, dt);
		if (look != Vector2()) {
			apply_look(session, i, look.x, look.y);
		}
	}
}

void clear_held_input(Session &session) {
	for (LocalPlayer &player : session.players) {
		player.input.keyboard_mouse = InputSource{};
		player.input.pad = InputSource{};
	}
}

void clear_pad_input(Session &session, int64_t device) {
	for (LocalPlayer &player : session.players) {
		if (player.input.joypad_device == device) {
			player.input.pad = InputSource{};
		}
	}
}

bool step_session(Session &session, const Ref<World3D> &world, float dt) {
	if (session.sim == nullptr) {
		return false;
	}
	gather_reports(session);
	answer_queries(session, world);
	std::vector<MythicPlayerInput> &inputs = session.scratch.inputs;
	inputs.clear();
	for (LocalPlayer &player : session.players) {
		inputs.push_back(sample_player_input(player.ids.player_id, player.input));
	}

	MythicStepInput input{};
	input.dt_seconds = dt;
	input.player_inputs = inputs.data();
	input.player_input_count = inputs.size();
	input.body_reports = session.scratch.reports.data();
	input.body_report_count = session.scratch.reports.size();
	const MythicBodyCommand *commands = nullptr;
	size_t command_count = 0;
	uint32_t unknown_reports = 0;
	const MythicPhysicsQuery *queries = nullptr;
	size_t query_count = 0;
	if (mythic_sim_step(session.sim, &input, &commands, &command_count, &unknown_reports, &queries, &query_count) !=
			MYTHIC_OK) {
		UtilityFunctions::push_error("mythic session: step failed: ", mythic_last_error());
		return false;
	}
	if (unknown_reports > 0) {
		UtilityFunctions::push_warning("mythic session: sim skipped ", unknown_reports, " report(s) for unknown bodies.");
	}
	if (const char *step_error = mythic_last_error()) {
		UtilityFunctions::push_error("mythic session: step: ", step_error);
	}
	session.pending_queries.assign(queries, queries + query_count);
	for (size_t i = 0; i < command_count; i++) {
		if (MythicCharacterBody *body = find_body_node(session, commands[i].body_id)) {
			body->apply_command(commands[i]);
		}
	}
	for (LocalPlayer &player : session.players) {
		if (mythic_sim_player_view(session.sim, player.ids.player_id, &player.view) != MYTHIC_OK) {
			player.view = MythicPlayerView{};
		}
	}
	return true;
}

EventSpan session_events(const Session &session) {
	EventSpan span;
	if (session.sim == nullptr) {
		return span;
	}
	if (mythic_sim_events(session.sim, &span.data, &span.count) != MYTHIC_OK) {
		UtilityFunctions::push_error("mythic session: events failed: ", mythic_last_error());
		return EventSpan{};
	}
	return span;
}

void toggle_ai_control(Session &session, uint32_t &swapped_body_id) {
	if (session.sim == nullptr || session.players.empty()) {
		return;
	}
	const uint32_t body = local_body_id(session, 0);
	MythicStatus status = MYTHIC_OK;
	if (body != 0) {
		status = mythic_sim_possess(session.sim, session.standby_ai_controller_id, body);
		if (status == MYTHIC_OK) {
			swapped_body_id = body;
			UtilityFunctions::print("mythic session: body ", body, " handed to AI controller.");
		}
	} else if (swapped_body_id != 0 && find_body_node(session, swapped_body_id) != nullptr) {
		status = mythic_sim_possess(session.sim, session.players.front().ids.controller_id, swapped_body_id);
		if (status == MYTHIC_OK) {
			UtilityFunctions::print("mythic session: body ", swapped_body_id, " returned to player controller.");
			swapped_body_id = 0;
		}
	}
	if (status != MYTHIC_OK) {
		UtilityFunctions::push_error("mythic session: controller swap failed: ", mythic_last_error());
	}
}

String accessory_id(const Session &session, int32_t definition) {
	const char *id = session.sim != nullptr ? mythic_sim_accessory_definition_id(session.sim, definition) : nullptr;
	return id != nullptr ? String(id) : String();
}

String character_id(const Session &session, int32_t definition) {
	const char *id = session.sim != nullptr ? mythic_sim_character_definition_id(session.sim, definition) : nullptr;
	return id != nullptr ? String(id) : String();
}

} // namespace mythic
