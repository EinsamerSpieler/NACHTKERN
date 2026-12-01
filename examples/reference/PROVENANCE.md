# Reference scene provenance

The room layout, cube geometry, two checker textures and camera positions were created for NACHTKERN 0.0.2. The procedural source is `generate.py`. The assets contain no external models, textures, fonts or recordings. SHA-256 digests of the reference assets and scene are in `SHA256SUMS`. Distribution terms follow the owner's project licensing decision.

The external-resource glTF uses `block.bin` and `checker.png`. The GLB embeds its geometry and painted-metal texture. Entities in the scene reuse both assets through Filament instances.
