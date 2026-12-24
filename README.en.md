[Tiếng Việt](README.md) | **English**

# 9Dragons NX (Nintendo Switch Homebrew Port)

An offline-playable Nintendo Switch homebrew port of the classic martial arts MMORPG **9Dragons (Cửu Long Tranh Bá)** (`9dragons_nx.nro`), paired with a bilingual Vietnamese/English Touch & Joy-Con Save/Server Editor (**9Dragons Admin Tool**, `9d_admin.nro`).

> **Note:** Built with devkitA64 / libnx / deko3d / Android-ARM64 bionic runtime shim (`libil2cpp.so` + `libunity.so` + custom native/IL2CPP hooks). Designed for offline single-player preservation on modded Nintendo Switch hardware.

---

## Key Features

### Game Client (`9dragons_nx.nro`)
- **Full Offline Play**: Local virtual server simulation handling character creation, login, scene transitions, mob spawning/AI/combat, quest progression, skills, alchemy/elixirs, crafting/refining, titles, mailboxes, and events without an external server.
- **Persistent Auto-Save (`saves/`)**: Debounced auto-save on inventory, equipment, skill, mastery, level, quest, fame, title, mail, and storage mutations, plus exit hooks on applet sleep/focus-loss/exit so progress is preserved safely when closing via the HOME menu.
- **Controller-Friendly Action Mapping**: Full analog movement & camera control, quickbar page switching, Khinh Công sprint, Vận Công meditation, inventory/character hotkeys, and context-sensitive `A` action (talk to NPC / pick up drop / attack nearest monster).
- **Accurate HUD & Cooldown Synchronization**:
  - Potion/medicine cooldown countdown synced across all matching bag slots.
  - Active martial-arts skill cooldown sweep and per-skill EXP rate synchronization (`SkillExp.ExpRate`).
  - Blood Point HUD counter (`BloodPointHud`), Fury gauge (`Fury`), `HoaHauDan` item flow, ticket/rename cards (`ChangeTickets`, `RenameCard`), and item-slot tooltip sizing (`GameWindows.TryPearl`).
- **Default High-Quality Graphics & Safe Overclock**: Switches to the native **deko3d Maxwell renderer** (`dkgles3` + offline `shaders.dkpack`, zero Mesa/Nouveau), includes built-in safe Switch overclocking (`CPU 1224 MHz / GPU 460 MHz` handheld, auto-restored on sleep/HOME/exit), and seeds a high-detail 60 FPS preset (`Native` resolution, `Very High` terrain & effects, `4x MSAA`, `60 FPS`, `Reflections`, `Post-FX/Bloom`, `Screen Filter 100`, `Lens Flare`, `Character Shadows`, `New Graphics`, `Grass 69 + Sway`, `Brightness 47`).
- **Protected 3-Second Startup Splash**: Displays an obfuscated built-in startup splash screen for 3 seconds on launch before loading the Unity runtime.

### Admin & Save Editor Tool (`9d_admin.nro`)
- **Bilingual UI (Vietnamese / English)**: Switch anytime via **`R3`** (Right Stick click), tapping `[VI] R3` / `[EN] R3` in the header, or row 0 in the **System** tab; language choice persists in `admin_lang.cfg`.
- **Desktop Save Editor (`9D_SaveEditor_PC.exe`)**: Windows desktop companion opening your `saves/` folder directly, inheriting all Switch Admin Tool features with drag-and-drop support, quality-colored item names, and fast multi-select operations.
- **7 Management Tabs**:
  - **Character (`Char`)**: Create, clone, switch, rename (Unicode), teleport across maps, edit Level, EXP, Gold, Cash (Kim Long), stats, HP/MP, injuries, Blood Points, bag & storage slots.
  - **Titles (`Title`)**: Edit Fame/Infamy tiers, PK Wins/Losses, and browse/grant any of 656 game titles (with **Clan** filter).
  - **Items (`Bag`)**: Inspect Bag, Worn, and Account Storage with complete categories (**Weapon**, **Coat**, **Pants**, **Bracers**, **Boots**, **Accessory**, **Gear Sets** with full set bonuses, **Costumes**, **Manuals**, **Elixirs**, **Gems**, **Potions**, **Quest**, **Materials**, **Bags**), item quality colors & full accessory/costume stats, **Clan (`[-]`)** & **Gender (`[+]`)** filters, and **multi-select batch add/delete**.
  - **Server (`Server`)**: Tune EXP multipliers, skill EXP rate, drop rates, refine rate & break/downgrade protection, level cap, server phase, mob respawn, and boss room timers (`mod_rates.json`).
  - **Admin (`GM`)**: Toggle offline GM Panel, God Mode, Lock HP/MP, Max Damage, No Cooldown, No Elixir Toxicity, Auto Pickup, move speed, time scale, and compose/send system gift mails.
  - **Events (`Event`)**: Enable/disable or customize offline events and rewards.
  - **System (`Sys`)**: Switch UI language, create/restore full `saves/` snapshot backups, view `logs/latest.log`, and toggle `debug.cfg` flags.

