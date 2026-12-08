#include "mythic_godot/navigation.h"

#include "mythic_godot/coordinates.h"
#include "mythic_godot/session.h"

#include <vector>

#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/navigation_mesh.hpp>
#include <godot_cpp/classes/navigation_mesh_source_geometry_data3d.hpp>
#include <godot_cpp/classes/navigation_server3d.hpp>
#include <godot_cpp/classes/standard_material3d.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

namespace mythic {

bool build_level_navigation(MythicSim *sim, Node *scene_root) {
	// Parse settings only: which nodes count as level geometry. Recast settings live in the sim.
	Ref<NavigationMesh> parse_settings;
	parse_settings.instantiate();
	parse_settings->set_parsed_geometry_type(NavigationMesh::PARSED_GEOMETRY_STATIC_COLLIDERS);
	parse_settings->set_source_geometry_mode(NavigationMesh::SOURCE_GEOMETRY_ROOT_NODE_CHILDREN);
	Ref<NavigationMeshSourceGeometryData3D> geometry;
	geometry.instantiate();
	NavigationServer3D::get_singleton()->parse_source_geometry_data(parse_settings, geometry, scene_root);

	const PackedFloat32Array godot_vertices = geometry->get_vertices();
	const PackedInt32Array indices = geometry->get_indices();
	if (godot_vertices.size() < 9 || indices.size() < 3) {
		UtilityFunctions::push_warning(
				"mythic navigation: no static collider geometry under the scene root; AI characters will idle.");
		return false;
	}
	// Godot's parser emits triangles counter-clockwise seen from their front (Recast's
	// convention); Godot -> sim is a proper rotation, so that winding carries over.
	const int64_t vertex_count = godot_vertices.size() / 3;
	std::vector<float> vertices(static_cast<size_t>(vertex_count) * 3);
	for (int64_t i = 0; i < vertex_count; i++) {
		const Vector3 v(godot_vertices[i * 3], godot_vertices[i * 3 + 1], godot_vertices[i * 3 + 2]);
		godot_to_sim(v, vertices[i * 3], vertices[i * 3 + 1], vertices[i * 3 + 2]);
	}
	std::vector<uint32_t> triangle_indices(static_cast<size_t>(indices.size() / 3) * 3);
	for (size_t i = 0; i < triangle_indices.size(); i++) {
		triangle_indices[i] = static_cast<uint32_t>(indices[static_cast<int64_t>(i)]);
	}
	uint32_t polygons = 0;
	if (mythic_sim_build_navigation(sim, vertices.data(), static_cast<uint32_t>(vertex_count), triangle_indices.data(),
				static_cast<uint32_t>(triangle_indices.size() / 3), nullptr, &polygons) != MYTHIC_OK) {
		UtilityFunctions::push_error("mythic navigation: build_navigation failed: ", mythic_last_error());
		UtilityFunctions::push_warning("mythic navigation: continuing without a navmesh; AI characters will idle.");
		return false;
	}
	UtilityFunctions::print("mythic navigation: navmesh built (", polygons, " polygons from ",
			triangle_indices.size() / 3, " triangles).");
	return true;
}

void free_navmesh_overlay(ObjectID &overlay) {
	if (Node *node = Object::cast_to<Node>(ObjectDB::get_instance(overlay))) {
		node->queue_free();
	}
	overlay = ObjectID();
}

void toggle_navmesh_overlay(const Session &session, ObjectID &overlay) {
	if (session.sim == nullptr || !scene_root_alive(session)) {
		return;
	}
	if (ObjectDB::get_instance(overlay) != nullptr) {
		free_navmesh_overlay(overlay);
		return;
	}
	const float *vertices = nullptr;
	size_t triangle_count = 0;
	if (mythic_sim_nav_debug_triangles(session.sim, &vertices, &triangle_count) != MYTHIC_OK) {
		UtilityFunctions::push_error("mythic navigation: nav_debug_triangles failed: ", mythic_last_error());
		return;
	}
	if (triangle_count == 0) {
		UtilityFunctions::print("mythic navigation: no navmesh to show.");
		return;
	}
	// Lift slightly off the floor to avoid z-fighting. Godot front faces are clockwise,
	// so emit each counter-clockwise sim triangle reversed.
	constexpr float kLift = 0.05f;
	PackedVector3Array points;
	points.resize(static_cast<int64_t>(triangle_count) * 3);
	for (size_t t = 0; t < triangle_count; t++) {
		for (int k = 0; k < 3; k++) {
			const float *v = &vertices[t * 9 + static_cast<size_t>(2 - k) * 3];
			points[static_cast<int64_t>(t * 3 + k)] = sim_to_godot(v[0], v[1], v[2] + kLift);
		}
	}
	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = points;
	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);
	Ref<StandardMaterial3D> material;
	material.instantiate();
	material->set_shading_mode(BaseMaterial3D::SHADING_MODE_UNSHADED);
	material->set_transparency(BaseMaterial3D::TRANSPARENCY_ALPHA);
	material->set_albedo(Color(0.1f, 0.8f, 0.3f, 0.35f));
	material->set_cull_mode(BaseMaterial3D::CULL_DISABLED);
	mesh->surface_set_material(0, material);
	MeshInstance3D *node = memnew(MeshInstance3D);
	node->set_name("NavmeshOverlay");
	node->set_mesh(mesh);
	session_scene_root(session)->add_child(node);
	// Sim coordinates are global; cancel any scene-root transform.
	node->set_global_transform(Transform3D());
	overlay = node->get_instance_id();
	UtilityFunctions::print(
			"mythic navigation: navmesh overlay shown (", static_cast<int64_t>(triangle_count), " triangles).");
}

} // namespace mythic
