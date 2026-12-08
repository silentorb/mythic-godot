# Navigation (Godot side)

Pathfinding and crowd steering are mythic-rs's (`mythic_nav`, upstream recastnavigation): [navigation](../../mythic-rs/docs/features/navigation.md). Godot's NavigationServer pathing is **not** used; only its source-geometry parser collects level triangles. Code: `include/mythic_godot/navigation.h`.

## `build_level_navigation(sim, scene_root)`

Run by `start_session` before any body exists:

1. `NavigationServer3D::parse_source_geometry_data` with a throwaway `NavigationMesh` set to `PARSED_GEOMETRY_STATIC_COLLIDERS` and `SOURCE_GEOMETRY_ROOT_NODE_CHILDREN` (parsing only: no bake).
2. Each vertex Godot → sim (`godot_to_sim`); the parser's winding already matches ([coordinates](coordinates.md)).
3. `mythic_sim_build_navigation(sim, verts_zup, n, indices, ntri, NULL /* defaults */, &polygons)`.

Log line: `mythic navigation: navmesh built (N polygons from M triangles)`. With no geometry or a failed build it warns and returns false; the session continues and AI characters idle.

## Debug overlay

`toggle_navmesh_overlay(session, overlay)` draws `mythic_sim_nav_debug_triangles` as a translucent green unshaded mesh (`NavmeshOverlay`, 5 cm above the surface, global transform reset) under the scene root, or frees it. The game binds it to an action.
