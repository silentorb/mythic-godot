#include "mythic_godot/hud.h"

#include <algorithm>
#include <cmath>

#include <godot_cpp/classes/color_rect.hpp>
#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/label.hpp>
#include <godot_cpp/classes/progress_bar.hpp>

using namespace godot;

namespace {

constexpr const char *kHealthPath = "Bars/Health";
constexpr const char *kStaminaPath = "Bars/Stamina";
constexpr const char *kFlashPath = "DamageFlash";
constexpr const char *kDeathPath = "DeathMessage";
constexpr float kFlashMin = 0.25f;
constexpr float kFlashMax = 0.6f;
constexpr float kFlashFadePerSecond = 1.5f;

/// "missile_wand" -> "Missile Wand".
String display_name(const String &id) {
	return id.replace("_", " ").capitalize();
}

} // namespace

void MythicHud::_bind_methods() {
	ClassDB::bind_method(D_METHOD("flash_damage", "fraction_of_max"), &MythicHud::flash_damage);
	ClassDB::bind_method(D_METHOD("set_death_text", "text"), &MythicHud::set_death_text);
	ClassDB::bind_method(D_METHOD("get_death_text"), &MythicHud::get_death_text);
	ClassDB::bind_method(D_METHOD("set_death_tint", "alpha"), &MythicHud::set_death_tint);
	ClassDB::bind_method(D_METHOD("get_death_tint"), &MythicHud::get_death_tint);
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "death_text"), "set_death_text", "get_death_text");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "death_tint", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_death_tint",
			"get_death_tint");
}

void MythicHud::_process(double delta) {
	if (flash <= 0.0f && !dead) {
		return;
	}
	flash = std::max(0.0f, flash - kFlashFadePerSecond * static_cast<float>(delta));
	if (dead) {
		flash = std::max(flash, static_cast<float>(death_tint));
	}
	apply_flash();
}

void MythicHud::apply_flash() {
	if (auto *rect = Object::cast_to<ColorRect>(get_node_or_null(NodePath(kFlashPath)))) {
		Color color = rect->get_color();
		color.a = flash;
		rect->set_color(color);
	}
}

void MythicHud::set_death_text(const String &text) {
	death_text = text;
}

String MythicHud::get_death_text() const {
	return death_text;
}

void MythicHud::set_death_tint(double alpha) {
	death_tint = std::clamp(alpha, 0.0, 1.0);
}

double MythicHud::get_death_tint() const {
	return death_tint;
}

void MythicHud::flash_damage(float fraction_of_max) {
	flash = std::clamp(kFlashMin + fraction_of_max, kFlashMin, kFlashMax);
	set_process(true);
}

void MythicHud::show_view(const MythicPlayerView &view, const MythicSim *sim) {
	if (auto *bar = Object::cast_to<ProgressBar>(get_node_or_null(NodePath(kHealthPath)))) {
		bar->set_max(view.health_max);
		bar->set_value(view.health);
	}
	if (auto *bar = Object::cast_to<ProgressBar>(get_node_or_null(NodePath(kStaminaPath)))) {
		bar->set_max(view.stamina_max);
		bar->set_value(view.stamina);
	}
	// One cell per action category, in data order; cells past the game's categories are hidden.
	for (int i = 0; i < MYTHIC_MAX_ACTION_CATEGORIES; i++) {
		const String cell = String("Actions/Action") + String::num_int64(i + 1);
		const MythicCategoryView &state = view.categories[i];
		if (auto *panel = Object::cast_to<Control>(get_node_or_null(NodePath(cell)))) {
			panel->set_visible(static_cast<uint32_t>(i) < view.category_count);
		}
		if (auto *name = Object::cast_to<Label>(get_node_or_null(NodePath(cell + String("/VBox/Name"))))) {
			const char *id = mythic_sim_accessory_definition_id(sim, state.definition);
			name->set_text(id != nullptr ? display_name(String(id)) : String("—"));
		}
		if (auto *cooldown = Object::cast_to<ProgressBar>(get_node_or_null(NodePath(cell + String("/VBox/Cooldown"))))) {
			cooldown->set_value(state.cooldown);
		}
	}
	dead = view.character_id != 0 && view.alive == 0;
	if (dead && flash < death_tint) {
		flash = static_cast<float>(death_tint);
		apply_flash();
		set_process(true);
	}
	if (auto *death = Object::cast_to<Label>(get_node_or_null(NodePath(kDeathPath)))) {
		death->set_visible(dead);
		if (dead) {
			const int64_t seconds = static_cast<int64_t>(std::ceil(view.respawn_in));
			Dictionary values;
			values["seconds"] = seconds;
			death->set_text(seconds > 0 ? death_text.format(values) : String("You died"));
		}
	}
}
