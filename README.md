# WinCraft Desktop Pets (PET)

An open-source desktop pet that brings a Minecraft-style block world and survival gameplay to the Windows taskbar.

> **NOT AN OFFICIAL MINECRAFT PRODUCT. NOT APPROVED BY OR ASSOCIATED WITH MOJANG OR MICROSOFT.**
>
> This is a non-commercial fan project with no affiliation, sponsorship, or endorsement from Mojang Studios or Microsoft. This repository contains no Minecraft game code, textures, models, fonts, sounds, or data files. Required assets are loaded read-only at runtime from the user's own legitimately owned Minecraft: Java Edition 26.1 installation. See [Legal and Disclaimer](#legal-and-disclaimer).

<img width="694" height="485" alt="wincraft-hero" src="https://github.com/user-attachments/assets/a7eb9fc3-8bda-4f33-965e-7e017a185597" />

## Features

- **Desktop pets**: transparent DirectComposition window, taskbar walking, skin and cape rendering, name tag, with independent configuration for up to 4 pets.
- **Minecraft-style world**: 2D dual-depth block world, block placing and mining, lighting, chests (27-slot single chests and 54-slot double chests with lid animation and sounds), item drops, particles, bows and tridents, and mobs (pig, cow, chicken, creeper, zombie).
- **Survival and containers**: Creative and Survival modes, health, hunger and sleepiness, fall damage and eating, inventory and hotbar, 2x2 and 3x3 crafting, furnaces, chests, tool durability, and correct-tool checks.
- **Camp and Player Mode**: WinCraft Control includes a Camp tab with a live supply-needs board and a Player Mode toggle. In Player Mode, left click breaks blocks, right click opens chests or furnaces or places palette blocks (Shift+right click forces placement), and Esc closes containers or exits.
- **MC-style message bar**: a click-through overlay at the bottom-left shows pet join and leave events, chat, system notices, and death messages, and can be toggled from WinCraft Control.
- **Autonomous survival**: pets flee from hostile mobs, find or craft food, craft and use beds, advance through real crafting and smelting chains (wood, stone, iron tools, furnaces, torches), pick up nearby drops, and ask creative pets for missing supplies. When interacting with blocks, the pet walks over, faces the block, waves, opens the real interface, operates real slots step by step, and closes it.
- **AI chat**: OpenAI-compatible chat API support (DeepSeek by default), with per-pet personas, long-term memory, chat history, and a multi-step action protocol. AI can also be disabled for local roaming only.
- **Desktop interaction skills**: cursor following, jumping, waving, digging and placing blocks, launching desktop applications, Windows UI Automation actions, and more. See `src/skills_*.cpp` and `src/uia.cpp`.
- **Control and chat front ends**: `petctl.exe` (WinCraft Control graphical panel), `petchat.exe` (console chat), and `pet.exe -console` (built-in debug console; run `help` for commands).

## Requirements

- Windows 10 or Windows 11, x64
- Visual Studio 2022 with the "Desktop development with C++" workload (MSVC, C++20)
- CMake 3.20 or newer (the version bundled with Visual Studio is sufficient)
- A legitimately owned copy of Minecraft: Java Edition 26.1 (only 26.1 is supported; the application reads only `versions\26.1\26.1.jar` and `assets` from it)
- Python 3.8 or newer (optional, only for the vanilla data extraction helper)

## Quick Start

