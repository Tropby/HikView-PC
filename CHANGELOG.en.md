# Changelog

[🇩🇪 Deutsch](CHANGELOG.md) · 🇬🇧 English

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), version numbers follow
[Semantic Versioning](https://semver.org/).

## [Unreleased]

## [0.14.0] – 2026-12-31

### Added

- 1+5 layout: one large and five small cameras, also with <kbd>Ctrl</kbd>+<kbd>6</kbd>.

### Fixed

- The preview in the taskbar shows the whole window instead of a single camera.
- Long camera names no longer push buttons out of the bar at the top.

## [0.13.0] – 2026-12-31

### Added

- The settings show whether there is a new version. The program does not look for it at start.
- Back up devices, scenes and settings to a file and restore them, also on another PC. Passwords are
  included in encrypted form if a passphrase is given.
- Type in a time during playback to jump to it: click the time at the bottom right or press <kbd>T</kbd>.
- Lock the program: after that it can only be used for watching, changes need a password.
- Cameras that report motion are marked in the live view (not yet tried with real devices).
  This can be switched off in the settings.
- Size and place of the window and the width of the device list are kept for the next start.
- Starting the program again brings the existing window to the front instead of opening another one.
- The screen stays on while video can be seen. This can be switched off in the settings.
- In full screen the mouse pointer disappears after three seconds without movement.
- The file properties of `HikViewPC.exe` contain version, product name and copyright.

### Fixed

- The program could crash when it was closed while video was still running.

## [0.12.0] – 2026-12-30

### Added

- View recordings picture by picture, forwards and backwards, with <kbd>,</kbd> and <kbd>.</kbd>. Single
  pictures have the full resolution, also when enlarged and in screenshots.
- Slow motion at ½× and ¼×, without sound.
- Enlarge the picture with the mouse wheel or <kbd>Alt</kbd>+<kbd>+</kbd>, live and in playback. Dragging or
  <kbd>Alt</kbd>+arrow keys move the visible part. The camera does not move.
- Devices that require HTTPS. The certificate is confirmed once; if it changes later, the program warns
  you and sends no login data.

### Fixed

- The arrows for scrolling through many scenes can be seen now.

## [0.11.0] – 2026-12-30

### Added

- Screenshots of the selected camera with <kbd>B</kbd> or of all visible ones with
  <kbd>Shift</kbd>+<kbd>B</kbd>, live and during playback. They are saved in “Pictures\HikView-PC”.

### Fixed

- Fast playback of recordings (2×, 4× and 8×) works now, without sound. So far the recorder was never
  asked for that speed.
- Fast export also from recorders that only hand out whole files. So far these were recorded at normal
  speed.
- The playback time no longer stands still for three seconds at the beginning.
- A maximized window no longer jumps to its normal size for a moment when leaving full screen.

## [0.10.0] – 2026-12-30

### Added

- IP address and ports of a device can be changed, together with its name under “Edit …” (<kbd>F2</kbd>).
  Its cameras keep their place in all scenes.

## [0.9.0] – 2026-12-30

### Added

- Focus of the camera next to the zoom, with <kbd>+</kbd> and <kbd>−</kbd>
- Presets of the camera below the PTZ control, called up with a click or <kbd>P</kbd>. Presets that
  Hikvision uses for commands such as a reboot are not offered.

## [0.8.0] – 2026-12-29

### Added

- PTZ control with zoom at the bottom left for cameras that support it, also through the recorder and
  with the keyboard. It can be hidden in the settings.
- Devices can be named, when adding them or later with <kbd>F2</kbd>. The name is only used in
  HikView-PC; nothing changes on the device.

## [0.7.0] – 2026-12-29

### Added

- Fast export: the period is downloaded from the recorder. If the recorder does not offer that, it is
  recorded at normal speed as before.
- Accent colour can be chosen
- Interface and README in English, language can be chosen in the settings
- `release.cmd` creates a complete release with license texts and the source code of the libraries

### Fixed

- The CPU display occasionally showed nonsensical values

## [0.6.0] – 2026-12-29

### Added

- Playback of up to nine cameras side by side on a common clock
- Export of a period as MP4, named after the camera and the period in ISO 8601

## [0.5.0] – 2026-12-29

### Added

- Playback of the recordings of one camera with a timeline

## [0.4.0] – 2026-12-29

### Added

- Display of CPU, GPU, RAM and the number of streams

## [0.3.0] – 2026-12-29

### Added

- Scenes change without delay, because the cameras stay connected
- LQ or HQ shown next to the camera name
- Program icon

### Changed

- Devices are no longer searched for automatically at the start

## [0.2.0] – 2026-12-29

### Added

- Scenes that can change automatically
- Dark design
- Settings, including starting in full screen

## [0.1.0] – 2026-12-29

### Added

- Live view in a freely arranged grid with up to 16 cameras
- Search for devices via SADP and ONVIF
- Devices and logins are saved, passwords encrypted
- Control by mouse and keyboard
