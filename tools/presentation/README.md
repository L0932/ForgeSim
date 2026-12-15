# ForgeSim Presentation Tools

Utilities for creating engine demonstrations, showcase videos,
screenshots, and other presentation material.

## ForgeSim Orbit Capture Utility

A standalone Python utility for automating smooth horizontal camera
orbits around selected objects in ForgeSim.

Useful for showcase videos, rendering demonstrations, and repeatable
camera movement during development.

## Requirements

- Windows
- Python 3
- ForgeSim Sandbox

No additional Python packages are required.

## Usage

1. Open ForgeSim and select an object in the scene.
2. Press `Ctrl+F` to enter orbit mode.
3. Position the camera at the desired starting angle.
4. Run the script from PowerShell:

   ```powershell
   py .\forgesim-orbit.py --seconds 10 --speed 1.0 --direction left
   ```

5. Return to ForgeSim before the countdown finishes and position
   the mouse cursor over the Scene viewport.

The camera will perform an automated orbit with smooth acceleration
and deceleration.

Press `Esc` to cancel an active orbit.

## Command-Line Arguments

| Argument | Default | Description |
|---|---|---|
| `--seconds` | `10` | Total orbit duration in seconds. |
| `--speed` | `1.0` | Camera movement speed multiplier. |
| `--pixels` | `360` | Horizontal mouse travel at 1x speed. |
| `--direction` | Left | Orbit direction (`left` or `right`). |
| `--delay` | `6` | Countdown before the orbit begins. |

Increasing the speed increases the orbit sweep while preserving
the specified duration.

## Examples

Slow cinematic orbit:

```powershell
py .\forgesim-orbit.py --seconds 15 --speed 0.5 --direction left
```

Faster showcase orbit:

```powershell
py .\forgesim-orbit.py --seconds 8 --speed 2.0 --direction right
```

Extended preparation time:

```powershell
py .\forgesim-orbit.py --seconds 10 --speed 1.0 --direction left --delay 15
```

Display available arguments:

```powershell
py .\forgesim-orbit.py --help
```

## Limitations

- Uses simulated Windows mouse input.
- Requires ForgeSim Sandbox to be the foreground window.
- Supports horizontal camera orbits.
- Actual angular displacement depends on ForgeSim's camera sensitivity.
- Intended for development and showcase capture.