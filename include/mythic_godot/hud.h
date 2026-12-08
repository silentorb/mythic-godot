#pragma once

#include "mythic.h"

#include <godot_cpp/classes/canvas_layer.hpp>
#include <godot_cpp/core/class_db.hpp>

namespace godot {

/// A local player's HUD (the root of the game's HUD scene): health and stamina bars, the four
/// a cell per action category, a crosshair, a damage flash and the death/respawn message. It only shows
/// the sim's `MythicPlayerView`; it holds no game state.
class MythicHud : public CanvasLayer {
	GDCLASS(MythicHud, CanvasLayer);

	float flash = 0.0f;

protected:
	static void _bind_methods();

public:
	void _process(double delta) override;

	/// Show `view`; `sim` names the categories' active accessories.
	void show_view(const MythicPlayerView &view, const MythicSim *sim);
	/// Flash red, stronger for a bigger share of max health.
	void flash_damage(float fraction_of_max);
};

} // namespace godot
