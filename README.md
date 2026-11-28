# Dum

A co-op dungeon crawler with a classic 2.5D first-person look and tabletop RPG rules.
Explore procedurally generated dungeons, find doors and secrets, keep your torch burning
and your belly full, and fight with weapons and spells. You don't have to aim precisely:
look roughly toward a monster and your character's stats and the dice decide what happens.

- Own software raycaster (no 3D graphics card needed), 640x360 internal resolution scaled to the window
- Classes: Warrior, Priest, Wizard, Rogue, Ranger, each with their own stats, skills, gear and spells
  (the wizard learns 18 spells from level 1 to 30; warriors learn fighting techniques instead)
- Wands and rods anyone can use - the better your device skill, the less often they fail
- Stat-based combat: d20 + skill + stat modifier vs. armor class, weapon dice, crits, sneak attacks
- Monsters with more than damage: poison, stat drain, gold and pack theft (never your last item), light-draining, summoning, breeding, blinking, invisibility, and prowlers that roam the level awake
- Food, light fuel, mana, hit points, leveling, spells, scrolls, potions, sleeping monsters
- Dungeon generator: rooms, caves, corridors, doors (locked and secret), rubble, lit and dark rooms, a distinct look per level (stone, cavern, ruins, wooden halls, dark stone, temple or crypt), rare static floor hazards (poison, shards, gas, lava, fire, ice), hidden lever vaults that close on a timer, visible one-way trapdoors, and special rooms (a monster den, an armoury, a library, a garden, a treasury, a crypt)
- Quests: a chain of boss quests going deeper, plus random per-level tasks
- Co-op multiplayer over UDP (ENet): host from the game or run a dedicated server, give/drop items
- All content in editable text files; all art and sound generated in code and replaceable by PNG/WAV files

## Building (Linux)

```sh
sudo apt install build-essential cmake pkg-config libsdl3-dev libsdl3-image-dev
cmake -S . -B build
cmake --build build -j
./build/dum
```

ENet is included in `third_party/enet`, so you don't need to install it.

The `Makefile` wraps the commands above: `make` builds `dum`, `dum_tool` and
`dum_selftest` in `build/`, `make windows` runs `tools/build-windows.sh`, and
`make clean` removes `build/`.

### Windows

Cross-compile on Linux (tested: the Windows server runs under Wine and Linux clients join it):

```sh
sudo apt install mingw-w64 cmake curl zip
./tools/build-windows.sh
```

This downloads the official SDL3/SDL3_image MinGW packages into `build-win/deps` and produces
`build-win/Dum-windows/` (`dum.exe`, the two SDL DLLs and `data/`) plus `Dum-windows.zip`,
ready to copy to a Windows PC. Building natively on Windows with MSYS2 or Visual Studio
(SDL3 + SDL3_image via vcpkg) uses the same CMake file.

macOS (Homebrew `sdl3 sdl3_image pkg-config`) should build the same way as Linux, but it
hasn't been tested.

## Playing

