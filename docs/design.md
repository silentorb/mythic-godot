# Design: systems to compose, not a framework to extend

These rules apply to mythic-godot, mythic-rs, and the games built on them.

## Rules

1. **Libraries of harmonious systems.** Each system does one job over plain data: a struct and free functions (`mythic::Session`, `step_session`, `sync_missiles`), or a small node (`MythicCharacterBody`, `MythicHud`). Systems agree on shared data (the sim handle, `BodyLink`, `LocalPlayer`, the C ABI structs) rather than on each other's internals.
2. **Integration lives at the surface.** The game owns the session and states its frame: which systems run, in what order, and what each sim event means for its presentation. Mythic does not ship a ready-made global, main loop or event dispatcher for the game to configure.
3. **No heavy abstractions that need extending.** No base classes to subclass, no virtual hooks, no registration of handlers to reach core flows. A game changes behaviour by calling different systems, or by writing its own next to them.
4. **Interfaces sparingly.** Use an interface or function-pointer table only for a heterogeneous list (a game's playbook table, the automation ops table) or a fringe case. Composition beats overriding.
5. **Content comes in as arguments.** Scene paths, data files, character definitions and debug bindings belong to the game and reach the systems as values (`SessionConfig`, scene arguments, node properties).

## What that looks like

A game's composition (Marloth Rogue's `MarlothGlobal::tick_once`, abridged):

```cpp
mythic::apply_stick_look(session, gamepad_look_speed, dt);
if (!mythic::step_session(session, world, dt)) return;
for (const MythicEvent &event : mythic::session_events(session)) {
	mythic::present_accessory_effects(session, accessory_scenes, event, effects_spawned);
	switch (event.kind) {
		case MYTHIC_EVENT_DIED:
			mythic::present_death(session, event);
			mythic::present_death_camera(session, death_cameras, event);
			break;
		case MYTHIC_EVENT_BODY_SPAWNED: mythic::spawn_linked_body(session, config, event.detail, event.body_id, event.pose); break;
		case MYTHIC_EVENT_BODY_REMOVED: mythic::remove_linked_body(session, event.body_id); break;
		case MYTHIC_EVENT_ACTIVATED: mythic::present_activation(session, event); break;
		case MYTHIC_EVENT_WOUNDED: mythic::spawn_oriented_effect(root, blood_scene, event.pose, next_blood_name()); break;
		case MYTHIC_EVENT_DAMAGED: mythic::present_damage(session, splitscreen, event); break;
	}
}
mythic::sync_missiles(session, accessory_scenes, missile_scene, missile_nodes);
mythic::sync_zones(session, accessory_scenes, zone_nodes);
mythic::sync_obstacles(session, accessory_scenes, obstacle_nodes);
mythic::sync_body_states(session);
mythic::update_player_presentation(session, splitscreen);
mythic::update_death_cameras(session, death_cameras, death_camera_settings, dt);
```

Every line is a choice the game can change (skip a system, reorder, give an event a different meaning) without touching Mythic. The cost is that each game writes a few hundred lines of composition; that is deliberate.

## Where new code goes

| It is… | Put it in |
|---|---|
| A gameplay rule or state | mythic-rs, the crate for that concern |
| A Godot-side system any first-person ARPG on Mythic needs | mythic-godot, as a new header/source pair (or the existing one for that concern) |
| A choice of content, presentation meaning or frame order | the game |
