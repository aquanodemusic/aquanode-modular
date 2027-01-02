# Aquanode Modular (Web)

The browser version of Aquanode Modular, built from the plugin's own C++ source with Emscripten.
`build.py` turns the repository into **one self-contained HTML page** (about 19 MB) that runs offline in any
current browser. Nothing is ported by hand: the real `AquanodeModularAudioProcessor`, every module and every
built-in plugin runs as WebAssembly inside the page's AudioWorklet.

## Building

You need python3, git and make (on Windows, use WSL) and install Emscripten.

## The files

| File | What it does |
| :--- | :--- |
| `build.py` | The whole build. **1.** Clones JUCE and patches it (idempotent): the platform branches JUCE has no web case for, the byte order (`JUCE_LITTLE_ENDIAN`, without which zips and WAVs come out byte-swapped), cooperative threads, host-ticked timers, and the backend below. **2.** Writes what the Projucer would, from the `.jucer`: `AppConfig.h`, `JuceHeader.h`, `BinaryData` and a Makefile of every source. **3.** Runs make. **4.** Puts it all in one page: the `.wasm` goes in gzip-compressed and base64-encoded, and the page unpacks it with `DecompressionStream`. |
| `juce_wasm.cpp` | The JUCE backend for the browser, in four parts that `juce_core`, `juce_events`, `juce_graphics` and `juce_gui_basics` include. **Windows:** every top-level component gets a peer (`WasmPeer`) that paints into an image; the page shows the image and passes the pointer, the wheel and keys back. That is how the cards show the app's own panels and the plugins' own windows. **Files** live in Emscripten's memory file system. `FileChooser` and `PopupMenu` become requests the page answers with the device's file picker or a menu of its own. A save chooser gets a file in memory, which the page downloads once it is written. Message boxes show as notes. |
| `juce_wasm_fonts.h`, `Roboto-OFL.txt` | Roboto Regular and Bold, built in and shaped by JUCE's HarfBuzz (SIL Open Font License). |
| `WebBridge.cpp` | A small C API the page talks to, using only the processor's public API. It covers patch editing, MIDI, `.aqua` import/export (`importPatchFromStream` / `exportPatchToStream`), undo, the registry with the sidebar groups, the curated presets, Random Preset, Add Effect, the Patch pill (`addPatchVersion`) and To Patch (`convertGuiToPatch`). For plugin cards it also covers every plugin's parameters and programs, its Random Plugin Preset source (`RandomPresetSources.h`) and the hooks below. |
| `WebHooks.cpp` | What a plugin's own window does that its parameters can't: built-in sound lists, preset files, samples and wavetables (Phizmo, PhizmOsc, Aquatique, Vita, Vita Enhanced, Cove Groove, Soundscape, Slicer, Granulate, Granulate FX, Grain Freeze, Audio Stretcher, Sample Field), Load & More for Drum Pads, Drum Morph, Filter Table, Microtuning and Frequency Drawer, and the Random Plugin Preset module's choices and Apply. Each numbered section (`#elif AQWEB_HOOK == n`) `#include`s one of the app's own `.cpp` files and registers its hooks after it; `build.py` compiles that section in place of the file, so the app's sources stay untouched. A hook breaks only if a method it calls is renamed, and then the compiler names it. |
| `page.html` | The page: layout and style, the host (runs the engine in the AudioWorklet, with a ScriptProcessor fallback) and the interface (sidebar, cards, cables, Modulation table, keyboard, Mutator, Render). |

**Threads.** A page opened as a local file can't use real threads, because they need cross-origin isolation.
So every `juce::Thread` runs cooperatively:

- It takes turns between audio blocks.
- Inside a turn, `wait()` ends the turn, and the next turn starts `run()` from the top once the thread is
  notified or its wait times out.
- `ThreadPool` jobs run as soon as they are added.

For worker loops like `while (! threadShouldExit()) { work(); wait(); }`, which is what the modules and plugins use
(Aquatique's wavetable builder, Tidebreeze's wave bank, the convolvers, Drum Morph, Frequency Drawer and others), this
behaves like a real thread. Heavy background work can briefly make audio glitch while it runs.

## Files, menus and downloads

Every **Load** button on a card (Sampler, Oscillator's Sample mode, Granulate, Sample Foundry, Raw Data, Spectral
Resynth, Wavetable and Wavetable Morph, the plugin patch modules ...) opens the device's file picker, because the
module's own `FileChooser` code runs unchanged. **Built-in** and other menus open as the page's menu. **Save**
buttons (Save Sample, Save IR, Record's Save, Export) download the file.

Modules whose loading lives on their card's custom panel get **Load & More** through hooks:

- Drum Pads (per pad, or up to 16 at once)
- Drum Morph (corners, random kits)
- Convolver and IR Forge
- Filter Table EQ (built-in tables, files)
- Microtuning (`.scl` / `.kbm`)
- Piano Roll (MIDI import/export)

## The interface

- Cards are laid out from each module's descriptor at the app's own card sizes. Every card with a panel of its own
  (`createExtraContentComponent`) shows that panel as the app draws it, and takes taps, drags, the wheel and typing.
  This covers the Piano Rolls, drum pads, waveforms, curves, grids, analysers, the Fruit DAW parts and the plugins'
  own windows on their GUI cards. **⤢** in a card's top row shows the panel bigger; on a plugin card it opens
  the plugin's window at its own size.
- The engine paints only what changed, within a few milliseconds per frame, and less often when the audio is
  busy. Panels outside the view are not painted.
- A plugin card's **Sounds & Controls** lists the plugin's random presets, programs, files, Save, and every one
  of its parameters, grouped and searchable.
- **Play / Stop** is a transport as a DAW's (an `AudioPlayHead` at the patch BPM). Piano Rolls, Cove Groove,
  sequencers and song players that follow the host start and stop with it. Until Play is first pressed there is
  none, as in the standalone app.
- Files given to plugins and modules are kept in the browser (IndexedDB) and written back to `/aquanode/Samples` on
  every start. The autosave is in IndexedDB too.
- The top bar has the app's **Patch**, **Edit** and **View** menus, with Delete, Undo, Play / Stop and BPM beside
  them.
- In the sidebar, every plugin has a **GUI** pill (a card with its own window) next to its **Patch** pill (the plugin
  built from modules).
- **Glass** is the default look. View ▸ Default Look switches to the default one.

## Requirements and limits

- **Browsers:** Chrome/Edge 91+, Firefox 113+, Safari 16.4+ (WebAssembly SIMD and DecompressionStream), on
  desktop, Android and iOS. Web MIDI works in Chrome, Edge and Firefox, but not in Safari.
- **No VST3 hosting.** A browser can't load plugins.
- **CPU:** a single engine thread. Heavy patches (several Vita instances playing chords) need a fast desktop CPU;
  patches of ordinary modules run fine on phones. Painting the panels shares that thread too: with several large
  plugin windows on screen, zoom out or scroll them out of view when the audio is near its limit.
- **Phizmo / PhizmOsc** start with a sine in the first wave slot, as in the app. Fill the slots in their own window, or from
  Sounds & Controls (Random preset, a built-in Transwave, Generate, or a file).
- **Pop-up windows** that a panel opens as windows of their own (a callout, an alert drawn by a plugin) are not
  shown. Menus, file choosers and message boxes are.

## Licences

The page is built from this repository (AGPL-3.0), so its full source is the repository with this folder in it.
JUCE is used under its AGPL-3.0 option. Roboto is under the SIL Open Font License (`Roboto-OFL.txt`).
