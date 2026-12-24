# Rayman Origins: Wii U Edition

Rayman Origins, native on Wii U, with the HD textures and films of the PC version. You build it yourself from your own
two copies of the game. Built on [PeperNuts' native Wii U port](https://github.com/PeperNuts/Rayman-Origins-WiiU).

> **There is no game to download here, and please do not ask for one.** This is source code and a build program.
> What it makes contains the game and is for you only: do not share the `.rpx`, `.wuhb`, `.hd` files or the title.

Unofficial fan project, not affiliated with or endorsed by Ubisoft or Nintendo. Rayman Origins is a trademark of
Ubisoft Entertainment.

## What is different from the original port

- Rendered at 1280x720 (the width steps down, to 1024 at the least, when a scene is too heavy), with 1,765 textures
  from the PC version
- The PC version's 720p intro, title demo and ending
- HD button pictures, and a Wii U Pro Controller instead of the Classic Controller
- A and B as on other Wii U games, and B jumps too
- A [screen of its own on the GamePad](#the-gamepad-screen), with the level's time, Lums and Electoons
- *Controls* and *Language* in the pause menu: jump button, button layout, vibration, who plays with which controller,
  and all six languages without leaving the game
- The Wii Remote held sideways works for player 1 too, with pictures of your own controller in the menus
- "Wii U Edition" on the title screen
- A faster renderer, for a steadier frame rate in busy places
- Boot screen, icon and boot sound; the title music starts right away; bug fixes (Resume in the pause menu, colours)

## The GamePad screen

![A level on the TV, with the GamePad showing the time, Lums, Electoons and players](docs/images/gamepad-screen.jpg)

The GamePad starts with the same picture as the TV, so you can play on it alone. To use its own screen, tap the GamePad
and then **GamePad screen**. The game remembers your choice.

| On the screen | What it shows |
|---|---|
| Top | The level, its world and your time |
| Left | Your Lums, and how many you need for each goal |
| Right | The medallion with the Electoons you have in this level. It has 3 or 6 places, as in the game |
| Middle | Who plays, and with which controller |

The Lum looks happy when you pick up a Lum and gets a crown from a Lum King, and an Electoon jumps into its place in the
medallion when you win it.

![The crown, an Electoon on its way to the medallion and three players](docs/images/gamepad-example.jpg)

*An example with made-up numbers, to show it all at once.*

The three buttons at the bottom work by touch: **Game picture** goes back to the TV's picture, **Pause** opens and closes
the pause menu, and **Language** opens the language page.

![Tap the GamePad to get the button for its own screen](docs/images/gamepad-button.jpg)

## Make your own copy

**You need**

- A Wii U with [Aroma](https://aroma.foryour.cafe/)
- Your own **Rayman Origins for Wii, Europe (`SOJP41`)**, as a disc image (`.iso`, `.rvz`, `.wbfs`, ...). You make one from
  your disc with a Wii or Wii U and [CleanRip](https://github.com/emukidid/cleanrip). Other regions do not work.
- Your own **PC version** of Rayman Origins, for the HD textures and films (tested with the GOG version)
- A PC with Windows 10 or 11, 15 GB of free space and [Python](https://www.python.org/downloads/) 3.10 or newer
  (tick *Add python.exe to PATH* when you install it)
- To install it on the Wii U Menu: the common key of your own Wii U. We cannot give it to you.

**Steps**

1. Download `Rayman-Origins-Wii-U-Edition-v1.1.zip` from the
   [latest release](https://github.com/sennecaelen/Rayman-Origins-Wii-U-Edition/releases/latest) and extract it to a folder.
2. Double-click **`Build Wii U Edition.bat`**. Windows may warn about an unknown file: *More info*, *Run anyway*.
3. Answer the questions. It checks what is missing (devkitPro, ffmpeg, ninja), helps you to install that, and asks for your
   disc image, your PC version and what to make.
4. Wait about 5 minutes. The folder with the result opens by itself.

**Installing on the Wii U Menu**

1. Copy the folder in `build\out\install` to the folder `install` on your SD card (FAT32).
2. Start Aroma, open [WUP Installer GX2](https://github.com/xhp-creations/WUP-Installer-GX2) and install it, on USB or on
   the console (5.1 GB).
3. Start it from the Wii U Menu. Aroma must be on. If it does not install, the common key was most likely not right.

**Or from the SD card**: copy the folders `wiiu` and `rayman` from `build\out\sd` to the root of the SD card.

**Coming from v1.0?** Build it again with v1.1. On the SD card, copy `wiiu` and `rayman` over the old ones and let
Windows replace the files; your saves in `rayman/save` stay. An installed title: install the new one over it, without deleting the old one
first, because deleting a title in System Settings can delete its saves too.

An installed title keeps its own saves; it does not see those of the SD card version (`sd:/rayman/save`).

### Without questions

`python edition/build_edition.py --help` shows the same program with options, for example:

```
python edition/build_edition.py --disc game.rvz --pc "C:\GOG Games\Rayman Origins" --glslcompiler glslcompiler.rpl --wup
```

`--pictures FOLDER` takes your own `icon.png` (128x128), `tv.png` (1280x720) and `drc.png` (854x480), and `--logo-film FILE.bik`
another opening logo. `glslcompiler.rpl` is v0.2.0 from [CafeGLSL](https://github.com/Exzap/CafeGLSL/releases/tag/v0.2.0).

## How it works

The port itself, its `port.cfg` options and the layout of this repository: [`docs/original-port.md`](docs/original-port.md).
What this edition adds is in `edition/` (the build program, textures and pictures) and `port/src`.

## Credits

- **PeperNuts**: the native Wii U port this is built on
- [decomp-toolkit](https://github.com/encounter/decomp-toolkit) and [wut](https://github.com/devkitPro/wut)
- Exzap: [CafeGLSL](https://github.com/Exzap/CafeGLSL), the shader compiler
- Maschell: [NUSPacker](https://github.com/Maschell/nuspacker), which showed how an installable title is put together
- Ubisoft Montpellier: Rayman Origins

## Licence

The port is PeperNuts' work.
