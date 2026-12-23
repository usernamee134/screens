# Screens

![Screens running with the default Omarchy theme](docs/screenshot.png)

Visual display layout and monitor manager for Hyprland on Omarchy. Arrange displays on a proportional 2D canvas with magnetic snapping, configure resolution, refresh rate, clean Hyprland scaling (`1/120` logical-pixel divisor rule), rotation, mirroring, VRR, and 10-bit color, test changes live with a 15-second safe-revert timer, and save atomically to `~/.config/hypr/monitors.lua`.

## Features

- **Proportional 2D Canvas**: Drag monitors with magnetic edge and center snapping (hold `Shift` for freehand placement) and visual alignment guides.
- **Live Hotplug**: Listens directly to Hyprland's `.socket2.sock` event stream to refresh connected displays automatically without clobbering unsaved edits.
- **Visual Identify Overlays**: Press `I` to pop up a centered, frameless overlay on each physical screen showing its connector name, model, mode, and scale.
- **Brightness & Night Light**: Adjust per-monitor backlight/DDC-CI brightness (via `omarchy-brightness-display`) and `hyprsunset` color temperature right from the inspector.
- **Hyprland-Clean Scaling**: Presets are computed per resolution using `gcd(width * 120, height * 120)` so logical sizes stay crisp with zero sub-pixel blur.
- **Safe Live Apply**: Applies via `hyprctl eval` with a 15-second countdown; if the display goes blank, doing nothing automatically restores the previous working layout.
- **Surgical Lua Save**: Updates `hl.monitor(...)` rules and `omarchy_gdk_scale` atomically in `~/.config/hypr/monitors.lua` while preserving comments and custom lines.
- **Hardware-Fingerprint Auto-Profiles**: Save named presets in `~/.local/share/screens/profiles.json` and optionally mark them `Auto` so matching monitor sets apply automatically on hotplug.
- **Omarchy Native**: Follows Omarchy's active accent color, Hyprland window rounding, and desktop language (`en`, `ru`, `da`) live.

## Keyboard Shortcuts

| Key | Action |
| --- | --- |
| `Space` | Apply layout live (with 15s revert confirmation) |
| `Ctrl+S` | Save layout to `~/.config/hypr/monitors.lua` |
| `Tab` / `Shift+Tab` | Select next / previous display |
| `Arrow keys` | Nudge selected display by 10 px |
| `Shift+Arrow keys` | Nudge selected display by 1 px |
| `Ctrl+Z` / `Ctrl+Shift+Z` | Undo / Redo |
| `R` | Refresh displays from Hyprland |
| `I` | Identify active displays |
| `L` | Preview generated `monitors.lua` |
| `Enter` / `Esc` | Keep or revert pending live layout |
| `?` | Toggle shortcut overlay |
| `Q` | Quit (prompts if changes are unapplied) |

## CLI

```sh
screens                    # Launch GUI
screens --demo             # Launch GUI with sample multi-monitor layout
screens list [--json]      # List connected Hyprland monitors
screens export             # Print merged monitors.lua preview to stdout
```

## Build, Test, Install

```sh
./bin/build                # Compile build/screens with qmake6 + make
./bin/test                 # Run offscreen Qt Test suite
./bin/install              # Build and install Arch package (launcher + icon)
```

## License

MIT — see [LICENSE](LICENSE).
