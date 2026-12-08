//! Playbooks: a game's table of named functional tests the host runs on request.

use crate::host::PlaybookGodotOps;

/// One named playbook. A game passes its playbooks to [`crate::start_automation`] as a plain
/// table (`&'static [Playbook]`).
#[derive(Clone, Copy)]
pub struct Playbook {
	pub id: &'static str,
	pub run: fn(&PlaybookGodotOps) -> PlaybookOutcome,
}

#[derive(Debug)]
pub struct PlaybookOutcome {
	pub ok: bool,
	pub error: String,
	pub diagnostics: String,
}

impl PlaybookOutcome {
	pub fn ok(diagnostics: impl Into<String>) -> Self {
		Self {
			ok: true,
			error: String::new(),
			diagnostics: diagnostics.into(),
		}
	}

	pub fn fail(error: impl Into<String>, diagnostics: impl Into<String>) -> Self {
		Self {
			ok: false,
			error: error.into(),
			diagnostics: diagnostics.into(),
		}
	}
}

/// Run playbook `id` from `playbooks`; an unknown id fails explicitly.
pub fn run_playbook(playbooks: &[Playbook], ops: &PlaybookGodotOps, id: &str, _args_json: &str) -> PlaybookOutcome {
	match playbooks.iter().find(|p| p.id == id) {
		Some(playbook) => (playbook.run)(ops),
		None => PlaybookOutcome::fail(format!("unknown playbook '{id}'"), ""),
	}
}

/// Poll in small frame batches until the sim tick reaches `target`.
pub fn wait_sim_ticks(ops: &PlaybookGodotOps, target: i64, timeout: std::time::Duration) -> Result<i64, String> {
	let started = std::time::Instant::now();
	loop {
		let tick = (ops.sim_tick)()?;
		if tick >= target {
			return Ok(tick);
		}
		if started.elapsed() > timeout {
			return Err(format!(
				"sim tick {tick} did not reach {target} within {}s",
				timeout.as_secs()
			));
		}
		(ops.wait_frames)(2)?;
	}
}

/// Global (Godot Y-up) position of the Node3D at `path` under the current scene.
pub fn body_position(ops: &PlaybookGodotOps, path: &str) -> Result<[f32; 3], String> {
	(ops.node_position)(path)?.ok_or_else(|| format!("body '{path}' not found"))
}

/// Distance between two Godot (Y-up) positions in the horizontal plane.
pub fn horizontal_distance(a: [f32; 3], b: [f32; 3]) -> f32 {
	((a[0] - b[0]).powi(2) + (a[2] - b[2]).powi(2)).sqrt()
}

#[cfg(test)]
mod tests {
	use super::*;
	use std::sync::Arc;

	fn stub_ops() -> PlaybookGodotOps {
		PlaybookGodotOps {
			load_scene: Arc::new(|_| Ok(())),
			wait_frames: Arc::new(|_| Ok(())),
			class_exists: Arc::new(|_| Ok(true)),
			scene_path: Arc::new(|| Ok(String::new())),
			scene_root_name: Arc::new(|| Ok(String::new())),
			feature_tags: Arc::new(|| Ok(String::new())),
			mesh_vertex_count: Arc::new(|_| Ok(Default::default())),
			node_position: Arc::new(|_| Ok(None)),
			sim_tick: Arc::new(|| Ok(0)),
			invoke: Arc::new(|_| Ok(serde_json::Value::Null)),
		}
	}

	fn passes(_: &PlaybookGodotOps) -> PlaybookOutcome {
		PlaybookOutcome::ok("passed")
	}

	fn fails(_: &PlaybookGodotOps) -> PlaybookOutcome {
		PlaybookOutcome::fail("failed", "")
	}

	const TABLE: &[Playbook] = &[Playbook { id: "Passes", run: passes }, Playbook { id: "Fails", run: fails }];

	#[test]
	fn runs_the_named_playbook_from_the_table() {
		let ops = stub_ops();
		let outcome = run_playbook(TABLE, &ops, "Passes", "");
		assert!(outcome.ok);
		assert_eq!(outcome.diagnostics, "passed");
		assert!(!run_playbook(TABLE, &ops, "Fails", "").ok);
	}

	#[test]
	fn unknown_playbook_fails_explicitly() {
		let outcome = run_playbook(TABLE, &stub_ops(), "Missing", "");
		assert!(!outcome.ok);
		assert_eq!(outcome.error, "unknown playbook 'Missing'");
	}
}
