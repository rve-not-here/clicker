# Clicker

A small autoclicker for Linux, built for Hyprland and Omarchy. It clicks the
real mouse through `/dev/uinput`, so it works in every application, and it
registers a global shortcut with Hyprland so you can start and stop it without
touching the window.

## Features

- Interval in milliseconds, plus optional random jitter.
- Left, right, or middle button; single or double clicks.
- A click limit, or unlimited clicking.
- A fixed position, re-asserted while clicking so the pointer stays put.
- A bindable global shortcut (any Ctrl/Alt/Super combination).
- Remembers its settings in `~/.config/clicker/config.json`.
- Follows the Omarchy theme and its language setting.
- Command-line control for scripts.

## Install

On Omarchy or another Arch-based system:

```sh
cd pkgbuild
makepkg -si
```

Or from a checkout, without installing:

```sh
./bin/build
./build/clicker
```

Build dependencies: Qt 6 (Base, Declarative, Quick Controls 2) and a C++
compiler. `./bin/test` builds and runs the unit tests offscreen.

### Permission for the virtual mouse

Clicker creates a mouse through `/dev/uinput`. The package installs a udev rule
that grants the active desktop user access:

```
KERNEL=="uinput", SUBSYSTEM=="misc", TAG+="uaccess", OPTIONS+="static_node=uinput"
```

After installing, unplug and replug nothing — just log out and back in, or run
`sudo udevadm control --reload && sudo udevadm trigger`. If the window shows
"Cannot open /dev/uinput", that rule or the `uinput` kernel module is missing.

## Use

Launch Clicker from the app launcher, or run `clicker`. Click **Start**, or
press **Space**. To stop, click **Stop** or press **Space** again.

The default shortcut is **Super+Shift+F9**. To change it, click the Hotkey
field and press a combination that includes Ctrl, Alt, or Super. Clicker checks Hyprland for a conflict first and
tells you what already owns the chord. The binding survives theme changes and
config reloads: Clicker notices when Hyprland drops it and puts it back.

Fixed position moves the pointer to the saved spot before clicking and keeps it
there while clicking runs. Use **Use current** to capture the pointer position.

Keyboard shortcuts in the window:

| Key | Action |
| --- | --- |
| Space | Start or stop |
| Q | Quit |
| ? | Show help |
| Esc | Close help or shortcut capture |

## Command line

```sh
clicker            # open the window (or raise the running one)
clicker --toggle   # start, or stop if already clicking
clicker --start    # start clicking
clicker --stop     # stop clicking
clicker --show     # bring the window back
clicker --status   # print the running instance's state as JSON
```

The control commands work without a display, which makes them handy in a
Hyprland bind, a script, or a status bar:

```sh
clicker --start; sleep 5; clicker --stop
clicker --status   # {"clicking":false,"clicks":0,...}
```

Only one instance runs at a time; a second launch hands its command to the
first over a local socket.

## Notes

- Wayland does not let ordinary applications click, so Clicker writes to
  `/dev/uinput`, the kernel's input injection interface. Nothing runs as root.
- Global shortcuts are a Hyprland feature. On other compositors the window
  still works; only the shortcut and fixed position are unavailable.
- Double click counts as two clicks toward a limit.
- The window is designed for tiling: its content stays at a readable width and
  centers itself in larger tiles.

## Translations

English, Danish, German, Spanish, French, Italian, Dutch, Brazilian Portuguese,
and Swedish. Catalogs live in `src/i18n/` and are compiled into the binary.
The language comes from `~/.config/omarchy/language`, so changing the desktop
language changes Clicker without a restart.

## License

MIT. See [LICENSE](LICENSE).
