# ADR-002 — World, scenes and assets

The 0.0.2 milestone uses EnTT internally and caller-provided canonical UUIDs for persistent identities. The world owns transforms and parent relationships. Reparenting preserves the local transform. Deletion removes the entire subtree. Scene schema version 1 represents full snapshots with stable entity order independent of creation history. CLI and future editor code call the same world, scene, camera and renderer operations.

The accepted Filament renderer owns Vulkan resources. gltfio creates a shared source asset with one instance per referencing entity. The asset manager is scoped to an immutable scene load on one engine and keys unique sources by their resolved path within that load. This avoids stale resources across scene loads and keeps resource ownership tied to the engine. A persistent cross-scene content-addressed cache would additionally need import settings and transitive content fingerprints. That cache remains a later optimization. The alternative of implementing a second mesh/material importer would duplicate gltfio.

All scene and glTF paths resolve under the scene directory. The importer resolves external URIs explicitly, permits embedded resources, and rejects unsupported path schemes and traversal. The graphics adapter keeps the current Linux SDK boundary. World, scene and camera logic use portable C++.

Acceptance covers UUID identity through serialization, rejection of cycles and invalid input, glTF and GLB resource loading, deduplication and teardown, both camera projections, native input and multiple GPU captures. The headless benchmark records CPU wall time for a submitted frame plus GPU completion, with explicit warmup and a fixed camera. It establishes a repeatable reference procedure for DESCENT.
