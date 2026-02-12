# screen-freeze - Agent Notes

## What This Is

Wayfire compositor plugin for freezing the screen display. Captures the current frame at compositor level and displays it instead of live content - used for shutdown/logout animations.

## Path Dependencies

**Build requirements:**
- PKG_CONFIG_PATH must include: `$HOME/.local/wayfire/lib/x86_64-linux-gnu/pkgconfig`
- Requires Wayfire installed at: `~/.local/wayfire/`
- wlroots headers at: `~/.local/wayfire/include/wlroots-0.19/`

**Install location:**
- Plugin: `~/.local/wayfire/lib/x86_64-linux-gnu/wayfire/libscreen-freeze.so`
- Metadata: `~/.local/wayfire/share/wayfire/metadata/screen-freeze.xml`

## Build Process

```bash
cd "$(dirname "$(readlink -f "$0")")"
PKG_CONFIG_PATH=$HOME/.local/wayfire/lib/x86_64-linux-gnu/pkgconfig meson setup build
cd build
ninja
ninja install
```

After install, add to `~/.config/wayfire.ini`:
```ini
[core]
plugins = ... screen-freeze ...
```

## Dependencies

- wayfire (custom build at ~/.local/wayfire/)
- wlroots-0.19
- wf-config
- OpenGL ES 3.0

## How It Works

The plugin uses Wayfire's rendering hooks:

1. **Post-render hook:** Intercepts frame after scene is rendered but before display
2. **On freeze:** Captures frame into OpenGL texture, switches to showing that texture
3. **On unfreeze:** Removes hook, resumes normal rendering

Key classes:
- `screen_freeze_output_data` - Per-output state (texture, hooks, state machine)
- `wayfire_screen_freeze` - Main plugin class, IPC method handlers

## IPC Methods

| Method | Description |
|--------|-------------|
| `screen-freeze/freeze` | Capture and freeze current frame |
| `screen-freeze/unfreeze` | Resume live rendering |
| `screen-freeze/black` | Show solid black screen |
| `screen-freeze/status` | Get current state |

All methods accept optional `{"output": "OUTPUT-NAME"}` parameter.

## Future Work

1. Add configurable transition effects
2. Test with multi-monitor setups
3. Integration with shutdown-effect service
