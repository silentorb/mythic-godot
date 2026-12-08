#pragma once

namespace mythic {

/// Register mythic-godot's node classes (`MythicCharacterBody`, `MythicViewModel`, `MythicHud`,
/// `MythicSplitscreen`). Call from the game's GDExtension initializer at
/// `MODULE_INITIALIZATION_LEVEL_SCENE`, before registering the game's own classes.
void register_classes();

} // namespace mythic
