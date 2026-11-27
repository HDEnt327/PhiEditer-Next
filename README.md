# PhiEditer v0.1.9.2 Modding

This Windows x86 build adds an in-editor shortcut for converting one movement event into linear segments. It uses the existing Cocos2d-x editor, chart data, preview, and PEC writer. This serves as an experiment for modding PhiEditer v0.1.9.2 and adding functionality semi-directly within the program (without launching a separate program or using RPE).

Initial version authored by ChatGPT 6.2 Sol.

Version 3 listens to the chart scene’s own Cocos2d keyboard callbacks. Press **Ctrl+Shift+L** or **F8** to open the same dialog.

## Use the shortcut

1. Make a copy of the original PhiEditer release folder so you can restore the original charts and settings. Put `PhiEditer-Axis-Easing-v3.exe` beside the copied `PhiEditer.exe`, DLLs, and `Resources` folder.
2. Run `PhiEditer-Axis-Easing-v3.exe`. Open the chart, go into judge-line event editing, and click the marker for a movement event.
3. Press **Ctrl+Shift+L** or **F8**. Enter an easing ID for each axis and the number of steps per beat. To see the difference on an event that moves both axes, try **X = 4** (ease-out quadratic), **Y = 5** (ease-in quadratic), and **8** steps per beat.
4. Click **Linearize**. The editor replaces that event in memory with ordinary linear movement events. Use the editor's regular preview and save controls.

For a small example, copy `examples/axis-demo.pec` into the copied release folder and change the `Chart:` value in its `Settings.txt` to `axis-demo.pec`. Select the movement on judge line 0 from beat 8 to beat 10. At eight steps per beat it becomes 16 linear movement events. The first segment ends at beat 8.125.

The step setting is a maximum spacing in beats. The extension divides the duration evenly when it does not land on the requested interval and adds a boundary at internal tempo changes. Each boundary samples X and Y independently in beat space. The final target and original start and end times are preserved. The editor writes the result as standard `cm` events with easing ID 1. The native Undo history does not include this conversion.

The operation requires a starting position or an earlier movement. It stops if another movement overlaps the interval or a position jump falls inside it. A single conversion is limited to 128 segments. The extension also rejects segment lengths of 10 ms or less because the original event comparator treats times that close as nearly equal.

## Easing IDs

| ID | Curve | ID | Curve | ID | Curve |
| --- | --- | --- | --- | --- | --- |
| 1 | Linear | 11 | In Quart | 21 | In Back |
| 2 | Out Sine | 12 | In-Out Cubic | 22 | In-Out Circ |
| 3 | In Sine | 13 | In-Out Quart | 23 | In-Out Back |
| 4 | Out Quad | 14 | Out Quint | 24 | Out Elastic |
| 5 | In Quad | 15 | In Quint | 25 | In Elastic |
| 6 | In-Out Sine | 16 | Out Expo | 26 | Out Bounce |
| 7 | In-Out Quad | 17 | In Expo | 27 | In Bounce |
| 8 | Out Cubic | 18 | Out Circ | 28 | In-Out Bounce |
| 9 | In Cubic | 19 | In Circ | 29 | In-Out Elastic |
| 10 | Out Quart | 20 | Out Back | | |

## Add or change a feature

| Source | What it controls |
| --- | --- |
| `source/editor.c` | Add a key binding in `editor_key` and dispatch the queued action in `editor_tick`. The keyboard hook runs in the chart scene. |
| `source/movement.c` | Change interpolation, sample placement, and event validation. |
| `source/dialog_template.py` | Edit the dialog's labels and controls. |
| `source/hooks.S` | Connect the extension to the chart keyboard callbacks and `HelloWorld::TimeUpdate`, and adapt calls to the native x86 routines. |
| `patch_editor.py` | Rebuild a patched EXE from the original, using the compiled extension. It matches the original EXE by SHA-256 and creates a new output file. |

Build from this folder on Linux or WSL with Python 3, GCC supporting `-m32`, and GNU binutils. The extension has no C library dependency.

```bash
python3 source/build.py payload.bin
python3 patch_editor.py /path/to/original/PhiEditer.exe /path/to/PhiEditer-Custom.exe
```

The Windows dialog, timing code, and marker handling run inside the patched process. The patch adds separate executable code and writable data sections, preserves address randomization, and replays the original instructions displaced by each hook. The first segment retains the original marker ID. The native `JudgeLine::AddMove` routine creates the remaining events. The marker hook skips drawing an extra movement marker if the original pool is exhausted.

## Verification

On Linux x86-64, `python3 source/tests/check.py` checks the executable's section layout and runs the patched hooks at two image bases with simulated Win32 calls and event insertion. It runs PhiEditer's original timing and easing code and checks the native move-call arguments, both key bindings, deferred dialog dispatch, cancellation, invalid edits, and the marker pool branch. Windows launch, the GUI, and saving remain untested.