| Key | Action |
|-----|--------|
| W A S D / arrow keys | move / strafe (arrows Left/Right turn) |
| Mouse | turn |
| Shift | run |
| (walking) | you are guided into doorways and corridors if you walk into the wall beside them, and walking into a closed door opens it |
| Left mouse / Ctrl | attack with your weapon (hold to keep attacking) |
| Right mouse / F | use the selected quick slot (spell, technique, wand or rod) |
| 1-9 | use quick slot 1-9 at once (Options: or only select it) |
| Mouse wheel | select a quick slot |
| B | **spell book**: every spell/technique of your class and your wands and rods. Press 1-9 to put the selected one on that key, Del to take it off, Enter to choose it. New spells and devices go on a free key by themselves |
| E / Space | use: pick up items, open/close doors, pick locks, clear rubble, take stairs (a prompt shows what E will do) |
| Shift+E | use the item at your feet without picking it up: read a scroll, drink a potion, eat, refuel, or wear/wield gear (what you were wearing is left on the floor, a swap). Works with a full pack |
| P | auto-pickup on/off (on by default: walking over items picks them up when your pack has room) |
| I | inventory: W/S, arrow keys or mouse to select (Left/Right switch between the two equipment columns; Down from the bottom of either goes to item a), Enter or double-click to use, eat, wear or wield (the bottom line says what Enter will do), D drop, Shift+D drop one, Del destroy (press twice; for junk you don't want), G give to ally. **To swap equipment**, select a worn slot (e.g. Armor) and press Enter: the pack items that fit it are marked green, pick one with W/S and press Enter. U takes the item off. You have two ring fingers: a new ring goes on the free hand, or pick which ring to replace. Gloves and a cloak have their own slots too, so a cloak is worn *over* your armor |
| C / J | character sheet / quest journal |
| Tab / M | dungeon map |
| H / X | quaff a healing potion / eat something (X picks the food that fits your hunger best; to eat a particular food, select it in the inventory and press Enter) |
| Y | **switch weapon**: ready the best ranged weapon in your pack (one you have ammunition for), or switch back to the best melee weapon. Your old weapon stays in the pack, so you can go sword → bow → sword without opening the inventory |
| T / Enter | chat |
| F1 / F2 | help / hide the key legend |
| Esc | menu (single player pauses) |
| F11 / Alt+Enter | fullscreen |
| F3 | show the frame rate |
| Q | **auto-fight** on/off: attack nearby awake monsters by yourself, turning toward them (casters use their selected attack spell while they have mana) |
| Z | **auto-explore**: walk to unexplored places and items, stops when a new monster appears or you get hurt |
| G | **travel**: a menu of the places you have found — stairs down, stairs up, coloured doors (and whether you have the key), the nearest unopened chest. G or Enter takes the first, 1-9 picks one. With only one place known, G goes straight there |
| R | auto-walk forward on/off |
| V | face the nearest monster |

### Graphics: renderer, resolution, animation

Under **Options**:

- **Renderer: GPU (OpenGL) or CPU.** The GPU renderer draws the 3D view on the graphics card
  at the full window resolution (at 1920x1080 it keeps 60 frames per second on an old AMD
  APU, using half a CPU core). It needs OpenGL 3.3, which every graphics driver from roughly
  the last ten years has, and nothing else to install. The CPU renderer is the original
  software renderer: it works everywhere, but larger views need a fast CPU with many cores.
  If OpenGL can't start, Dum says why and uses the CPU renderer. You can switch any time;
  `--gpu` / `--cpu` on the command line choose for one run.
- **Resolution** (640x360 classic up to 1920x1080): with the CPU renderer, how sharp the 3D
  view is drawn (higher needs more CPU; press F3 to see the frame rate). With the GPU renderer
  the 3D view always uses the whole window, and this only sets how sharp the weapon in your
  hand and the screen effects are. The HUD, screens and menus look the same either way.
- **Textures: pixelated or smooth** (GPU only). Pixelated is the crisp classic look. Smooth
  upscales the art with a pixel-art smoother and filters it.
- **Animation: on or off.** On: monsters walk, flap their wings, slither or wobble, and fall
  over when killed. Other players walk too. Off: still pictures, as in the classic look. You
  can draw your own animation frames, see [docs/ART_AND_SOUND.md](docs/ART_AND_SOUND.md).
- **Dungeon atmosphere.** Walls and floors have quieter, more varied stonework, with faint
  dust, cracks, ash and old stains set into the ground rather than raised like items. Distance
  fog, corner darkening and soft contact shading give depth; torchlight is warm, ambient light
  is cool, and spells tint what they touch. Sprites are shaded slightly towards the light.
  The CPU and GPU renderers use the same lighting maths, so they show the same picture.
- **Window size** sets the window to 960x540 up to 2560x1440. You can also drag the window's
  edges, and Dum remembers the size. F11 switches to fullscreen.

All of these are saved in the settings. `--res WxH` and `--window WxH` on the command line
override them for one run.

### Playing with less precise or less frequent input

Dum is meant to be playable without fast or exact hand movements. Z (explore), G (stairs) and
Q (auto-fight) let you play a whole level with a few key presses. Under **Options** you can
slow the game down (single player), make keyboard turning slower or faster, choose strong aim
assist (a much wider target cone) and let auto-fight turn you toward enemies. Walking into
doors opens them, walking into locked doors picks the lock, walking into rubble digs, and
walking into the wall beside a doorway slides you into it. Single player pauses whenever a
menu or screen is open.

All keys can be changed in the main menu under **Controls**. They're saved in the settings
file. F1 in the game shows your current keys.

## Campaigns, hand-made maps, quests

Under **Adventure** in the main menu you can pick the endless dungeon or a campaign: a series
of levels (hand-made or random) with goals and story texts. The sample campaign is
*The Sunken Crypt*. Make your own with `./build/dum_tool newcampaign <id>` and edit the text
files. Everything is explained in **[docs/CAMPAIGNS.md](docs/CAMPAIGNS.md)**.

## The Abyss (high scores)

Choose **Adventure: The Abyss** in the main menu. It is the endless dungeon, but it starts at
about Easy, and every level down the monsters get another 50% of level 1's health and damage
(level 3 = 2x, level 5 = 3x, level 9 = 5x as strong; to-hit also creeps up) and 20% more of
them (level 6 = 2x as many). That comes on top of the deeper, tougher kinds of monster every
dungeon level brings anyway. XP and gold grow with the strength, so you can keep up for a
while. The Abyss ignores the Difficulty setting in the menu: everyone climbs the same ladder,
so the high scores compare. The Abyss remembers your deepest descent: when the whole party
dies you wake up only two levels above it (never below level 1), keeping your gear—but the
Abyss takes a fifth of the gold you still carry and a tenth of your experience. Runs are
ranked by a score of **deepest level minus two per death**, so a clean climb can beat one
that went a little deeper but died more. The deepest level reached, the number of deaths and
where you first died go on **High scores: The Abyss** in the main menu
(`abyss_scores.txt` next to the saves). Levels don't collapse in The Abyss. The numbers are
in `[difficulty abyss]` in `data/difficulty.txt` (`per_level = 0.5`,
`count_per_level = 0.2`).
A dedicated server runs it with `--campaign abyss`.

## The town, recall and collapsed levels

- Every adventure starts in **town** (level 0): a compact open square with five shops (General
  Store, Armoury, Weaponsmith, Alchemist, Magic Shop), a sign beside each door, and the stairs
  down. Walk into a shop door or press E to trade. Shops sell for the item's value and buy for half (quest treasures: full
  value). They keep a few expensive, shop-only masterworks as a long-term goal for your gold —
  an everburning lantern, fine gloves, a warding mantle, a magic ring. What each shop sells and
  buys is in `data/stores.txt`.
