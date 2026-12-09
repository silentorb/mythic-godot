#include "mythic_godot/sounds.h"

#include "mythic_godot/character_body.h"
#include "mythic_godot/session.h"

#include <algorithm>
#include <set>

#include <godot_cpp/classes/audio_stream_player3d.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/scene_tree_timer.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

namespace mythic {

namespace {

/// Lifetime of a sound whose stream does not know its length (s).
constexpr double kUnknownLengthLifetime = 2.0;
/// Kept past the stream's end before the player is freed (s).
constexpr double kLifetimeMargin = 0.1;

String string_field(const Dictionary &entry, const char *key) {
	const Variant value = entry.get(key, Variant());
	return value.get_type() == Variant::STRING ? String(value) : String();
}

Array array_field(const Dictionary &document, const char *key) {
	const Variant value = document.get(key, Variant());
	return value.get_type() == Variant::ARRAY ? Array(value) : Array();
}

/// Sound id `id` (from `where`) if the table has it; else reported, unless its sound was
/// already reported as dropped, and empty.
String checked_sound(const SoundTable &table, const std::set<String> &dropped, const String &id, const String &where) {
	if (id.is_empty() || table.sounds.count(id) > 0) {
		return id;
	}
	if (dropped.count(id) == 0) {
		UtilityFunctions::push_warning("mythic sounds: ", where, " names unknown sound '", id, "'; dropped");
	}
	return String();
}

/// Body node and character definition id of character `character` (body `body_id` when
/// known, else searched).
MythicCharacterBody *character_body(const Session &session, uint32_t character, uint32_t body_id, String &definition) {
	for (const BodyLink &link : session.bodies) {
		if (body_id != 0 && link.body_id != body_id) {
			continue;
		}
		MythicBodyView view{};
		if (mythic_sim_body_view(session.sim, link.body_id, &view) != MYTHIC_OK || view.character_id != character) {
			continue;
		}
		definition = character_id(session, view.definition_index);
		return Object::cast_to<MythicCharacterBody>(ObjectDB::get_instance(link.node));
	}
	return nullptr;
}

const CharacterSounds *sounds_of(const SoundTable &table, const String &definition) {
	auto it = table.characters.find(definition);
	return it != table.characters.end() ? &it->second : nullptr;
}

} // namespace

bool load_sound_table(const String &path, SoundTable &out) {
	out = SoundTable{};
	if (!FileAccess::file_exists(path)) {
		UtilityFunctions::push_error("mythic sounds: sound table ", path, " not found");
		return false;
	}
	Ref<JSON> json;
	json.instantiate();
	if (json->parse(FileAccess::get_file_as_string(path)) != OK) {
		UtilityFunctions::push_error("mythic sounds: ", path, ":", json->get_error_line(), ": ", json->get_error_message());
		return false;
	}
	const Variant data = json->get_data();
	if (data.get_type() != Variant::DICTIONARY) {
		UtilityFunctions::push_error("mythic sounds: ", path, " is not an object");
		return false;
	}
	const Dictionary document = data;
	SoundTable table;
	std::set<String> dropped;
	const Array sounds = array_field(document, "sounds");
	for (int64_t i = 0; i < sounds.size(); i++) {
		if (sounds[i].get_type() != Variant::DICTIONARY) {
			continue;
		}
		const Dictionary entry = sounds[i];
		const String id = string_field(entry, "id");
		const String file = string_field(entry, "file");
		if (id.is_empty()) {
			UtilityFunctions::push_warning("mythic sounds: a sound in ", path, " has no id; dropped");
			continue;
		}
		Ref<AudioStream> stream;
		if (!file.is_empty() && ResourceLoader::get_singleton()->exists(file)) {
			stream = ResourceLoader::get_singleton()->load(file);
		}
		if (stream.is_null()) {
			UtilityFunctions::push_warning("mythic sounds: sound '", id, "' file '", file, "' is missing or not audio; dropped");
			dropped.insert(id);
			continue;
		}
		const Variant volume = entry.get("volume", 1.0);
		table.sounds[id] = SoundEntry{ stream, static_cast<float>(double(volume)) };
	}
	const Array accessories = array_field(document, "accessories");
	for (int64_t i = 0; i < accessories.size(); i++) {
		if (accessories[i].get_type() != Variant::DICTIONARY) {
			continue;
		}
		const Dictionary entry = accessories[i];
		const String id = string_field(entry, "id");
		const String use = checked_sound(table, dropped, string_field(entry, "use"), String("accessory '") + id + "'");
		if (!id.is_empty() && !use.is_empty()) {
			table.accessory_use[id] = use;
		}
	}
	const Array characters = array_field(document, "characters");
	for (int64_t i = 0; i < characters.size(); i++) {
		if (characters[i].get_type() != Variant::DICTIONARY) {
			continue;
		}
		const Dictionary entry = characters[i];
		const String id = string_field(entry, "id");
		if (id.is_empty()) {
			continue;
		}
		const String where = String("character '") + id + "'";
		CharacterSounds character;
		character.death = checked_sound(table, dropped, string_field(entry, "death"), where);
		character.hurt = checked_sound(table, dropped, string_field(entry, "hurt"), where);
		character.landing = checked_sound(table, dropped, string_field(entry, "landing"), where);
		table.characters[id] = character;
	}
	out = std::move(table);
	return true;
}

Node *play_sound_at(const SoundTable &table, SoundState &state, const String &id, Node *world, const Vector3 &position,
		float volume_scale) {
	if (world == nullptr || id.is_empty()) {
		return nullptr;
	}
	auto it = table.sounds.find(id);
	if (it == table.sounds.end() || it->second.stream.is_null()) {
		return nullptr;
	}
	const SoundEntry &sound = it->second;
	AudioStreamPlayer3D *player = memnew(AudioStreamPlayer3D);
	player->set_name(String("Sound_") + id);
	player->set_stream(sound.stream);
	player->set_volume_db(static_cast<float>(UtilityFunctions::linear_to_db(sound.volume * volume_scale)));
	player->set_max_distance(table.max_distance);
	// Readable names (`Sound_<id>2`, …) when several of one sound overlap.
	world->add_child(player, true);
	player->set_global_position(position);
	player->play();
	// Freed after the stream's length, not on `finished`: the same with every audio driver
	// (the Dummy driver of headless runs never finishes a stream).
	const double length = sound.stream->get_length();
	const double lifetime = (length > 0.0 ? length : kUnknownLengthLifetime) + kLifetimeMargin;
	if (SceneTree *tree = player->get_tree()) {
		Ref<SceneTreeTimer> timer = tree->create_timer(lifetime);
		timer->connect("timeout", Callable(player, "queue_free"));
	}
	state.played++;
	return player;
}

void present_sounds(Session &session, const SoundTable &table, SoundState &state, const MythicEvent &event, Node *world) {
	if (session.sim == nullptr || world == nullptr) {
		return;
	}
	switch (event.kind) {
		case MYTHIC_EVENT_ACTIVATED: {
			auto use = table.accessory_use.find(accessory_id(session, static_cast<int32_t>(event.other_id)));
			MythicCharacterBody *body = find_body_node(session, event.body_id);
			if (use == table.accessory_use.end() || body == nullptr) {
				return;
			}
			const Node3D *head = body->get_head();
			play_sound_at(table, state, use->second, world,
					head != nullptr ? head->get_global_position() : body->get_global_position());
			return;
		}
		case MYTHIC_EVENT_DAMAGED: {
			auto last = state.last_hurt.find(event.character_id);
			if (last != state.last_hurt.end() &&
					(last->second >= state.now || state.now - last->second < table.hurt_interval)) {
				return;
			}
			String definition;
			MythicCharacterBody *body = character_body(session, event.character_id, event.body_id, definition);
			const CharacterSounds *sounds = sounds_of(table, definition);
			if (body == nullptr || sounds == nullptr || sounds->hurt.is_empty()) {
				return;
			}
			if (play_sound_at(table, state, sounds->hurt, world, body->get_global_position()) != nullptr) {
				state.last_hurt[event.character_id] = state.now;
			}
			return;
		}
		case MYTHIC_EVENT_DIED: {
			String definition;
			MythicCharacterBody *body = character_body(session, event.character_id, event.body_id, definition);
			if (const CharacterSounds *sounds = sounds_of(table, definition); body != nullptr && sounds != nullptr) {
				play_sound_at(table, state, sounds->death, world, body->get_global_position());
			}
			return;
		}
		default:
			return;
	}
}

void update_sounds(Session &session, const SoundTable &table, SoundState &state, Node *world, double dt) {
	state.now += dt;
	if (session.sim == nullptr) {
		return;
	}
	for (const BodyLink &link : session.bodies) {
		auto *body = Object::cast_to<MythicCharacterBody>(ObjectDB::get_instance(link.node));
		if (body == nullptr) {
			continue;
		}
		const float speed = body->take_landing_speed();
		if (speed <= 0.0f || world == nullptr) {
			continue;
		}
		MythicBodyView view{};
		if (mythic_sim_body_view(session.sim, link.body_id, &view) != MYTHIC_OK) {
			continue;
		}
		const CharacterSounds *sounds = sounds_of(table, character_id(session, view.definition_index));
		if (sounds == nullptr) {
			continue;
		}
		const float scale = table.landing_full_speed > 0.0f ? std::min(1.0f, speed / table.landing_full_speed) : 1.0f;
		play_sound_at(table, state, sounds->landing, world, body->get_global_position(), scale);
	}
}

} // namespace mythic
