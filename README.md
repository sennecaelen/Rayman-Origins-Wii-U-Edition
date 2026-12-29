<p align="center">
  <img src="docs/images/banner.png" alt="Rayman Origins: Wii U Edition" width="840">
</p>

# Rayman Origins: Wii U Edition

<p align="center">
  <a href="#what-works"><img src="https://img.shields.io/badge/Wii%20U-Aroma%20only-009AC7" alt="Wii U, only with Aroma"></a>
  <img src="https://img.shields.io/badge/TV-720p-E8641B" alt="720p on the TV">
  <img src="https://img.shields.io/badge/textures-HD-C2185B" alt="HD textures">
  <a href="#online"><img src="https://img.shields.io/badge/online-2--4%20players-6B4FD6" alt="Online with 2 to 4 players"></a>
  <img src="https://img.shields.io/badge/controllers-GamePad%20%C2%B7%20Pro%20%C2%B7%20Wii%20Remote-2FA35A" alt="GamePad, Pro Controller and Wii Remote">
</p>

<p align="center">
  <img src="https://img.shields.io/badge/Workshop-GameBanana-D9A400?logo=gamebanana&amp;logoColor=white" alt="Workshop with skins from GameBanana">
  <img src="https://img.shields.io/badge/Miiverse-supported-7AB800" alt="Miiverse supported">
  <img src="https://img.shields.io/badge/server-Protarium-3B6EDC" alt="Online server by Protarium">
  <a href="https://github.com/sennecaelen/Rayman-Origins-Wii-U-Edition/releases/latest"><img src="https://img.shields.io/github/v/release/sennecaelen/Rayman-Origins-Wii-U-Edition?label=version&amp;logo=github&amp;color=E8641B" alt="Newest version"></a>
  <a href="https://github.com/sennecaelen/Rayman-Origins-Wii-U-Edition/releases"><img src="https://img.shields.io/github/downloads/sennecaelen/Rayman-Origins-Wii-U-Edition/total?label=downloads&amp;logo=github&amp;color=00A5C0" alt="Downloads"></a>
</p>

<p align="center">
  <a href="#what-works">What works</a> &nbsp;·&nbsp;
  <a href="#online">Online</a> &nbsp;·&nbsp;
  <a href="#the-workshop">Workshop</a> &nbsp;·&nbsp;
  <a href="#make-your-own-copy">Make your own copy</a> &nbsp;·&nbsp;
  <a href="#updating">Updating</a> &nbsp;·&nbsp;
  <a href="#something-goes-wrong">Help</a> &nbsp;·&nbsp;
  <a href="#credits">Credits</a>
</p>

