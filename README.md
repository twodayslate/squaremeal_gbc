# Square Meal for Game Boy Color

A native Game Boy Color adaptation of Nitrome’s 2007 dungeon game. Stun a monster with a block, face it and swallow it. Eat every monster to clear the room. Food earns 50 points and monsters earn 100.

## Controls

| Control | Action |
| --- | --- |
| D-pad | Move or face a direction |
| A or B | Swallow the block, food or stunned monster directly ahead. Face the target before pressing. With a full mouth, the same button spits. Holding the button repeats the action. |
| Start | Pause or resume |
| A / B in menus | Confirm / go back |

The level selector shows all fifty dungeons in five rows of ten. Blue numbers mark available rooms, a white number marks your selection, and question marks cover locked rooms. Use A to enter or B to return.

The cartridge saves your highest unlocked dungeon, best score and sound settings to battery-backed RAM. To play together, connect two color systems running the same ROM with a Game Boy Color link cable. Choose **2P Link** on both, then **Host** on one and **Join** on the other. Both players enter the host’s highest unlocked dungeon.

## Build

Open `project.gbsproj` in GB Studio 4.3.2 and use **Game → Export As → Export ROM**. With the ModRetro Chromatic plugin, select the extracted project and run **rom_build**. The graphics, soundtrack and all fifty room layouts are bundled in the project. The build needs no network connection once the compiler is installed.

The editor scene is the cartridge entry point. The native game lives under `plugins/squaremeal/engine`. The C sources implement movement, combat, rendering, menus, audio and serial input. To edit a dungeon, change its grid in `data/levels.json` and run `python3 tools/compile_levels.py` with Pillow installed before building.

The level selector’s editable backgrounds are in `data/level_select`. After editing them, run `python3 tools/compile_level_select.py` with NumPy and Pillow to rebuild the GBC tiles, palettes, and unlock patches.

The wall torch sheet in `data/terrain/wall_torches.png` contains four 16 × 16 poses across and seven wall variants down. Each flame pose lasts two ticks of the 25 Hz game clock. The orange glow follows a separate 13-tick cycle. After editing the sheet, run the same level compiler.

## Character artwork

The PNG sheets in `data/sprites` contain both players, the four enemy types, moving blocks and the explosion. Each drawing occupies a 64 × 64 transparent cell. The sheets run eight cells across, with the character’s ground point at (32, 44). Each directional group runs left, right, up, down.

Edit the sheets with the colors in `data/sprites/palettes.json`. Run `python3 tools/compile_sprites.py` with Pillow installed, then rebuild the ROM. The compiler converts the drawings to native 8 × 16 objects and checks each character’s tile budget. Eye, horn and mouth colors share an extra hardware palette. Both player sheets use the original body animation with the score and timer overlays removed. On crowded scanlines, the local player’s face and body receive the first hardware sprite slots.

## Audio

The Sound menu offers **Native** and **Sample** under **Track**. Native is the default. It plays three pitched voices transcribed from Lee Nicklen’s title and dungeon recordings. The wave channel carries the low title bass or the dungeon melody. During a sampled effect the two pulse channels carry the melody and bass. The music clock continues through the effect. The arrangement approximates the original instrumentation, percussion and dynamics.

Sample plays the original recorded mixes through the cartridge’s 16,384 Hz sample player. Its limited amplitude resolution can be audible in quiet passages. Both modes use the original nine gameplay effects and logo sting. Music and effects have independent switches. Turning both off powers down the audio unit.

The build uses the included sample banks and note tables. To regenerate the sample banks, run `python3 tools/compile_audio.py path/to/sounds` on the FFDec MP3 exports with NumPy and FFmpeg installed. For the native score, run `python3 tools/compile_score.py path/to/sounds path/to/nmp.onnx` with FFmpeg, NumPy, SciPy, ONNX Runtime and Spotify Basic Pitch’s ICASSP 2022 ONNX model.

## Original game

Nitrome created *Square Meal*. The original credits name Mat Annal for artwork, Heather Stancliffe for programming and Lee Nicklen for music. This unofficial port uses the original room layouts, graphics and sound as its source material. The bundled MIT notice covers upstream GB Studio project materials. Original game content belongs to its respective rights holders.

[Play the original on Friv](https://www.friv.com/z/games/squaremeal/game.html)

## Platform differences

The GBC shows a scrolling 160 × 144 view of the dungeon. Title and character art use hardware palettes. The Sound menu selects the native arrangement or the sampled recording. Menus and the HUD use gamepad controls, the high score is stored locally, and co-op uses two linked systems. The simulation samples movement and actions at the original 25 Hz. The GBC uses a deterministic random sequence for enemies and redraws fewer animation poses. The camera uses the co-op midpoint and keeps the local player inside the smaller viewing area at maximum separation.

## Gameplay regression checks

Build with the ModRetro Chromatic plugin and enable debug artifacts. In an environment with PyBoy 2.7.0, run the following from the extracted project directory. The script starts a separate emulator, uses an in-memory save, and samples the cartridge at logic-tick boundaries.

```sh
python3 tools/check_gameplay.py build/SquareMeal.gbc build/SquareMeal.gbc.debug/symbols.noi
```

