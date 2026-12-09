#pragma once

#include <cstdint>
#include <vector>

#include <godot_cpp/classes/camera3d.hpp>
#include <godot_cpp/classes/canvas_layer.hpp>
#include <godot_cpp/classes/packed_scene.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/object_id.hpp>
#include <godot_cpp/variant/rect2.hpp>

namespace godot {

class MythicHud;

/// Local splitscreen: one pane per local player, each a `SubViewportContainer` →
/// `SubViewport` (sharing the session's 3D world) holding that player's `Camera3D` and HUD.
/// Node names: `Pane<n>/SubViewport/{Camera3D,Hud}` (n from 1). A pane's camera copies the
/// pose and lens of the camera it follows (its player's body `Head/Camera3D`) every frame.
/// Presentation only: which body a player drives comes from the sim via MythicGlobal.
class MythicSplitscreen : public CanvasLayer {
	GDCLASS(MythicSplitscreen, CanvasLayer);

	struct Pane {
		ObjectID container;
		ObjectID camera;
		ObjectID hud;
		/// The body camera this pane shows through (none while its player has no body).
		ObjectID source;
	};

	std::vector<Pane> panes;
	Ref<PackedScene> hud_scene;
	Vector2 laid_out_size;

	void layout();
	void follow_source(const Pane &pane) const;

protected:
	static void _bind_methods();

public:
	/// First render layer (1-based) of the per-player view-model layers: player *i* (0-based)
	/// draws its first-person accessory on layer `kViewModelLayerFirst + i`, hidden from the
	/// other panes.
	static constexpr int kViewModelLayerFirst = 11;
	static constexpr int kMaxPanes = 4;
	/// Render layers 15..18: player *n*'s own body, which its own pane does not draw.
	static constexpr int kSelfLayerFirst = 15;

	/// Pane `index`'s share of the screen (normalized) with `count` panes: 1 = full; 2 =
	/// left/right halves; 3 = two top quadrants and a full-width bottom half; 4 = quadrants.
	static Rect2 split_rect(int index, int count);
	/// Render-layer bit of player `index`'s view model.
	static uint32_t view_model_layer_bit(int index);
	/// Render layer bit of pane `index`'s own body (hidden from that pane only).
	static uint32_t self_layer_bit(int index);

	void _process(double delta) override;

	/// HUD scene instanced into each new pane (null = panes without a HUD).
	void set_hud_scene(const Ref<PackedScene> &p_hud_scene);
	/// Add a pane for the next player and re-split the screen; returns its index.
	int64_t add_pane();
	int64_t get_pane_count() const;
	/// Pane `index`'s rect in screen pixels (empty if out of range).
	Rect2 get_pane_rect(int64_t index) const;
	MythicHud *get_hud(int64_t index) const;
	Camera3D *get_pane_camera(int64_t index) const;
	/// Show pane `index` through `source` (null = keep the last view).
	void set_follow(int64_t index, Camera3D *source);
};

} // namespace godot
