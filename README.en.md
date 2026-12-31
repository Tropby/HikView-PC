<div align="center">

<img src="resources/HikView-PC.svg" width="96" alt="Program icon">

# HikView-PC

**A pure viewer for Hikvision cameras and recorders on Windows**

![Windows 10 and 11](https://img.shields.io/badge/Windows-10%20%7C%2011-0078d4)
![C++20](https://img.shields.io/badge/C%2B%2B-20-00599c)
![Qt 6](https://img.shields.io/badge/Qt-6-41cd52)
![libVLC 3](https://img.shields.io/badge/libVLC-3-ff8800)
[![License: MIT](https://img.shields.io/badge/License-MIT-d3202b)](LICENSE)

[🇩🇪 Deutsch](README.md) · 🇬🇧 English

</div>

![Live view with nine cameras in the light design](docs/live-en.png)

> [!IMPORTANT]
> HikView-PC does **not** change any settings on cameras or recorders. It can move PTZ
> cameras while you operate the controls; other than that it only watches.

> [!NOTE]
> 🤖 This software was created with AI (Claude by Anthropic).

## ✨ Features

- 🔍 **Find devices** on the network via SADP and ONVIF, or add them by IP address, and name them
- 🎥 **Live view** with up to 16 cameras, arranged by drag and drop
- 🕹️ **PTZ**: pan, tilt and zoom cameras that support it, focus, call up presets
- 🏃 **Motion** marked in the live view, can be switched off
- 🎬 **Scenes** saved as tabs and shown one after the other automatically
- ⏪ **Playback** from the recorder, up to nine cameras on a common clock
- 🔎 **Enlarge the picture** with the mouse wheel, live and in playback
- 🎞️ **Single pictures and slow motion** in playback, forwards and backwards
- 💾 **Export** of a period as MP4, with no loss of picture quality
- 🔒 **Lock**: watching only, changes need a password
- 🎨 **Light or dark** with an accent colour of your choice
- 🌍 **English and German**
- ⌨️ **Mouse and keyboard**: everything important works with both
- 📊 **Load** of CPU, GPU and RAM always in view

## 📸 Pictures

![Playback of four cameras with timeline and export in the dark design](docs/playback-en.png)

<div align="center">

<img src="docs/settings-en.png" width="420" alt="Settings with design, accent colour and language">

</div>

The camera pictures are drawn examples.

## 🚀 Getting started

1. Click **Search**. Devices that were found appear under “Found on the network”.
2. Double-click the device and log in. It then appears under “My devices”.
3. Drag cameras from the list into the grid. Done.

Everything is there again at the next start. Cameras whose password is saved start by themselves.

> [!TIP]
> A separate account on the device that may only use live view and playback is recommended.

> [!WARNING]
> Stream encryption must be turned off on the device, otherwise the picture stays black.

## 📖 Usage

<details>
<summary><b>🔍 Adding devices</b></summary>

The program never searches by itself. If a device got a new IP address, clicking “Search” once is
enough. If nothing is found, the Windows firewall is usually blocking the replies. With “Add” a device
can also be entered by IP address and ports.

If the account may not read the channel list of a recorder, only channel 1 appears. The number of
channels can then be set by right-clicking the device.

If a device redirects to HTTPS, the program follows by itself. If it no longer accepts HTTP at all, tick
“Log in via HTTPS” or enter an address with `https://`. The first time, the program shows the
fingerprint of the certificate and asks whether to trust the device. If the certificate changes later,
it warns you and sends no login data. The video itself still comes unencrypted via RTSP.

</details>

<details>
<summary><b>🎥 Placing cameras in the tiles</b></summary>

- Drag a camera from the list onto a tile. Dragging one tile onto another swaps them.
- Right-click a tile, “Choose camera”.
- Click a tile, then double-click the camera in the list.
- Right-click a device, “Put all channels into the grid”.

Small tiles show the substream, large ones the main stream. Next to the camera name you see which one
is running: **LQ** (substream) or **HQ** (main stream). Only the selected tile can be heard.

The mouse wheel enlarges a part of the picture up to eight times, dragging moves it. This works in every
tile, live and in playback, and does not move the camera. The main stream shows more detail. While
paused, the still picture only has the resolution of the screen; <kbd>,</kbd> or <kbd>.</kbd> fetches the
single picture in full resolution. Scenes do not change automatically meanwhile.

Screenshots are saved in “Pictures\HikView-PC”. Live, the camera sends the picture in full resolution;
during playback it is as large as on the screen. If the picture is enlarged, the screenshot shows the
visible part in playback and the whole picture live.

</details>

<details>
<summary><b>🎬 Scenes</b></summary>

A scene is a grid with its cameras. The tabs above the grid switch between scenes, “+” creates a new
one. Double-click renames, dragging changes the order, right-click offers duplicating and deleting.

With “Cycle every” ticked, all scenes are shown one after the other, each for the number of seconds
set beside it (5 to 3600), in full screen as well. Cycling waits while a single camera is enlarged or
a menu or dialog is open.

The cameras of the other scenes stay connected in the background, so that switching takes no time.
This applies to up to 32 streams in total and costs network traffic, computing power and about 55 MB
of memory per stream. It can be turned off in the settings.

</details>

<details>
<summary><b>⏪ Playback</b></summary>

“Playback” in the bar at the top shows the recordings of the selected camera, “Live” leads back.
Double-click another camera in the list to change to it. The time stays the same when you change the
camera or the day.

The timeline shows one day: blue is continuous recording, orange was triggered by motion or an alarm.
A click jumps to that point, the mouse wheel zooms, dragging moves the visible part. Gaps are skipped.
All times are those of the recorder's own clock.

The time at the bottom right can be clicked and overwritten, for example with `14:35`, `14:35:20` or just
`1435`. <kbd>Enter</kbd> jumps there on the chosen day, <kbd>Esc</kbd> cancels.

With 2×2 and 3×3 several cameras play side by side on a common clock. New tiles are filled with the
cameras of the live view; they are placed and swapped in the same way. The timeline shows the
recordings of the selected tile in full colour and those of the others in pale. The pictures can be
about one second apart.

<kbd>,</kbd> and <kbd>.</kbd> go back and forward picture by picture. The first time, the program loads
the pictures around that point; after that there is no waiting. Single pictures have the full resolution,
also when enlarged and in screenshots. With several cameras this applies to the selected tile, the others
stand still. Slow motion is available at ½× and ¼×, without sound.

The account needs the playback permission on the device. For fast playback (2×, 4×, 8×) the
recorder sends all pictures accordingly faster, which takes more network traffic; there is no sound
then. If the recorder cannot do that, it stays at normal speed. If “Keep the cameras of all scenes connected”
is off, the live pictures are disconnected meanwhile.

</details>

<details>
<summary><b>💾 Export</b></summary>

“Export” shows a period. Start and end can be typed in, dragged on the timeline or set to the current
position with <kbd>I</kbd> and <kbd>O</kbd>. The camera of the selected tile is saved as MP4; the
picture is unchanged, the sound is converted.

The file name consists of the camera name, the date and the period in ISO 8601, with hyphens in place
of the colons that Windows forbids: `Driveway 2026-12-29T17-54-35--17-55-35.mp4`. If there is a gap in
the period, each part gets a file of its own.

The program downloads the period as fast as the network and the recorder allow. If the recorder does
not offer that, it is recorded at normal speed, and the export takes as long as the period. The bottom
left shows which way is in use. Several exports are done one after the other. Some recorders only hand out whole files. Then everything outside the period is thrown away on
arrival; if the period is far back in a large file, it takes a while until there is progress. During
the download about twice the disk space is needed temporarily.

</details>

<details>
<summary><b>🕹️ PTZ</b></summary>

If the selected camera can pan, tilt or zoom, the controls appear at the bottom left above the load as
soon as the live picture is running. The camera moves while the button or key is held. The keys work
when the grid has the focus, also in full screen. The user account needs the permission for PTZ control
on the device.

<kbd>+</kbd> focuses farther, <kbd>−</kbd> nearer. The focus mode of the camera is a setting and stays
as it is: if it is automatic, the camera may change the focus again later.

Below them are the presets, the positions stored in the camera. A click moves the camera there.
<kbd>P</kbd> shows them as a list, also in full screen. The program only calls presets up; it cannot create,
change or delete them. Numbers 33 to 49 and 90 to 105 are left out on purpose: Hikvision uses them for
commands such as rebooting the camera.

Some recorders report all presets as set. The program then shows only those with a name of their own;
“Show all” brings up the others.

Some recorders report fixed cameras as PTZ cameras. In that case the controls can be hidden in the
settings.

</details>

<details>
<summary><b>🏃 Motion in the live view</b></summary>

When a camera reports motion, its tile in the grid gets an orange border and the note “Motion”. Both disappear
about five seconds after the last report. Crossing a line or entering an area counts as well. A camera shown
large has no border and is therefore not marked.

The program only listens for this, through the recorder for cameras connected to one. For anything to arrive,
motion detection has to be switched on in the device with the action “Notify Surveillance Center”, and the user
account needs the permission to receive alarms. Both can only be set in the web interface of the device; this
program does not change them. Marking can be switched off in the settings.

</details>

<details>
<summary><b>⚙️ Settings</b></summary>

- Design: same as Windows, light or dark
- Accent colour: eight to choose from, or your own
- Language: same as Windows, German or English (applies from the next start)
- Start in full screen
- Show device list
- Show controls for PTZ cameras
- Mark motion in the live view
- Cycle through scenes
- Keep the screen on while video can be seen
- Keep the cameras of all scenes connected

The program remembers size and place of the window and the width of the device list when it is closed. It
runs only once: starting it again brings the existing window to the front.

**Back up …** saves devices, scenes and settings to a file, **Restore …** takes them over, also on another
PC. This replaces everything that was there, and the program starts again. Passwords are only included if
you give a passphrase for the backup.

**Lock …** leaves only watching, also after a restart. Live pictures, changing scenes, full screen,
enlarging, sound, screenshots and playback with export still work. The panel on the left only appears in
playback, to choose cameras. PTZ control, grid and choice of cameras in the live view, editing devices and
scenes, and settings are gone until the password is entered through the padlock at
the top right or <kbd>Ctrl</kbd>+<kbd>,</kbd>. It stays valid the next time you lock if the field is left
empty. This protects against accidents and curious hands, not against someone who can change the files of
the program. If the password is forgotten, close the program and delete the line `locked=true` in
`settings.ini`.

At the bottom you see whether there is a new version. The program only looks for it when the settings are
opened: it asks GitHub for the latest version and sends nothing about devices or settings. Nothing is
downloaded; the link leads to the page of that version.

</details>

<details>
<summary><b>📊 Load</b></summary>

The bottom left shows what the program is using: CPU, GPU, RAM and the number of streams with a
picture. “16 + 3” means 16 visible and 3 in the background. The values of the whole PC appear when you
point at them. As in the Task Manager, CPU and GPU relate to the whole processor.

</details>

## ⌨️ Controls

| Action | Mouse | Keyboard |
| --- | --- | --- |
| Search for devices | Button | <kbd>Ctrl</kbd>+<kbd>F</kbd> |
| Add device | Button | <kbd>Ctrl</kbd>+<kbd>N</kbd> |
| Show or hide the device list | Button | <kbd>G</kbd> |
| Open device or camera | Double-click in the list | Arrow keys, <kbd>Enter</kbd> |
| Change name, IP address and ports of a device | Right-click the device | <kbd>F2</kbd> |
| Remove device, different login | Right-click the device | <kbd>Menu</kbd> |
| Settings | Button | <kbd>Ctrl</kbd>+<kbd>,</kbd> |
| Full screen | Button | <kbd>F</kbd> or <kbd>F11</kbd>, back with <kbd>Esc</kbd> |
| Live and playback | Buttons | <kbd>L</kbd> and <kbd>W</kbd> |

### 🎥 Live view

| Action | Mouse | Keyboard |
| --- | --- | --- |
| Grid 1×1, 2×2, 3×3, 4×4, 1+7, 1+5 | Buttons | <kbd>Ctrl</kbd>+<kbd>1</kbd> to <kbd>6</kbd> |
| Change scene | Tabs | <kbd>Ctrl</kbd>+<kbd>PgUp</kbd>/<kbd>PgDn</kbd> or <kbd>Ctrl</kbd>+<kbd>Tab</kbd> |
| Cycle through scenes | Check box | <kbd>A</kbd> |
| Select tile | Click | Arrow keys |
| Enlarge tile and back | Double-click | <kbd>Enter</kbd>, <kbd>Esc</kbd> |
| Clear tile | Right-click | <kbd>Del</kbd> |
| Previous or next camera in the tile | Buttons | <kbd>PgUp</kbd>, <kbd>PgDn</kbd> |
| Channel of a recorder | Double-click in the list | Digits, also two of them |
| Substream on/off | Button | <kbd>S</kbd> |
| Sound on/off | Button | <kbd>M</kbd> |
| Pan and tilt the camera | Hold the arrows at the bottom left | Hold <kbd>Shift</kbd>+arrow keys |
| Camera zoom | <kbd>+</kbd> and <kbd>−</kbd> at the bottom left | Hold <kbd>+</kbd> or <kbd>−</kbd> |
| Focus | <kbd>+</kbd> and <kbd>−</kbd> at the bottom left | Hold <kbd>Ctrl</kbd>+<kbd>+</kbd> or <kbd>Ctrl</kbd>+<kbd>−</kbd> |
| Call up a preset | Click at the bottom left | <kbd>P</kbd>, arrow keys, <kbd>Enter</kbd> |
| Enlarge the picture, move the visible part | Mouse wheel, drag | <kbd>Alt</kbd>+<kbd>+</kbd>/<kbd>−</kbd>, <kbd>Alt</kbd>+arrow keys |
| Whole picture again | Mouse wheel back | <kbd>Alt</kbd>+<kbd>0</kbd> |
| Screenshot of the selected camera | Button or right-click the tile | <kbd>B</kbd> |
| Screenshot of all visible cameras | Button or right-click the tile | <kbd>Shift</kbd>+<kbd>B</kbd> |
| Reconnect | Right-click the tile | <kbd>F5</kbd> |

### ⏪ Playback

| Action | Mouse | Keyboard |
| --- | --- | --- |
| Play and pause | Button | <kbd>Space</kbd> |
| Forward and back 10 seconds | Buttons | <kbd>←</kbd> <kbd>→</kbd>, one minute with <kbd>Shift</kbd> |
| Back and forward one picture | Buttons | <kbd>,</kbd> and <kbd>.</kbd> |
| Speed, also slow motion | Selection | <kbd>+</kbd> and <kbd>−</kbd> |
| Jump to a time | Click the time | <kbd>T</kbd>, time, <kbd>Enter</kbd> |
| Change day | Buttons, calendar | <kbd>Ctrl</kbd>+<kbd>←</kbd>/<kbd>→</kbd> |
| Select tile | Click | <kbd>Tab</kbd> |
| Enlarge the picture | Mouse wheel, drag | as in the live view |
| Export, start, end | Button | <kbd>E</kbd>, <kbd>I</kbd>, <kbd>O</kbd> |

## 🔐 Stored data

Everything is in `%LOCALAPPDATA%\HikView-PC`:

| File | Content |
| --- | --- |
| `devices.json` | Devices |
| `grid.json` | Scenes |
| `settings.ini` | Settings |

The password is only saved if “Save password” is ticked. It is encrypted with Windows DPAPI and can
only be read with the same Windows account on the same PC.

In a backup, passwords are encrypted with the passphrase you chose (AES-256-GCM, key from PBKDF2).
Addresses, user names and scenes are in it as plain text. After restoring, the previous files are kept
beside the new ones with the ending `.previous`.

## 🛠️ Building

You need Qt 6.10 (MinGW 64-bit) with MinGW 13.1 and Ninja in `C:\Qt`, and CMake 3.25 or later. Other
paths can be set in a `CMakeUserPresets.json` of your own. libVLC is downloaded automatically when you
configure for the first time (about 100 MB).

```powershell
cmake --preset release
cmake --build --preset release
ctest --preset release
```

The program is then at `build\release\bin\HikViewPC.exe`.

<details>
<summary><b>📦 Creating a release</b></summary>

1. Set the version in `CMakeLists.txt` and add a section for it to both changelogs.
2. Double-click `release.cmd`. It builds, tests and packs everything into `build\dist\<version>`.
3. Create a release on GitHub and attach the two ZIPs and `SHA256SUMS.txt` from that folder.
   The text for the description is in `RELEASE_NOTES.md`.

Nothing is uploaded by itself.

</details>

<details>
<summary><b>🌍 Translating</b></summary>

The texts in the source code are German, the English ones are in `translations/hikview_en.ts`. After
changes to the source code this command brings the file up to date; then edit it with Qt Linguist:

```powershell
cmake --build --preset debug --target update_translations
```

</details>

<details>
<summary><b>🐞 Troubleshooting</b></summary>

To print raw data: `QT_LOGGING_RULES=hikview.*.debug=true`. It contains addresses and serial numbers,
but no passwords.

</details>

## 📝 Changes

The [changelog](CHANGELOG.en.md) lists what is new in each version.

## 📄 License

[MIT](LICENSE). For Qt, libVLC and other libraries see
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

This project is not affiliated with Hikvision.
