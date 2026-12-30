# Changelog

## 2026-12-30

### Added

- **Chest block**: a 27-slot container; adjacent chests automatically merge into a 54-slot double chest, with 26.1-style lid animation, open and close sounds, contents dropping when broken, and persistence in session saves.
- **Pet-side chest interface**: `Chest` and `Large Chest` panels with inventory and hotbar slots, click transfer, and Shift quick move; manually right-clicking a chest opens the real interface.
- **26.1-style chest rendering**: world chest body, lid and latch UV model, lid hinge rotation, per-vertex lighting, plus 3D inventory icon, held, and dropped item rendering.
- **Player Mode and Camp gameplay** (independent of pet control): WinCraft Control adds a Camp tab with enter and exit buttons. Left click breaks blocks; right click opens chests or furnaces, or places palette blocks (wallpaper layer first, then foreground; Shift skips interaction to force placement); Esc closes containers or exits. Includes player-side chest and furnace interfaces and a creative palette.
- **Camp needs board**: when a survival pet lacks materials, the panel shows the requirement and the pet calls it out, with full Chinese item names.
- **Minecraft-style message bar**: a bottom-left overlay for pet join and leave events, chat, system notices, and death messages, rendered with Minecraft ASCII and Unifont CJK pixel fonts, configurable and toggleable from WinCraft Control.
- **Sleepiness system**: builds up while awake, recovers while sleeping, and wakes naturally when rested; the control panel shows the sleepiness value.
- **Autonomous AI survival and production**:
  - Threat reaction: interrupt the current activity and flee immediately when a zombie or creeper is seen.
  - Hunger: take ready-made food from world chests or actually craft bread (3 wheat).
  - Sleepiness: find or take a bed, craft a bed when needed (3 red wool + 3 planks), and sleep.
  - Tools and production chain: chop trees, craft a crafting table, wooden pickaxe, stone pickaxe, furnace, cooked food or charcoal, torches, and an iron pickaxe.
  - Idle pickup of nearby dropped items.
  - Ask creative pets for missing materials and post requests on the Camp panel and message bar.
- **Creative pet gifting**: a creative pet walks over and drops items as a gift when asked, raising the relationship value.
- **Humanized AI block interaction**: when crafting, smelting, using, or opening a chest, the pet walks to the block, faces it, waves, opens the real interface, operates the real slots step by step, and closes it. While smelting, it waits by the furnace, reopens the furnace periodically to check progress, and opens it again to collect the finished output.
- New skills `chest_take` (walk to a chest and take items) and `flee` (run from hostile mobs); `craft`, `smelt`, and `use` were reworked.
- **Grid pathfinding**: detours around obstacles, jumps up one-block steps, and switches between foreground and background bands.
- Idle AI standby actions (sitting down and waving at the user) and a slower AI walking pace.
- Food crumb particles while eating.
- **Creative inventory page 6, Food and Materials** (sticks, coal, ingots, food, mob drops, and other survival items 2000-2037); the building page pins the chest, crafting table, furnace, torch, and bed first.
- Chest recipe, block loot table, and other 26.1 data files are added to local extraction (`data/mc` and `bin/data/mc`); release packages still do not ship Minecraft data files.
- Control panel additions: sleepiness in pet status, MC message bar toggle, and Player Mode button.

### Changed

- AI-tended furnaces run at half speed for a more natural, human-like smelting pace.
- Interaction ranges now follow Minecraft 26.1: Survival block 4.5 blocks and entity 3.0 blocks; Creative block 5.0 blocks and entity 5.0 blocks. Mining, placing, container interaction, and AI checks use the same rules.
- Placing a crafting table, furnace, or torch now waves toward a target 1 to 2 blocks away instead of teleporting the block into place.
- Interfaces opened by AI remain visible on the pet window during operation and close automatically when done.
- Sleeping aligns to the bed's facing direction.
- Container state and crafting-grid items are cleaned up and returned when a chest is broken, an interface is closed externally, or a pet dies or is removed.
- When a mining target is broken by another action between frames, the action is treated as complete instead of reporting failure.
- Death messages distinguish fall, starvation, zombie, and creeper deaths and are shown in the message bar.
- Rewrote top-face smooth lighting to fix dark top faces and abrupt lighting changes between blocks.

### Fixed

- Fixed AI block interaction issues where the pet did not approach, did not face the block, did not open the interface, or took items remotely.
- Fixed AI chest retrieval teleporting across the map; the pet must now walk to the chest and open it.
- Fixed pets getting stuck when blocked by obstacles.
- Fixed sleeping direction occasionally reversing and the body hanging off the block.
- Fixed dark and uneven top-face lighting.
- Fixed leftover open-lid or interface state after pet death, chest removal, or external interface closure.
- Fixed missing crumb particles during eating.
- Fixed missing 26.1 interaction range modifiers in Creative mode.

### Upgrade Notes

- **Save compatibility**: session saves now include `ch|` chest rows; older `session.sav` files load correctly with empty chests, and chest contents persist with the save.
- **Configuration**: `config.ini` adds `mcChat` (default `1`, enabled), toggleable from WinCraft Control.
- **Interaction range changes**: Creative block interaction range increases from 4.5 to 5.0 blocks, matching vanilla 26.1; Survival stays at 4.5 blocks (entity interaction is 3.0 in Survival and 5.0 in Creative).
