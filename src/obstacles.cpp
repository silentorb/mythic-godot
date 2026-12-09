#include "mythic_godot/obstacles.h"

#include "mythic_godot/coordinates.h"
#include "mythic_godot/physics_services.h"
#include "mythic_godot/session.h"

#include <godot_cpp/classes/box_shape3d.hpp>
#include <godot_cpp/classes/collision_shape3d.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/static_body3d.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

namespace mythic {

namespace {

StaticBody3D *stand_obstacle(Node *root, const MythicObstacleView &obstacle, const ObstacleScenes &scenes,
		const char *accessory_id) {
	StaticBody3D *body = memnew(StaticBody3D);
	body->set_name(String("Obstacle") + String::num_uint64(obstacle.obstacle_id));
	body->set_collision_layer(kLayerWorld);
	body->set_collision_mask(0);
	// Sim yaw about +Z is Godot yaw about +Y with the same sign (docs/coordinates.md); the box's
	// width runs along local X, its depth along local Z.
	body->set_transform(Transform3D(
			Basis(Vector3(0.0f, 1.0f, 0.0f), obstacle.yaw), sim_to_godot(obstacle.x, obstacle.y, obstacle.z)));

	Ref<BoxShape3D> box;
	box.instantiate();
	box->set_size(Vector3(obstacle.width, obstacle.height, obstacle.depth));
	CollisionShape3D *shape = memnew(CollisionShape3D);
	shape->set_name("Shape");
	shape->set_shape(box);
	shape->set_position(Vector3(0.0f, obstacle.height / 2.0f, 0.0f));
	body->add_child(shape);

	if (accessory_id != nullptr) {
		auto scene = scenes.find(accessory_id);
		if (scene != scenes.end() && scene->second.is_valid()) {
			if (Node3D *looks = Object::cast_to<Node3D>(scene->second->instantiate())) {
				looks->set_name("Looks");
				body->add_child(looks);
			} else {
				UtilityFunctions::push_warning("mythic obstacles: the scene for '", accessory_id, "' is not a Node3D");
			}
		}
	}
	root->add_child(body);
	return body;
}

} // namespace

void sync_obstacles(const Session &session, const ObstacleScenes &scenes, ObstacleNodes &nodes) {
	if (session.sim == nullptr) {
		return;
	}
	const MythicObstacleView *obstacles = nullptr;
	size_t count = 0;
	if (mythic_sim_obstacles(session.sim, &obstacles, &count) != MYTHIC_OK) {
		UtilityFunctions::push_error("mythic obstacles: view failed: ", mythic_last_error());
		return;
	}
	Node *root = session_scene_root(session);
	ObstacleNodes live;
	for (size_t i = 0; i < count; i++) {
		const MythicObstacleView &obstacle = obstacles[i];
		auto it = nodes.find(obstacle.obstacle_id);
		if (it != nodes.end() && ObjectDB::get_instance(it->second) != nullptr) {
			live[obstacle.obstacle_id] = it->second;
		} else if (root != nullptr) {
			const char *accessory = mythic_sim_accessory_definition_id(session.sim, obstacle.accessory_index);
			live[obstacle.obstacle_id] = stand_obstacle(root, obstacle, scenes, accessory)->get_instance_id();
		}
	}
	for (const auto &[id, node_id] : nodes) {
		if (live.find(id) == live.end()) {
			if (Node *node = Object::cast_to<Node>(ObjectDB::get_instance(node_id))) {
				node->queue_free();
			}
		}
	}
	nodes = std::move(live);
}

void free_obstacles(ObstacleNodes &nodes) {
	for (const auto &[id, node_id] : nodes) {
		if (Node *node = Object::cast_to<Node>(ObjectDB::get_instance(node_id))) {
			node->queue_free();
		}
	}
	nodes.clear();
}

} // namespace mythic