---

## Controls & Touch Guide

### 1. In Game (`9dragons_nx.nro`)

| Button / Input | Action |
| :--- | :--- |
| **Left Stick** | Move character |
| **Right Stick** | Rotate camera |
| **`A`** | Smart context action by shortest distance: **Talk to NPC** (when talk bubble is visible) / **Pick up nearest ground drop** / **Basic attack nearest enemy** |
| **`ZL`** | Meditate / Vận Công (`SkillRuntime.VanKhiPress`) |
| **`ZR`** | Toggle Khinh Công (light-body dash) |
| **`L3` (Left Stick Click)** | Previous QuickBar skill page |
| **`R3` (Right Stick Click)** | Next QuickBar skill page |
| **`+` (Plus)** | Toggle Inventory (Bag) window |
| **`-` (Minus)** | Toggle Character Status window |
| **Touchscreen** | Multi-touch (up to 4 fingers) for full HUD, skill slots, potions, quests, map, shops, and NPC dialogs |

### 2. In Admin Tool (`9d_admin.nro`)

| Button / Input | Action |
| :--- | :--- |
| **`L` / `R`** | Switch between the 7 main tabs (Char, Title, Bag, Server, GM, Event, Sys) |
| **`D-Pad Up / Down`** | Navigate rows (`ZL` / `ZR` fast page-scroll inside Item/Title pickers) |
| **`D-Pad Left / Right`** | Decrease / increase value (hold **`ZR`** for **`×10`** step) |
| **`A`** | Edit field / open on-screen keyboard / confirm / open details |
| **`B`** | Back / close active modal |
| **`X`** | Add item/event/mail / open Item or Title catalog / keyword search inside pickers |
| **`Y`** | Switch sub-tabs (Bag ↔ Worn ↔ Storage; Fame ↔ Titles; GM ↔ Mailbox) or quick action (apply VIP Pack on Char tab, reset search filter) |
| **`-` / `+`** (inside Item/Title pickers) | Cycle **Clan** filter (`-`, or `L`/`R` in Title Picker) and **Gender** filter (`+` in Item Picker); touch filter pills also supported |
| **`ZL`** | Open Character Manager modal (`A` Select, `X` Create New, `Y` Clone, `-` Delete) |
| **`R3` (Right Stick Click)** or tap **`[VI] R3` / `[EN] R3`** | Toggle UI language **Vietnamese ↔ English** (persists to `admin_lang.cfg`) |
| **`+` (Plus)** | Save all pending changes to SD card (`saves/`) |
| **`-` (Minus)** | Exit Admin Tool (or delete selected character in Character Manager) |
| **Touchscreen** | Tap rows/header/footer buttons, drag to scroll lists, or drag the right-side scrollbar |

---

## Changelog — v1.0.9

