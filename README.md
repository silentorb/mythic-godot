# mythic-godot

Mythic's Godot layer: a C++ library of small, composable systems that host the [mythic-rs](../mythic-rs) simulation in a Godot 4 game (session and bulk step exchange, character bodies, physics services, input, navigation, splitscreen, HUD, view model, presentation), plus a gRPC playbook automation host for functional tests.

Games link it into their own GDExtension and write their frame by composing these systems. See [AGENTS.md](AGENTS.md) and [docs/](docs/README.md).
