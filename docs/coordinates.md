# Coordinates

The sim (mythic-rs, `mythic.h`) is **right-handed Z-up**: +X right/east, +Y forward/north, +Z up; yaw is counter-clockwise about +Z (0 faces +Y), pitch positive looking up. Godot is right-handed **Y-up**. Convert only here (`include/mythic_godot/coordinates.h`), never in Rust:

\[
(x,\ y,\ z) \mapsto (x,\ z,\ -y)
\]

`sim_to_godot(x, y, z)` and `godot_to_sim(v, x, y, z)`. The map is a proper rotation (determinant +1) taking sim +Z to Godot +Y, so yaw about sim +Z equals Godot Euler yaw about +Y with the **same sign** (`godot_yaw = sim_yaw`); yaw 0 faces sim +Y, Godot −Z. Pitch about the body's right axis is unchanged. Velocities and gravity use the same map.

**Winding:** the map preserves handedness, so triangle winding carries over. Godot's source-geometry parser emits counter-clockwise front faces (Recast's convention, used as-is for the navmesh); Godot `ArrayMesh` front faces are clockwise, so debug meshes built from sim triangles reverse each triangle.