### Game Client (`9dragons_nx.nro` — NACP `1.0.9`)
- **Native `deko3d` Maxwell Renderer (`dkgles3`) Promoted to Main**: Replaces `switch-mesa` with native `deko3d` + offline `shaders.dkpack` (zero Mesa/Nouveau symbols) for significantly higher FPS and stability.
- **Built-in Safe Switch Overclock (`clkrst`)**: Automatically boosts **CPU `1224 MHz` / GPU `460 MHz`** (preserves Docked GPU `768 MHz`), cleanly restoring original clocks on focus loss / sleep / HOME / exit.
- **New Default Graphics Preset (60 FPS High Quality)**: `Native` resolution, `Very High` terrain & effects, `4x MSAA`, `60 FPS`, `Reflections`, `Post-FX/Bloom`, `Screen Filter 100 (k 0.750)`, `Lens Flare`, `Character Shadows`, `New Graphics`, `Grass 69 (80 m) + Sway`, `Brightness 47 (gamma 1.21)`.
- **Complete `deko3d` Visual Fixes**: Eliminated Switch-only 4×8 green warp flicker (via patched `uam` shader compiler disabling experimental dual-issue), fixed terrain texture splatting (e.g., Thạch Gia Trang), and expanded the FBO table to `1024` slots to fix corrupted black striped/blocky character & mob shadows in dense 200+ mob maps.
- **Clean Release Build**: Removed temporary one-shot diagnostic trace logs (`GF#0`, `TF#0`, `FRAME`, `UP`).

> **Upgrade Note (from v1.0.7 / v1.0.8):** v1.0.9 **requires both** `9dragons_nx.nro` and `shaders.dkpack` from `base.zip` or `update_from_v1.0.7_v1.0.8.zip`.

---

## Changelog — v1.0.8

### Game Client (`9dragons_nx.nro` — keeps NACP `1.0.7`)
- **Fixed Blacksmith NPC Refinement (*Mạc Thái Lan*, etc.)**: Resolved *"No server connection."* errors for **Weapon Refinement**, **Clothes Refinement**, and **Seal Option Expand / Reroll** — all three now work offline with full gauge animations, effects, and autosave.
- **Fixed Bá Vương Động Floor 3 → Floor 4 Stair Trap**: Passing through the Floor 3 gate now places the character safely on the open corridor floor at the base of the Floor 4 stairs instead of getting trapped underneath the staircase.
- **Fixed Minimap Boss Icons (Bá Vương Động & Other Maps)**: Filtered out false red Boss icons caused by shadow mini-bosses and unspawned multi-point spawners while preserving genuine World and Field Bosses (such as Floor 4 *Vệ Tướng Quân* and major field bosses).
- **Fixed Intermittent Black Screen on Launch**: Increased thread-stack headroom on startup to eliminate occasional frame-0 black-screen hangs and crashes when pressing HOME.

---

## Changelog — v1.0.7

### Game Client (`9dragons_nx.nro`)
- **Offline 3D Pet System (44 Pets)**: Summon up to **3 Pets at once** (`L` or **Linh Thú** menu), including **4 exclusive Tuyệt Thế Pets**, with target-attack & auto-loot toggles, sizing, leveling (`1–99`), enhancement (`+0..+15`), direct stat bonuses, and **6 Guardian Skills** with 30-minute buff icons. Pet & Wardrobe consumables now drop from mobs/bosses and are sold in gold NPC shops.
- **9Dragons Awaken Gear, Weapons & Skills**: Added **20 Awaken Costumes**, **20 Awaken Weapons**, **20 Dark Soul & Eclipse Weapons** (authentic PC icons), **10 rank-12 weapon skills**, **2 AoE ultimates**, *Vô Ảnh Hưởng Tiễn* Lightfoot, and weapon refinement up to **`+25` (`+20+5`)** with new `+21..+25` glow effects.
- **202 High-Tier Clan Skills & Special Skills**: Unlocked full high-tier skill trees across all 6 clans at Clan Master NPCs, plus **9 special weapon skills**, **11 Jianghu ultimates**, and their skill books.
- **Costume Auras & Offline Wardrobe**: Added **15 aura sets** for **168+ costumes**, unlocked the offline **Wardrobe (Đồ Giám)**, and added skill rank (`1–12`) badges on the QuickBar.
- **Bug Fixes (vs v1.0.6)**: Fixed false boss icons on the map; fixed Switch **`A`** reverting to basic attack with an active combo skill; fixed crashes on **Dragon Chest** and elixirs with *No Elixir Toxicity* enabled; fixed weapons above `+20` losing glow/skills, **Bloom Filter** resetting on restart, and initial combat/Lightfoot stutter; restored 3D models, icons, stats, and weapon animations for **600+ costumes/outfits** (*Hàn Tích, Hoàng Long Y, Hắc Long Y, Diêm La y, Huyết Tiên y...*) and hundreds of older weapons; fixed the **Tu La Ma Hậu Y** ground aura ring appearing oval, floating, and clipping on sloped terrain.
- **Performance**: Rebuilt with LTO + PGO (`render_scale=0.85`) for smoother combat and loading.

