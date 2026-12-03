# Industrial demo audio assets

The demo includes three unchanged HQ preview encodings from Freesound. Source pages identify each work as CC0 Public Domain; source and preview details are retained here. `SHA256SUMS` records the redistributed file hashes.

| File | Source | Use | Preview details |
|---|---|---|---|
| `metal-door.mp3` | [Metal Door Open and Close 01](https://freesound.org/people/MalikArsYasakani/sounds/880543/) by MalikArsYasakani | Door event | 44.1 kHz stereo, 2.78 s |
| `metal-footsteps.mp3` | [Retro-Styled Footsteps - Metal](https://freesound.org/people/MalikArsYasakani/sounds/845047/) by MalikArsYasakani | Metal walk/sprint/crouch/landing events | 44.1 kHz mono source, 2.37 s |
| `stone-footsteps.mp3` | [Retro-Styled Footsteps - Stone](https://freesound.org/people/MalikArsYasakani/sounds/845027/) by MalikArsYasakani | Concrete walk/sprint/crouch/landing events | 44.1 kHz mono source, 2.06 s |

Freesound's public HQ previews are distributed unchanged as MP3 (the original download endpoints require a Freesound login). The replay verifies MP3 decoding through the normal engine mixer. Pitch/time variations are not fabricated; each material event uses the selected recording at its authored gain and pitch. The door sound is spatialized and remains subject to distance and room occlusion.

Machine hum, ventilation, wood/gravel footsteps and impact variants remain deterministic generated test fixtures from `examples/audio/generate.py`. They are explicitly not production recordings. Preview media details are as published on the source pages. The project keeps the CC0 source page URLs as provenance; attribution is not required by CC0.
