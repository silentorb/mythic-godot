# Session and step exchange

`include/mythic_godot/session.h`. A **session** is one sim, its local players, and the links between sim bodies and their nodes. The records, their invariants and the sim's step pipeline are mythic-rs's ([world and characters](../../mythic-rs/docs/features/world-and-characters.md)); this is the Godot side.

## Data

| Type | Holds |
|---|---|
| `SessionConfig` | The game's choices: `definition_files` (`DataFile { name, path }`, loaded into every new sim; mythic-rs requires `stats`, `damage_types`, `skills`, `action_categories`, `accessories`, `factions` and `characters`, see [stats and resources](../../mythic-rs/docs/features/stats-resources.md#loading)), `player_definition`, `default_ai_definition`, `body_scene` (root must be `MythicCharacterBody`), `body_scene_directory` (default `res://scenes/bodies`). A character definition's own body scene is `<body_scene_directory>/<definition>.tscn` when it exists (`body_scene_for`); otherwise `body_scene`. |
| `Session` | Owned `sim`, `scene_root`, `players` (`LocalPlayer`, join order), `player_spawns`, `standby_ai_controller_id`, `bodies` (`BodyLink { body_id, node }`), `pending_queries`, step scratch. |
| `LocalPlayer` | `ids` (player, controller, character), `input` ([input](input.md)), last step's `view` (`MythicPlayerView`), `view_model_body_id`. |

The game owns a `Session` by value and passes it to the functions below. `end_session` frees its body nodes and sim; presentation the game spawned (splitscreen, missiles, overlays) is the game's to free.

## Start (`start_session`)

1. `create_sim`: create the sim and load `definition_files` (all-or-nothing; a load failure starts no session).
2. Collect `player_spawn` markers (group, Node3D descendants of the scene root, tree order). None is an explicit failure.
   Then bind the [action categories](input.md#action-categories) into `Session.actions`. A category without its `use_<id>` input action is an explicit failure.
3. `build_level_navigation` from the scene's static colliders ([navigation](navigation.md)). Failure is logged; the session runs and AI idles.
4. Player 1 via `add_local_player` (below), with no pad.
5. A **standby AI controller** with no body (for the debug swap, `toggle_ai_control`).
6. For each `ai_spawn` marker: a character (marker metadata `character_definition` if set, else `default_ai_definition`; an unknown id is an explicit failure), its body, and an AI controller possessing it.

On any failure it logs, frees the nodes it made, destroys the sim and leaves the session empty.

`add_local_player(session, config, joypad_device)` creates a player and its controller, a `player_definition` character, and a body at the next unused `player_spawns` pose (also the respawn point), assigns and possesses. It refuses (warning, sim untouched) past `kMaxLocalPlayers` (4) or when no spawn is left. Returns the player index or -1.

## Bodies

| Item | Contract |
|---|---|
| `MythicCharacterBody` | `CharacterBody3D` with a `body_id` property; `make_report` (pose, velocity, on-floor, gravity, converted to Z-up), `apply_look` (yaw rotates the body, pitch the `Head` node, ±80°), `apply_command` (look, velocity, `move_and_slide`; reaching the floor from the air while falling faster than the `landing_speed` property, default 4 m/s, is a landing: it emits `landed(speed)` and is kept for `take_landing_speed()`, which returns the speed once and then 0), `become_corpse` (corpse layer, capsule tipped if there is a `MeshInstance3D`, view model cleared, then the `became_corpse` signal), `hidden` (set each frame by `sync_body_states`; `hidden_changed(hidden)` on change). It makes no decisions. Expected children: `Head` → `Camera3D` → optional `ViewModel` (`MythicViewModel`), and an optional `MeshInstance3D` capsule; other depictions (sprites) listen to its signals. |
| Node name / group | `Body<id>` under the scene root, group `character_body`. |
| Placement | The transform is set **before** `add_child`: a kinematic body moved after entering the tree sits at the origin in the physics space until the next step and shoves other bodies. |
| Freed node | The next step despawns its body in the sim (the character persists). |
| Camera | `Head/Camera3D` is never made current; splitscreen pane cameras copy it ([presentation](presentation.md)). |

`spawn_linked_body(session, config, definition_index, body_id, pose)` / `remove_linked_body` keep `session.bodies` in step with `BODY_SPAWNED` (its `detail` picks the body scene) / `BODY_REMOVED` events (removal unlinks first, so the next step does not despawn it again).

## Step exchange (`step_session`)

Once per physics frame, after the game's look input:

1. **Reports in:** despawn bodies whose nodes were freed; a `MythicBodyReport` per live body node.
2. **Service results in:** answer last step's physics queries against the given `World3D` and pass them to `mythic_sim_apply_service_reply` ([physics services](physics-services.md)).
3. **Player input in:** `sample_player_input` per local player ([input](input.md)).
4. **Sim step:** `mythic_sim_step`. A failed step returns false (logged) and nothing below runs. Unknown reports are warned about; step errors (`mythic_last_error` after an OK step) are logged.
5. **Commands out:** each body node applies its command (look, velocity, `move_and_slide`); the step's queries are kept for the next frame.
6. **Views:** each local player's `MythicPlayerView` is refreshed.

Then `session_events(session)` iterates the step's `MythicEvent`s (valid until the next sim call on the thread).

## A game's frame

The game decides what runs and what events mean. Marloth Rogue's `MarlothGlobal` is the reference: stick look → `step_session` → per event `present_accessory_effects` and a `switch` (died → `present_death` and `present_death_camera`, spawned → `spawn_linked_body`, removed → `remove_linked_body`, activated → `present_activation`, wounded → `spawn_oriented_effect` with its blood scene, damaged → `present_damage`) → `sync_missiles` → `sync_zones` → `sync_obstacles` ([physics services](physics-services.md#obstacles)) → `sync_body_states` → `update_player_presentation` → `update_death_cameras` ([presentation](presentation.md#death-camera)). See [design](design.md).

Summoned characters ([summons](../../mythic-rs/docs/features/summons.md)) arrive as `BODY_SPAWNED` and leave as `BODY_REMOVED`, like a respawn and a corpse, so the same two cases present them.

A session ends with its world scene: when `scene_root_alive` turns false (scene change or freed root), the game should `end_session` so the next scene starts a fresh sim at tick 0.

## Helpers

`local_body_id` / `local_body_node` (player index → possessed body), `local_player_of_character`, `local_player_dead` (has a character whose last view is dead), `find_body_node`, `session_tick`, `accessory_id` (definition index → id, "" for none), `apply_look` / `apply_stick_look` (ignored while the player is dead), `clear_held_input` / `clear_pad_input`, `toggle_ai_control` (debug: hand player 1's body to the standby AI and back).