### Admin Tool (`9d_admin.nro`) & PC Save Editor (`9D_SaveEditor_PC.exe`)
- Added 2D previews, **(Owned) / (Learned)** tags, multi-item adding, refinement up to **`+25`**, PC Dark Soul/Eclipse icons, 26 new skill books, full Awaken stats, **Pets & Wardrobe** items, and direct **Dress Fabric** editing.

---

## Changelog — v1.0.6

### Game Client (`9dragons_nx.nro` — keeps NACP `1.0.5`)
- **New Map — Kunlun Mountain / Côn Lôn Sơn (`ConLon_Play`)**: Completed terrain, monsters, bosses, NPCs (names, titles, role icons, shops, dialogues), and 4 courier teleport points (*Đông Đạo Thiên Đường*, *Thăng Thiên Đường Môn*, *Dược Thôn*, *Bến Đò*).
- **Crash Fixes & Transition Stability**: Fixed crashes when leaving Kunlun Mountain for another map (such as Viêm Ma Sơn); added unified scene-loading memory management and `DestroyWorld` safety guard for smoother map transitions.
- **Bá Vương Động Courier Teleport Fix**: Fixed *"Di chuyển tiêu cục thất bại."* when teleporting via village ticket to Bá Vương Động (Floor 3 and Bá Vương Quyết entrance).

### Admin Tool (`9d_admin.nro`) & PC Save Editor (`9D_SaveEditor_PC.exe`)
- Added **Kunlun Mountain (`ConLon_Play`)** to the map teleport list and updated the item database.

---

## Changelog — v1.0.5

### Game Client (`9dragons_nx.nro` — NACP `1.0.5`)
- **Heavy-Map Crash Fixes & Lâu Lan Unlocked**: Fixed out-of-memory crashes when loading **North Sea Ice Palace (`BacHai_Play`)** and **Tibet (`TayTang_Play`)**; fixed *"Di chuyển tiêu cục bị thất bại."* so courier teleport works directly to **Lâu Lan (`LauLan_Play`)** with all 5 village/gate destinations.
- **Global FPS Optimization Without Graphics Downgrade**: Added configurable camera far-clip cap defaulting to `150m` (`view_distance=150` in `debug.cfg`, set `0` to restore stock distance) with synchronized atmospheric fog across all maps, noticeably boosting FPS when looking far without lowering near/mid texture or model quality.
- **World Boss Icons on Minimap & Expanded Map**: Added red skull Boss markers on both the minimap and full-screen map matching the mobile client while preserving original Boss respawn timers.
- **Safe Dungeon Exit Recovery & Save Protection**: Quitting or crashing inside a dungeon (`SinhTu_Play`, `DiemVuong_Play`, `NgucBangGia_Play`, `HoangKimThanh_Play`, `KimVuong_Play`, `HacChu_Play`, etc.) automatically returns the character outside the corresponding parent map on next login and discards uncompleted mid-dungeon gold/loot; added an anti-wipe guard protecting bag/gold/quest data.

### Admin Tool (`9d_admin.nro`) & PC Save Editor (`9D_SaveEditor_PC.exe`)
- **Added Lâu Lan (`LauLan_Play`) Teleport**: Added Lâu Lan with default spawn coordinates to both the Switch Admin Tool and PC Save Editor.

