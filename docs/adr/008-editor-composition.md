# ADR-008 — Editor composition on Filament

Status: accepted for NK-022.

The optional editor uses SDL3 for events and the Dear ImGui platform backend. Use ImGui 1.92.5 and Filament's filagui helper from the same checksum-verified v1.81.0 source archive as the installed SDK headers. Restrict panel layout to one native window with adjustable splitters and project-local settings.

Render the engine view to a Filament-owned color attachment and display it as an ImGui image. Translate ImGui draw data to a second Filament view using filagui and present through the established SDL Wayland Vulkan swapchain. The editor owns UI state and schedules editing commands. Filament continues to own the device, command submission, texture uploads and synchronization. Destroy UI views and textures before destroying the engine and retire framebuffer attachments after GPU work completes.

Direct use of ImGui's Vulkan backend would require independent device submission, swapchain integration and synchronization with Filament internals. Compositing a CPU screenshot would incur a GPU readback, pixel copy and upload for each frame. Rendering to a sampled attachment keeps both passes in Filament. The additional attachment consumes GPU memory proportional to viewport size.

Acceptance requires a presented demo viewport and UI in one native Wayland window, successful resize and repeated teardown, working picking and shared edits, and no Vulkan core or synchronization diagnostics on the exercised path.

[Filament Renderer API at the pinned revision](https://github.com/google/filament/blob/22c5385ad79d62893d2c49b8fa9b2c0f9112b1cc/filament/include/filament/Renderer.h)
