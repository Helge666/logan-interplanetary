# Plugin GUI

The plugin's editor is this web page, shown in a WebView (WebView2 on Windows, WebKitGTK on Linux) and served
from the plugin binary (embedded with `juce_add_binary_data`, looked up by file name, so all file names here must
be unique). Without a web view (`LOGAN_WEB_UI=OFF`, or no webkit2gtk-4.1 on Linux) the plugin falls back to
the generic test editor.

| Path | Content |
|---|---|
| `index.html`, `plugin.css`, `plugin.js` | Plugin page: the instrument plus the bar of extra features |
| `gui/layout.js`, `gui/state.js`, `gui/assets/` | From Helge's GUI 02 (`Logan_GUI_02/`, not in Git), unchanged: coordinates, the parameter model and the graphics. The demo-only files (`assets/masters/`, the original photo) are left out. |
| `gui/assets/instrument-plain.png` | GUI 02's background without the printed control labels, made by `tools/ui/retouch_labels.py` (Pillow, NumPy, SciPy). The labels are drawn as vector text by `plugin.js`, so they stay sharp at every size; the original logos are retouched out as well. |
| `gui/assets/velvet-*.jpg` | Helge's velvet backdrops (`graphics/*_velvet_background.png`, 8236 x 3056, same frame as the photo document) scaled to 2560 x 950. They are mirrored around the instrument, so they are stretched to exactly the photo's rectangle and never shifted. |
| `gui/assets/logo-*.png` | Helge's logos ("LOGAN Interplanetary", "STRONG MELODY II"), ink only at 4x resolution, from `graphics/logo_layer*.png` by `tools/ui/extract_logo.py` (it prints the rectangle for `plugin.js`). |

## Page layout

The instrument photo (reference size 2048 × 759) fills the width; below it is a bar of 4.8 % of the width (the
editor keeps this aspect ratio when resized). Everything scales with the width (`1rem` = 1 % of the width).

- **Instrument:** 8 drawbars, 4 envelope sliders, the 5 mode buttons (radio buttons: pressing one releases
  the previous one, like the hardware), PITCH and IMPED. screws and the 49 keys (pressed keys get a shading
  over the key top). The split diamond has its original size and only shows the split; it is set in the bar.
  Drag, mouse wheel (Shift = fine), double-click = default. Computer keys A W S E D F T G Z H U J K O L P Ö
  play from the second C.
- **Bar (Arturia style):** readout of the control under the mouse (idle: the active mode) | OUTPUT: volume,
  stereo (dropdown: Mono / Wide / Dual) | KEYBOARD: lowest key, split (first treble key) | CHARACTER:
  noise, hum, mains (dropdown), drift | UNIT: tolerance, unit | GATE: on/off, threshold, range, release | VIEW: backdrop (Plain Black, Blue Velvet, Red Velvet; a
  non-automatable parameter, saved with the project). Dropdowns show their value themselves and stay out of
  the readout. Knobs and
  steppers: drag vertically, wheel, double-click.

## Bridge (ui/plugin.js ↔ src/plugin/PluginEditor.cpp)

All values are normalised (0..1), like host automation; the plugin parameters are the single source of truth.

| Direction | Name | Payload |
|---|---|---|
| JS → C++ | `loganHello()` | returns `{params: [{id, name, value, default, text, steps, choices?}]}` (`choices`: entry names of choice parameters) |
| JS → C++ | `loganSet(id, value)` | sets a parameter (wrapped in a gesture if none is open) |
| JS → C++ | `loganGesture(id, active)` | begin/end of a drag, for host automation recording |
| JS → C++ | `loganNote(key, on)` | key index 0..48; the plugin adds the octave |
| C++ → JS | event `loganParams` | `{params: [{id, value, text}]}`, changed parameters at 30 Hz |
| C++ → JS | event `loganKeys` | `{held: [key]}`, held keys (MIDI input and the page's own) |

GUI control → parameter: `percussion` → `bass_perc`, `extraBass` → `bass_bass`, `bass*/treble*` drawbars and
envelopes → the parameters of the same name, `register0..4` → `mode`, `split` → `split_key` (keys / 49),
`pitch` → `tuning`, `impedance` → `impedance`.

## Preview without the plugin

The page also runs in a normal browser (silent, with placeholder values):
`python -m http.server 8766 --directory ui`, then open http://localhost:8766.

## Debugging inside the plugin (Windows)

Start the standalone app with `WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS=--remote-debugging-port=9333` and open
http://127.0.0.1:9333 (DevTools protocol) to inspect the page.