### Remaining Maps Status
- **Kunlun Mountain (`ConLon_Play`)**, **East Sacred Hall**, and **West Sacred Hall** currently do not have local map packs available.

---

## Changelog — v1.0.4

### Game Client (`9dragons_nx.nro` — NACP `1.0.4`)
- **Fixed Clan Contribution**: Donating silver/items to your clan now works offline instead of showing *"No server connection."*
- **Fixed Clan Skill Learning**: Characters meeting level requirements can now learn martial-arts skills properly, with skill category labels and required realm/level displayed accurately in the Skill Teach UI.
- **Persistent Fury Percentage**: Fury gauge percentage is now saved and restored properly across game restarts.
- **Fixed Unarmed Saber Bug**: Fixed certain Demon Clan Sabers causing the character to punch bare-handed instead of wielding the equipped weapon.
- **NPC & Ambient Map Audio**: Added NPC healing and weapon-repair SFX, and fixed map ambient sound effects looping endlessly.
- **NPC Dialog Joy-Con Navigation**: Added Left Stick / D-Pad navigation through NPC options (quests, shop, healing, forge/repair, talk, close) with **`A`** to confirm.
- **Expanded Auto-Hunt Radius & Map Pack Support**: Increased auto-combat monster search radius, removed the experimental bot system for better stability/performance, improved scene memory cleanup between transitions, and added support for all 31 local map bundles.

### Admin Tool (`9d_admin.nro`) & PC Save Editor (`9D_SaveEditor_PC.exe`)
- **New Windows PC Save Editor (`9D_SaveEditor_PC.exe`)**: Edit the `saves/` folder directly on PC with bilingual EN/VI support and item **quality-tier colors** on weapon, gear, and costume names.
- **Added Bracers Category & 7 New Item Tabs**: Added **Bracers** alongside **Manuals**, **Elixirs**, **Gems**, **Potions**, **Quest**, **Materials**, and **Bags**.
- **Proper Resonance Gear Sets**: Separated complete matching **Gear Sets** with set resonance bonuses (add whole sets cleanly without mixed pieces).
- **Multi-Select & Full Stat Inspection**: Supports multi-selecting items to batch-add or batch-delete from inventory/storage, displays full stats for Accessories and Costumes, fixes incorrect item icons, and filters out non-functional test items.

### Data Pack — 20 New Maps Added (31 Maps Total)
- **Main / Leveling / Town Maps**: Hangzhou (`Hàng Châu`), Datong (`Đại Đồng`), Liaodong (`Liêu Đông`), Nanchang (`Nam Xương`), Jinan (`Tế Nam`), Ba Wang Cave (`Bá Vương Động`), North Sea Ice Palace (`Bắc Hải Băng Cung`), Tibet (`Tây Tạng`), Loulan (`Lâu Lan`).
- **Dungeon / Boss / Special Maps**: Valley of Hell (`Diêm Vương Cốc`), Black Clan (`Hắc Chu`), Golden King (`Kim Vương`), Golden Castle (`Hoàng Kim Thành`), Ice Prison (`Ngục Băng Giá`), PvP Arena (`Tỷ Võ Trường`), Hangzhou Boss (2 maps), Nanchang Boss (2 maps), Liaodong Boss.

### Known Issues (To Be Fixed in Next Update)
- **North Sea Ice Palace (`BacHai_Play`)** and **Tibet (`TayTang_Play`)** currently **crash** on Switch.
- **Loulan**, **Kunlun Mountain**, **East Sacred Hall**, and **West Sacred Hall** are currently **inaccessible**.
- These remaining map issues will be investigated and fixed in the next update.

---

## Changelog — v1.0.3

### Game Client (`9dragons_nx.nro` — NACP remains `1.0.2`)
- **Fixed Solid White Square NPC Icons on Minimap & Expanded Map**: Protected all `8` runtime `16×16` NPC `Texture2D` assets with `HideFlags.HideAndDontSave` (`61`) so `Resources.UnloadUnusedAssets()` no longer destroys unloaded native textures after scene load; switched to mipmap-free `RGBA32` textures (`Clamp` + `Point`) with `Apply(false, false)`; added lazy native-pointer (`+0x10`) recovery; properly deactivated and `Object.Destroy`ed stale `NpcMiniPin` pool entries inside `nd_reset_mini_npc_pool()` on map expand/collapse; and verified `RawImage.get_texture()` before activating pin `GameObject`s.

