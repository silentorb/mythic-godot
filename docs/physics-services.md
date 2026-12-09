# Physics services (Godot side)

The sim decides; Godot (Jolt) collides. The query protocol (shapes, one-step latency, result rules) is mythic-rs's: [physics services](../../mythic-rs/docs/features/physics-services.md). Code: `include/mythic_godot/physics_services.h`, called by `step_session` ([session](session.md)).

## C ABI (`mythic.h`)

1. `mythic_sim_step` returns this step's `MythicPhysicsQuery` array (valid until the next step); the session copies it.
2. Before the next step, every query is answered and passed to `mythic_sim_apply_service_reply(results, count)`.
3. The sim applies the results at the **start** of that step.

| Kind | Fields | Results |
|------|--------|---------|
| `MYTHIC_QUERY_RAY` | `a` → `b`, `exclude_body_id` | At most one: the first hit on world or a living body |
| `MYTHIC_QUERY_SPHERE` | centre `a`, `radius`, `exclude_body_id` | One per living body overlapping (world is ignored) |

`MythicPhysicsResult { query_id, hit: MYTHIC_HIT_WORLD | MYTHIC_HIT_BODY, body_id, x, y, z }`: the contact point for rays, the body position for spheres. An unknown `hit` makes `apply_service_reply` fail with `MYTHIC_ERR_INVALID_ARGUMENT` and apply nothing.

## Implementation

`answer_physics_queries(world, queries, bodies, out)` uses the world's direct space state:

- **Ray:** `intersect_ray` with mask `world | bodies`, excluding the RID of `exclude_body_id`'s node.
- **Sphere:** `intersect_shape` with a `SphereShape3D`, mask `bodies`, up to 32 results.
- A collider that is a `MythicCharacterBody` reports `MYTHIC_HIT_BODY` with its `body_id`; anything else is world.

## Collision layers

The game's `project.godot` names them (`layer_names/3d_physics`); mythic-godot uses these bits:

| Layer | Bit | Used by |
|-------|-----|---------|
| 1 `world` | 1 | Level geometry (default for static bodies) |
| 2 `bodies` | 2 | Living character bodies (the game's body scene: layer 2, mask 1 \| 2) |
| 3 `corpses` | 4 | Corpses (`MythicCharacterBody::become_corpse`: layer 3, mask 1, so they rest on the world and block nothing) |

Queries never include the corpse layer; the sim also ignores hits on corpses.

## Obstacles

The sim's timed obstacles ([summons](../../mythic-rs/docs/features/summons.md), such as an ice wall) have no collider of their own: the host stands them. `sync_obstacles(session, scenes, nodes)` (`include/mythic_godot/obstacles.h`) diffs `mythic_sim_obstacles` by id each frame:

- For each new obstacle, a `StaticBody3D` named `Obstacle<id>` under the scene root, on layer 1 `world` (mask 0), with a `BoxShape3D` child of the obstacle's width × height × depth. Its base sits on the obstacle's position and it faces the obstacle's yaw (width along local X, depth along local Z).
- If the placing accessory has an `obstacle` scene (`AccessoryScenes`: `scenes/accessories/<id>/obstacle.tscn`, [presentation](presentation.md#accessory-scenes)), an instance of it is added under the body as `Looks`; the box stays the collider. Without one, the obstacle is invisible but solid.
- Obstacles no longer listed are freed; `free_obstacles` frees them all at session end.

Being on the world layer, an obstacle blocks bodies' `move_and_slide`, and rays (attacks, missiles, aimed placements) hit it as `MYTHIC_HIT_WORLD`. It isn't part of the navmesh, which is built once from the level's static colliders ([navigation](navigation.md)): AI paths ignore it until navmesh obstacles exist (porting gap C12).
