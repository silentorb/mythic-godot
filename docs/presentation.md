# Presentation: splitscreen, HUD, view model, missiles, effects, sounds

`include/mythic_godot/presentation.h`, `splitscreen.h`, `hud.h`, `view_model.h`. Nodes show sim views and events; they hold no game state. Data: `mythic_sim_player_view` and step events ([combat](../../mythic-rs/docs/features/combat.md#views-and-events-host)).

## Splitscreen (`MythicSplitscreen`)

`spawn_splitscreen(session, hud_scene, root_viewport, root_3d)` adds a `CanvasLayer` named `Splitscreen` under the scene root, one pane per local player:

```
Splitscreen
  Pane<n>            SubViewportContainer (stretch, mouse_filter IGNORE)
    SubViewport      no own world: renders the session's World3D
      Camera3D       copies the followed body camera (global transform, fov, near, far) every frame
      Hud            an instance of the game's HUD scene (optional)
```

- `split_rect(index, count)` (normalized): 1 = full; 2 = left/right halves; 3 = two top quadrants + full-width bottom half; 4 = quadrants. Re-applied when the window size changes. `add_pane()` re-splits.
- While it exists the root viewport's 3D is off (`Root3dOverride`, restored by `free_splitscreen`): only panes render the world. Its 3D audio listener is off too (the bodies' own cameras live in the root viewport, and would each hear the world); every pane's `SubViewport` has `audio_listener_enable_3d`, so it hears at its camera.
- **View-model layers:** player *i*'s view model draws on render layer `11 + i` (11–14, `view_model_layer_bit`); pane *i*'s camera culls the other three.
- **Self layers:** player *i*'s own body draws on render layer `15 + i` (15–18, `self_layer_bit`), which pane *i*'s camera (and the body's own camera) culls, so a first-person player never sees its own body while the others do.

## Per-player presentation (`update_player_presentation`)

Per local player, after the step: the pane HUD's `show_view(view, sim)`; the player's own body's view model shows the wielded accessory, i.e. the last used action category's (nothing for a corpse), on the player's layer; the body's other `VisualInstance3D`s go on the player's self layer, and when the player's body changes (respawn, debug swap) the previous body's view model is cleared and its visuals return to layer 1; the pane camera follows the body's `Head/Camera3D`.

## Bodies

- Each body's scene is chosen by its character definition: `<SessionConfig::body_scene_directory>/<definition>.tscn` (default `res://scenes/bodies`), else `body_scene` ([session](session.md)). Summoned characters arrive through `BODY_SPAWNED`, whose `detail` names their definition.
- `sync_body_states(session)`: each frame, every body node's `hidden` from `mythic_sim_body_view` (a held [`hidden` status](../../mythic-rs/docs/features/statuses.md)).
- `MythicCharacterBody` signals `became_corpse`, `hidden_changed(hidden)` and `landed(speed)` (reaching the floor from the air falling faster than its `landing_speed`, default 4 m/s), so a game's depiction (a sprite, a model) reacts without Mythic knowing it. The default capsule tips over on death.

Event helpers: `present_death` (body becomes a corpse), `present_activation` (the acting local player's view model swings or recoils), `present_damage` (that player's HUD flashes `amount / health_max`; it runs per `DAMAGED` event, and a blow of several [damage types](../../mythic-rs/docs/features/damage-types.md#hosts-c-abi) yields one event per type, the type in `detail`).

## Death camera

`include/mythic_godot/death_camera.h`. While a local player is dead, its first-person camera collapses: it sinks to the floor, rolls, and turns toward where its killer stood when it died (a fixed point, as in CompuQuest's Kotlin original; Marloth's Unreal `CameraTransition` did the drop and roll). The camera is the corpse's `Head/Camera3D`, which the player's pane follows; only that node moves, never `Head` or the body (`Head` carries the pitch the body reports). A respawn brings a new body with its own camera, so nothing is reset.

- `DeathCameraSettings` (defaults, Kotlin's `playerDeathCollapse`): `floor_height` 0.15 m over the body origin (its feet); `drop_rate` 0.05, `turn_rate` 0.1 and `roll_rate` 0.05, each the fraction of the remaining gap closed per 60 Hz step (applied as `1 - (1 - rate)^(dt·60)`); `roll_toward_killer` 0.3 rad, `roll_without_killer` 0.5 rad.
- `DeathCameras`: one entry per local player (`kMaxLocalPlayers`): `active`, `has_target`, `target` (Godot global position). The game owns it.
- `present_death_camera(session, cameras, event)`, in the game's `MYTHIC_EVENT_DIED` case: for a local player's character it starts the entry; with a killer (`other_id` ≠ 0) whose living body (not a corpse) exists, the target is that body's `Head` global position (origin + 1.6 m without a head). No killer (debug damage, environment): no target, so the camera only sinks and rolls.
- `update_death_cameras(session, cameras, settings, dt)`, each frame after `update_player_presentation`: for each active entry while the player's view is dead, the possessed corpse's camera eases its height toward the floor, its yaw (shortest way) and pitch toward the target, and its roll toward the roll for its case. The angles are eased as the camera's global Euler angles (YXZ), so the corpse's yaw and head pitch at death need no unpicking. An entry clears once the player lives again.
- Look is ignored while dead: `apply_look` (and so `apply_stick_look` and a game's mouse look through it) does nothing for a player whose view says dead (`local_player_dead`), whether or not the game runs a death camera.

## HUD (`MythicHud`)

A `CanvasLayer`, the root of the game's HUD scene, instanced as `Hud` in each pane. Node paths it binds (missing ones are skipped):

| Path | Type | Shows |
|------|------|-------|
| `Bars/Health` | ProgressBar | `value = health`, `max_value = health_max` |
| `Bars/Stamina` | ProgressBar | stamina / max |
| `Actions/Action1..8` | PanelContainer | One cell per [action category](../../mythic-rs/docs/features/action-categories.md), in data order. Cells past the game's categories are hidden. |
| `Actions/ActionN/VBox/Name` | Label | The category's active accessory id prettified (`missile_wand` → "Missile Wand"), "—" when none is held |
| `Actions/ActionN/VBox/Cooldown` | ProgressBar (0..1) | Cooldown fraction |
| `DamageFlash` | ColorRect | Alpha `0.25 + fraction` (≤ 0.6) on damage, fading 1.5/s; held at least at the root's `death_tint` while dead (default 0: none), fading after respawn |
| `DeathMessage` | Label | Visible while dead: the root's `death_text` with `{seconds}` = ⌈respawn_in⌉ (default "You died — respawning in {seconds}"), "You died" once it reaches 0 |

Controls should use `mouse_filter = IGNORE` so clicks reach the game's `_unhandled_input`.

## View model (`MythicViewModel`)

- Under the body camera (`Head/Camera3D/ViewModel`).
- `show_accessory(id)` instantiates `<scene_directory>/<id>.tscn` (property, default `res://scenes/view_models`) when it exists, and shows nothing otherwise; `accessory_id` (read-only) is the id shown.
- `play_activation(kind)`: melee is a horizontal slash orbiting the camera (blade laid flat from a grip below the eye, swept 60° right to 60° left: 0.05 s wind-up, 0.14 s sweep, 0.16 s return); missile recoils (0.05 s + 0.12 s).
- `render_layers` applies to every `VisualInstance3D` of the shown accessory.
- Scene hooks, so a game's view model (e.g. a sprite) can present itself: when the scene root has `play_activation(kind)` it is called instead of the built-in slash or recoil; when it has `set_cooldown(fraction)` it gets the wielded accessory's remaining cooldown fraction (0 = ready), from `update_player_presentation` each frame and on being shown.

## Accessory scenes

`AccessoryScenes` (`include/mythic_godot/accessory_scenes.h`) picks an accessory's scene for a role by file name: `<directory>/<accessory id>/<role>.tscn` (default `res://scenes/accessories`), loaded once and cached, misses too. Roles (`accessory_role::`): `missile`, `activation`, `impact`, `explosion`, `affected`, `zone`, `obstacle`. A game adds art by adding files; a missing one means that role shows nothing (missiles: the game's default scene). The views and events name their accessory definition ([combat](../../mythic-rs/docs/features/combat.md#views-and-events-host)); `mythic_sim_accessory_definition_id` maps it to the id.

## Missiles and effects

- `sync_missiles(session, scenes, fallback, nodes)`: diff `mythic_sim_missiles` by id; instance the firing accessory's `missile` scene, else `fallback`, as `Missile<id>` under the scene root; each frame set its position with its -Z along the velocity (a missile at rest keeps its facing); free the vanished. `free_missiles` at session end. Resting grenades need nothing extra.
- `sync_zones(session, scenes, nodes)`: the same for `mythic_sim_zones` ([hazards](../../mythic-rs/docs/features/hazards.md)) with the placing accessory's `zone` scene, named `Zone<id>`, scaled by the zone's radius (author it for 1 m). Zones without a scene show nothing. `free_zones` at session end.
- Obstacles are solid as well as seen, so `sync_obstacles` lives with the [physics services](physics-services.md#obstacles); its per-accessory scenes are their looks.
- `present_accessory_effects(session, scenes, event, serial)`: per step event, a one-shot effect from the event's accessory, named `<Role><n>` (`serial` counts up):
  - `ACTIVATED` → `activation` at the user's `Head` global transform (eye and look), under the scene root (e.g. a bite ahead of the attacker)
  - `MISSILE_IMPACT` → `impact` at the hit point
  - `EXPLODED` → `explosion` at the blast point, scaled by its radius (author it for 1 m)
  - `AFFECTED` → `affected` as a child of the recipient's body, so it follows it (a heal sparkle)
- `MythicTransientEffect` (`Node3D`): the root for one-shot effects with no end of their own (sprites, meshes); emits `finished` after `lifetime` seconds (default 0.3).
- `spawn_oriented_effect(root, scene, pose, name)`: instance a one-shot effect at the pose's point with its −Z along the pose's look (yaw/pitch, e.g. a `WOUNDED` event's blow direction). The scene root must emit `finished` (it is connected to `queue_free`); without it the effect is freed at once, with a warning. The caller names it (e.g. a counter, so freed names are never reused).

A null scene shows nothing; presentation never stops a session.

## Sounds

`include/mythic_godot/sounds.h`. Positional one-shot sounds for step events and landings, chosen by the game's **sound table**, a presentation-only data file: the sim and the C ABI know nothing of sounds. Like the death camera, Kotlin CompuQuest's audio is the model (sounds per accessory use and per character, hurt throttled, a 30 m reach); Unreal Marloth's `AudioApplications` likewise made sound an accessory-use concern.

```json
{
  "sounds": [ { "id": "swish_attack", "file": "res://assets/audio/swish_attack.wav", "volume": 1.0 } ],
  "accessories": [ { "id": "sword", "use": "swish_attack" } ],
  "characters": [ { "id": "player", "death": "skeleton_death", "hurt": "player_hurt", "landing": "feet_landing" } ]
}
```

- `load_sound_table(path, table)`: `sounds` (id, `res://` file, linear volume, default 1), `accessories` (accessory definition id → its use sound), `characters` (character definition id → optional `death`, `hurt`, `landing`). A sound whose file is missing or not audio, and a reference to an unknown sound id, are each reported with `push_warning` and dropped (a reference to a sound already dropped for its file is not reported again). An unreadable document is a `push_error` and returns false with an empty table; the game runs silent. `SoundTable` also holds `hurt_interval` (0.5 s), `max_distance` (30 m) and `landing_full_speed` (6 m/s).
- `SoundState` (the game owns it, and resets it with the session): `now` (seconds, advanced by `update_sounds`), each character's last hurt time.
- `present_sounds(session, table, state, event, world)`, per step event:
  - `ACTIVATED` → the accessory's use sound at the user's `Head` (body origin without one)
  - `DAMAGED` → the character's `hurt` at its body, once per character per step (a blow of several damage types is several events) and only when `hurt_interval` has passed since its last hurt sound (Kotlin's 30-frame timer)
  - `DIED` → the character's `death` at its body (now a corpse)
- `update_sounds(session, table, state, world, dt)`, each frame: advances `now`, and for each linked body whose `take_landing_speed()` is above 0 plays its character's `landing` at volume × `min(1, speed / landing_full_speed)` (Kotlin's landing: faster than 4 m/s, full at 6 m/s). Landing is detected by the host body, not the sim.
- `play_sound_at(table, state, id, world, position, volume_scale)`: the player behind them, for games' own sounds. A new `AudioStreamPlayer3D` named `Sound_<id>` (readable suffixes for overlaps: `Sound_<id>2`) under `world`, at the global position, `volume_db = linear_to_db(volume)`, `max_distance` from the table, playing. It is freed by a `SceneTreeTimer` after the stream's `get_length()` + 0.1 s (2 s for a stream of unknown length), not on `finished`, so it behaves the same under the Dummy audio driver of headless runs, and playbooks can find it.

**Listeners and a known difference.** Every splitscreen pane listens at its camera, and Godot mixes a positional sound once per listener in range. So with several panes a sound near more than one player is heard once for each of them (louder), whereas Kotlin played each sound once, at its nearest listener, and culled it past 30 m from all of them. Here `max_distance` gives the same 30 m reach per listener.