---

## Changelog — v1.0.2

### Game Client (`9dragons_nx.nro` — NACP `1.0.2`)
- **Functional NPC Icons on Minimap & Expanded Map**: Generates `8` distinct `16×16` pixel textures (`Blacksmith / Repair`, `Storage`, `Medicine / Clinic`, `Shop`, `Warp / Courier`, `Clan Master`, `Event / Gather`, plus small talk dots when `_miniExpanded` is open) classified via `NpcRoleDatabase.Get(uid)` (with Vietnamese title/displayName fallback) and positioned under `_miniMapRt` via `MiniUV`.
- **Strict Equipped Bag Slots & Full-Bag Warning**: Replaces `PlayerItems.BagCellOpen`, `Inventory.FirstEmpty`, and `Inventory.FreeCells` in-place via `hook_arm64` to match equipped bag pouches (`Worn[23/24/21/22]`, leaving NPC storage intact) and shows *"Túi đồ đã đầy, không còn chỗ trống."* when picking up items with no open slots left; existing non-empty overflow pages remain visible so legacy items can still be moved, sold, or stored without loss.
- **Smooth Fury Drain, Rebalanced Fill Rate & Full 50s Burst Audio**: Prevents combat hits/kills from refilling `Mode 1` while the gauge is draining; rebalances offline Fury gain to `+25` hit dealt / `+20` hit taken / `+80` mob kill (`Max = 10,000`, keeping stock Mobile `Mode 1 = 200s`, `Mode 2 = 50s`); loops `AngerFire01.wav` (`12.50s`) every `12.4s` while `Mode == 2` and `Value > 2400` so burst SFX persists throughout the full `50s`.
- **Lowered HudBuffBar Row Aligned with HP Bar**: Shifts `HudBuffBar.Build` down by `+ scale * 31.0f` (`+10` → `+41`), preventing buff icons from overlapping the player's `[Lv]` readout.
- **Equipment Durability Scaling Fix & Stock Mobile Wear**: Automatically migrates legacy items stuck at `durMax == 100` (from older saves / `9d_admin` v0.1) to their actual `equip_rt` `dm` cap (fixing false full-bar display with low-durability blinking and excessive drain), while keeping stock Mobile v0.3.61 (`1×`) combat wear.

### Admin Tool (`9d_admin.nro` — NACP `0.2`)
- **Respect Unlocked Bag Pages**: `admin_add_item()` checks equipped bags in `worn[23/24/21/22]` and reports full bag instead of overflowing into slots `50..124`.
- **Proper Durability Initialization & Repair**: Spawns new items with `durCur = 0, durMax = 0` so the game initializes exact `equip_rt` `dm` values, fixes the Repair action, and displays `(v + 99) / 100` UI durability values.

---

## Changelog — v1.0.1

