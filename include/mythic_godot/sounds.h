#pragma once

#include "mythic.h"

#include <cstdint>
#include <map>
#include <unordered_map>

#include <godot_cpp/classes/audio_stream.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector3.hpp>

// Sounds: positional one-shot sounds for step events and landings, chosen by a game's sound
// table (a presentation-only data file; the sim knows nothing of sounds). The game loads the
// table, keeps a `SoundState`, and calls `present_sounds` per event and `update_sounds` per
// frame. See docs/presentation.md (Sounds).
namespace mythic {

struct Session;

/// A playable sound: its stream and linear volume (1 = as recorded).
struct SoundEntry {
	godot::Ref<godot::AudioStream> stream;
	float volume = 1.0f;
};

/// A character definition's sounds (sound ids; empty = none).
struct CharacterSounds {
	godot::String death;
	godot::String hurt;
	godot::String landing;
};

struct SoundTable {
	/// Sound id -> sound.
	std::map<godot::String, SoundEntry> sounds;
	/// Accessory definition id -> sound id played when it is used.
	std::map<godot::String, godot::String> accessory_use;
	/// Character definition id -> its sounds.
	std::map<godot::String, CharacterSounds> characters;
	/// Least time between two hurt sounds of one character (s).
	float hurt_interval = 0.5f;
	/// Distance (m) past which a sound is not heard (`AudioStreamPlayer3D::max_distance`).
	float max_distance = 30.0f;
	/// A landing at this downward speed (m/s) or faster plays at full volume; slower, scaled.
	float landing_full_speed = 6.0f;
};

/// Load a sound table document (JSON):
/// `{"sounds": [{"id", "file", "volume"}], "accessories": [{"id", "use"}],
///   "characters": [{"id", "death", "hurt", "landing"}]}`.
/// A sound whose file is missing, and a reference to an unknown sound id, are each reported
/// (`push_warning`) and dropped. Returns false (logged) when the document is unreadable;
/// `out` is then empty.
bool load_sound_table(const godot::String &path, SoundTable &out);

/// What sounds remember between events and frames.
struct SoundState {
	/// Seconds since the session started (advanced by `update_sounds`).
	double now = 0.0;
	/// Character id -> `now` when its last hurt sound played.
	std::unordered_map<uint32_t, double> last_hurt;
	/// Sounds played so far.
	uint64_t played = 0;
};

/// Per step event, under `world` (e.g. the session's scene root):
/// - `ACTIVATED`: the accessory's use sound at the user's `Head`
/// - `DAMAGED`: the character's hurt sound at its body, at most once per character per step and
///   `hurt_interval`
/// - `DIED`: the character's death sound at its body
/// Other events, and ids without a sound, play nothing.
void present_sounds(Session &session, const SoundTable &table, SoundState &state, const MythicEvent &event,
		godot::Node *world);

/// Each frame: advance `state.now` by `dt`, and play the landing sound of every body that
/// landed since the last call (`MythicCharacterBody::take_landing_speed`), its volume scaled by
/// `min(1, speed / landing_full_speed)`.
void update_sounds(Session &session, const SoundTable &table, SoundState &state, godot::Node *world, double dt);

/// Play sound `id` once at `position` (Godot global) as an `AudioStreamPlayer3D` named
/// `Sound_<id>` under `world`, its volume scaled by `volume_scale`; it is freed after the
/// stream's length (+0.1 s). Returns null when `id` has no sound or `world` is null.
godot::Node *play_sound_at(const SoundTable &table, SoundState &state, const godot::String &id,
		godot::Node *world, const godot::Vector3 &position, float volume_scale = 1.0f);

} // namespace mythic
