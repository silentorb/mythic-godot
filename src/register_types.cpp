#include "mythic_godot/register_types.h"

#include "mythic_godot/character_body.h"
#include "mythic_godot/hud.h"
#include "mythic_godot/splitscreen.h"
#include "mythic_godot/transient_effect.h"
#include "mythic_godot/view_model.h"

#include <godot_cpp/core/class_db.hpp>

using namespace godot;

namespace mythic {

void register_classes() {
	GDREGISTER_CLASS(MythicCharacterBody);
	GDREGISTER_CLASS(MythicViewModel);
	GDREGISTER_CLASS(MythicHud);
	GDREGISTER_CLASS(MythicSplitscreen);
	GDREGISTER_CLASS(MythicTransientEffect);
}

} // namespace mythic
