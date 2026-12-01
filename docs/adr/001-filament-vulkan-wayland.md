# ADR-001 — Filament Vulkan and native Wayland

Accepted for the Linux 0.0.1 renderer.

The official Filament v1.81.0 Linux x86-64 SDK uses the libc++ ABI and its default Linux Vulkan platform targets X11. The spike linked it with Clang 23.1.5 and libc++ 23.1.5. On KDE Wayland, a custom Filament Vulkan platform enabled the Wayland surface extension and presented a 640×480 swapchain on the Radeon RX 9070 GRE with RADV. Evidence is in `artifacts/wayland-spike.log` and `artifacts/build-wayland-spike.sh`.

SDL3 owns the window and creates its Vulkan surface on the main thread. The adapter passes the surface and SDL pixel extent to Filament. Filament owns the Vulkan instance, device, swapchain, submission, and transferred surface. Wayland advertises an undefined swapchain extent on RADV. On a pixel-size change the adapter retires the old swapchain, waits for its destruction, and supplies the new extent when creating the replacement. Headless rendering uses Filament's dimensioned swapchain and needs no SDL video session.

The upstream Wayland source build was considered. It also needs a platform selection at build time and requires building the renderer and shader tools locally. The SDK with a small surface adapter retains the verified upstream artifacts. The stock XWayland path remains a possible fallback if a future platform requires it. This milestone uses native Wayland, so a fallback adds no verified coverage.

Acceptance requires a presented Vulkan frame on a native SDL Wayland window, successful presentation after changing pixel dimensions, repeated teardown and startup, and a headless framebuffer capture. The SDK is prebuilt, so project Debug and sanitizer builds do not instrument Filament's internals. Validation is supplied separately through the Vulkan loader.
