#pragma once

#include "mythic_automation.h"

#include <string>

#include <godot_cpp/classes/node.hpp>

namespace godot {
class MythicSplitscreen;
}

// Godot side of playbook automation: the ops table the Rust host calls (docs/automation.md).
// The game owns an `AutomationContext`, builds the table from it, and starts its own cdylib's
// host with that table and its playbooks.
namespace mythic {

struct Session;

/// What the ops need from the game. Plain data, filled by the game; it must outlive the host.
struct AutomationContext {
	/// A node in the tree (scene changes, the current scene, quitting).
	godot::Node *host = nullptr;
	/// The running session, or null.
	const Session *(*session)() = nullptr;
	/// The session's splitscreen, or null.
	godot::MythicSplitscreen *(*splitscreen)() = nullptr;
	/// The last op's error text (read by the host through `last_error`).
	std::string last_error;
};

/// The ops table over `context` (its `userdata`).
MythicGodotOpsVtable make_ops_vtable(AutomationContext &context);

/// Environment flag set to 1 / true / yes.
bool env_truthy(const char *name);

} // namespace mythic