- **Word of Recall** (every class starts with one; General Store and Alchemist sell more):
  read it in the dungeon and after 15-25 s the party is taken to town. Read it in town to go
  straight back down to the deepest level reached. Read another to cancel.
- **Collapsed levels:** from level 5 on, the oldest level collapses every time you reach a new
  depth: at level 5 level 1 collapses, at level 6 level 2 collapses, and so on. The four deepest
  levels stay open (at level 5 the town stairs lead to level 2, at level 6 to level 3, ...).
  An unkilled quest boss on a collapsed level moves down to the first open level. Stairs up from
  the first open level lead straight to town.
- Levels are generated anew on every visit (like Angband), so items left lying around are lost
  when you leave a level.

## Keys, vaults and chests

- **Coloured doors** (red, blue, green, yellow) can't be picked or bashed. From level 2 on,
  a level may have a *vault*: a dead-end room behind such a door. "A door with a coloured
  lock guards a treasure" tells you when there is one. Its key lies somewhere you can reach
  without it. Keys go on your **key ring**: they are always picked up, take no pack slot,
  and show in the inventory title and as small coloured keys next to your gold. Walk into
  the door (or press E) with its key to open it; the key is used up. A coloured door shows
  on the map in its colour, and G can take you there.
- **Chests** stand in rooms, and vaults hold one or two richer ones. Press E in front of
  one to open it: gold and items, nothing at all, or a **trap** (poison needle, gas, fire,
  monsters appearing, an alarm that wakes the whole level, a rune that teleports you away).
  A trapped chest still has its treasure inside. Opening a chest is your chance to spot
  and disarm its trap (class disarm skill, DEX and level count). Walking over a chest never
  opens it.
- **Finding out first:** the *Detect Traps and Treasure* spell (rogues learn it at level 2)
  and scroll (the Alchemist sells it) show every chest nearby on your map: red = trapped,
  grey = empty, gold = treasure. In the 3D view a detected trapped chest glows red, and the
  E prompt says what's inside. A detected trap is much easier to disarm. Classes with a
  good eye (search skill, rogues most of all) may also notice by themselves what's odd about
  a chest they stand next to.
- **Lever vaults:** some levels hide a small treasure vault behind a plain wall. A brass
  **lever** on a nearby wall is always in plain sight: stand in front of it and press E to
  pull it. The wall slides open, but only for a while, so walk over and grab what you can.
  The door stays open at least 15 seconds, longer if the vault is far from the lever. It
  never closes on you while you stand in the doorway or inside the vault, and the lever can
  be pulled again, so you cannot lock yourself out. "Somewhere on this level, a wall lever
  opens a hidden vault" tells you that one exists. Vaults hold one or two richer chests.

## Trapdoors

- Some dungeon levels have a **trapdoor**: a wooden hatch with iron bands and a brass ring,
  set into a room floor. It is always visible, so you can simply walk around it.
