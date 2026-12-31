# CDi3DS

Probably has bugs. Now you can play these two masterpieces in glasses-free 3D. I made this as a joke personal project, so idk if it plays through the whole game.

CDi3DS is a small Philips CD-i emulator for the Nintendo 3DS, made for two games from 1993: *Link: The Faces of Evil* and *Zelda: The Wand of Gamelon*. It shows them in stereo 3D and gives them controls that do what you expect.

**No games and no BIOS are included.** You need your own disc of a game and your own CD-i BIOS. It does not run other CD-i software.

- [What it adds](#what-it-adds)
- [What you need](#what-you-need)
- [Installing](#installing)
- [Controls](#controls)
- [What has been tested](#what-has-been-tested)
- [Building](#building)
- [Troubleshooting](#troubleshooting)
- [Legal](#legal)

## What it adds

- Real depth on the 3D slider: the scenery, the figures and the lettering each lie at their own distance
- New controls: Up goes through doors, B jumps, and you can steer in the air. The original controls are one touch away
- L and R switch between your items, and the touch screen lists them
- L and R jump to the next open place on the map
- You can skip the start-up and go straight to the game's menu

## What you need

- A 3DS that can start homebrew
- A disc image of one or both games as a raw `.bin` file (2352 bytes per sector)
- A CD-i BIOS file, 512 KB
- For sound, your console's DSP firmware at `/3ds/dspfirm.cdc`

Only these versions of the games are known to work. Others are refused.

| File | SHA-1 |
| --- | --- |
| Link: The Faces of Evil (Europe) | `001dddf10baff8603bfd2d52cf39e82c699b402c` |
| Zelda: The Wand of Gamelon (Europe) | `79190b82602650dffc3b05a5d6f0c546a347c7e6` |
| BIOS of the CD-i 220 (`cdi220b.rom`), recommended | `53360a1f21ddac952e95306ced64186a3fc0b93e` |

## Installing

1. Copy `cdi3ds.3dsx` to `/3ds/` on the SD card.
2. Make the folder `/3ds/cdi3ds/`.
3. Copy your files into it: the `.bin` of each game and the BIOS. The BIOS file's name must end in `.rom`. The other names don't matter.
4. Start CDi3DS from the Homebrew Launcher.

**To save space**, you can pack a disc and the BIOS into one file of about 125 MB instead of 600. This needs [Node.js](https://nodejs.org) on a computer:

```bash
node tools/pack.cjs "your disc.bin" "your bios.rom" faces.cdi
node tools/pack.cjs "your other disc.bin" "your bios.rom" gamelon.cdi
```

Put the `.cdi` files into `/3ds/cdi3ds/`. The `.bin` and `.rom` files are then not needed there. A packed file contains your disc and your BIOS, so don't share it.

## Controls

| Button | New controls | Original controls |
| --- | --- | --- |
| Circle Pad, D-Pad | Walk, climb | Move the pointer |
| Up | Go through doors | Jump |
| Down | Crouch | Crouch |
| A, Y | Sword, talk | Button 1 |
| B | Jump | |
| X | Use the item | Button 2 |
| L, R | Next item; on the map, next place | Faster |
| SELECT | All items | |
| START | Pause | Pause |
| START + SELECT | Leave the game | Leave the game |

On the CD-i's own start screen, move the pointer to **PLAY CD-I** and press A.

Save in the game's own menu (X on the map). The games save to the CD-i's battery memory, which is kept as `faces.sav` and `gamelon.sav` in `/3ds/cdi3ds/`.

## What has been tested

CDi3DS starts and runs on an Old 3DS. The detailed tests were done in the Azahar emulator.

Tested in the emulator: the start-up, films, menus, maps, the first levels, doors, entering a shop, saving and loading, a slow SD card, and switching between the two games.

Not played yet: buying items, using ropes, the bosses, and the endings. A different CD-i 220 or 200 BIOS may work, but only the one in the table has been played with on the 3DS side.

## Building

You need Linux or WSL on Windows, and [devkitPro](https://devkitpro.org/wiki/Getting_Started) with the `3ds-dev` group. Then:

```bash
bash build.sh
```

This makes `cdi3ds.3dsx`. If devkitPro is not in `/opt/devkitpro`, set `DEVKITPRO` first.

It was built in Ubuntu (WSL) with devkitARM r68, libctru 2.7.0 and citro3d 1.7.1. `source/pipe.c` relies on how citro3d is laid out inside, so a different citro3d version may need changes there.

| Folder | What is in it |
| --- | --- |
| `source/core` | The CD-i: processor, video, disc drive and sound, plus the new controls and the depth |
| `source` | The 3DS side: loading, sound output, saving, screens |
| `tools` | `pack.cjs` packs discs. `cpu` writes the processor's code, `source/core/m68k.inc` |
| `tests` | Runs the CD-i on a PC without a window and saves pictures. See `tests/run.sh` |

## Troubleshooting

| What you see | What to do |
| --- | --- |
| "This disc version is not known" | Compare your file with the SHA-1 table above |
| "The disc is missing" | The `.bin` must be a raw image. An `.iso` or `.chd` doesn't work |
| "The BIOS file is missing" | It must be exactly 524,288 bytes and end in `.rom` |
| "No sound: 3ds/dspfirm.cdc is missing" | Dump your console's DSP firmware, for example with DSP1 |

## Legal

This is a fan project. It is not affiliated with Nintendo, Philips or Animation Magic. The names of the games are only used to say what it works with.

This repository has no BIOS, disc images, game code, art, music or saves, and gives you no license to any of them.

The code is under the [MIT license](LICENSE).
