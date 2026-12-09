# Presentation: splitscreen, HUD, view model, missiles, effects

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
- While it exists the root viewport's 3D is off (`Root3dOverride`, restored by `free_splitscreen`): only panes render the world.
- **View-model layers:** player *i*'s view model draws on render layer `11 + i` (11–14, `view_model_layer_bit`); pane *i*'s camera culls the other three.

## Per-player presentation (`update_player_presentation`)

Per local player, after the step: the pane HUD's `show_view(view, sim)`; the player's own body's view model shows the wielded accessory, i.e. the last used action category's (nothing for a corpse), on the player's layer, and when the player's body changes (respawn, debug swap) the previous body's view model is cleared; the pane camera follows the body's `Head/Camera3D`.

Event helpers: `present_death` (body becomes a corpse), `present_activation` (the acting local player's view model swings or recoils), `present_damage` (that player's HUD flashes `amount / health_max`; it runs per `DAMAGED` event, and a blow of several [damage types](../../mythic-rs/docs/features/damage-types.md#hosts-c-abi) yields one event per type, the type in `detail`). There is no helper yet for `AFFECTED` (a [recipient effect](../../mythic-rs/docs/features/accessories.md#recipients-and-conditions), such as a heal or buff, landed on `character_id` from `other_id`'s accessory `detail`); games ignore it until heal and buff presentation exists. Likewise `EXPLODED` (a [blast missile](../../mythic-rs/docs/features/hazards.md) detonated at `pose.x/y/z`, radius in `amount`) and the zones view (`mythic_sim_zones`: placed hazard zones) have no helper yet; resting grenades need nothing extra, since `sync_missiles` simply sees them stop moving.

## HUD (`MythicHud`)

A `CanvasLayer`, the root of the game's HUD scene, instanced as `Hud` in each pane. Node paths it binds (missing ones are skipped):

| Path | Type | Shows |
|------|------|-------|
| `Bars/Health` | ProgressBar | `value = health`, `max_value = health_max` |
| `Bars/Stamina` | ProgressBar | stamina / max |
| `Actions/Action1..8` | PanelContainer | One cell per [action category](../../mythic-rs/docs/features/action-categories.md), in data order. Cells past the game's categories are hidden. |
| `Actions/ActionN/VBox/Name` | Label | The category's active accessory id prettified (`missile_wand` → "Missile Wand"), "—" when none is held |
| `Actions/ActionN/VBox/Cooldown` | ProgressBar (0..1) | Cooldown fraction |
| `DamageFlash` | ColorRect | Alpha `0.25 + fraction` (≤ 0.6) on damage, fading 1.5/s |
| `DeathMessage` | Label | Visible while dead: "You died — respawning in ⌈respawn_in⌉" |

Controls should use `mouse_filter = IGNORE` so clicks reach the game's `_unhandled_input`.

## View model (`MythicViewModel`)

- Under the body camera (`Head/Camera3D/ViewModel`).
- `show_accessory(id)` instantiates `<scene_directory>/<id>.tscn` (property, default `res://scenes/view_models`) when it exists, and shows nothing otherwise; `accessory_id` (read-only) is the id shown.
- `play_activation(kind)`: melee is a horizontal slash orbiting the camera (blade laid flat from a grip below the eye, swept 60° right to 60° left: 0.05 s wind-up, 0.14 s sweep, 0.16 s return); missile recoils (0.05 s + 0.12 s).
- `render_layers` applies to every `VisualInstance3D` of the shown accessory.

## Missiles and effects

- `sync_missiles(session, missile_scene, nodes)`: diff `mythic_sim_missiles` by id; instance the scene as `Missile<id>` under the scene root, set positions, free the vanished. `free_missiles` at session end.
- Obstacles are solid as well as seen, so `sync_obstacles` lives with the [physics services](physics-services.md#obstacles); its per-accessory scenes are their looks.
- Summoned characters use the game's body scene through `BODY_SPAWNED` like any other body; there is no per-definition body scene yet.
- `spawn_oriented_effect(root, scene, pose, name)`: instance a one-shot effect at the pose's point with its −Z along the pose's look (yaw/pitch, e.g. a `WOUNDED` event's blow direction). The scene root must emit `finished` (it is connected to `queue_free`); without it the effect is freed at once, with a warning. The caller names it (e.g. a counter, so freed names are never reused).

A null scene shows nothing; presentation never stops a session.
