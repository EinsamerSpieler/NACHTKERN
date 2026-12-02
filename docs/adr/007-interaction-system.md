# ADR-007: Scene interaction adapter

Status: accepted for NK-015.

Use a small engine interaction module over the existing EnTT-backed world and Jolt physics adapter. Persistent UUIDs identify targets; the adapter owns no entity or physics resources. Camera-ray queries use the first collider hit, so intervening fixed or dynamic geometry occludes targets. Doors remain Jolt kinematic bodies and only advance when a destination-shape overlap query is clear. Static primitive sensor colliders define triggers; character overlap emits tick-stamped events. Scene-authored switches reference entity UUIDs, including explicit controlled-light UUIDs.

Alternative: embed actions in the renderer or implement a second gameplay component registry. Rejected because it would couple gameplay to rendering or duplicate EnTT/world ownership. A Jolt constraint for carried items is deferred; the present lightweight camera-follow behavior is intended for small props only and does not simulate their momentum.

Acceptance: versioned JSON roundtrip, reject missing targets, wall occlusion, locked switch-controlled door, obstruction stop, dynamic pickup/drop, Enter/Stay/Exit ordering, stable replay output, graphics smoke and real Vulkan captures. Debug/Release and sanitizer builds plus Vulkan Core and synchronization validation are part of the 0.2.0 gate.
