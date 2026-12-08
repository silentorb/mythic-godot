#include "mythic_godot/player_input.h"

#include <godot_cpp/classes/input_event_action.hpp>
#include <godot_cpp/classes/input_event_joypad_button.hpp>
#include <godot_cpp/classes/input_event_joypad_motion.hpp>
#include <godot_cpp/classes/input_event_key.hpp>
#include <godot_cpp/classes/input_event_mouse.hpp>
#include <godot_cpp/classes/input_map.hpp>

using namespace godot;

namespace mythic {

namespace {

constexpr const char *kAxisActionNames[kAxisActionCount] = {
	kActionMoveLeft,
	kActionMoveRight,
	kActionMoveForward,
	kActionMoveBack,
	kActionLookLeft,
	kActionLookRight,
	kActionLookUp,
	kActionLookDown,
};

/// Latch a press edge of `action` from `event`; returns true on a new press. Releases always
/// count; presses only when `allow_press`.
bool press_edge(const Ref<InputEvent> &event, const StringName &action, bool &held, bool allow_press = true) {
	if (!event->is_action(action)) {
		return false;
	}
	if (event->is_action_pressed(action, false)) {
		if (!allow_press) {
			return false;
		}
		const bool edge = !held;
		held = true;
		return edge;
	}
	if (event->is_action_released(action)) {
		held = false;
	}
	return false;
}

/// `press_edge` for category bit `bit` of a held mask.
bool press_edge_bit(const Ref<InputEvent> &event, const StringName &action, uint32_t &held, uint32_t bit, bool allow_press) {
	bool is_held = (held & bit) != 0;
	const bool edge = press_edge(event, action, is_held, allow_press);
	held = is_held ? (held | bit) : (held & ~bit);
	return edge;
}

/// (x right, y back) from a source's four strengths, at most unit length.
Vector2 axis_vector(const InputSource &source, AxisAction left, AxisAction right, AxisAction up, AxisAction down) {
	return Vector2(source.axes[right] - source.axes[left], source.axes[down] - source.axes[up]).limit_length(1.0f);
}

Vector2 move_vector(const InputSource &source) {
	return axis_vector(source, kAxisMoveLeft, kAxisMoveRight, kAxisMoveForward, kAxisMoveBack);
}

/// Take `source`'s latched presses into `result` (held uses stay set).
void take_latch(InputLatch &latch, MythicPlayerInput &result) {
	if (latch.jump) {
		result.buttons |= MYTHIC_BUTTON_JUMP;
	}
	// A use is sent while held, so the sim reactivates the moment the cooldown ends; the
	// latched press also counts, so a click shorter than a physics step is not lost.
	result.use_primary_categories |= latch.use_primary | latch.held_primary;
	result.use_secondary_categories |= latch.use_secondary | latch.held_secondary;
	latch.jump = false;
	latch.use_primary = 0;
	latch.use_secondary = 0;
}

} // namespace

bool build_action_bindings(const MythicSim *sim, ActionBindings &out, String &error) {
	out = ActionBindings{};
	InputMap *map = InputMap::get_singleton();
	const uint32_t count = mythic_sim_action_category_count(sim);
	for (uint32_t i = 0; i < count && i < MYTHIC_MAX_ACTION_CATEGORIES; i++) {
		const char *id = mythic_sim_action_category_id(sim, i);
		const String name = String::utf8(id != nullptr ? id : "");
		const StringName primary = StringName("use_" + name);
		if (map == nullptr || !map->has_action(primary)) {
			error = "no input action '" + String(primary) + "' for action category '" + name + "'";
			return false;
		}
		out.primary[i] = primary;
		const StringName secondary = StringName("use_" + name + "_secondary");
		if (map->has_action(secondary)) {
			out.secondary[i] = secondary;
		}
		out.count = i + 1;
	}
	return true;
}

EventRoute route_input_event(const Ref<InputEvent> &event, const std::vector<int32_t> &player_devices) {
	EventRoute route;
	if (event.is_null() || player_devices.empty()) {
		return route;
	}
	if (Object::cast_to<InputEventKey>(*event) != nullptr || Object::cast_to<InputEventMouse>(*event) != nullptr ||
			Object::cast_to<InputEventAction>(*event) != nullptr) {
		route.kind = EventRoute::Feed;
		return route;
	}
	const bool button = Object::cast_to<InputEventJoypadButton>(*event) != nullptr;
	if (!button && Object::cast_to<InputEventJoypadMotion>(*event) == nullptr) {
		return route;
	}
	route.device = event->get_device();
	for (size_t i = 0; i < player_devices.size(); i++) {
		if (player_devices[i] == route.device) {
			route.kind = EventRoute::Feed;
			route.player = i;
			route.pad = true;
			return route;
		}
	}
	if (event->is_action_pressed(kActionJoinGame, false)) {
		route.kind = EventRoute::Join;
	} else if (button && event->is_pressed() && player_devices.size() == 1 && player_devices.front() < 0) {
		route.kind = EventRoute::ClaimForFirst;
	}
	return route;
}

void feed_input_event(const Ref<InputEvent> &event, bool allow_use, const ActionBindings &bindings, InputSource &source) {
	if (event.is_null()) {
		return;
	}
	for (int i = 0; i < kAxisActionCount; i++) {
		if (event->is_action(kAxisActionNames[i])) {
			source.axes[i] = event->get_action_strength(kAxisActionNames[i]);
		}
	}
	InputLatch &latch = source.latch;
	if (press_edge(event, kActionJump, latch.held_jump)) {
		latch.jump = true;
	}
	for (uint32_t i = 0; i < bindings.count; i++) {
		const uint32_t bit = 1u << i;
		if (press_edge_bit(event, bindings.primary[i], latch.held_primary, bit, allow_use)) {
			latch.use_primary |= bit;
		}
		if (!bindings.secondary[i].is_empty() &&
				press_edge_bit(event, bindings.secondary[i], latch.held_secondary, bit, allow_use)) {
			latch.use_secondary |= bit;
		}
	}
}

MythicPlayerInput sample_player_input(uint32_t player_id, LocalPlayerInput &input) {
	MythicPlayerInput result{};
	result.player_id = player_id;
	// Same shape as Input.get_vector (length <= 1); the stronger device wins.
	// Godot's vector is y-down-is-back; sim move_y is forward-positive.
	const Vector2 keys = move_vector(input.keyboard_mouse);
	const Vector2 pad = move_vector(input.pad);
	const Vector2 move = pad.length_squared() > keys.length_squared() ? pad : keys;
	result.move_x = move.x;
	result.move_y = -move.y;
	take_latch(input.keyboard_mouse.latch, result);
	take_latch(input.pad.latch, result);
	return result;
}

Vector2 sample_stick_look(const LocalPlayerInput &input, float speed_radians_per_second, double dt) {
	const Vector2 stick = axis_vector(input.pad, kAxisLookLeft, kAxisLookRight, kAxisLookUp, kAxisLookDown);
	const float scale = speed_radians_per_second * static_cast<float>(dt);
	// Stick right turns clockwise (negative yaw); stick up (negative y) looks up.
	return Vector2(-stick.x * scale, -stick.y * scale);
}

} // namespace mythic
