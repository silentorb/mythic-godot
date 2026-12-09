# Playbook automation

Functional tests drive a real Godot process over gRPC. The host is mythic-godot's; each game supplies its **playbooks** (named Rust functions) and the entry points that start the host.

## Pieces

| Piece | Where | Role |
|---|---|---|
| `mythic_automation_proto` | `crates/` | Protobuf contract (`package mythic.automation`): `Ping`, `ListPlaybooks`, `RunPlaybook`, `Shutdown`. Test drivers depend on it by path. |
| `mythic_automation` | `crates/` | tonic server on a background thread; marshals Godot ops to the main thread (`poll_main_thread`, once per frame). `start_automation(host, port, vtable, playbooks)` serves a `&'static [Playbook]` table (`Playbook { id, run }`); an unknown id fails explicitly. Helpers: `PlaybookOutcome::ok/fail`, `wait_sim_ticks`, `body_position`, `horizontal_distance`. |
| `include/mythic_automation.h` | C | `MythicGodotOpsVtable`, the same layout as `mythic_automation::GodotOpsVtable`. |
| `mythic::make_ops_vtable(AutomationContext&)` | `include/mythic_godot/automation.h` | Fills the table. `AutomationContext` is plain data the game fills: a `host` node in the tree, function pointers returning the running `Session` and its splitscreen, and the last-error slot. |

## Wiring a game

1. The game's Rust crate holds its playbooks as `pub static PLAYBOOKS: &[Playbook]`.
2. The game's cdylib exports `<game>_automation_start(host, port, const MythicGodotOpsVtable *)` (forwarding to `start_automation` with its table), `_poll` and `_stop`, plus its own last-error.
3. The game's host node (an autoload) checks its enable flag, fills an `AutomationContext`, builds the table with `make_ops_vtable`, starts the host, and polls it each `_process`. Marloth Rogue: `MarlothAutomationHost`, `MARLOTH_AUTOMATION_ENABLED` / `_HOST` / `_PORT`.

## Ops

Table entries: `load_scene`, `wait_frames` (handled in Rust across polls), `class_exists`, `scene_path`, `scene_root_name`, `feature_tags`, `mesh_info`, `node_position` (global Y-up position of a Node3D under the current scene), `sim_tick` (the running session's tick; physics playbooks wait on it, not on frames), `request_shutdown`, `last_error`, and `invoke`.

`invoke` takes a JSON request `{"op": name, ...}` and returns a JSON object:

| Op | Does / returns |
|---|---|
| `action {action, pressed}` | Injects an `InputEventAction` (through the real input path) |
| `joypad_button {button, pressed, device = 0}` | Injects a joypad button |
| `joypad_axis {axis, value, device = 0}` | Injects a joypad axis position (-1..1) |
| `key {keycode, pressed}` | Injects a physical key |
| `aim_local_at {node}` | Turns player 1's body (yaw) and head (pitch) to look from its eye at the middle of a Node3D |
| `local_body {}` | `{body_id, name}` of player 1's body |
| `players {}` | `{players: [{index, player_id, character_id, body_id, body_name, joypad_device}]}` |
| `split_panes {}` | `{panes: [{x, y, width, height}]}` in screen pixels |
| `body_view {node}` | `{found, character_id, alive, corpse, health, health_max, hidden}` (`hidden`: a held [`hidden` status](../../mythic-rs/docs/features/statuses.md)) |
| `player_view {player = 0}` | A local player's HUD view (`character_id`, `alive`, `health`, `health_max`, `stamina`, `respawn_in`, `wielded` (accessory id), `actions`: `[{category, accessory, cooldown}]` per action category, `hidden`) |
| `debug_damage_player {amount, player = 0}` | Sourceless, untyped damage (no resistance applies) to that player's character next step |
| `debug_add_accessory {id, duration = 0, player = 0}` | Give that player's character the accessory `id` (e.g. a status such as `hidden`) next step, for `duration` s (0: until removed); mythic-rs `mythic_sim_debug_add_accessory` |
| `node_property {node, property}` | `{found, value}`; `property` may be a sub-property path (`environment:adjustment_saturation`), `null` when a link in it is null |
| `find_nodes {pattern}` | `{paths}` under the current scene whose names match the glob |
| `batch {requests: [...]}` | `{replies: [...]}`, all in the same frame |

Replies are limited to 8 KiB.