- Stepping onto it drops the **whole party** one level down. There is no confirmation and
  no matching way back up: it is a one-way shortcut, not a staircase. You land at the
  up-stairs of the level below.
- "Somewhere on this level, a trapdoor drops to the level below" tells you one exists.
  A seen trapdoor appears on the minimap and in the G travel list, and auto-walk avoids
  trapdoors unless you deliberately travel to one.

## Bows, crossbows, slings and ammo

With **Options → Ammo: used up** (the default), every shot uses ammunition. Each weapon says
what it shoots: **bows shoot arrows, crossbows shoot crossbow bolts, slings shoot sling
pebbles**.

- The loaded ammo sits in the **Quiver** slot (equipment, right column). Load ammo by
  selecting it in your pack and pressing Enter. Ammo of the loaded kind that you pick up
  goes straight into the quiver. Stacks hold up to 99.
- **Ammo has its own stats**, added to the weapon's for each shot: Steel-tipped Arrows
  +2 damage, Fire Arrows +1/+1 and fire damage, Steel Bolts +1/+3, Iron Shot +2... The
  inventory shows them. They never count for melee.
- The HUD shows what's loaded and how many you have: "37 Arrows (+15)" means 37 in the
  quiver and 15 more arrows in your pack. When the quiver runs dry, it reloads from your
  pack by itself (the kind you shot last first). With none left, you are told, and you can
  switch to a melee weapon.
- About half of the shots that miss, and a quarter of those that hit, can be **picked up
  again** where they landed. The Weaponsmith sells bundles, and ammo turns up in the
  dungeon and in chests. Rangers start with 40 arrows.
- **Ammo: unlimited** turns all this off: shots are free and no ammo appears anywhere. In
  co-op the host's setting applies (dedicated server: `--no-ammo`).

## Saving, difficulty, tips

- The game **saves automatically** every minute, on every level change and when you leave.
  **Continue** in the main menu picks up where you left off. Co-op games have their own save:
  when hosting, you can continue the saved dungeon. Friends who rejoin with the same name get
  their character back, and a player who leaves keeps their character and belongings.
- **Difficulty** (main menu): Story, Easy, Normal, Hard or Nightmare (editable in
  `data/difficulty.txt`). It changes monster damage, health, accuracy, alertness and speed,
  how many monsters there are and how soon the tougher kinds appear, how many traps and
  hazards a level holds, hunger and torch burn rate, respawn time, rewards, and whether a
  dead party starts over or gets back up.
  The host's setting applies in co-op. See [docs/BALANCING.md](docs/BALANCING.md).
- **Torches:** spare torches with the same time left stack ("2 x Torch (10:00)"). Use a spare
  torch while holding one to combine them (more fuel, and a bit brighter).
- **Pack order:** the pack is grouped by kind (weapons, armor, lights, ammo, devices, potions,
  scrolls, food, fuel, jewellery). Identical plain weapons, armor and jewellery share one slot
  ("2 x Elven Bow"), so they stay together.
- **Pack full?** Press E on food, a potion or a scroll lying on the floor to eat, drink or read
  it right there (the prompt says so).
- **Rubble** (rocks with a dark gap above them) blocks some passages. Walk into it or press E
  a few times to dig through. Going **up** stairs asks for a second E press.
