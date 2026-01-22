# Screen Freeze

A Wayfire compositor plugin that instantly freezes the screen display. Captures the current frame at compositor level and displays it instead of live content - useful for seamless shutdown/logout animations.

## Features

- **Instant freeze** - Captures frame at GPU level, no screenshot file I/O
- **IPC control** - Control via Wayfire's IPC socket
- **Multiple outputs** - Supports freezing individual or all outputs
- **Black screen mode** - Option to display solid black instead of frozen frame

## Requirements

- Wayfire compositor (tested with 0.11.x)
- wlroots 0.19+
- meson build system

## Building

```bash
# Set PKG_CONFIG_PATH to your Wayfire installation
export PKG_CONFIG_PATH=$HOME/.local/wayfire/lib/x86_64-linux-gnu/pkgconfig

meson setup build
cd build
ninja
ninja install
```

The plugin installs to your Wayfire plugin directory (typically `~/.local/wayfire/lib/x86_64-linux-gnu/wayfire/`).

## Usage

### Enable the Plugin

Add `screen-freeze` to your plugins list in `~/.config/wayfire.ini`:

```ini
[core]
plugins = ... screen-freeze ...
```

### IPC Methods

Control the plugin via Wayfire's IPC socket:

| Method | Description |
|--------|-------------|
| `screen-freeze/freeze` | Capture current frame and freeze display |
| `screen-freeze/unfreeze` | Resume live rendering |
| `screen-freeze/black` | Show solid black screen |
| `screen-freeze/status` | Get current state of all outputs |

All methods accept an optional `output` parameter to target a specific output.

### Example with wf-msg

```bash
# Freeze all outputs
wf-msg screen-freeze/freeze

# Freeze specific output
wf-msg screen-freeze/freeze '{"output": "DP-1"}'

# Show black screen (for shutdown)
wf-msg screen-freeze/black

# Resume normal display
wf-msg screen-freeze/unfreeze

# Check status
wf-msg screen-freeze/status
```

## Status

**Experimental** - Currently has a known issue where mouse input stops working when the plugin loads. See [NOTES.md](NOTES.md) for debugging status.

## How It Works

The plugin uses Wayfire's post-render hooks to intercept the final frame before it's sent to the display:

1. On `freeze`: Captures the current frame into an OpenGL texture
2. Subsequent frames: Renders the captured texture instead of live content
3. On `unfreeze`: Removes the hook, resumes normal rendering

This approach works at the compositor level - no screenshots, no file I/O, just "stop updating the display with new content."

## License

MIT License - see [LICENSE](LICENSE)
