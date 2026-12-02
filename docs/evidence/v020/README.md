# NK-015 verification evidence

This evidence is generated from `examples/pbr/workshop-physics.json` on the CachyOS project workstation. The two PNG files are actual Filament Vulkan framebuffer readbacks from an AMD Radeon RX 9070 GRE, RADV Mesa 26.3.1-arch3.5. `interaction-replay.csv` is the event stream produced by the versioned CSV pose/action fixture; CTest ran that replay twice and compared the files byte for byte. `SHA256SUMS` records the committed evidence digests.

The final local NK-015 gate passed CPU Debug, Release and ASan/UBSan at 12/12 tests each, and Vulkan Debug, Release and ASan/UBSan at 21/21 each. LeakSanitizer remained enabled. GPU sanitizer used the pre-existing RADV process preload documented in `PROGRESS.md`. Core plus Synchronization Validation passed 10 instances in both Vulkan Debug and Release. The native Wayland smoke presented 8 Vulkan frames and passed its SDL movement, mouse, flashlight and close probe.

Full configure/build/CTest and validation logs are kept in the ignored local `artifacts/nk015/` directory; they are not duplicated into the public source tree. The committed summary is in `PROGRESS.md`.