- Settings and saves are stored in `~/.local/share/dum/dum/` (Linux) or
  `%APPDATA%\dum\dum\` (Windows).

**Auto-aim:** the yellow brackets show which monster your weapon will hit (blue = spell target).
Attacks roll a d20 plus your skill and modifiers against the monster's armor class.

## Co-op

- In the menu choose **Host co-op game**, or run `./build/dum --host`. Others choose
  **Join co-op game** and enter your address, or run `./build/dum --connect <ip>`.
- Dedicated server without a window: `./build/dum --dedicated [--port 27666]`
- The default port is UDP 27666. Over the internet, the host needs to forward that port.
- Anyone who takes the stairs brings the whole party along. Dead players respawn at the up
  staircase after 12 s while someone is still alive. If the whole party dies, a new party
  starts over.
- Kills give full XP to everyone. Drop items with D or hand them over with G (the ally must
  be within 3 steps).
- **Players can leave and come back.** Their character, with everything it carries, waits
  for them. The others play on.
- **The host can leave too.** If friends are still playing when the host leaves the game or
  closes the window, the host's window shows *Still hosting* and keeps the game running for
  them. Enter joins again, and Esc ends the game for everyone. When the last friend leaves,
  the game is saved and the window goes back to the menu. Closing the window a second time
  also ends it.
- **Everyone needs the same data files** (`data/*.txt`: monsters, items, spells, classes,
  shops, difficulty), because the game sends them by number. When you join, your game sends
  a checksum of each file. If any differ from the host's, you can't join, and both of you
  are told which files differ. Then copy the host's files (or agree on a version). Nothing
  but the checksums is sent. Pictures and sounds don't need to match.

## Modding

See **[docs/ART_AND_SOUND.md](docs/ART_AND_SOUND.md)** (replacing pictures and sounds) and
**[docs/BALANCING.md](docs/BALANCING.md)** (all the rules and formulas, how to rebalance).

Everything is in `data/` and read at startup. The game finds `data/` next to the executable
or in its parent directory, so `build/dum` uses the repository's `data/` directly.

- `data/classes.txt`, `items.txt`, `monsters.txt`, `spells.txt`, `stores.txt`: all game
  content. The formats are described at the top of each file. **How to add your own
  monsters, items, spells, classes and shops, with examples: [docs/MODDING.md](docs/MODDING.md).**
  `./build/dum_tool ids` lists every id (and its picture file name), and
  `./build/dum_tool check` finds mistakes in your files.
- **Art:** run `./build/dum --export-art "monster_*" --out art --scale 4` to write the
  generated pictures as big PNG templates to paint over, then put finished ones in
  `data/gfx/` and the game uses them instead of the generated ones. Delete a file to
  get the generated picture back. Wall, floor and door textures must be power-of-two sizes
  (64x64, 128x128...). Sprites can be any size, and transparent pixels are see-through.
  Names: `wall_brick`, `floor_stone`, `monster_goblin`, `monster_goblin_attack`,
  `monster_goblin_walk1`... (walk animation), `monster_goblin_die1`... (death animation),
  `player_wizard`, `item_potion_heal`, `hand_sword` (first-person weapon), `spell_fireball`...
  Draw big if you like: anything over 256 pixels is scaled down when loaded.
  The full guide, with sizes and a step-by-step for your own monster, is in
  [docs/ART_AND_SOUND.md](docs/ART_AND_SOUND.md).
- **Sound:** put `data/sfx/<name>.wav` files in place to replace the synthesized effects:
  swing hit miss shoot cast explode hurt door pickup die levelup growl step stairs crit heal.

## Developer options

```
--continue            continue the saved single player game
--campaign ID         play a campaign from data/campaigns (new games, --host, --dedicated)
--difficulty D        story | easy | normal | hard | nightmare (--host / --single / --dedicated)
--save FILE           dedicated server: save file (default dum-server.sav)
--seed N              fixed dungeon seed
--res WxH             internal resolution (default 640x360)
--gpu / --cpu         renderer for this run
--campaign abyss      start The Abyss (also for --dedicated)
--level N             start at character level N
--class C             class for --single / --host / --connect
--spawn goblin,orc    spawn monsters in front of you (single player / host) [--awake]
--depth N             jump to dungeon level N at start
--give id,id          put items in your pack (ids from data/items.txt)
--auto explore,fight  start auto-explore / travel / auto-fight (for testing)
--screenshot f.png    run headless-capable for --frames N frames, save a screenshot, exit
                      (--turn RAD, --ui inventory|map|character|quests|help,
                      --ui inventory:N selects row N, inventory:N! presses Enter on it)
--export-art [PAT]    write generated art as PNGs (--out DIR --scale N --anim --force)
```

`./build/dum_tool ids` lists ids and picture names, and `./build/dum_tool check` checks
the data files.

`./build/dum_selftest` runs a headless test: it generates hundreds of dungeons and runs a
3-minute game with three bots, one local and two over real UDP.

## Layout

```
src/common   math, RNG, binary serialization
src/game     data loading, map + dungeon generator, shared state/protocol
src/server   authoritative simulation: AI, combat, quests, inventory
src/client   renderers (CPU: renderer.cpp, GPU/OpenGL: gpu.cpp), procedural art, sound, HUD/UI, input/prediction
src/net      ENet + in-process loopback transport
src/tools    dum_tool: generate/check maps and campaigns
data/        game content
docs/        guides: MODDING, ART_AND_SOUND, CAMPAIGNS, BALANCING, INTERNALS (how the code works)
third_party/ ENet (MIT)
```

## Licence

Dum is free software under the **GNU General Public License v3.0** (see `LICENSE`): you may
use, change and share it, and versions you distribute must stay open source under the same
licence. The libraries it uses (ENet, SDL3, SDL3_image and, in the Windows build, the MinGW
runtime) have their own licences, listed in `THIRD_PARTY_NOTICES.md`.
