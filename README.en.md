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
- **Pre-configured Default Graphics**: Optimized Switch preset (`High` resolution, `30 FPS`, `2x` MSAA, bloom, real-time character shadows) seeded automatically on first launch (`prefs.kv`).
- **Protected 3-Second Startup Splash**: Displays an obfuscated built-in startup splash screen for 3 seconds on launch before loading the Unity runtime.

### Admin & Save Editor Tool (`9d_admin.nro`)
- **Bilingual UI (Vietnamese / English)**: Switch anytime via **`R3`** (Right Stick click), tapping `[VI] R3` / `[EN] R3` in the header, or row 0 in the **System** tab; language choice persists in `admin_lang.cfg`.
- **7 Management Tabs**:
  - **Character (`Char`)**: Create, clone, switch, rename (Unicode), teleport across maps, edit Level, EXP, Gold, Cash (Kim Long), stats, HP/MP, injuries, Blood Points, bag & storage slots.
  - **Titles (`Title`)**: Edit Fame/Infamy tiers, PK Wins/Losses, and browse/grant any of 656 game titles.
  - **Items (`Bag`)**: Inspect Bag, Worn, and Account Storage; search the full item catalog (`items_vi.tsv` + embedded icons `icons.bin`) and spawn/refine/socket/delete items.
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
| **`ZL`** | Open Character Manager modal (`A` Select, `X` Create New, `Y` Clone, `-` Delete) |
| **`R3` (Right Stick Click)** or tap **`[VI] R3` / `[EN] R3`** | Toggle UI language **Vietnamese ↔ English** (persists to `admin_lang.cfg`) |
| **`+` (Plus)** | Save all pending changes to SD card (`saves/`) |
| **`-` (Minus)** | Exit Admin Tool (or delete selected character in Character Manager) |
| **Touchscreen** | Tap rows/header/footer buttons, drag to scroll lists, or drag the right-side scrollbar |

---

## Installation (Release Archives)

Download **both** archives from the [Releases](../../releases) page:
1. `9dragons_nx_v1.0.0_base.zip` — `9dragons_nx.nro`, `9d_admin.nro`, runtime `.so` libraries, fonts, configs, and base `assets/`.
2. `9dragons_nx_v1.0.0_packs.zip` — packed game data (`assets/packs/`).

Extract both archives directly to the root of your Switch microSD card (`sdmc:/`), merging folders when prompted so the final layout is:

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
