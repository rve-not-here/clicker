# Clicker

A small autoclicker for Linux, built for Hyprland and Omarchy, with X11
support as well. It clicks the real mouse through `/dev/uinput`, so it works
in every application, and it registers global shortcuts with Hyprland on
Wayland or XGrabKey on X11 so you can start and stop it without touching the
window.

## Features

- Interval in milliseconds, plus optional random jitter.
- Left, right, or middle button; single or double clicks.
- A click limit, or unlimited clicking.
- An optional countdown before clicking starts, so you can switch to the
  target window or move the pointer first.
- A fixed position, re-asserted while clicking so the pointer stays put.
- A compact floating window, centered instead of tiled on Hyprland.
- Up to three bindable single-key global shortcuts. Each key is grabbed
  globally, so it takes over that key while Clicker is running.
- Shortcuts fire while Sober/Roblox has focus on Hyprland.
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
compiler. The libX11 development files are optional; when present, Clicker
enables X11 global shortcuts. `./bin/test` builds and runs the unit tests
offscreen.

### Updating

From your Clicker checkout, rebuild and install the newest package:

```sh
cd /path/to/clicker
git pull
cd pkgbuild
makepkg -f
sudo pacman -U "$(ls -t clicker-[0-9]*-x86_64.pkg.tar.zst | head -n1)"
```

Quit Clicker completely and launch it again afterwards; a running process
keeps using the old binary. Check the installed and running versions with:

```sh
pacman -Q clicker
clicker --version
```

`makepkg -si` builds and installs in one step. `sudo` is only needed for the
package installation; Clicker itself runs as your user.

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

Launch Clicker from the app launcher, or run `clicker`. It opens as a small
floating window centered on the screen. Click **Start**, or press **Space**.
To stop, click **Stop** or press **Space** again.

Set **Delay** to a number of seconds to get a countdown before the first
click. The window shows the remaining seconds, and **Cancel** (or **Space**)
stops the countdown. A delay of 0 starts immediately.

Clicker manages up to three single-key global shortcuts in **Custom Key
Bindings**. The default is **F9**. Click **Set Key** and press one key; no
modifiers are required or recorded. **Esc** cancels capture, and the
**Bind Escape instead** button assigns Escape itself. A shortcut takes over
that key in every application while Clicker is running, and the bindings
section warns you. Use **Add Binding** for another slot, **Remove** to delete
one, and **Reset to Default** to restore the default. A key can only be
assigned once, and Clicker reports a duplicate before saving it.

On Hyprland the shortcuts are runtime bindings, and Clicker restores them when
a config reload drops them. On X11 they are root-window key grabs. On other
Wayland compositors Clicker shows **Unavailable**; bind `clicker --toggle` in
the desktop's own shortcut settings instead.

Fixed position moves the pointer to the saved spot before clicking and keeps it
there while clicking runs. Use the crosshair button next to **Position** (hover
it for the tooltip) to capture the current pointer position.

### Sober and Roblox

Sober runs Roblox as a native Wayland window (`org.vinegarhq.Sober`). On
Hyprland, Clicker registers compositor shortcuts, so a bound key fires while
Roblox has focus and does not require the Clicker window to be focused. This
was verified with Z, X, and C while Sober was focused, including fullscreen.

A single-key shortcut is consumed globally: while Clicker runs, Roblox does
not receive that key. That is the tradeoff of binding Z/X/C. Prefer keys such
as F6-F8 if the game uses letter keys. Clicker never grabs mouse buttons or
monitors raw input.

On a native X11 session the same keys are grabbed with XGrabKey. Clicker
deliberately does not claim X11 support under Wayland/XWayland, where such
grabs are not system-wide. Global shortcuts on other Wayland compositors are
reported as unavailable rather than claimed as working.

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
clicker --show     # bring the window back, launching it if needed
clicker --status   # print the running instance's state as JSON
```

The control commands work without a display, which makes them handy in a
Hyprland bind, a script, or a status bar:

```sh
clicker --start; sleep 5; clicker --stop
clicker --status   # {"running":true,"clicking":false,"starting":false,...}
```

Only one instance runs at a time; a second launch hands its command to the
first over a local socket. `--show` opens the window when none is running;
the other control commands need a running instance and exit with an error if
there is none.

## Notes

- Wayland does not let ordinary applications click, so Clicker writes to
  `/dev/uinput`, the kernel's input injection interface. Nothing runs as root.
- Global shortcuts use Hyprland's runtime bindings on Wayland and XGrabKey on
  X11. Other Wayland compositors are reported as unavailable rather than
  pretending a shortcut works; bind `clicker --toggle` in the desktop's
  shortcut settings. Fixed position remains Hyprland-only.
- Double click counts as two clicks toward a limit.
- On Hyprland, Clicker adds a named runtime window rule so the window opens
  floating, centered, and at its compact size. The rule is disabled on exit.
  On X11 the window is a tool window, which most window managers keep floating.
  If the window is made shorter than its content, the page scrolls.

## Translations

English, Danish, German, Spanish, French, Italian, Dutch, Brazilian Portuguese,
and Swedish. Catalogs live in `src/i18n/` and are compiled into the binary.
The language comes from `~/.config/omarchy/language`, so changing the desktop
language changes Clicker without a restart.

## License

MIT. See [LICENSE](LICENSE).
