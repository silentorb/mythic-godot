# mythic-godot docs (read on demand)

Contracts for mythic-godot's systems. Skim the triggers and read only the matching file. The simulation's own contracts (records, step pipeline, combat, AI, navigation, physics-query protocol) are mythic-rs's [`docs/features/`](../../mythic-rs/docs/features/README.md); these docs cover the Godot side.

| File | Read when… |
|------|------------|
| [design.md](design.md) | Adding or changing **any system or API** here or in a game's composition: library-not-framework, composition over overriding, where integration goes. |
| [session.md](session.md) | The **session** (`mythic::Session`, `SessionConfig`), populating it from `player_spawn` / `ai_spawn` markers, the per-frame **step exchange**, body nodes (`MythicCharacterBody`), events, a game's **frame recipe**. |
| [coordinates.md](coordinates.md) | Converting between the sim's right-handed **Z-up** and Godot's **Y-up**. |
| [physics-services.md](physics-services.md) | Answering the sim's **ray / sphere queries** with Godot's physics, **collision layers**, standing the sim's timed **obstacles** as colliders (`sync_obstacles`). |
| [input.md](input.md) | **Input**: per-device routing to local players, joining, latching, sampling, mouse and stick look, input-map action names. |
| [presentation.md](presentation.md) | **Splitscreen** panes, the **HUD** (`MythicHud` node paths), the first-person **view model**, missiles, one-shot effects, the **death camera**, **sounds** (sound table, positional one-shots, listeners). |
| [navigation.md](navigation.md) | Building the sim's **navmesh** from level geometry, the debug overlay. |
| [automation.md](automation.md) | **Playbook automation**: the gRPC host, the Godot ops table and `invoke` ops, wiring a game's playbooks. |
