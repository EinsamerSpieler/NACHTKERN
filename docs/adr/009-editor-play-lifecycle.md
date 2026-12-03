# ADR-009 — Play mode lifecycle

Play owns a validated in-memory scene clone, including its world, rendering and audio settings and original asset root. The editor keeps its document, selection, camera, inspector drafts and command history. The runtime can change only the clone.

The editor suspends its edit view and hands its SDL window and Filament session over to the existing interactive runtime loop. The runtime takes exclusive input and presents to that window until Escape or a window close request. Mouse motion queued during the transition is discarded. On exit, runtime physics, interaction and audio owners leave scope. The viewport restores its scene assets and render target from the editor document. Mouse capture and accumulated input are reset at both transitions.

A separate runtime process would put the player in a second window and require process and focus coordination. A separate engine within the same process would duplicate GPU resources and complicate Wayland surface ownership. This design reuses the established runtime loop and allows one simulation and one audio device owner at a time.

Acceptance requires repeated native Play/Stop with actual audio callbacks and physics mutation, an unchanged scene file and editor document, preserved selection and undo history, and release of mouse capture. The industrial demo replay checks the complete gate, switch, lighting relay, payload, triggers and audio route on the same gameplay systems.
