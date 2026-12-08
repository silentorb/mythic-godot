#ifndef MYTHIC_AUTOMATION_H
#define MYTHIC_AUTOMATION_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Godot operations the automation host (crates/mythic_automation, a Rust gRPC server) calls
 * on Godot's main thread while a playbook runs. Filled by mythic-godot
 * (mythic::make_ops_vtable); layout matches mythic_automation::GodotOpsVtable. Each game's
 * own cdylib exports the entry points that start the host with its playbook table. */
typedef struct MythicGodotOpsVtable {
	void *userdata;
	int32_t (*load_scene)(void *userdata, const char *path);
	int32_t (*wait_frames)(void *userdata, int32_t count);
	int32_t (*class_exists)(void *userdata, const char *name);
	int32_t (*scene_path)(void *userdata, char *buf, size_t buf_len);
	int32_t (*scene_root_name)(void *userdata, char *buf, size_t buf_len);
	int32_t (*feature_tags)(void *userdata, char *buf, size_t buf_len);
	int32_t (*mesh_info)(
			void *userdata,
			const char *node_path,
			int32_t *out_found,
			int32_t *out_has_mesh,
			int32_t *out_surface_count,
			int32_t *out_vertex_count);
	int32_t (*request_shutdown)(void *userdata);
	int32_t (*last_error)(void *userdata, char *buf, size_t buf_len);
	/* Global Godot (Y-up) position of a Node3D under the current scene; out_found = 0 if absent. */
	int32_t (*node_position)(
			void *userdata,
			const char *node_path,
			int32_t *out_found,
			float *out_x,
			float *out_y,
			float *out_z);
	/* The running session's sim tick (0 when none). */
	int32_t (*sim_tick)(void *userdata, int64_t *out_tick);
	/* Generic op: JSON request {"op": ...} -> JSON reply in out (NUL-terminated). Non-zero = error
	 * (see last_error). Ops: docs/automation.md. */
	int32_t (*invoke)(void *userdata, const char *request_json, char *out, size_t out_len);
} MythicGodotOpsVtable;

#ifdef __cplusplus
}
#endif

#endif /* MYTHIC_AUTOMATION_H */
