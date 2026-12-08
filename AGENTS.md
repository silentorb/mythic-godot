# Agent notes — mythic-godot

## Project

**mythic-godot** is Mythic's Godot side: a C++ (godot-cpp) **static library** of small systems that host mythic-rs's simulation in Godot, plus the playbook **automation host**. Games (Marloth Rogue; CompuQuest next) compile it into their own single GDExtension and compose its systems themselves.

It sits in the same place margen-godot does for margen:

| Layer | Repo | Holds |
|---|---|---|
| Engine-neutral core | **mythic-rs** | Gameplay crates and `mythic_ffi`, the C ABI (`include/mythic.h`: plain structs, bulk arrays, right-handed Z-up) |
| Godot systems | **mythic-godot** (this repo) | Session and step exchange, character body, physics services, input, navigation, splitscreen, HUD, view model, presentation, automation |
| Game | e.g. **marloth-rogue-godot** | Scenes, data, its composition of these systems (e.g. `MarlothGlobal`), playbooks |

- **No gameplay rules here.** Rules live in mythic-rs; this repo converts and presents. Coordinates convert only here (`include/mythic_godot/coordinates.h`), never in Rust.
- **No game content here.** No scene paths of a particular game, no data files, no character definition ids: games pass them in (`mythic::SessionConfig`, scene arguments, properties).

## Design rules (read [docs/design.md](docs/design.md))

- A **library of harmonious systems**, not a framework: plain structs and free functions plus a few nodes, each reading or writing one slice of the sim's bulk data. The game writes its frame (the order of systems, what each sim event means) itself.
- **Compose, don't extend.** No base classes for games to subclass, no virtual hooks, no ready-made global the game configures. Use interfaces (or function-pointer tables) only for heterogeneous lists (e.g. a playbook table) and fringe cases.
- One concern per header; keep systems independent of each other where practical.

## Layout

| Path | Role |
|---|---|
| `CMakeLists.txt` | Static library `mythic_godot`. Expects the game to have added godot-cpp (target `godot-cpp`) first; finds `mythic.h` under `MYTHIC_RS_ROOT` (default `../mythic-rs`) |
| `include/mythic_godot/*.h`, `src/*.cpp` | The systems, namespace `mythic`; node classes `Mythic*` (register with `mythic::register_classes()`) |
| `include/mythic_automation.h` | C layout of the Godot ops table the Rust automation host calls |
| `crates/mythic_automation`, `crates/mythic_automation_proto` | The Rust gRPC playbook host (tonic) and its protobuf contract; games depend on it by Cargo path and pass their playbook table |
| `docs/` | Contracts: [README](docs/README.md) indexes them; read on demand |

## Build and verify

The C++ only builds inside a game's extension (it needs the game's godot-cpp and links the game's `mythic_ffi` runtime). Marloth Rogue builds it with `native/gdextension/scripts/build.sh`, which also builds `mythic_ffi` from mythic-rs.

Full verify (silentorb-workbench, from its root):

```bash
scripts/run -C ../mythic-godot marloth-godot cargo test
scripts/run -C ../mythic-godot marloth-godot cargo clippy --all-targets
```

then every dependent game's full verify (Marloth Rogue: `cargo test` in `native/`, its functional playbooks after a native rebuild, and its Windows build gate), since that is what compiles and exercises the C++.

## Lock-step

- A `mythic.h` / `mythic_ffi` change in mythic-rs reaches this repo and every game in the same change.
- A change to a system's API here reaches every game that calls it.
- `include/mythic_automation.h` and `mythic_automation::GodotOpsVtable` share one layout: change both together.

## Conventions

- C++17, godot-cpp; tabs; LF ([`.editorconfig`](.editorconfig), [`.gitattributes`](.gitattributes)).
- Expected failures are explicit: log (`push_error` / `push_warning`) and return false / -1 / null; the session keeps running where it can (no navmesh → AI idles; missing presentation scene → nothing shown).
- When behaviour changes, update the matching doc in `docs/` in the same change.
