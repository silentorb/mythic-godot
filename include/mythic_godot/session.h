#pragma once

#include "mythic.h"
#include "mythic_godot/body_link.h"
#include "mythic_godot/player_input.h"

#include <cstdint>
#include <vector>

#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/packed_scene.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/world3d.hpp>
#include <godot_cpp/core/object_id.hpp>
#include <godot_cpp/variant/string.hpp>

namespace godot {
class MythicCharacterBody;
}

// World session: a sim, its local players, and the links between sim bodies and their nodes.
// Plain data plus free functions; the game owns a `Session` and calls these in the order it
// wants (see docs/session.md). Nothing here loads scenes or decides presentation.
namespace mythic {

constexpr const char *kPlayerSpawnGroup = "player_spawn";
constexpr const char *kAiSpawnGroup = "ai_spawn";
constexpr const char *kCharacterBodyGroup = "character_body";
/// Optional Node3D metadata on an `ai_spawn` marker overriding the AI character definition.
constexpr const char *kCharacterDefinitionMeta = "character_definition";

/// Most local (splitscreen) players in one session.
constexpr size_t kMaxLocalPlayers = 4;

/// A definition document: its sim name ("stats", "characters", …) and resource path.
struct DataFile {
	godot::String name;
	godot::String path;
};

/// The game's choices for a session. Filled by the game; read, never kept, by these functions.
struct SessionConfig {
	/// Loaded into every new sim before any character exists (all-or-nothing).
	std::vector<DataFile> definition_files;
	/// Character definition for local players.
	godot::String player_definition;
	/// Character definition for `ai_spawn` markers without `kCharacterDefinitionMeta`.
	godot::String default_ai_definition;
	/// Scene instanced for a body whose character definition has no scene of its own; its root
	/// must be a `MythicCharacterBody`.
	godot::Ref<godot::PackedScene> body_scene;
	/// A character definition's own body scene is `<body_scene_directory>/<definition>.tscn`
	/// when that exists (same root rule). Empty: every body uses `body_scene`.
	godot::String body_scene_directory = "res://scenes/bodies";
};

/// The body scene for characters of `definition_id`: its own scene under
/// `config.body_scene_directory`, else `config.body_scene`.
godot::Ref<godot::PackedScene> body_scene_for(const SessionConfig &config, const godot::String &definition_id);

/// A local human player's sim records.
struct LocalPlayerIds {
	uint32_t player_id = 0;
	uint32_t controller_id = 0;
	uint32_t character_id = 0;
};

/// A local human player: sim records, input devices, and the last step's view.
struct LocalPlayer {
	LocalPlayerIds ids;
	LocalPlayerInput input;
	MythicPlayerView view{};
	/// Body whose view model shows this player's wielded accessory (presentation bookkeeping).
	uint32_t view_model_body_id = 0;
};

struct Session {
	/// Owned: destroyed by `end_session`. Null when no session runs.
	MythicSim *sim = nullptr;
	godot::ObjectID scene_root;
	/// Local players in join order (index 0 = player 1).
	std::vector<LocalPlayer> players;
	/// Every `player_spawn` marker's pose at session start, in tree order: player *n* starts
	/// (and respawns) at the *n*-th.
	std::vector<MythicPose> player_spawns;
	/// Input actions for the game's action categories (`use_<id>`), built at session start;
	/// the game passes them to `feed_input_event`.
	ActionBindings actions;
	/// AI controller with no body, used to take over a player's body (debug swap).
	uint32_t standby_ai_controller_id = 0;
	std::vector<BodyLink> bodies;
	/// Last step's physics queries, answered before the next step.
	std::vector<MythicPhysicsQuery> pending_queries;
	/// Reused step buffers.
	struct Scratch {
		std::vector<MythicBodyReport> reports;
		std::vector<MythicPhysicsResult> results;
		std::vector<MythicPlayerInput> inputs;
	} scratch;
};

/// New sim with `files` loaded. Null (logged) when creation or loading fails.
MythicSim *create_sim(const std::vector<DataFile> &files);

/// Create the sim, build level navigation, create player 1 at the first `player_spawn` and an
/// AI-possessed body at each `ai_spawn` under `scene_root`. On failure logs, frees what it made
/// and leaves `out` empty.
bool start_session(godot::Node *scene_root, const SessionConfig &config, Session &out);

/// Free the session's body nodes and its sim; `session` becomes empty. Presentation the game
/// spawned (splitscreen, missiles, overlays) is the game's to free.
void end_session(Session &session);

bool session_running(const Session &session);
godot::Node *session_scene_root(const Session &session);
/// The scene root still exists and is in the tree (a scene change ends the session).
bool scene_root_alive(const Session &session);

/// Add the next local player, owning joypad `device` (-1 = none): a new player, its controller
/// and a `config.player_definition` character at the next unused spawn (also its respawn
/// point). Returns its index, or -1 (logged) when full, out of spawns, or the sim fails.
int64_t add_local_player(Session &session, const SessionConfig &config, int32_t joypad_device);

/// `group` members that are Node3D descendants of `scene_root`, in tree order.
std::vector<godot::Node3D *> find_spawns(godot::Node *scene_root, const char *group);

/// Node name for a body: `Body<id>`.
godot::String body_node_name(uint32_t body_id);

/// Instantiate `body_scene` as the node of sim body `body_id` at `pose` (sim coordinates)
/// under `scene_root`. On failure logs and returns false.
bool spawn_body_node(
		godot::Node *scene_root,
		const godot::Ref<godot::PackedScene> &body_scene,
		uint32_t body_id,
		const MythicPose &pose,
		BodyLink &out_link);

/// `spawn_body_node` under the session's scene root, linked into `session.bodies`, with the
/// body scene for character definition `definition_index` (`BODY_SPAWNED`'s detail).
bool spawn_linked_body(
		Session &session, const SessionConfig &config, uint32_t definition_index, uint32_t body_id, const MythicPose &pose);
/// Free body `body_id`'s node and unlink it (the sim already removed the body).
void remove_linked_body(Session &session, uint32_t body_id);

godot::MythicCharacterBody *find_body_node(const Session &session, uint32_t body_id);
/// Body local player `index`'s controller possesses (0 = none or out of range).
uint32_t local_body_id(const Session &session, size_t index);
godot::MythicCharacterBody *local_body_node(const Session &session, size_t index);
/// Local player whose character is `character_id`, or -1.
int64_t local_player_of_character(const Session &session, uint32_t character_id);
uint64_t session_tick(const Session &session);

/// Local player `index` has a character and its last view says it is dead.
bool local_player_dead(const Session &session, size_t index);

/// Mouse look for local player `index` (radians; yaw CCW, pitch up), applied on the client to
/// its body and reported to the sim with the next step. Ignored while the player is dead (its
/// death camera, if the game runs one, owns the view).
void apply_look(const Session &session, size_t index, float yaw_delta, float pitch_delta);
/// Right-stick look of every local player for this frame.
void apply_stick_look(const Session &session, float speed_radians_per_second, double dt);
/// Forget all held input (e.g. when the window loses focus: releases never arrive).
void clear_held_input(Session &session);
/// Forget held input from joypad `device` (it disconnected; it stays its player's).
void clear_pad_input(Session &session, int64_t device);

/// One step exchange: despawn bodies whose nodes were freed, answer last step's physics queries
/// against `world`, sample local input, step the sim, apply body commands, and refresh each
/// local player's view. Returns false (logged) when the step itself failed.
bool step_session(Session &session, const godot::Ref<godot::World3D> &world, float dt);

/// Events from the last step, valid until the next sim call on this thread.
struct EventSpan {
	const MythicEvent *data = nullptr;
	size_t count = 0;
	const MythicEvent *begin() const { return data; }
	const MythicEvent *end() const { return data + count; }
};
EventSpan session_events(const Session &session);

/// Debug: hand player 1's body to the standby AI, or give the body in `swapped_body_id` back.
void toggle_ai_control(Session &session, uint32_t &swapped_body_id);

/// Accessory definition id for a view's definition index ("" = none).
godot::String accessory_id(const Session &session, int32_t definition);
/// Character definition id for a body view's or `BODY_SPAWNED`'s definition index ("" = none).
godot::String character_id(const Session &session, int32_t definition);

} // namespace mythic
