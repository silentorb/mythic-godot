#include "mythic_godot/accessory_scenes.h"

#include <godot_cpp/classes/resource_loader.hpp>

using namespace godot;

namespace mythic {

Ref<PackedScene> AccessoryScenes::get(const char *accessory_id, const char *role) {
	if (accessory_id == nullptr || role == nullptr) {
		return Ref<PackedScene>();
	}
	const std::string key = std::string(accessory_id) + "/" + role;
	auto it = cache.find(key);
	if (it != cache.end()) {
		return it->second;
	}
	Ref<PackedScene> scene;
	const String path = directory.path_join(String(accessory_id)).path_join(String(role) + String(".tscn"));
	ResourceLoader *loader = ResourceLoader::get_singleton();
	if (loader->exists(path)) {
		scene = loader->load(path);
	}
	cache.emplace(key, scene);
	return scene;
}

Ref<PackedScene> AccessoryScenes::get(const MythicSim *sim, int64_t accessory_index, const char *role) {
	if (sim == nullptr || accessory_index < 0 || accessory_index > INT32_MAX) {
		return Ref<PackedScene>();
	}
	return get(mythic_sim_accessory_definition_id(sim, static_cast<int32_t>(accessory_index)), role);
}

void AccessoryScenes::clear() {
	cache.clear();
}

} // namespace mythic
