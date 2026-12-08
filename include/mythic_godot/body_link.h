#pragma once

#include <cstdint>

#include <godot_cpp/core/object_id.hpp>

namespace mythic {

/// A sim body and the node presenting it.
struct BodyLink {
	uint32_t body_id = 0;
	godot::ObjectID node;
};

} // namespace mythic
