//! Godot playbook automation: an in-process tonic gRPC host that runs a game's playbooks,
//! marshaling Godot operations to the main thread through a C callback table
//! (`include/mythic_automation.h`, filled by mythic-godot's `mythic::make_ops_vtable`).
//!
//! A game's own cdylib exports the start/poll/stop entry points and passes its playbook table
//! to [`start_automation`]. See `docs/automation.md`.

mod host;
mod playbook;

pub use host::{
	poll_main_thread, start_automation, stop_automation, AutomationStartError, GodotOps, GodotOpsVtable, MeshInfo,
	PlaybookGodotOps,
};
pub use playbook::{body_position, horizontal_distance, run_playbook, wait_sim_ticks, Playbook, PlaybookOutcome};
