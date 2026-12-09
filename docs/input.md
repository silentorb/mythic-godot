# Input (local players)

`include/mythic_godot/player_input.h`. A thin device adapter: Godot input events → per-player `MythicPlayerInput` for the step. It is not a Node; controllers are sim records.

## Action names

The game's input map (`project.godot`, device -1 actions) must define: `move_left`, `move_right`, `move_forward`, `move_back`, `jump`, `look_left`, `look_right`, `look_up`, `look_down`, `join_game`, and one action per [action category](../../mythic-rs/docs/features/action-categories.md) in the game's data. Debug and menu actions (and `ui_cancel` for releasing the mouse) are the game's own; it handles them before routing.

### Action categories

Category `x` is bound by naming convention:
- `use_x` is the primary use. It is **required**.
- `use_x_secondary` is the secondary use. It is optional; without it the category has no secondary button.

`build_action_bindings(sim, out, error)` reads the categories from the sim (`mythic_sim_action_category_count` / `_id`) and checks the input map. `start_session` builds them into `Session.actions`. A missing `use_x` stops the session from starting, with an error naming the action and the category, so a category is never silently unusable. The game passes `session.actions` to `feed_input_event`. Each category's buttons always use that category's active accessory, so the same button means the same kind of action whatever the loadout.

## Sources and routing

Each local player's `LocalPlayerInput` has a **keyboard/mouse** source (only player 1's is fed), a **pad** source, and `joypad_device` (-1 = none). A source (`InputSource`) holds analog strengths (`move_*`, `look_*`) and the press latch (jump, and category uses as bit masks).

`route_input_event(event, player_devices)`:

| Event | Route |
|-------|-------|
| Key, mouse, `InputEventAction` (automation) | Player 1's keyboard/mouse source (`Feed`) |
| Joypad button / motion on an owned device | The owner's pad source (`Feed`) |
| `join_game` pressed on an unowned device | `Join` (the game calls `add_local_player` with that device) |
| Other joypad press on an unowned device while player 1 is alone with no pad | `ClaimForFirst` (the device becomes player 1's; the press is consumed) |
| Anything else on an unowned device | `Ignore` |

`feed_input_event(event, allow_use, bindings, source)` updates strengths with `get_action_strength` (the input map's deadzones apply) and latches press edges with a held flag per action, so each press latches once (repeating trigger motion and injected events included). Uses latch only when `allow_use` (the game passes false for the click that captures the mouse).

## Sampling and look

- `sample_player_input(player_id, input)`: the stronger of the two sources' movement vectors (each clamped to length 1), their buttons and category masks ORed into `use_primary_categories` / `use_secondary_categories`, latches taken and cleared. A category bit is also set every step its action is **held**, so the sim reactivates the accessory the moment its cooldown ends.
- `sample_stick_look(input, speed, dt)`: the pad's `look_*` vector × speed × dt (yaw, pitch). `apply_stick_look(session, speed, dt)` applies it to each player's body before the step, like mouse look.
- Mouse look: the game applies `apply_look(session, 0, -relative.x * sensitivity, -relative.y * sensitivity)` on the event itself (immediate, template feel); the sim sees it in the next body report.
- Look is ignored while the player is dead (`local_player_dead`): `apply_look`, and so stick look, does nothing until it respawns ([death camera](presentation.md#death-camera)).
- Held state cannot rely on the merged `Input` singleton, so the game calls `clear_held_input` on `NOTIFICATION_APPLICATION_FOCUS_OUT` and `clear_pad_input(device)` on `joy_connection_changed(device, false)` (the device stays owned).
