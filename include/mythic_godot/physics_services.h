#pragma once

#include "mythic.h"
#include "mythic_godot/body_link.h"

#include <vector>

#include <godot_cpp/classes/world3d.hpp>

// Physics services: answer the sim's spatial queries with Godot's (Jolt) direct space state.
// See docs/physics-services.md and mythic-rs docs/features/physics-services.md.
namespace mythic {

/// Collision layers (project.godot `layer_names/3d_physics`).
constexpr uint32_t kLayerWorld = 1u << 0;
constexpr uint32_t kLayerBodies = 1u << 1;
constexpr uint32_t kLayerCorpses = 1u << 2;

/// Answer `queries` (sim coordinates) against `world`'s space. Rays report their first hit
/// on world or living bodies; spheres report every living body they overlap. Colliders that
/// are `MythicCharacterBody` nodes are reported as bodies, anything else as world.
void answer_physics_queries(
		const godot::Ref<godot::World3D> &world,
		const std::vector<MythicPhysicsQuery> &queries,
		const std::vector<BodyLink> &bodies,
		std::vector<MythicPhysicsResult> &out_results);

} // namespace mythic
