#include "mythic_godot/physics_services.h"

#include "mythic_godot/character_body.h"
#include "mythic_godot/coordinates.h"

#include <godot_cpp/classes/physics_direct_space_state3d.hpp>
#include <godot_cpp/classes/physics_ray_query_parameters3d.hpp>
#include <godot_cpp/classes/physics_shape_query_parameters3d.hpp>
#include <godot_cpp/classes/sphere_shape3d.hpp>
#include <godot_cpp/variant/typed_array.hpp>

using namespace godot;

namespace mythic {

namespace {

constexpr int32_t kMaxSphereResults = 32;

TypedArray<RID> exclusion(uint32_t body_id, const std::vector<BodyLink> &bodies) {
	TypedArray<RID> exclude;
	if (body_id == 0) {
		return exclude;
	}
	for (const BodyLink &link : bodies) {
		if (link.body_id != body_id) {
			continue;
		}
		if (auto *body = Object::cast_to<MythicCharacterBody>(ObjectDB::get_instance(link.node))) {
			exclude.push_back(body->get_rid());
		}
	}
	return exclude;
}

MythicPhysicsResult result_for(uint32_t query_id, Object *collider, const Vector3 &point) {
	MythicPhysicsResult result{};
	result.query_id = query_id;
	if (auto *body = Object::cast_to<MythicCharacterBody>(collider)) {
		result.hit = MYTHIC_HIT_BODY;
		result.body_id = static_cast<uint32_t>(body->get_body_id());
	} else {
		result.hit = MYTHIC_HIT_WORLD;
	}
	godot_to_sim(point, result.x, result.y, result.z);
	return result;
}

} // namespace

void answer_physics_queries(
		const Ref<World3D> &world,
		const std::vector<MythicPhysicsQuery> &queries,
		const std::vector<BodyLink> &bodies,
		std::vector<MythicPhysicsResult> &out_results) {
	out_results.clear();
	if (world.is_null() || queries.empty()) {
		return;
	}
	PhysicsDirectSpaceState3D *space = world->get_direct_space_state();
	if (space == nullptr) {
		return;
	}
	for (const MythicPhysicsQuery &query : queries) {
		const Vector3 a = sim_to_godot(query.ax, query.ay, query.az);
		if (query.kind == MYTHIC_QUERY_RAY) {
			Ref<PhysicsRayQueryParameters3D> params = PhysicsRayQueryParameters3D::create(
					a, sim_to_godot(query.bx, query.by, query.bz), kLayerWorld | kLayerBodies,
					exclusion(query.exclude_body_id, bodies));
			const Dictionary hit = space->intersect_ray(params);
			if (!hit.is_empty()) {
				Object *collider = hit["collider"];
				out_results.push_back(result_for(query.query_id, collider, hit["position"]));
			}
		} else if (query.kind == MYTHIC_QUERY_SPHERE) {
			Ref<SphereShape3D> sphere;
			sphere.instantiate();
			sphere->set_radius(query.radius);
			Ref<PhysicsShapeQueryParameters3D> params;
			params.instantiate();
			params->set_shape(sphere);
			params->set_transform(Transform3D(Basis(), a));
			params->set_collision_mask(kLayerBodies);
			params->set_exclude(exclusion(query.exclude_body_id, bodies));
			const TypedArray<Dictionary> hits = space->intersect_shape(params, kMaxSphereResults);
			for (int64_t i = 0; i < hits.size(); i++) {
				const Dictionary hit = hits[i];
				Object *collider = hit["collider"];
				auto *body = Object::cast_to<MythicCharacterBody>(collider);
				if (body == nullptr) {
					continue;
				}
				out_results.push_back(result_for(query.query_id, body, body->get_global_position()));
			}
		}
	}
}

} // namespace mythic