1. Obtain `pet.exe`, `petctl.exe`, and `petchat.exe` (after building them yourself, they are located in `build\Release\`).
2. Run `petctl.exe` (WinCraft Control) and select your `.minecraft` root folder in the asset settings. The application only reads `versions\26.1\26.1.jar` and resources under `assets`; it does not modify or upload your game files.
3. Generate the vanilla recipe, block loot table, and tag JSON files from your own `versions\26.1\26.1.jar` (these files are not included in this repository):

   ```powershell
   python tools\extract_vanilla_data.py
   ```

   This writes `bin\data\mc\`. If `pet.exe` is started from another folder, either pass `--out <folder>\data\mc` or place `data\mc` next to `pet.exe`.
4. To use AI features, enter your API Key, Base URL, and Model in the AI settings. The default Base URL is `https://api.deepseek.com` and the default model is `deepseek-flash`; refer to your provider for currently available models. Configuration is stored per pet in `%APPDATA%\WinCraft\pets\<id>\config.ini`.
5. Launch `pet.exe` from the control panel. Without a valid asset folder, `pet.exe` shows `Not ready`; once the correct folder is selected and assets are loaded, it displays normally.
6. In WinCraft Control, open the Camp tab to view outstanding supply needs, toggle Player Mode, and switch the MC-style message bar.
7. Optional: run `petchat.exe` to chat from a console, or run `pet.exe -console` to use debug commands.

## Building from Source

From the repository root:

```powershell
.\build.ps1
```

Or invoke CMake manually:

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

Build outputs are written to `build\Release\`: `pet.exe`, `petctl.exe`, and `petchat.exe`. The project uses Windows SDK and system libraries (Direct3D 11, DirectComposition, Direct2D, DirectWrite, WIC, WinHTTP, UI Automation, and others) and requires no additional third-party packages. The font resource `third_party/unifont/unifont_cjk.hex` is embedded into `pet.exe` as RCDATA at compile time.

## Repository Layout

```text
.
├─ src/                      Application, rendering, gameplay, and skill sources
├─ third_party/
│  └─ unifont/               GNU Unifont 16.0.04 cropped subset (unifont_cjk.hex) and notes
├─ tools/
│  └─ extract_vanilla_data.py  Local data/mc extractor for a user-owned 26.1.jar
├─ LICENSES/                 Full license texts for third-party components
├─ CMakeLists.txt
├─ build.ps1
├─ LICENSE                   License for PET's original code (GPL-3.0)
├─ THIRD_PARTY_NOTICES.md    Third-party component list and license notes
├─ CHANGELOG.md              Release notes and recent changes
└─ README.md
```

Note: `src/miniaudio.h`, `src/miniz.c`, `src/miniz.h`, and `src/stb_vorbis.c` retain their original upstream license comments. All other PET source files have had comments removed.

## Runtime Data and Privacy

- **Asset loading**: the application only reads `versions\26.1\26.1.jar` and `assets` from the `.minecraft` folder you select. It does not write to the game directory and does not bundle or redistribute any Minecraft assets. The vanilla recipe, block loot table, and tag JSON files required by survival gameplay are generated locally into `data\mc` from your own jar by `tools/extract_vanilla_data.py` and are ignored by Git.
- **Local configuration and saves**: stored under `%APPDATA%\WinCraft\`, including per-pet `pets\<id>\config.ini`, chat persona, memory, history, and world saves. These files are not part of this repository; do not commit your local configuration or saves to Git.
- **Skins and capes**: when a Minecraft ID is entered, the application requests the corresponding player's skin or cape from Mojang public APIs; local OptiFine cape files are also supported.
- **AI and desktop automation**: when chat, autonomous AI, or desktop skills are enabled, relevant conversation content, prompts, and necessary desktop context are sent to the LLM provider you configure. Desktop actions are performed through Windows UI Automation. Aside from this, the project includes no telemetry, analytics, or additional uploads.

## Third-Party Components

| Component | Version | Purpose | License |
| --- | --- | --- | --- |
| miniaudio | v0.11.25 | Audio output | Public Domain (Unlicense) or MIT No Attribution |
| miniz | 3.1.2 | ZIP extraction and Deflate compression | MIT License |
| stb_vorbis | v1.22 | Ogg Vorbis decoding | MIT License or Public Domain (Unlicense) |
| GNU Unifont (cropped subset) | 16.0.04 | Bitmap font rendering | GPL v2+ with font embedding exception, or SIL OFL 1.1 |

For full copyright notices, license texts, and modification details, see [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md) and `LICENSES/`.

## License

- PET's original source code is released under the **GNU General Public License v3.0**; see [`LICENSE`](LICENSE) for the full text.
- Third-party components (miniaudio, miniz, stb_vorbis, GNU Unifont) remain under their respective licenses and are not relicensed by PET's GPL-3.0.
- PET's license covers only PET's original code and does not include or grant any rights to Minecraft, Mojang, or Microsoft code, assets, trademarks, or other intellectual property.

## Legal and Disclaimer

- This project is a personal, non-commercial fan tool and is not affiliated with, approved by, or endorsed by Mojang Studios or Microsoft.
- Using this project requires your own legitimately owned copy of Minecraft: Java Edition 26.1. Neither the repository nor any release package contains the game itself, decompiled source code, textures, models, fonts, sounds, or data tables. The application only reads locally installed game assets at runtime.
- Minecraft and its associated names, trademarks, copyrights, and content belong to Mojang Studios and Microsoft and are governed by the [Minecraft EULA](https://www.minecraft.net/en-us/eula) and [Minecraft Usage Guidelines](https://www.minecraft.net/en-us/usage-guidelines). Use, modify, and distribute this project in compliance with those terms, and do not use it for commercial sale, paid distribution, or to imply official endorsement.
- If you intend to use this project or derivative works commercially, obtain permission from the rights holders and consult qualified legal counsel first.

## Acknowledgements

Thanks to Mojang Studios for creating Minecraft, and to the authors and maintainers of miniaudio, miniz, stb_vorbis, and GNU Unifont.
