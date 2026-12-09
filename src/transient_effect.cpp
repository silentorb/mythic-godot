#include "mythic_godot/transient_effect.h"

using namespace godot;

void MythicTransientEffect::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_lifetime", "seconds"), &MythicTransientEffect::set_lifetime);
	ClassDB::bind_method(D_METHOD("get_lifetime"), &MythicTransientEffect::get_lifetime);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "lifetime", PROPERTY_HINT_RANGE, "0,10,0.01,suffix:s"), "set_lifetime",
			"get_lifetime");
	ADD_SIGNAL(MethodInfo("finished"));
}

void MythicTransientEffect::_process(double delta) {
	if (done) {
		return;
	}
	elapsed += delta;
	if (elapsed >= lifetime) {
		done = true;
		emit_signal("finished");
	}
}

void MythicTransientEffect::set_lifetime(double seconds) {
	lifetime = seconds;
}

double MythicTransientEffect::get_lifetime() const {
	return lifetime;
}
