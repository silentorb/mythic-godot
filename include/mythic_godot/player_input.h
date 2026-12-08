#pragma once

#include "mythic.h"

#include <cstddef>
#include <cstdint>
#include <vector>

#include <godot_cpp/classes/input_event.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/vector2.hpp>

// Thin device adapter for local human players: Godot input events -> sim PlayerInput.
// Not a Node; player controllers are sim records. Each local player has its own input
// sources: keyboard/mouse (player 1 only) and at most one gamepad. Events are routed by
// device, so the `project.godot` input map (device -1 actions) stays the source of truth.
//
// The game's input map must define the actions below, plus one `use_<id>` action per action
// category in its data (`ActionBindings`); debug and menu actions are the game's own, handled
// before or after routing.
namespace mythic {

constexpr const char *kActionMoveLeft = "move_left";
constexpr const char *kActionMoveRight = "move_right";
constexpr const char *kActionMoveForward = "move_forward";
constexpr const char *kActionMoveBack = "move_back";
constexpr const char *kActionJump = "jump";
constexpr const char *kActionLookLeft = "look_left";
constexpr const char *kActionLookRight = "look_right";
constexpr const char *kActionLookUp = "look_up";
constexpr const char *kActionLookDown = "look_down";
/// Start on a gamepad nobody owns: a new local player joins with it.
constexpr const char *kActionJoinGame = "join_game";

/// Analog actions whose strength a source tracks (movement and stick look).
enum AxisAction : uint8_t {
	kAxisMoveLeft,
	kAxisMoveRight,
	kAxisMoveForward,
	kAxisMoveBack,
	kAxisLookLeft,
	kAxisLookRight,
	kAxisLookUp,
	kAxisLookDown,
	kAxisActionCount,
};

/// Input actions for the game's action categories, by convention: category `x` is used by
/// `use_x` (primary effects, required) and `use_x_secondary` (secondary effects, optional).
/// Index i = action category i (`mythic_sim_action_category_id`).
struct ActionBindings {
	godot::StringName primary[MYTHIC_MAX_ACTION_CATEGORIES];
	/// Empty when the game binds no secondary action for the category.
	godot::StringName secondary[MYTHIC_MAX_ACTION_CATEGORIES];
	uint32_t count = 0;
};

/// Build `sim`'s category bindings from the input map. False (with `error` naming the
/// category) when a category has no `use_<id>` action.
bool build_action_bindings(const MythicSim *sim, ActionBindings &out, godot::String &error);

/// Jump and category-use presses latched from input events between physics steps. Latching
/// gives exact press edges for gamepad triggers (whose motion events repeat while held) and
/// for injected events, whatever frame they arrive in.
struct InputLatch {
	bool jump = false;
	/// Categories pressed since the last step (bit i = category i).
	uint32_t use_primary = 0;
	uint32_t use_secondary = 0;
	/// Held state per latched action, so a held trigger or key latches once. A held use
	/// (pressed while allowed) keeps sending its category every step until released.
	bool held_jump = false;
	uint32_t held_primary = 0;
	uint32_t held_secondary = 0;
};

/// One device's state for one player: analog strengths and latched presses.
struct InputSource {
	float axes[kAxisActionCount] = {};
	InputLatch latch;
};

/// A local player's devices. Player 1 also takes keyboard and mouse.
struct LocalPlayerInput {
	InputSource keyboard_mouse;
	InputSource pad;
	/// Godot joypad device id owned by this player, -1 = none.
	int32_t joypad_device = -1;
};

/// Where an input event goes.
struct EventRoute {
	enum Kind {
		/// Nobody uses it (e.g. an unowned pad's stick).
		Ignore,
		/// Feed `player`'s keyboard/mouse source (`pad` false) or pad source (`pad` true).
		Feed,
		/// Start on an unowned pad: a new player wants to join with `device`.
		Join,
		/// While player 1 plays alone without a pad, a press on an unowned pad claims
		/// `device` for player 1 (the press itself is consumed).
		ClaimForFirst,
	};
	Kind kind = Ignore;
	size_t player = 0;
	bool pad = false;
	int32_t device = -1;
};

/// Route `event` among local players whose joypad devices are `player_devices` (index 0 =
/// player 1; -1 = no pad). Keys, mouse and action events (automation) go to player 1;
/// joypad events to the player owning their device.
EventRoute route_input_event(const godot::Ref<godot::InputEvent> &event, const std::vector<int32_t> &player_devices);

/// Record `event` into `source`: analog strengths and jump and category-use press edges
/// (`bindings`). Uses are latched only when `allow_use` (the click that captures the mouse
/// is not an action).
void feed_input_event(const godot::Ref<godot::InputEvent> &event, bool allow_use, const ActionBindings &bindings,
		InputSource &source);

/// Sample movement and buttons for `player_id` from both of `input`'s sources and take
/// (and clear) the latched presses; held uses stay set. Call once per physics step.
MythicPlayerInput sample_player_input(uint32_t player_id, LocalPlayerInput &input);

/// Right-stick look for this frame from `input`'s pad, radians: (yaw delta, pitch delta),
/// CCW / up positive.
godot::Vector2 sample_stick_look(const LocalPlayerInput &input, float speed_radians_per_second, double dt);

} // namespace mythic
