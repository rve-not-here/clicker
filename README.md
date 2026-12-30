# Clicker

A small Linux automation tool with three independent modes. **Auto Clicker**
clicks the real mouse, **Auto Key** presses configured keys for you, and
**Sequence** runs a list of click/key/wait steps as a small macro. All of them
use `/dev/uinput`, so they work in any application. Auto Clicker can register
global single-key shortcuts with Hyprland on Wayland or XGrabKey on X11; Auto
Key only types while Sober/Roblox is focused.

## Features

- Three exclusive modes: **Auto Clicker**, **Auto Key**, and **Sequence**.
  Only one can run at a time.
- Auto Clicker: interval, random jitter, mouse button, double click, limit,
  countdown delay, and fixed position.
- Auto Key: up to three single keys and a press interval. It presses one key
  per interval, in order, only while Sober/Roblox is focused.
- Sequence: up to 50 steps (click with an optional position, key press, or
  wait), run in order and repeated a set number of times (0 = forever). The
  click limit also applies. Position moves need Hyprland.
- Optional sound and/or desktop notification when automation starts or stops,
  so the Start/Stop shortcut confirms itself from any app.
- Up to three bindable single-key global shortcuts for Auto Clicker. Each key
  is grabbed globally, so it takes over that key while Clicker is running.
- One **Start/Stop** action: the main button (accent **Start**, red **Stop**
  while running) and a customizable global shortcut (F11 by default) toggle
  the selected mode from any app, including while the window is minimized.
  The shortcut is rebound in the pane's Start/Stop Shortcut section.
- A compact floating window, centered instead of tiled on Hyprland.
- Remembers its settings in `~/.config/clicker/config.json`.
- Follows the Omarchy theme and its language setting.
- Command-line control for scripts.

## Install

On Omarchy or another Arch-based system:

```sh
cd pkgbuild
makepkg -si
```

