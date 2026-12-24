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

You need two versions of the game: the **Wii** version, which is the game itself, and the **PC** version, for the HD
textures and films. The build program puts them together. You do not need to know how to program.

### Which versions work?

| Version | Works? |
|---|---|
| Wii, **Europe** (`SOJP41`) | Yes, and it is the only Wii version that does |
| Wii, USA or another region | No. The program stops and tells you |
| PC, **GOG** | Yes, this is the one we use |
| PC, **Steam** | It should. As far as we can check, it has the same files as the GOG version, but we have not built with it ourselves yet |
| PC, **Ubisoft Connect** | Probably, but not tested. See the check below |
| *Rayman Origins: Enhanced Edition* (2026) | Not supported. You need the original PC game from 2012 |

**Check your PC version:** open the folder of the game and then the folder `GameData`. These four files must be in it:
`bundle_PC.ipk` (about 2 GB), `intro.bik`, `cine_fin.bik` and `rolling_demo.bik`. The game only has to be installed; you
do not have to start it.

Did you build it with the Steam or Ubisoft version? Please [tell us](https://github.com/sennecaelen/Rayman-Origins-Wii-U-Edition/issues) if it worked.

### What else you need

- A Wii U with [Aroma](https://aroma.foryour.cafe/), and an SD card (FAT32) with 5 GB free
- A PC with Windows 10 or 11 and 15 GB of free space
- Your Wii disc as an image (`.iso`, `.rvz`, `.wbfs`, `.wia`, `.ciso` or `.gcz`). You make one from your own disc with a Wii or
  Wii U and [CleanRip](https://github.com/emukidid/cleanrip)

### Step 1: install the programs

You do this only once.

1. **Python** 3.10 or newer, from [python.org](https://www.python.org/downloads/). Tick **Add python.exe to PATH** in the first window
   of the installer.
2. **devkitPro**, with its Wii U tools:
   1. Download the Windows installer from [devkitPro's Getting Started page](https://devkitpro.org/wiki/Getting_Started) and run it. Keep the folder
      `C:\devkitPro`. There is no choice for the Wii U in the list; that is what the next step is for.
   2. Open **MSys2** from the folder *devkitPro* in the Start menu. Type this and press Enter:

      ```
      pacman -S wiiu-dev
      ```

   3. Press Enter if it asks which packages you want (all of them), and then `Y`. Wait until it is done and close the window.

You do not have to look for **ffmpeg**, **ninja** and **glslcompiler.rpl**: the build program offers to get them for you.

### Step 2: build the game

1. Download `Rayman-Origins-Wii-U-Edition-v1.1.3.zip` from the
   [latest release](https://github.com/sennecaelen/Rayman-Origins-Wii-U-Edition/releases/latest). Take that file, not *Source code*.
2. Right-click it and choose **Extract All**. Do not start anything from inside the ZIP file.
3. Double-click **`Build Wii U Edition.bat`**. If Windows shows a warning, choose *More info* and *Run anyway*.
4. Answer the questions:

   | It asks for | What to do |
   |---|---|
   | Your Wii disc | Press Enter and choose your disc image |
   | Your PC version | It often finds the game by itself. If not, press Enter and choose the folder (see below) |
   | What to make | **2**, for the SD card, is the easiest. **1** makes a title for the Wii U Menu and needs a key (see step 3) |
   | Your own pictures | `n`, unless you made your own icon and boot screens |

5. Wait. It took about 5 minutes on our PC, and it can take longer on yours. The folder with the result opens by itself.

**Where is the folder of my PC version?**

- **Steam:** right-click the game in your library, then *Manage* and *Browse local files*
- **GOG:** usually `C:\GOG Games\Rayman Origins`
- **Ubisoft Connect:** usually `C:\Program Files (x86)\Ubisoft\Ubisoft Game Launcher\games\Rayman Origins`

### Step 3: put it on your Wii U

**Choice 2, from the SD card**

1. Copy the folders `wiiu` and `rayman` from `build\out\sd` to the root of the SD card, so not into another folder.
2. Put the card in the Wii U and start Aroma. The game is now in the Wii U Menu.

**Choice 1, installed on the Wii U Menu**

This needs the *common key* of your own Wii U. We cannot give it to you or help you find it online. No key? Use choice 2: it
is the same game.

1. Copy the folder in `build\out\install` to the folder `install` on your SD card.
2. Start Aroma, open [WUP Installer GX2](https://github.com/xhp-creations/WUP-Installer-GX2) and install it, on USB or on
   the console (5.1 GB).
3. Start it from the Wii U Menu. Aroma must be on.

The two keep their saves apart: an installed title does not see those of the SD card version (`sd:/rayman/save`).

**Coming from an older version?** Do you have v1.1.1 or older? Then build it again: the console could freeze when you closed the game. The game itself is the same in v1.1.2 and v1.1.3. On the SD card, copy `wiiu` and `rayman` over the old ones and let
Windows replace the files; your saves in `rayman/save` stay. An installed title: install the new one over it, without
deleting the old one first, because deleting a title in System Settings can delete its saves too.

### Something goes wrong

| What you see | What to do |
|---|---|
| *Python 3.10 or newer is needed* | Install Python again and tick **Add python.exe to PATH** |
| *Extract the whole ZIP file to a folder first* | You started it from inside the ZIP. Extract it first |
| *devkitPro is missing, or its Wii U tools are* | Do step 1.2 again, with the `pacman` command |
| *No GameData\bundle_PC.ipk in that folder* | Choose the folder that has `GameData` in it. Is it there, but without that file? Then it is another version of the game |
| *this is not Rayman Origins for Wii, Europe* | Your disc is from another region |
| It stops at *Building the program*, with file names that start with `._` | You extracted the ZIP on a Mac, which adds hidden files. Copy the ZIP itself to the PC and extract it there |
| *ninja failed*, with *can't open file ...toolsdownload_tool.py* | This was a mistake in v1.1.2 and older. Download the latest version |
| The title does not install | The common key was most likely not right. Build it again, or use choice 2 |
| The game is not in the Wii U Menu | Is Aroma on? Is the file at `wiiu/apps/rayman-origins.wuhb` on the SD card? |

Something else? [Open an issue](https://github.com/sennecaelen/Rayman-Origins-Wii-U-Edition/issues) with the text from the window, and say which PC version you have. Please never
add game files or keys.

### Questions

**Can you send me the finished game?** No. It contains the game, so everyone makes it from their own copies.

**Can I do it without the PC version?** No, the HD textures and films come from it.

**Does it work on a Mac or Linux?** The build program is for Windows only. If you download it on a Mac, extract the ZIP on the PC.

**Does it work in Cemu?** It is made for a real Wii U. We do not support Cemu.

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
