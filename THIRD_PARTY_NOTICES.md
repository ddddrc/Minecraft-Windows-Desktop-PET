# Third-Party Notices

WinCraft Desktop Pets (PET) includes the following third-party components. Each component remains under its own license; copyright belongs to its respective authors.

| Component | Version | Files in this repository | License | Copyright / Author |
| --- | --- | --- | --- | --- |
| miniaudio | v0.11.25 | `src/miniaudio.h` | Public Domain (Unlicense) or MIT No Attribution, at your option | Copyright 2026 David Reid |
| miniz | 3.1.2 | `src/miniz.c`, `src/miniz.h` | MIT License (upstream also describes it as public domain) | Copyright 2013-2014 RAD Game Tools and Valve Software; Copyright 2010-2014 Rich Geldreich and Tenacious Software LLC |
| stb_vorbis | v1.22 | `src/stb_vorbis.c`, `src/stb_vorbis_impl.c` | MIT License or Public Domain (Unlicense), at your option | Copyright (c) 2017 Sean Barrett |
| GNU Unifont (cropped subset) | 16.0.04 | `third_party/unifont/unifont_cjk.hex` | GNU GPL v2+ with the GNU font embedding exception, or SIL Open Font License 1.1, at your option | GNU Unifont project and contributors (Roman Czyborra, Paul Hardy, and others) |

## License texts

- miniaudio: `LICENSES/miniaudio.txt` (identical to the notice at the end of `src/miniaudio.h`)
- miniz: `LICENSES/miniz.txt` (identical to the notice at the top of `src/miniz.c`)
- stb_vorbis: `LICENSES/stb_vorbis.txt` (identical to the notice at the end of `src/stb_vorbis.c`)
- GNU Unifont: `LICENSES/OFL-1.1.txt`; upstream project: <https://unifoundry.com/unifont/>

## Notes

- `src/miniaudio.h`, `src/miniz.c`, `src/miniz.h`, and `src/stb_vorbis.c` are kept unmodified, including their original copyright and license comments. The comment removal performed for this public repository applies only to PET's own source files.
- `third_party/unifont/unifont_cjk.hex` is a cropped subset of upstream `unifont-16.0.04.hex`. It is a modified version of the font data; see `third_party/unifont/README.md` for the retained ranges.
- PET's own source code is licensed under GNU GPL v3.0 (see `LICENSE`). That license does not apply to the third-party components listed above and does not grant any rights to Minecraft, Mojang, or Microsoft intellectual property.