A release package is also attached to each
[GitHub release](https://github.com/rve-not-here/clicker/releases), and an
AUR package recipe lives in `aur/`.

Or from a checkout, without installing:

```sh
./bin/build
./build/clicker
```

Build dependencies: Qt 6 (Base, Declarative, Quick Controls 2, Multimedia)
and a C++ compiler. The libX11 development files are optional; when present, Clicker
enables X11 global shortcuts. `./bin/test` builds and runs the unit tests
offscreen.

### Updating

From the Clicker source directory (the one containing `clicker.pro`):

```sh
git pull
cd pkgbuild
makepkg -si
```

`makepkg -si` builds the current version and asks for your password to install
it. If you already ran `makepkg -f`, that only built the package; install the
file it produced:

```sh
sudo pacman -U clicker-1.2.0-1-x86_64.pkg.tar.zst
```

Quit Clicker completely and launch it again afterwards; a running process
keeps using the old binary. Check the installed and running versions with:

```sh
pacman -Q clicker
clicker --version
```

`sudo` is only needed for the package installation; Clicker itself runs as
your user.

### Permission for virtual input

Clicker creates a virtual mouse and keyboard through `/dev/uinput`. The package
installs a udev rule that grants the active desktop user access:

```
KERNEL=="uinput", SUBSYSTEM=="misc", TAG+="uaccess", OPTIONS+="static_node=uinput"
```

After installing, unplug and replug nothing — just log out and back in, or run
`sudo udevadm control --reload && sudo udevadm trigger`. If the window shows
"Cannot open /dev/uinput", that rule or the `uinput` kernel module is missing.

## Use

Launch Clicker from the app launcher, or run `clicker`. It opens as a compact
floating window centered on the screen: a landscape two-column window,
720×480 by default (control column on the left, the selected mode's settings
on the right). Choose the mode in the left column's switch, then click
**Start** or press **Space** to run it. Click **Stop** or press **Space**
again to stop it. Switching modes stops the previous mode before the other
can start. Everything else — the mode's own settings, the Start/Stop
shortcut, custom bindings, feedback, and profiles — lives in the single
settings pane beside the controls; scroll it when the window is short.

The window can be resized down to 480×380; below 640 px wide the columns stack vertically and the page scrolls.

#### Auto Clicker

Set **Interval** and optional jitter, choose the mouse button, and set a click
limit or leave it unlimited. **Delay** adds a countdown before the first click;
the window shows the remaining seconds, and **Cancel** (or **Space**) stops
the countdown.

The **Start/Stop Shortcut** (in the settings pane) defaults
to **F11** and toggles the selected mode, even when Clicker is minimized. It
can be rebound or disabled, and the key is persisted; a key already used by
another binding is rejected so registrations never collide.

**Custom Key Bindings** manages up to three single-key global shortcuts that
start or stop Auto Clicker. The default is **F9**. Click **Set Key** and press
one key; no modifiers are required or recorded. **Esc** cancels capture, and
**Bind Escape instead** assigns Escape itself. A shortcut takes over that key
in every application while Auto Clicker is running, and the bindings section
warns you. Use **Add Binding** for another slot, **Remove** to delete one, and
**Reset to Default** to restore the default. A key can only be assigned once.

On Hyprland these are runtime bindings, and Clicker restores them when a config
reload drops them. On X11 they are root-window key grabs. On other Wayland
compositors Clicker shows **Unavailable**; bind `clicker --toggle` in the
desktop's own shortcut settings instead.

#### Auto Key

Select **Auto Key**, then use **Add Key** and **Set Key** to configure up to
three single keys. Set the **Interval** between presses. Auto Key presses one
configured key per interval, cycling through the list in order.

Auto Key only runs while the **Sober/Roblox** window is focused. If focus moves
to any other window, key presses stop immediately and the status changes to
**Waiting for Sober**. The custom Auto Clicker shortcuts are paused in Auto Key
mode; the separate Start/Stop shortcut remains available.
Auto Key never grabs mouse buttons or performs invasive input monitoring.

#### Sequence

Select **Sequence**, then use **+** to add steps. Each step is a click (with a
mouse button and an optional position), a key press, or a wait in
milliseconds; steps can be reordered with the up/down arrows. **Repeat** sets
how many times the whole sequence runs (0 = forever, until stopped or bound
by the click limit). Moving the cursor for a positioned click needs Hyprland;
on other sessions the click lands wherever the cursor already is.

Fixed position moves the pointer to the saved spot before clicking and keeps it
there while clicking runs. Use the crosshair button next to **Position** (hover
it for the tooltip) to capture the current pointer position.

### Sober and Roblox

Sober runs Roblox as a native Wayland window (`org.vinegarhq.Sober`). Clicker
watches the active Hyprland window and enables Auto Key only while Sober has
focus, including fullscreen. This was verified with Z, X, and C while Sober
was focused. Auto Key sends keys through a virtual keyboard, so it does not
need to grab those keys across the desktop and does not require the Clicker
window to be focused.

Auto Clicker's global shortcuts also work while Sober is focused because they
are compositor bindings. Those shortcuts are consumed globally, so Roblox does
not receive a bound key while Auto Clicker mode is active. Prefer F6-F8 if the
game uses letter keys.

On a native X11 session Auto Key asks X11 which window has focus. Clicker does
not claim X11 global-shortcut support under Wayland/XWayland, where such grabs
are not system-wide. Auto Key on other Wayland compositors is reported as
unavailable rather than claimed as working.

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
clicker --toggle   # start or stop the selected mode
clicker --start    # start the selected mode
clicker --stop     # stop the selected mode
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
- Auto Clicker's custom global shortcuts use Hyprland's runtime bindings on Wayland
  and XGrabKey on X11. They are paused automatically in Auto Key mode. The
  separate Start/Stop shortcut remains active. Other
  Wayland compositors are reported as unavailable rather than pretending a
  shortcut works; bind `clicker --toggle` in the desktop's shortcut settings.
  Fixed position remains Hyprland-only.
- Auto Key uses a virtual keyboard and Sober focus tracking. It never grabs
  the configured keys globally; when Sober loses focus, it stops pressing.
- Double click counts as two clicks toward a limit.
- On Hyprland, Clicker adds a named runtime window rule so the window opens
  floating, centered, and at its compact size. The rule is disabled on exit.
  On X11 the window is a tool window, which most window managers keep floating.
  If the window is made shorter than its content, the page scrolls.

## Continuous integration

GitHub Actions builds the app and runs the unit tests on every pull request.
A second job posts a single, updated review comment with the result and a few
automated notes (sensitive paths, debug output, missing tests, generated
artifacts). The workflow lives in `.github/workflows/ci.yml`; Dependabot keeps
its actions current.

## Translations

English, Danish, German, Spanish, French, Italian, Dutch, Brazilian Portuguese,
and Swedish. Catalogs live in `src/i18n/` and are compiled into the binary.
The language comes from `~/.config/omarchy/language`, so changing the desktop
language changes Clicker without a restart.

## License

MIT. See [LICENSE](LICENSE).
