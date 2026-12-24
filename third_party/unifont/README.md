# GNU Unifont subset (`unifont_cjk.hex`)

This file is a cropped subset of GNU Unifont 16.0.04 (`unifont-16.0.04.hex`) used for bitmap text rendering in PET.

- Upstream project: <https://unifoundry.com/unifont/>
- Upstream version: 16.0.04
- Format: plain-text GNU Unifont `.hex`, one glyph per line (`XXXX:bitmap`), LF line endings
- Glyph count: 29,872 lines
- Retained code point ranges: `0100-024F`, `2000-206F`, `3000-9FFF`, `F900-FAFF`, `FF00-FFEF`
- Modification: all other glyph lines from the upstream file were removed; glyph bitmap data was not altered

## License

GNU Unifont is distributed by the GNU Unifont project under the GNU GPL v2 or later with the GNU font embedding exception, and under the SIL Open Font License 1.1. This cropped subset is redistributed under the SIL Open Font License 1.1; see `LICENSES/OFL-1.1.txt` in the repository root and the upstream page for details.

Copyright belongs to the GNU Unifont authors and contributors (Roman Czyborra, Paul Hardy, and others); see the upstream project for the full notices.
