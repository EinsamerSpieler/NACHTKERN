# Scene editing

`nk::world::SceneEdit` in `nk_world` owns the editable scene, undo and redo history, and the saved snapshot. It uses the scene v1 loader and canonical serializer. A command group either commits all its changes or leaves the scene and history intact. The optional graphics modules are independent of this API.

Run `nk scene commands SOURCE COMMANDS.json OUTPUT` to apply one group and save it atomically. The command reports a JSON object with `schema_version`, `ok` and an `error` string on failure. An existing output is preserved if validation or writing fails.

| Command | Fields | Effect |
|---|---|---|
| `create` | `entity` | Add a scene v1 entity. The transform defaults to identity. |
| `set` | `id`, `field`, `value` | Set the name, parent, transform, asset, or a component. Use null to remove an optional field. UUIDs are immutable. Reparenting preserves the local transform. |
| `duplicate` | `id`, `ids` | Copy an entire subtree. The map assigns a fresh UUID to every copied entity. Internal parents and interactable targets are remapped. |
| `erase` | `id` | Delete the entire subtree. Resolve surviving references in the same group. |
| `settings` | `field`, `value` | Set or remove a scene-wide `rendering`, `gravity` or `audio` block. |
| `bus-gain` | `bus`, `value` | Set one named bus gain. |
| `patch` | `value` | Apply an array of legacy JSON Patch operations. |

For example, one group can rename an entity and move it to the root.

```json
[
  {"op":"set","id":"a0000000-0000-4000-8000-000000000001","field":"name","value":"Entry"},
  {"op":"set","id":"a0000000-0000-4000-8000-000000000001","field":"parent","value":null}
]
```

A command file can also contain `{"steps":[GROUP,"undo","redo"]}`, where each group is a command array. A failed step rolls back the workflow. Undo and redo operate within the current session. A new effective change clears redo history. The saved canonical snapshot determines dirty state, including when undo or redo returns to a saved state. Undo stores at most 64 MiB of snapshots.

Changes validate scene structure, hierarchy, references and asset path containment before commit. Model contents are checked by the existing import path. Save As keeps asset-bearing documents and histories in their original scene directory so the same relative paths continue to identify the same resources. Asset-free sessions can save in another directory.
