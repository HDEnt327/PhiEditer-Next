# PhiEditer v0.1.9.2 event easing and judge lines

Version 10 adds typed beat ranges and temporary range markers to line parenting. It includes the chart-loading fix and Ctrl+digits selection for judge lines 30–49.

## Manage judge lines

Put `PhiEditer-Event-Easing-v10.exe` beside the original EXE and launch it. To select an active judge line, hold **Ctrl** and tap its digits in order. For line 37, hold **Ctrl** and tap **3**, then **7**. Press **F9** to manage judge lines.

- **Add Line** appends and selects the next index, starting at 30 on an ordinary chart. The maximum is 50 active lines, with IDs 0–49. A new line has the stock invisible defaults. Change its alpha and position to show it in preview.
- **Select** takes any active line ID. Use it to switch lines for note and event editing, including extra lines whose controls have no mouse-selection callback.
- **Remove Last Line** asks for confirmation and only removes the highest-numbered added line. It refuses if the line has notes or edited events. If Undo or Redo history could restore content, save and reopen before removing the line. Existing line IDs stay the same.

Use the usual save control. The active count is recovered on reopen from the highest line ID in the PEC chart. The original 30 slots remain available. Open charts with added lines in the patched editor. If a chart has a supported command with an invalid line ID or an incomplete set of fields, the patched editor skips that record and blocks chart writes to protect the original.

## Line parenting

1. On the child line, open judge-line event editing and press **F7**. Enter the parent line ID.
2. Enter **Start beat** and **End beat**, or leave both blank to use the selected ranged movement (`cm`) or rotation (`cr`). If you selected a temporary event that should contribute only its duration, check **Use selected event as range only**. Enable the track containing that marker so Apply can replace it. Pick the tracks and click **Apply**.
3. Repeat on each child. Save the chart to keep the generated events.

| Track | Effect during the selected span |
| --- | --- |
| Movement | Adds the parent's change in position to the child's motion. |
| Rotation | Orbits the child around the parent and adds the parent's change in angle to the child's own angle. With Movement unchecked, the pivot stays at the parent's starting position. |
| Alpha | Copies opacity jumps and fades within the span, then restores the child's alpha at the end. |
| Speed | Copies speed changes within the span, then restores the child's speed at the end. |

The bake samples all movement and rotation events on the affected child tracks, including their original timing and easing. The child holds its last local pose during gaps and continues following the parent. The generated events replace the affected events inside the range. The last generated pose holds until the next event on that track. Include or split any child event that crosses the start or end beat. Actual events on the same movement or rotation track must be non-overlapping. Position and direction jumps inside the range still need a separate span. Alpha and speed require the corresponding child track to have no edits inside the span. The command writes ordinary PEC events. To reflect a later change to the parent, use the original child events and apply the command again.

For a square, place the parent at the center and place the child line centers above, below, left, and right of it. Keep the top and bottom horizontal and the sides vertical. Select the same span on each child and enable **Movement** and **Rotation**. At the default eight steps per beat, the curve is approximated by segments up to 1/8 beat long, with a 128-segment limit.

## Event easing

1. Put `PhiEditer-Event-Easing-v10.exe` beside the original `PhiEditer.exe`, DLLs, and `Resources` folder. Open the patched executable and work on a chart copy.
2. In judge-line event editing, select the event's marker and press **Ctrl+Shift+L** or **F8**.
3. Choose the easing ID and steps per beat, then click **Linearize**. Use the regular preview and save controls.

| Selected event | Dialog | What is saved |
| --- | --- | --- |
| Movement (`cm`) | X easing, Y easing, steps per beat | Linear movement segments (`cm`, easing ID 1) |
| Alpha fade (`cf`) | Easing, steps per beat | Linear alpha segments (`cf`) within the fade's original interval |
| Speed change (`cv`) | Easing, steps per beat | Instant speed changes (`cv`) inserted between the preceding and selected speed markers on the same judge line |

For speed, select the **later marker**. Its original beat and speed are the ramp's destination. The preceding marker sets its start. Both original markers remain in the chart. The intervening speed holds each sample until the next marker. The first speed marker on a judge line has no preceding anchor.

For alpha, start with a ranged fade (`cf`). The line needs an instant alpha marker (`ca`) at or before the fade to establish its starting opacity. Samples round to integer opacity and clamp to 0–255. Use an instant change at the start of the fade if you need to set the starting opacity explicitly. Overlapping ranged events and jumps inside a fade or movement must be resolved before conversion.

The default 8 steps per beat gives 1/8-beat spacing on whole-beat intervals. The extension divides other durations evenly and includes tempo changes. PEC timestamps are saved to 0.001 beat. Each conversion supports up to 128 segments. Movement events also use the editor's 10 ms tolerance. The conversion is outside the original Undo history.

### Demo charts

Copy one of the example charts into the release folder and set `Chart:` in `Settings.txt` to its filename.

- `axis-demo.pec` has a movement on judge line 0 from beats 8–10.
- `alpha-speed-demo.pec` has an alpha fade from beats 8–10 and speed anchors at beats 8 and 10 on judge line 0. With easing 4 and 8 steps per beat, the fade becomes 16 segments. The speed conversion adds 15 markers between the two original anchors.
- `parenting-demo.pec` has four children on lines 1–4 with stationary moves from beats 8–12. Apply **F7** to each move with parent **0** and both geometric tracks checked. Line 0 translates and turns 90 degrees clockwise.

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
| `source/lines.c` | Change line selection, defaults, and deletion checks. |
| `source/movement.c` | Change interpolation, sample placement, and event validation. |
| `source/parenting.c` | Evaluate parent tracks and generate child events over the selected span. |
| `source/dialog_template.py` | Edit the dialog's labels and controls. |
| `source/hooks.S` | Connect the extension to the chart keyboard callbacks and `HelloWorld::TimeUpdate`, and adapt calls to the native x86 routines. |
| `patch_editor.py` | Rebuild a patched EXE from the original, using the compiled extension. It matches the original EXE by SHA-256 and creates a new output file. |

Build from this folder on Linux or WSL with Python 3, GCC supporting `-m32`, and GNU binutils. The extension has no C library dependency.

```bash
python3 source/build.py payload.bin
python3 patch_editor.py /path/to/original/PhiEditer.exe /path/to/PhiEditer-Custom.exe
```

The Windows dialogs, timing code, line management, and marker handling run inside the patched process. The patch adds separate executable code and writable data sections, preserves address randomization, and replays the original instructions displaced by each hook. The first movement or alpha segment retains the original marker ID. The editor’s native insertion routines create the new events. If a marker pool is full, extra events remain in the chart and their markers become visible as the timeline frees space.

## Verification

On Linux x86-64, `python3 source/tests/check.py` checks the executable's section layout and runs the patched hooks at two image bases with simulated Win32 calls and event insertion. It runs PhiEditer's original timing and easing code and checks the native insertion-call arguments for movement, alpha, and speed, both key bindings, deferred dialog dispatch, cancellation, invalid edits, and marker-pool handling. The tests also check high line IDs, out-of-range records, write protection, selection bounds, and guarded removal. The chart-load fixture checks the unchanged stock startup count, ordinary charts without extra controls, charts with extra controls, and a failed control creation. The complete Windows GUI and save/reopen workflow remain untested.

The parenting tests cover the square's four sides at intermediate and final times, a rotation marker as the span selector, and alpha and speed restoration. Pass `--chart /path/to/chart.pec` to exercise the patched reader call sites using each supported line record from a chart. The harness checks argument forwarding with a simulated scanner and does not launch the Windows application.