### Game Client (`9dragons_nx.nro` — NACP `1.0.1`)
- **Combat, Saber & Auto-Combat Audio Fix**: Fixed hits against monsters playing swing-miss air whooshes during both manual combat and Auto-Hunt (especially on Saber / `_b_c_` combos and martial-arts skill cues), synchronized female shout voice lines (`CombatAudio.female`), moved 2D combat SFX onto a dedicated active `AudioSource`, and removed duplicate-suppression clipping so **Khinh Công** sprint audio loops seamlessly.
- **Full Character Select Equipment & Refinement VFX**: Character selection models now display full weapon refinement + extreme glow, armor refinement aura (`Clothes >= +7`), and full equipped set-bonus visual effects.
- **Peace ↔ Combat Stance Transition Animations**: Added proper draw/sheathe stance animations matched by weapon type, clan, and gender when toggling combat mode.
- **Offline NPC Shop Buy / Sell Fix**: Fixed *"No server connection"* error when buying or selling items at NPC shops offline; directly updates inventory, currency, audio cues, and autosave.
- **Vận Công (Meditation) ↔ Khinh Công (Sprint) Mutual Exclusion**: Prevented activating Khinh Công while meditating and vice versa across Joy-Con `ZR`/`ZL`, HUD touch buttons, and QuickBar slots (toggling OFF the active state still works normally).
- **Performance, Map Loading & First-Action Stutter Elimination**: Fixed `ADRP` trampoline relocation restoring `5/5` skill cooldown hooks, upgraded `data_pack.bin` block cache to `128 MB`, replaced single-window read-ahead with a persistent `64 KB` block cache (`512 KB` sequential read-ahead), and added a low-priority background RAM prefetcher for all 14 action bundles (`~320.5 MB`), eliminating first-action ~1.5s freezes and speeding up map loads.
- **Updated Default Graphics Preset (v2)**: Tuned default Switch graphics settings (`Medium` terrain, `Off` MSAA, keeping `High` resolution, `High` effects, `30 FPS`).

### Admin Tool (`9d_admin.nro`)
- **Clan & Gender Filters**: Expanded clan metadata tagging (`994` clan-tagged items across `7,797` entries in `items_vi.tsv`) and added bilingual VI/EN **Clan (`[-]`)** and **Gender (`[+]`)** filter pills in the Item Picker, plus **Clan** filter pills in the Title Picker.

---

## Installation (Release Archives)

Download all archives from the [Releases](../../releases) page (`packs_maps` is split into 2 parts to stay under GitHub Releases' `2 GiB` per-file limit; if you are already on **v1.0.7**, you only need the small `9dragons_nx_v1.0.8_update_from_v1.0.7.zip` patch):
1. `9dragons_nx_v1.0.8_base.zip` — `9dragons_nx.nro`, `9d_admin.nro`, Pet & icon data (`data_pets*`, `data_awaken_icons.bin`), runtime `.so` libraries, fonts, configs, and base `assets/`.
2. `9dragons_nx_v1.0.8_packs_core.zip` — `maps.json` and core game data bundles (UI, characters, skills, `data_fxv4_awaken.bundle`, audio, items, shared assets).
3. `9dragons_nx_v1.0.8_packs_maps_part1.zip` — map bundles Part 1.
4. `9dragons_nx_v1.0.8_packs_maps_part2.zip` — map bundles Part 2 (together with Part 1 providing all **39 map bundles**, including **Kunlun Mountain / Côn Lôn Sơn**).
5. `9dragons_nx_v1.0.8_pc_save_editor.zip` *(optional)* — **9D Save Editor PC** (`9D_SaveEditor_PC.exe`) for editing your `saves/` folder on Windows.

Extract all Switch archives (`base`, `packs_core`, `packs_maps_part1`, `packs_maps_part2`) directly to the root of your Switch microSD card (`sdmc:/`), merging folders when prompted so the final layout is:

```text
sdmc:/
└── switch/
    ├── 9dragons_nx/
    │   ├── 9dragons_nx.nro
    │   ├── debug.cfg
    │   ├── lib*.so
    │   ├── fonts/
    │   └── assets/
    │       ├── bin/
    │       ├── packs/
    │       └── *.json / *.txt
    └── 9d_admin/
        └── 9d_admin.nro
```

Launch **9Dragons NX** or **9Dragons Admin Tool** via the Homebrew Menu (Atmosphère / title override mode recommended for full RAM access).

---

## Building from Source

Requires **devkitPro** (`devkitA64`, `libnx`, `deko3d`, `switch-tools`) under MSYS2 / Linux:

```bash
# Build 9dragons_nx.nro
cd work/game_nx
make -j4

# Build 9d_admin.nro
cd ../savemod_nx
make -j4
```

> Note: `work/game_nx/source/nd_vidcal_lut.inc` is generated locally from a local `startup.png` via `tools/pack_startup_asset.py` and excluded from VCS.

---

## Contributor

- https://github.com/BanhMi93P