Rayman Origins running natively on the Wii U, with the HD textures and videos from the PC version. It's built on top of
[PeperNuts' Wii U port](https://github.com/PeperNuts/Rayman-Origins-WiiU), which did the hard part of getting the Wii game to run.

> [!IMPORTANT]
> There's no game to download here, so please don't ask for one. You need your own Wii disc and your own PC copy, and the program in
> the release builds the game from those on your PC. The result has the whole game in it, so keep it to yourself.

[I just want to play, where do I start?](#make-your-own-copy)

This is a fan project. It has nothing to do with Ubisoft or Nintendo.

---

![A level on the TV, with the GamePad showing the time, Lums, Electoons and players](docs/images/gamepad-screen.jpg)

## What works

| On the Wii U | | |
|:--|:--|:--|
| **Aroma** | ![works](https://img.shields.io/badge/works-2FA35A) | The game is a `.wuhb` file, only Aroma can start those |
| **Tiramisu** | ![doesn't work](https://img.shields.io/badge/doesn%27t%20work-C2352B) | Put Aroma on the same SD card, you can keep both |

| Your copy of the game | | |
|:--|:--|:--|
| **Wii, Europe** (`SOJP41`) | ![works](https://img.shields.io/badge/works-2FA35A) | |
| **Wii, other regions** | ![doesn't work](https://img.shields.io/badge/doesn%27t%20work-C2352B) | The build program stops and tells you |
| **PC, GOG** | ![works](https://img.shields.io/badge/works-2FA35A) | This is the one I use |
| **PC, Steam** | ![should work](https://img.shields.io/badge/should%20work-D9A400) | Same files as GOG as far as I can see, but I haven't built with it |
| **PC, Ubisoft Connect** | ![not tested](https://img.shields.io/badge/not%20tested-D9A400) | Probably fine |
| **Enhanced Edition (2026)** | ![doesn't work](https://img.shields.io/badge/doesn%27t%20work-C2352B) | You need the PC game from 2012 |

Not sure about your PC version? Look in its `GameData` folder. If `bundle_PC.ipk` (about 2 GB), `intro.bik`, `cine_fin.bik` and
`rolling_demo.bik` are in there, you're good.

If you got it working with Steam or Ubisoft Connect, [let me know](https://github.com/sennecaelen/Rayman-Origins-Wii-U-Edition/issues)!

### What you need

- The Wii version and the PC version of the game. The Wii version is the actual game, the HD textures and videos come from the PC version
- A Wii U with [Aroma](https://aroma.foryour.cafe/) and a FAT32 SD card with 6 GB free
- A PC with Windows 10 or 11 and 16 GB free
- An image of your Wii disc (`.iso`, `.rvz`, `.wbfs`, `.wia`, `.ciso` or `.gcz`). You can dump your own disc on a Wii or Wii U with
  [CleanRip](https://github.com/emukidid/cleanrip)

## What's different from the original port

**Playing together**
- [Online co-op](#online) with friends, public rooms and a leaderboard
- [The Workshop](#the-workshop), with characters and standees from GameBanana
- Achievements and Miiverse

**Picture and sound**
- 720p, with almost 1,800 textures from the PC version. In really busy scenes the resolution drops a bit to keep the game running smoothly
- The 720p intro, title demo and ending from the PC version
- A new main menu and a music page
- Its own icon, boot screen and boot sound

**Controls**
- HD button icons that match your controller, also for the Pro Controller
- A and B work like in other Wii U games, and B also jumps
- Player 1 can use a sideways Wii Remote
- [Your time, Lums and Electoons on the GamePad](#the-gamepad-screen), if you want
- Controls, Players and Language in the pause menu

It also has a faster renderer and a bunch of bug fixes.

## Online

Pick **Online** in the main menu. You can make a room for friends, for everyone, or one that only opens with a code, and choose the
level together. You don't have to set anything up, the game knows the server.

Online only works on the server of [Protarium](https://protarium.online). For your friends list and Miiverse you also need Protarium on
your Wii U: [download it on their GitHub](https://github.com/Protarium-Network/Inkay-GitHub-Release/releases). Without it you can still play with a code.

- Everyone needs the same version of the game. If a room has another version, the game tells you. Then everyone runs `Update.bat`
- Two players is what we tested the most. Three or four works, but see it as experimental
- Your own progress stays as it is, online play has a save of its own
- Your name and your times and scores can be on the leaderboard, which is also a public web page. The game tells you, and you can hide
  your name there

Playing on another server? Put a file `online.txt` in the `rayman` folder on the card, with `server = the.address:4406` in it.

## The Workshop

You find it in the main menu. It shows characters and standees that people made for GameBanana. Pick one and the game downloads it
from GameBanana itself. The characters you got are waiting in the Snoring Tree.

Everything in there belongs to the people who made it. Their names are shown in the game, and none of it is in this repository.
Some mods can't work on the Wii U, we leave those out when we know about them.

## The GamePad screen

The GamePad shows the same picture as the TV, so you can play off-TV. Tap it and pick **GamePad screen** if you'd rather see your
time, Lums, Electoons and players. The game remembers what you picked.

![The GamePad with the level, the time, the Lums, the Electoons and three players](docs/images/gamepad-example.jpg)

*The numbers in this one are made up, just to show everything at once.*

## Make your own copy

You don't have to know how to program. Installing the programs is the most work, and you only do that once.

### Step 1: install the programs

<details>
<summary>Show step 1</summary>

1. Install [Python](https://www.python.org/downloads/) 3.10 or newer. Tick **Add python.exe to PATH** in the first window.
2. Install [devkitPro](https://devkitpro.org/wiki/Getting_Started) with the Windows installer and leave the folder at `C:\devkitPro`. You won't
   see the Wii U in its list, that's normal.
3. Open **MSys2** from the *devkitPro* folder in the Start menu, and run this:

   ```
   pacman -S wiiu-dev
   ```

   Press Enter if it asks which packages you want, then `Y`. Close the window when it's done.

It also needs ffmpeg, ninja, two Python packages (numpy and Pillow) and glslcompiler.rpl, but the build program can get those for you.

</details>

### Step 2: build the game

<details>
<summary>Show step 2</summary>

1. Download `Rayman-Origins-Wii-U-Edition-v2.0.zip` from the
   [latest release](https://github.com/sennecaelen/Rayman-Origins-Wii-U-Edition/releases/latest). Not the one called *Source code*.
2. Extract the whole ZIP. Don't start anything from inside it.
3. Double-click `Build Wii U Edition.bat`. If Windows complains, click *More info* and *Run anyway*.
4. Pick your Wii disc image and your PC version when it asks. If it wants to know about your own pictures, just type `n`: the icon and boot screen are then made from your game.
5. Wait. This takes a few minutes, longer on a slow PC.

It usually finds the PC version by itself. If it doesn't:

- Steam: right-click the game, then *Manage* and *Browse local files*
- GOG: usually `C:\GOG Games\Rayman Origins`
- Ubisoft Connect: usually `C:\Program Files (x86)\Ubisoft\Ubisoft Game Launcher\games\Rayman Origins`

</details>

### Step 3: put it on your Wii U

<details>
<summary>Show step 3</summary>

Put your Wii U's SD card in the PC. When the build is done, it asks if you want the game copied to the card. Say `y`, eject the card,
put it back in the Wii U and start Aroma. The game is in the Wii U Menu.

You can also do it by hand: copy the `wiiu` and `rayman` folders from `build\out\sd` to the root of the card.

</details>

### Updating

Double-click `Update.bat` in the folder where you built the game. It downloads the newest version, builds it with the same choices
as last time and copies it to your card if you want. It only copies what changed, and your saves stay where they are.

<details>
<summary>Coming from v1.1.3 or older, or from the version on the Wii U Menu</summary>

On v1.1.3 or older you don't have `Update.bat` yet, so download the new ZIP one more time and do step 2 and 3 again.

Did you install the game on the Wii U Menu? That version is gone since v1.1.4, because it could lose your saves when you closed the
game. Please switch to the SD card version. Once that works you can delete the installed one in *System Settings*, under
*Data Management*. Your old saves don't come along, sorry.

</details>

### Something goes wrong

<details>
<summary>Show the messages and what to do</summary>

| What you see | What to do |
|---|---|
| *Python 3.10 or newer is needed* | Install Python again and tick **Add python.exe to PATH** |
| *Extract the whole ZIP file to a folder first* | You started it from inside the ZIP |
| *devkitPro is missing, or its Wii U tools are* | Run the `pacman` command from step 1 again |
| *No SD card found* | The card has to be FAT32 and have Aroma's `wiiu` folder on it. Or copy the files by hand |
| *No GameData\bundle_PC.ipk in that folder* | Pick the folder that has `GameData` in it. If the file isn't there, it's another version of the game |
| *this is not Rayman Origins for Wii, Europe* | Your disc is from another region |
| It stops at *Building the program* and shows file names starting with `._` | You extracted the ZIP on a Mac. Copy the ZIP to the PC and extract it there |
| *ninja failed* with *can't open file ...toolsdownload_tool.py* | That was a bug in v1.1.2 and older, get the latest version |
| *The room has another version of the game* | Everyone in the room runs `Update.bat`, so that you all have the newest version |
| *The server does not answer* | Check the internet connection of the Wii U, and try again later |
| The game isn't in the Wii U Menu | Check that Aroma is on and that `wiiu/apps/rayman-origins.wuhb` is on the card |

</details>

Still stuck? [Open an issue](https://github.com/sennecaelen/Rayman-Origins-Wii-U-Edition/issues), paste the text from the window and tell me which PC
version you have. Don't attach any game files.

### Questions

**Can you send me the finished game?** No, it has the whole game in it.

**Can I skip the PC version?** No, the HD textures and videos come from it.

**Mac or Linux?** The build program is Windows only.

**Does it work on Tiramisu?** No, only on Aroma.

**Cemu?** This is made for a real Wii U, I don't support Cemu.

### Building from the command line

<details>
<summary>Show the command</summary>

```
python edition/build_edition.py --disc game.rvz --pc "C:\GOG Games\Rayman Origins" --glslcompiler glslcompiler.rpl
```

You need `glslcompiler.rpl` v0.2.0 from [CafeGLSL](https://github.com/Exzap/CafeGLSL/releases/tag/v0.2.0). With `--pictures FOLDER` you can use your own
`icon.png` (128x128), `tv.png` (1280x720) and `drc.png` (854x480), and `--logo-film FILE.bik` changes the opening logo. `--help` shows the rest.

How the port works is in [`docs/original-port.md`](docs/original-port.md). The stuff this edition adds is in `edition/` and `port/src`.

</details>

## Credits

- **PeperNuts** for the native Wii U port this is built on
- **Katsu** for [**Protarium**](https://protarium.online): the server that online play runs on, the friends list and Miiverse
- rule86ofinternet for the Cloudflare server
- Exzap for [CafeGLSL](https://github.com/Exzap/CafeGLSL), the shader compiler
- The people behind [decomp-toolkit](https://github.com/encounter/decomp-toolkit) and [wut](https://github.com/devkitPro/wut)
- curl, Mbed TLS, zlib and Brotli, for the connection to GameBanana ([licences](port/lib))
- Ubisoft Montpellier for Rayman Origins

Rayman Origins is a trademark of Ubisoft Entertainment.

## Licence

The port is PeperNuts' work.
