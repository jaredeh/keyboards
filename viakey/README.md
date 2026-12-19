# viakey

A native Omarchy app to remap and test a VIA keyboard, without usevia.app. On
the YUNZII AL80 it also controls the little screen.

## Install

```sh
bin/install -y    # build, package and install; leave off -y to be asked first
```

It needs Omarchy (or Arch with Qt 6). `sudo` may ask for your password.

## Set up a keyboard

1. Plug it in with its USB cable and set it to USB mode. Wireless receivers do
   not carry VIA.
2. Get the keyboard's VIA JSON file, the same one usevia.app asks for, then
   drop it on the window or run `viakey import layout.json`. This is needed once.
3. Open viakey (`Super + Space`, "viakey").

For the YUNZII AL80, use
[AL80_QMK_V0104-FIX-20250424.json](https://github.com/ArgentStonecutter/keyboards/tree/main/yunzii/al80),
which includes a key the original file leaves out.

## Keymap

Pick a layer (**Base**, **Fn**, ...), click a key, then click what it should do.
Knob turns have their own buttons. The **Any** box takes expressions such as
`LCTL(KC_C)` or `LT(1,KC_SPC)`. Hover over a key to see what it does.

Changes are written to the keyboard at once.

- **▽** (Basic tab) lets the key fall through to the layer underneath.
- **∅** makes the key do nothing.
- `Ctrl+Z` undoes changes made since the app connected.

### Backups

Each time it connects, the keymap is saved to `~/.config/viakey/backups/` if it
changed. To put one back, close the app and run:

```sh
viakey restore ~/.config/viakey/backups/<file>.json
```

## Test

- **Top:** your keyboard. Keys light as you press their switches.
- **Middle:** a full-size keyboard showing what the computer receives. Click a
  key to see which keys and layer send it. Dimmed keys cannot be typed with
  this keymap.
- **Bottom:** special functions (Bluetooth, lighting, screen, launchers) and
  how to reach each one.

Desktop shortcuts are paused while testing, so Print Screen and Super
combinations arrive in the app. Click **Keymap** to get them back.

## Screen (YUNZII AL80)

Put a picture or GIF on the home page, the GIF page, the picture page or the
startup animation, switch pages, and set the clock. No custom firmware needed.

**Stored animations cannot be read back**, so replacing one may be permanent.

| Slot | Size | Frames |
| --- | --- | --- |
| Home page animation | 96 × 64 | 42 |
| GIF page | 96 × 160 | 160 |
| Picture | 96 × 160 | 1 |
| Startup animation | 96 × 160 | 64 |

## Shortcuts

| Key | Action |
| --- | --- |
| `T` | Test keys |
| `0`–`9` | Switch layer (Base is 0) |
| `←` `→` | Move between keys |
| `Ctrl+Z` / `Ctrl+Shift+Z` | Undo, redo |
| `Esc` | Deselect |
| `?` | Shortcuts |
| `Q` | Quit |

The window takes its colours, font and corners from the current Omarchy theme.

## Other keyboards

Import their VIA JSON and add their USB IDs to `pkgbuild/70-viakey.rules`.

## Not done

Macros, VIA's lighting menus, layout options other than the default, and
translations.

## Development

```sh
bin/build    # into build/viakey
bin/test     # runs against a fake keyboard
```

The screen protocol is ported from
[techno1731/yunzii-al80-unlocked](https://github.com/techno1731/yunzii-al80-unlocked)
(MIT).
