# Input (local players)

`include/mythic_godot/player_input.h`. A thin device adapter: Godot input events → per-player `MythicPlayerInput` for the step. It is not a Node; controllers are sim records.

## Action names

The game's input map (`project.godot`, device -1 actions) must define: `move_left`, `move_right`, `move_forward`, `move_back`, `jump`, `use_primary`, `use_secondary`, `look_left`, `look_right`, `look_up`, `look_down`, `slot_1`..`slot_4`, `join_game`. Debug and menu actions (and `ui_cancel` for releasing the mouse) are the game's own; it handles them before routing.

## Sources and routing

Each local player's `LocalPlayerInput` has a **keyboard/mouse** source (only player 1's is fed), a **pad** source, and `joypad_device` (-1 = none). A source (`InputSource`) holds analog strengths (`move_*`, `look_*`) and the press latch (jump, uses, slots).

`route_input_event(event, player_devices)`:

| Event | Route |
|-------|-------|
| Key, mouse, `InputEventAction` (automation) | Player 1's keyboard/mouse source (`Feed`) |
| Joypad button / motion on an owned device | The owner's pad source (`Feed`) |
| `join_game` pressed on an unowned device | `Join` (the game calls `add_local_player` with that device) |
| Other joypad press on an unowned device while player 1 is alone with no pad | `ClaimForFirst` (the device becomes player 1's; the press is consumed) |
| Anything else on an unowned device | `Ignore` |

`feed_input_event(event, allow_use, source)` updates strengths with `get_action_strength` (the input map's deadzones apply) and latches press edges with a held flag per action, so each press latches once (repeating trigger motion and injected events included). Uses latch only when `allow_use` (the game passes false for the click that captures the mouse).

## Sampling and look

- `sample_player_input(player_id, input)`: the stronger of the two sources' movement vectors (each clamped to length 1), their buttons ORed, latches taken and cleared. A use button is also set every step its action is **held**, so the sim reactivates the accessory the moment its cooldown ends.
- `sample_stick_look(input, speed, dt)`: the pad's `look_*` vector × speed × dt (yaw, pitch). `apply_stick_look(session, speed, dt)` applies it to each player's body before the step, like mouse look.
- Mouse look: the game applies `apply_look(session, 0, -relative.x * sensitivity, -relative.y * sensitivity)` on the event itself (immediate, template feel); the sim sees it in the next body report.
- Held state cannot rely on the merged `Input` singleton, so the game calls `clear_held_input` on `NOTIFICATION_APPLICATION_FOCUS_OUT` and `clear_pad_input(device)` on `joy_connection_changed(device, false)` (the device stays owned).
