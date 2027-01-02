# Aquanode Modular

![Aquanode Modular Showcase](./Assets/aquanode_showcase_glass.png)

## Downloads

See the builds in the [Releases](https://github.com/aquanodemusic/aquanode-modular/releases) page. The current version is 7.6.4, I consider it feature-complete but I may improve it every once in a while.

Signed [Mac Versions](https://github.com/lnswlrd/aquanode-modular) are compiled by CutUp Studios, the Mac versions in this release are generated using the GitHub Actions Compiler and unsigned, see "How to build directly on GitHub" below.

---

## Overview

**Aquanode Modular** is a free, versatile modular synthesizer written in JUCE v9.0.6 / C++ precompiled for Android (`.apk`), Linux (untested, Standalone and `.so` Synth, Ubuntu 24.04 or newer) and Windows (10 or newer, in the form of both a VST3 plugin and standalone `.exe`, with an effect version, **Aquanode Modular FX**, also precompiled as a VST3 for Windows and Linux). There is also a html version of Aquanode Modular, ready to be used in any modern browser on any system, that uses the same codebase and saves / loads your patches, but it is less tested / optimized than the other releases.

Mac Versions of Aquanode Modular and my previous standalone plugins are available thanks to [CutUp Studios](http://cutup.se/). Feel free to check out their plugins as well!

Whether you want to load the VST3 version of Aquanode Modular inside your favourite DAW or use the DAW-functionalities of Aquanode Modular to host external VST3 plugins, or any combination in between, is completely up to you.

Inspired by classic hardware and digital modular environments, Aquanode Modular is an experimental playground to place modules, drag patch cables, and build complex sounds out of simple blocks. Other synthesizers and effects of mine, such as Phizmo or VirtualDX7, are built in as plugins, each playable with its own interface or taken apart into modules.

It works entirely offline without update checks, sign-in or downloaders. The Android app doesn't even ask for the internet permission.

The complete source code is available fully in this repository without any third-party repositories (except of course JUCE and the Development Kits you need to download yourself if you want to build it) and can be used to compile Aquanode Modular for any platform supported by JUCE.

### How to use Aquanode Modular

Aquanode Modular consists of four central elements: 
- A sidebar where you can have a look around all included modules and plugins. Tap one of them twice to load them into the patch area.
- A top bar with useful functions, such as saving / loading patches, showing / hiding the sidebar or keyboard, changing the look and feel of the plugin and so on.
- A piano roll with a toggle to resize it.
- A patch area where your actual patch, a collection of modules and plugins connected by cables, lives. 

Modules are simple audio building blocks. A sound generator, effect, or Midi / Automation utility usually comes in the form of a **module** (or module card). A **patch** is a connected set of modules. A **plugin** is a more sophisticated bunch of modules hidden behind a graphical user interface. In most cases, you can turn a plugin into a patch or part of a patch, using a button in a plugin's header.

The general idea and patch workflow is that you connect some optional MIDI or Automation Utility modules to your sound generation modules, add some effects after them, and everything finally goes into an Audio Out module to send the sound out of the plugin to make it audible. Many user friendly enhancements exist, for example simply dragging one module over another will, if they are compatible, automatically connect them with a cable, as drawing a cable from one module's output into another's input can be a bit finicky if the modules are placed far away or the patch is not zoomed in. Click a cable twice to delete it, or select a module or cable and press Delete. Triple-click a module to clear its self-feedback cables.

Round sockets carry audio, square ones modulation, rounded squares with a cyan ring MIDI. Inputs are on the left, outputs on the right. One output can feed many inputs, and several cables into one input are mixed. Any module card's knob can be modulated when you drag a cable from an output onto it. A ring around a modulated knob shows how far it can move. The **Modulation** table at the end of the sidebar lists every knob cable with its amount, where bipolar swinging can be activated.

### Features

Aquanode Modular's versatility comes from a large amount of well-rounded modules (currently 238, plus the plugins' own modules, minus one on Android which has no VST3 import module) from the combination of sound generators such as Chord Wavetable Synthesizers, physically modelled Pianos and Granulators as well as effects such as Cepstral Impulse Response Generators, Dub Delays, Resonators and Pitch Quantizers in combination with a modular setup where you can freely link all these modules in any order you desire. A Random Plugin Preset module builds a preset from scratch using predefined categories for a quick-start into sounddesign.

On top of that, it allows for Feedback Loops where you can route the output of an effect back into itself or somewhere earlier in the patch - something that many other plugins don't allow you to do as it *can* produce loud volume spikes, however the sounds you can get out of this are special: For example, a feedback loop of a Pitch Shifter and Reverb gives you a shimmer reverb, but Aquanode Modular also of course has a shimmer reverb module by itself. Feedback has two modes that can be chosen via the "keep feedback loops audible" toggle, if it is on the volume of the feedback is limited, if off, a feedback loop may drift off or build up a DC offset so your loop may become silent when in fact there would be usable sound in it that the other mode adds back.

The mutator mode in the top bar wiggles all available knobs by an amount you choose (never the cables or the output level), stores two states A and B and breeds them. Each card also has its own **Random** button that mutates only that card and can be reverted, to experiment with small changes to a patch with a "biological" touch.

This feature set is rounded off with Microtuning and MPE capabilities, the latter also simulated on Android, and custom colorways and designs for the UI, like a skeuomorphic or glassy hardware look. For MPE (MIDI Polyphonic Expression) exists a toggle near the search bar to activate. Then, every finger on the on-screen keys (or every note from an MPE controller) can slide sideways to bend a note, move up and down for Slide (CC 74), and add pressure (on Android only when the screen reports it). The MPE module from the sidebar turns each note's Slide, Pressure and Bend into cables.

Patches can be saved as `.aqua` files that contain the full setup you wired and set. The plugins inside Aquanode Modular can, in most cases, save their own preset as well. The app opens with the patch that was there when you left it, on Android too. 

#### Sample Loading 
Long samples play straight from the hard drive, so a one hour recording needs hardly any memory, and they load in the background while the patch goes on sounding. Sampler, Raw Data, Sample Foundry, Paulstretch Sampler, Fruit DAW and the Fruit Arranger take up to 12 hours, Granulate and Granulate FX 3 hours, GrainFreeze, AudioStretcher, SampleField, the Multipart Sampler and every row of the Multi Sample 30 minutes, the Slicer 10 minutes. In the browser everything has to fit into memory, the upper limit in the HTML version is 20 minutes. A patch holds up to 1 GB of sounds, if it gets larger you are asked to trim the samples down: *Trim Selection* in the samplers keeps only Start to End, *Trim Left* and *Trim Right* in the Clip menu of Fruit DAW and the Fruit Arranger drop what lies before or after a clip. An MP3 of more than 10 minutes stays an MP3 inside the patch (versions before 7.6.3 cannot open such a patch's long samples). **Your files are only ever read, never overwritten:** Whatever you save goes into a new file, if there is a file of that name already, the new one gets a number, e.g. *Kick (2).wav*, when there is a "Kick (1).wav" on your hard drive. The same holds for saving `.aqua` patches.

### Changelog

Aquanode Modular contains almost all plugins from my earlier [aquanode-plugins](https://github.com/aquanodemusic/aquanode-plugins) repository, with fewer bugs and shipped right in the plugin, so you do not need to download them individually. Aquanode Modular thus is intended as a replacement of all the individual plugins available in that repository, now inside a single, clean modular environment. Besides that, the updated version of Aquanode Modular also includes:
- **Import of external VST3 plugins**, both synths and effects, using the VST3 module (not in the Android version, as VSTs are not compatible with Android),
- physical modelling sound generators from both electric and acoustic pianos to orchestral instruments,
- more plugins like ROMpler-inspired synthesizers, classic semi-modular analog VCO synths and wavetable synthesizers,
- the Vita plugin, a port of Vital, updated, cleaned, and even available in the Android version,
- a 303-style bass line synth fitted to recordings of the classic hardware, 
- cepstral drum morphing,
- a preset cloud visualizer for all built-in presets and preset morphing module,
- blooming midi chord pattern generators,
- creative filter effects like filtering a sound using the spectrum of another sound,
- the **Fruit DAW** plugin to have a complete DAW as a plugin or four-module patch (channel rack, piano roll, playlist and mixer) inside Aquanode Modular,
- **Fruit Arranger** which automatically maps independent pianoroll-synth-effect lanes from your patch itself to a track overview,
- the capability of loading Aquanode Modular inside Aquanode Modular (5 times deep),
- a Phrase Maker, a plugin that renders the app's own synths, plugins and drum kits (or takes your samples) into 12, 16 or 24 lanes, cuts them into grains and lays them out as a beat, a phrase or a loop, every lane with a whimsical filter or shape,
- a Drum Resynthesizer, a drum loop sliced at its hits, up to 16 slices assigned to 4 x 4 pads and played back resynthesized,
- the option to reference Samples only by File Paths in the Patch menu (off by default, always inside the patch on Android and in the browser, wavetables are always kept inside),
- **Nordic**: 164 modules recreating the capabilities of a 2003 Swedish virtual-analogue modular synthesizer from by-ear measurements / listening to it, with a look of their own, running at 96 kHz inside a patch of any rate. **Load Patch opens `.pch2` files** as Aquanode patches; the **Nordic Canvas** saves them too. A genetic Mutator, a Morph Pad and a Preset Generator (70 finished sounds, endless new ones in 19 kinds, morphing between two) come along with it,
- **Bassmaker**, an analogue bass rack module remade from measurements,
- **Paulstretch**, live on any sound that passes through it, and as a sampler that stretches a region of a sample by up to a factor of 1000,
- **Inertia**: one module, and every knob of the patch follows your hand smoothly and a little behind,
- **Formula Wavetable**: wavetables written as formulas,
- **Midi Trigger**: draw a modulation curve, and every key you press plays it,
- cables that light up as loud as what runs through them (on by default, the *Wire* checkbox in the colour picker panel turns it off),
- a **Multipart Sampler**: one sample, loaded or recorded in place, separated into slices with effects and sockets of their own, which can be sent on into the other samplers and plugins,
- Microtuning and thorough MPE capability with a MPE-piano roll where you can draw note pitch bends directly,
- Latency reporting and optional internal latency compensation over the whole patch,
- a module search bar, more designs and colourways, plugin window and graphic piano roll resizing, as well as
- more presets and random preset generators.

---

## The full list of the codebase structure, modules and plugins

Click on a heading to open it. All in all there are 238 modules and 48 plugins, whose patch versions add 196 plugin modules (each named *Plugin - Part* in the sidebar), and the 164 modules of **Nordic**.
<details>
<summary><strong>Codebase</strong></summary>

| Folder | Contents |
| :--- | :--- |
| `Source/Engine` | The audio processor: audio callback, voices and MIDI, patch building, cable graph, saving and loading, undo, Render to File, MTS-ESP, the Mutator. |
| `Source/Editor` | The interface: window and top bar, patch canvas, module cards, sidebar, colour panel, Mutator, Modulation table, on-screen keyboard. |
| `Source/Modules` | Every module, in folders named like the sidebar. `Core` has the base classes and the module list (`ModuleRegistry.cpp`), `Shared` the shared DSP. |
| `Source/Platform` | Saving without ever replacing a file, and for Android the system file picker and document folders. |
| `Source/Engine/Presets` | Random Preset and Add Effect: the engines, genre recipes, DX7 voice generator and hand-made presets. |
| `Source/Plugins` | A folder per built-in plugin: its card wrapper and patch version, and in `Code` the plugin's own sources, with the small changes needed to run inside Aquanode Modular instead of standalone (from the now archived Aquanode-Plugin-Bundle Repository). `Host` has the plugin catalogue and the VST3 host. |
| `Source/Resources` | The Aquanode Modular Logo / Icon. |
</details>
<details>
<summary><strong>Sound Generation (61)</strong></summary>

| Module | Description |
| :--- | :--- |
| 303 | Bass line synth fitted to recordings of the classic hardware. **Engine** chooses its own sound (Original) or a circuit simulation (Lemus) with different sub-units and a filter trim. Plays from MIDI (Free, Mono with slide, Poly) or its own 1-4 bar pattern grid, with RANDOM hooks (arps, octaves, acid lines, ambient drifts). |
| 808 | The 808's sixteen voices on 4 x 4 pads, modelled and fitted to recordings of the machine at every knob setting; its own Tone, Decay, Snappy and Tuning plus three knobs on the model per pad. |
| 909 | The 909's voices on 4 x 4 pads, modelled and fitted to recordings of the machine; any of its 71 fitted sounds on any pad. |
| Drum Resynthesizer | A drum loop sliced at its hits and played on 4 x 4 pads, resynthesized: Load Loop finds the hits (Sensitivity for more or fewer), ASSIGN puts each slice you tap onto the selected pad and moves to the next (up to 16), FILL takes the first 16 in order. Every pad plays its slice taken apart and put back together - partials as sines, the rest as shaped noise, the strike's first milliseconds as they were - so Tune moves the pitch without the speed and Decay stretches it past its cut; Attack, Body, Noise and Resynth (the resynthesis against the slice itself) per pad. The loop and its slices are saved with the patch. |
| Tabla Kit | A tabla's strokes on 4 x 4 pads, resynthesized from recorded strokes (Ghe open and bent, Na, Ta, Tin, Taka), Dha and Dhin both drums at once. Pick says which stroke a pad plays: By Velocity (soft to hard), or the Character knob through the bol's strokes, Stepped (one of them) or Smooth (blended between two, so the knob glides through the drum's characters) - the knob shows the stroke's number, the pad its bol; Attack, Bend and Ring per pad. |
| Additive Wavetable | A wavetable made of sines: 12 to 1024 partials per frame, Position gliding each partial from frame to frame; 110 presets, four tables assigned per partial or range. |
| Additive | Draw up to 256 harmonics, shaped by Tilt, Odd/Even and Stretch; Lock To pulls every partial onto a scale - or onto a chord (Chord Major, 6/9, m7, Maj9, m11, 13, Quartal ... on its Root, in any octave, so any key plays that chord), by Amount. Engine Enhanced moves them around as a spectral synth does: a spectral Filter (low / high / band pass, peak, notch, comb, vowel formants), Shift, Spread, Drift, Width and per-partial Move drawn on the card, which also shows where they sound; Generate rolls a sound in eleven available kinds. |
| Analog | The FM Oscillator with per-voice drift, random phases and up to 7-voice unison. |
| Bowed | A bowed string (bow between bridge and neck, stick-slip friction) or a clarinet (reed and bore) that sustains while a key is held - straight from MIDI, nothing to patch; velocity sets the bow speed, aftertouch (or MPE pressure) leans into it. |
| Chord Table | Generated chord wavetables with 16-voice chord-stacked unison and spectral morphs. |
| Acoustic Guitar | A physically modelled steel-string guitar (six strings into its body's air and top resonances) fitted to recordings, with strumming, palm mute and breath control. |
| Cello | A physically modelled solo cello: a bowed string fitted to recordings through 157 measured body modes, Legato with glide, Pizzicato, Arco Studio, Pizz Studio, Pizz Mellow and Pizz Modal (a pizzicato rebuilt from a measured cello's partials), breath control. |
| Clap | Analog clap from three noise bursts and a tail; Model Snappy (a tight clap) and Clack (a bright crack), measured from a drum track. |
| Clarinet | A physically modelled clarinet (reed, bore, tone holes, register vent, bell) tuned and voiced against recordings, Legato or Poly, breath control; Voicing Refined, Original or Studio. |
| Drum Pads | Sixteen pads for your own drum sounds, with Level, Pan, Tune, Decay, Tone and choke groups per pad; the sounds are saved with the patch. |
| Drawbar | A tonewheel organ in the B3 manner: nine drawbars, percussion, key click, leakage, vibrato / chorus and a built-in Leslie (Stop / Slow / Fast, the mod wheel switches; Slow RPM, Fast RPM and Inertia), fitted to a recorded organ; MPE. |
| Droplets | Random sine pings following real bubble acoustics, a stream for every held key - tuned to the key played (By Key) or to the drop's size. |
| Dual VCO | Two engines. Synth: a two-oscillator analog polysynth adapted from Paul Kellett's JX10 (MIT licence), with 20 presets from Init to leads, pads and basses; VCO drifts freely like old hardware, DCO stays in tune. Oscillators: two panel-style VCOs and a mixer, ungated, for building the voice yourself. |
| Soft Pad | A pad for the mood: drifting sines with a whisper of soft organ and tine, playing quartal and pentatonic chords by itself; very quiet by design. |
| Summer Winds | Wind bells modelled on a recorded set, played by gusting wind or the keys. |
| Electric Piano | A tine piano, modelled (hammer, tine and bell, magnetic pickup, felt, damper, pedal), with Tone, a warm tube Drive, a phaser and the Suitcase's stereo vibrato; three Engines: Classic, Mellow or Studio. |
| Electric Guitar | A physically modelled electric guitar (six strings, a magnetic pickup, an oversampled amp and cabinet) fitted to recordings in five styles from Clean to Lead, with strumming, palm mute and breath control. |
| Formant | Singing oscillator morphing through the vowels A-E-I-O-U. |
| Formant FM | Singing, speaking and whispering FM: eight voiced formant operators and eight noise formants, drawn and dragged on the card, Formant Sequences through vowels and consonants, Ensemble, Presets. |
| Grand | The piano model as a concert grand with sympathetic strings, mics and lid, in two voicings (Felt, Clear). |
| Granulator | Granular sampler with a cloud of pitched grains per note; Grain Atk / Rel shape each grain's fade. |
| Hats | Analog hi-hats from six detuned squares; Decay goes from closed to open; Model Snip (a short bright snip measured from a drum track). |
| Kick | Analog kick with a pitch-drop envelope and drive; Model Snap Kick (a kick-clap measured from a drum track). |
| Modal Drum | Physically modelled percussion, from marimba to bell. |
| Multi Sample | Up to eight audio files played side by side, with a Track knob for which one goes out (or all). |
| Multipart Sampler | Arguably the most versatile sampler of the Sampler Section, record, separate, add effects, send the result to other samplers inside Aquanode Modular. |
| Noise | White or pink noise per voice. |
| Oscillator | The core polyphonic FM operator with FM In and Env In. |
| Paulstretch Sampler | Stretches a region of a sample from 0.25x to 1000x into a pad, worked out in the background; plays from the keys, loops without a seam, and saves the result. Trim Selection keeps only the region. |
| Phase Distort | Phase-distortion oscillator; DCW morphs the wave without moving the pitch. |
| Piano | Real-time physical piano model in three voicings: Felt, Mid and Hard. |
| Pluck | Karplus-Strong plucked string, or Model Harp: a concert harp string fitted to a recorded harp. |
| PWM | Polysynth VCO with PWM and a square sub-oscillator. |
| Random Plugin Preset | One of the synth plugins (AlphaBeta, Aquanova, Aqua Vibrio, Aquatique, Phizmo, Reflex, Tidebreeze, VirtualDX7) playing a preset its own generator rolled: pick the Plugin, its Engine (Native or Classic, for AlphaBeta and Aqua Vibrio), the Kind of preset (Anything by default) and, for Aquatique, a Genre; Apply rolls one. Plugin Window shows it in the plugin's own window, Save Preset writes it as the plugin's own preset file (.aquatique, .abpreset, .aquanova, .json, .phizmo, .xml, .tidebreeze, or a single-voice .syx for VirtualDX7), Open in Plugin puts the plugin itself with this preset in the module's place. VirtualDX7 always uses its built-in engine and picks from the built-in FM voices of the FM row. The patch keeps the plugin's whole state, so it plays the same preset when reopened. |
| Raw Data | Any file read as sound (Encoding, Byte Order, Channels, Start Offset, Amount, Sample Rate, Detect, Import), played like the Sampler, Trim Selection included. |
| Resynth Piano | A piano rebuilt from 33 recorded notes as partials, hammer samples and noise (no recordings inside, 1 MB). |
| Sample Foundry | A warping sampler: Warp plays the sample in time with the patch at any key - its tempo found on load (Seg. BPM), warp markers set in the waveform (one on every hit at a tap), six modes: Beats (the hits whole, Preserve, Transient Loop, Envelope), Tones and Texture (grains, Grain Size, Flux), Re-Pitch (tape), Complex and Enhanced (Rubber Band R3, four voices, Enhanced with Formants). Load Sample takes a file, a built-in drum (the kits of Cove Groove and the Drum Pads and the Tabla Kit's strokes, as a One-Shot) or a new recording: Rec / Pause records Rec In (notes or not), each pause makes the take the sample, recording again goes on from there. The sample and its markers are saved with the patch. |
| Sampler | Keyboard-mapped sample player with a zoomable waveform; Save Sample writes the chosen interval played at any key (Save As -36..+36 st) as FLAC or WAV, Trim Selection keeps only Start to End. |
| Snare | Two shell tones and a noise burst for the wires. |
| Super | A supersaw designer: seven saws in two designs (A, B) with Morph between them, the classic late-90s layout to start from, a tracking high-pass, a filter, Chord and an arpeggiator with Latch. |
| Growl | Bass growls for colour bass: six formula wavetables and a Custom one made on the card (Generate, Iterate through sweeps, Capture, Resample), a synced LFO and envelope to table / vowel / cutoff, a vowel filter, drive and a built-in three-band upward / downward squash; twelve held presets and eight one-hits; MPE. Recommended: Use Spectral Pitch Quantizer with this or similar Pitch Locking effects. |
| Strings | A physically modelled string section: every note played by up to eight players with their own tuning, vibrato and entry, across the stereo field, Arco or Pizzicato (each also as Studio voicings, and Pizz Modal from a measured cello's partials), breath control. |
| Spectral Resynthesis | A sound taken apart by the FFT and played from the keys: time-stretch, freeze, and spectral editing by region or by note, drawn on its spectrogram. |
| Transwave | Wavetable oscillator generated from a seed and one of twelve archetypes. |
| Unison | Up to nine detuned, panned copies of a note. |
| Warp | Band-limited morphing oscillator with seven phase warps, 16-voice unison and a Random Amp spectral morph. |
| Wavefold | West Coast-style FM into a wavefolder, no filter. |
| Wavetable | Scans a sample as single-cycle frames. |
| Formula Wavetable | A wavetable generated from a mathematical formula, in three steps. **Surface**: z over x and y, drawn in 3D (drag to turn it) - Cartesian reads it line by line (x along the wave, 2048 points, y from the first frame to the last), Polar in rings around its middle, so every wave closes without a step, Tube takes it as the radius of a closed curve and plays its projection. **Modify**: a second formula that makes another table of it, or of a wavetable you load, pick or send in (`in` is its wave, `table (x, y)` any point of it). **Spectrum**: a third one over the harmonics (`in` a harmonic's level, `q` its number), worked out on its own result as often as Passes says. Knobs a to d can act as multipliers for x y and z wherever you like to add them in the formula. Roll for a new formula, a Functions list is available. Save writes a WAV of 2048-sample frames, Send puts it into a Wavetable, a Filter Table EQ, a Wavetable Morph, Vita, Aquatique, AlphaBeta or PhizmOsc. |
| Wavetable Morph | Two wavetables (files, built-in tables or freshly generated ones) blended into a new one: crossfade, spectral, log spectral, cepstral (A's harmonics through B's spectral envelope), partials travelling from A to B, difference, spectral difference, ring, spectral peak / min and odd / even. Across spreads the morph over the table so Position scans it; Listen plays A, B or the result (the default). Save writes the result as a WAV, Send to puts it into a Wavetable, a Filter Table EQ, another Wavetable Morph, Vita, Aquatique, AlphaBeta or PhizmOsc. |
| Wind | Physically modelled flute, pan flute and clarinet; aftertouch (or MPE pressure) blows harder. |
| Drum Morpher | Four drum sounds at the corners of a square, and the cursor anywhere in it plays a new drum made from them: lined up at their attack, decay and end, their cepstral tone shapes and pitched partials blended. |
| Random Preset Cloud | The synth plugins' presets as a map of coloured dots, similar sounds close together - tap one to play it. Open Preset / Open Position adds the synth as a card of its own (in Fruit DAW: in the first empty lane). |
| Sitar | A sitar, physically modelled: a wire-plucked string on the broad, curved bridge (jawari) that makes it buzz - the louder the swing, the brighter, so the bright formant sweeps down through every note - with eleven sympathetic strings. |
| Aqua Drumkit | The drum modules' nine engines on a 3 x 3 kit: Kick and Snap Kick, Snare, Clap, Snappy Clap and Clack, Hats and Snip Hats, and the Modal Drum (its Tune sets its pitch here). |
| Sync Osc | Hard sync: a master oscillator at the key's pitch restarts a second one, the slave, at each of its cycles. |
</details>

<details>
<summary><strong>Plugins (48)</strong></summary>

| Plugin | Kind | Description | Patch version |
| :--- | :--- | :--- | :--- |
| **Additive Keys** | Synth | An additive synth with four envelope groups, a formant filter with vowel presets, 20 factory sounds and a preset roller in 12 kinds (Bell, Organ, Pad, Strings, Brass, Choir, Bass, Pluck, E-Piano, Lead, Glass, Sweep), every roll matched in loudness. Each source can play a **Wavetable** of its bars. | Synth |
| **AliasSynth** | Synth | A synth without any anti-alias, frequencies folded around a Nyquist limit of your choosing (or held at that rate, S&H), with a sine FM modulator, a wavefolder, bit reduction, glide and an ADSR. | Oscillator |
| **AM-20** | Synth | A polyphonic synth modelled after measurements of a classic 1978 semi-modular monosynth: two VCOs, resonant filters and a patch panel. *Save* / *Load* its own `.am20` presets, or VST programs and banks (`.fxp`, `.fxb`). | Synth |
| **AlphaBeta** | Synth | A smooth-filter synth: its liquid filter and chorus, the CRT matrix and its randomizer, and a second, Classic engine. Loads `.abpreset`, and `.fxp` / `.fxb` presets in the Alpha format. | Oscillator, Balance & Drive, Filter, Envelope, LFO, Mod Matrix, Amp, Chorus, Output |
| **Aqua Vibrio** | Synth | A virtual-analog synth with two engines (Native and Classic). It imports Virus presets (`.mid` / `.syx` and `.fxb` banks) presets; no wavetables of the hardware are included or remade - the Classic engine can use a folder of sampled waves you supply. | Voice, Effects |
| **Aquanova** | Synth | A virtual-analog supernova-style synth: three oscillators, the oscillator and filter matrices, the 42-band vocoder and the effects. | Oscillator, Noise, Ring Mod, Mixer, Filter, Amp, Envelope, LFO, Vocoder, EQ, Distortion, Comb, Chorus, Delay, Reverb, Effects Mix, Panner, Output, Arpeggiator |
| **Aquatique** | Synth | A massive wavetable synth. Its 87 table slots are all generated by its own recipes (pulse widths, sync sweeps, folds, vowels, spectral clouds ...); *Wavetables* loads a zip or folder of your own tables, each oscillator's *Load* button takes any table file (WAV, FLAC, AIFF, Ogg), and the **wavetable generator** is always on the panel. Every knob can be modulated by any source: right-click (or long-press) a knob, drop a source onto it, or use the **MATRIX** page; a pink ring on the knob shows each modulation. *Save* / *Load* are Aquatique's own presets: a `.aquatique` file holds every setting and, in its `samples/` folder, the tables the oscillators play (a generated one as its recipe). Can load `.nmsv` files but contains nothing of the reference's content. It comes with its own built-in sounds and a patch generator (pick a genre and a sound type - bass, lead, pad, keys, sequence, effect, dub techno chord - and press Generate). Plays MPE. | Voice, Effects |
| **AudioStretcher** | Synth | Stretches a loaded audio file in time and pitch independently using the Rubberband Library. | Player |
| **Bassmaker** | Synth | A remake of a mid-1990s analogue bass module, measured from its sound - no ROM, no samples: two oscillators with hard sync and pulse width, its filter in 12 and 24 dB, two envelopes, the LFO, Autoglide / Single / Multi triggering, mono or up to eight voices. Below the panel the 303 module's grid as its arpeggiator. 42 sounds of its own, New rolls more; `.bassmaker` presets, MPE. | Arp, Keys, LFO, Envelope 2, Oscillators, Filter, Amp, Output |
| **CombWeave** | Synth | Two banks of up to 128 sine partials on every note - spread linearly, exponentially or as harmonics, folded back or note-locked - each with its own envelope and high-pass. | Comb Osc, Output |
| **Cove Groove** | Synth | Generates noisy hardgroove loops: eight drum lanes with ten fitted sounds each, three drum-machine voices (808, 909, 707 recipes fitted to the machines' measured envelopes and spectra), eight physically modelled kits (808 and 909 fitted to recordings of the machines, Classic, Electro, Large Drums, Metal, Orchestral, World) with a tweak row for the model and a view of each lane's loudness, and your own samples (beside a lane's name), five groove styles, GENERATE / RND, 35 presets, kits, and a phaser, moving band-pass, delay and drive. It follows the DAW's transport or runs on its own tempo. | Sequencer, Kick, Bass, Clap, Closed Hat, Open Hat, Cymbal, Perc, FX Hits, Bus |
| **FM12** | Synth | A 12-operator PM/FM synth with a modulation matrix, user waves (saved with the patch and its presets) and a stereo chorus. | Synth |
| **Frequency Drawer** | Synth | A drawing synth: Paint on the canvas and it plays left to right. It renders in the background, keeps the drawing in the patch and exports it as FLAC. | *GUI only* |
| **GrainFreeze** | Synth | A phase-vocoder player. Load a sound, stretch it in time or freeze it on one spot (Spectral or Cepstral, with glide), scrub its waveform. Keys play it pitched from C4. | Player |
| **Nordic Canvas** | Synth | A patch of nothing but **Nordic** modules on one resizable card. Opens **and saves** `.pch2` patch files, with their eight variations and morph groups; Add Module, Undo / Redo, 70 sounds of its own under Presets. *Aquanode Background Mode* wears the background the app has. Audio In feeds its Stereo In modules. | Its modules |
| **Phizmo** | Synth | The four-sound transwave synth: two transwave oscillators per sound, the arpeggiator, insert effects, a global reverb and performance macros. Its RANDOM badge rolls presets in eight styles, arrows step through the presets (Factory, Gizmo, Classic and the five of PhizmOsc, set up on Phizmo's own knobs), and a die at each waveform rolls a new one. MPE controls each note's bend, pressure (louder and brighter, or what the preset's matrix does with it) and slide (brightness, or the transwave with an MPE module). | Sound, Voice, Osc, Filter, Ring, Bus, Insert FX, Reverb, Output |
| **PhizmOsc** | Synth | A smaller two-oscillator transwave synth with its evolution envelopes, filter, chorus and reverb. Presets carry their wavetables with them; its patch version generates new ones. Arrows step through the presets, and a die at each waveform rolls a new one, or picks one of Phizmo's 36 transwaves. PhizmOsc sounds generally grittier than Phizmo. It has MPE as in Phizmo. | Transwave Osc, Scanner, Mixer, Voice Filter, Bus Filter, Envelope, Pitch Env, LFOs, Voice Bus, Chorus, Reverb |
| **Reflex** | Synth | A three-oscillator VA synth with its arpeggiator, trance gate, delay and reverb; its own preset generator (ten kinds, Super Random, Mutate and Blend) and a crude loader for the `.fxb` / `.fxp` banks of the synth it recreates. | Voice, Effects |
| **SampleField** | Synth | A field of samples: every held key plays them one after another at random, with random pan, rate and level, a time limit and an echo per voice. | Field |
| **Slicer** | Synth | The drum slicer: load a loop, it finds the hits and lays one slice on each key from C1 up, with reverse, loop and mono. Clicks on the waveform add, play, remove or move slices (Remove for touch screens; only Move moves anything), **Random** plays random slices for as long as it is on (Random Bias favours the short or the long ones), **Show Play** lights every slice that plays, and the engine is **Clean** (stereo, high-quality, the sample's own pitch and tempo) or **Lo-Fi** (its earlier mono, linear sound); **To Piano Roll** writes the slices into a Piano Roll that plays it (the first 48 from C2, each as long as it plays). **Keys** switches between Slices on Keys and **One Slice, Chromatic**: the slice you tap in the waveform on every key around Root, pitched by Resample (faster and higher, the tape kind) or Keep Length (its length kept). Patches saved before the Engine switch open in Lo-Fi, as they sounded. | Slice Player |
| **Phrase Maker** | Synth | 12, 16 or 24 lanes of sound, cut into grains and laid out as a beat, a phrase or a loop. A lane holds a sample of yours, any synth of the app (a generator, a plugin with a rolled preset, a module with moved knobs), one you choose, a drum pattern (Cove Groove or a drum kit), or chords from a MIDI Bloom in front of a synth; GENERATE renders every lane faster than real time (about 30 s each, in the chosen key and scale), cuts the renders into grains from milliseconds to seconds, measures each grain roughly (loudness, brightness, noisiness, punch) and lays out the phrase. Lanes show a "rendering" screen while they render. **Live** (off by default, more CPU) plays the grains and filters as they go instead of from bounced loops. The lanes' sounds are always saved inside the patch as FLAC (expect up to about 100 MB with 24 lanes). | *GUI only* |
| **Soundscape Ecology** | Synth | The procedural nature synth: three slots of Biophony, Geophony and Anthrophony models with weather, time of day and stereo placement. | Slot, Field, Gate, Climate, Habitat, Output |
| **Tabla** | Synth | A physically modelled tabla: the bols sit on the keys from C3 up, and the two drums can be clicked or dragged (Slide Mode bends the pitch like a palm on the skin). Resynthesized switches to strokes of a real tabla (the Tabla Kit's models), which still bend live; muted strokes choke what still rings, a tap picks among five dayan strokes by where it lands, and Sympathetic and Bass Coupling ring the modelled skins along. | Bayan, Dayan, Output |
| **Tidebreeze** | Synth | A ROMpler-style synth whose waves are all generated, not recorded: 35 factory waves (airy voices, flutes, strings, bells, organs, surf, whale song ...) built from spectral recipes at load, 55 presets, two layers, an arpeggiator and 17 effects. **ROLL** rolls new presets by category, **ROLL WAVE** new waves, and **LOAD FILE** turns your own audio into a wave. | Wave, Envelope, LFO, Filter, Amp, Arp, Insert FX, Send FX, Output |
| **VirtualDX7** | Synth | The six-operator FM synth with two engines: its native engine, and the bit-accurate VDX7 emulation by chiaccona once you load your own DX7 firmware ROM. Loads any DX7 `.syx` bank. The native engine plays MPE (per-note bend and pressure). | Operator, Envelope, Pitch EG, LFO, Function, Chord |
| **Vita** | Synth | Adapted from the Vital synthesizer by Matt Tytel, under the GNU GPL v3 (`Source/Plugins/Vita/Code/VITAL_LICENSE`). Its bundled libraries (kissfft, concurrentqueue and others) carry their own licences. Vital's name, logo and everything online are removed. The card draws with `juce::Graphics` instead of OpenGL. Adding it asks for the original or **Enhanced Vita**: up to 12 oscillators (FM / RM within each group of three), 3 samplers and 15 filters, each in a list of its own that scrolls by dragging (a scroll bar beside the oscillators and samplers, below the filters, and beside the oscillators on the Advanced page) with + / - at its end; every filter has toggles for all 12 oscillators and the 3 samplers and takes the filter before it; a Drawn filter model (a curve drawn in Vita's line editor, moved by Cutoff, its depth on Resonance); every effect up to three times; everything in the mod matrix. It opens regular Vita patches as they sound. Each oscillator's wavetable menu has Copy settings from the last edited oscillator (in both). | Voice, Osc, Sampler, Filter, Amp, Env, LFO, Random, Macros, Mod, Mono Voice, Mono Env, Mono LFO, Mono Random, Chorus, Compressor, Delay, Distortion, EQ, Effects Filter, Flanger, Phaser, Reverb, Output |
| **Vita FX** | Effect | Vita's effects rack on its own: Audio In through its chorus, compressor, delay, distortion, EQ, filter, flanger, phaser and reverb in any order, with only Vita's effects page on the card. Adding it asks for the original or **Vita FX Enhanced** (every effect up to three times, each copy anywhere in the chain: the three dots on its row). | *GUI only* (the patch version of Vita has every effect as a module) |
| **NoteAdder** | MIDI | Adds notes around the ones you play - manual, scale and custom modes, animation, humanize and decay. | Note Filter, Chord, Transpose, Manual Chord, Scale Chord, Per Note Chord |
| **83ChorusVerb** | Effect | VirtualDX7's effects as a rack: Chorus, Delay, Phaser and Reverb (with Freeze), each with its own switch. | Chorus, Delay, Phaser, Reverb |
| **AlphaBetaFX** | Effect | AlphaBeta's drive, liquid filter and chorus as an effect, in both models (Native and Classic). | Filter, Chorus |
| **AutoMorphEQ** | Effect | Seven bell filters, each morphing on its own between a start and an end frequency and level in one of seven shapes. | Band, Output |
| **Bandpass Modulator** | Effect | A moving band-pass: the band steps through its range at a tempo division (eight modulation types), with distortion, an echo, autopan and skew. **Note Lock** keeps every step on the notes you light up, **MIDI Lock** on the notes you play, and the steps come from seeded random numbers, so a seed always moves the same way. | Effect 
| **CenterComb** | Effect | Up to 129 bell filters mirrored around a centre frequency, with Mirror / Wrap modes and smoothing. | Comb Bank |
| **EcoSee** | Effect | A spectral / cepstral analyser for bioacoustics with a build-your-own 3D view, made with bird calls and field recordings in mind. Audio passes through unchanged. | *GUI only* |
| **FlowEQ** | Effect | Three bell filters whose frequency, gain and Q follow hand-drawn curves (or wavetables), with gesture recording straight from the graph. | Bell, Flow Curve |
| **FullFilter** | Effect | Up to 128 bell filters on the harmonics of the played note, up to twelve notes at once. | Bell Bank |
| **Phorest** | Effect | The deep phaser: up to 48 allpass stages swept by seven LFO shapes (or by hand), with feedback, stereo offset, detune and Dry Cancel. | Phaser |
| **PrecisionUtility** | Effect | A channel utility: up to 10 s of latency, a blendable polarity invert, a volume per channel and stereo placement of each input. Bit for bit transparent at its defaults. | Utility |
| **Resonate** | Effect | A seven-voice tuned resonator with four engines (Modelled, Native, Crisp, Dark), which keeps its tuning when you switch between them. Notes on MIDI In retune it. | Bank |
| **SpectralCompare** | Effect | A live spectrogram with the Side In laid over it, a delta view and spectral EQ drawing. | *GUI only* |
| **SpectralCompress** | Effect | A spectral OTT-style compressor with a drawable target curve. | *GUI only* |
| **SpectralFilter** | Effect | Draw per FFT bin a gain (+-24 dB), a phase turn, a frequency shift and a pan over the live spectrum, each with Strength, Shift and Auto scrolling, a Frequency Window and Export IR. | Curves |
| **SpectralStereoize** | Effect | Draws the stereo width per frequency, from mono to extra wide. | Width |
| **Springer** | Effect | A spring reverb of up to seven coupled coils, from dub springiness to phasing laser sounds; its patch version lays the coils out as a ring you can re-patch. | Coil, Output |
| **TapElectric** | Effect | Tape deck character: electric hum with six harmonics, shaped tape noise, drift, wobble and saturation. | Hum, Tape Noise, Tape In |
| **Vocode** | Effect | A filter-bank vocoder with up to 256 bands; **Width** goes from narrow ringing bands to wide washy ones. **High Quality** is smoother and clearer, with steeper bands. | Vocoder |
| **Aquanode Modular** | Workspace | Loads a whole second Aquanode Modular onto one card, with its own patch, sidebar and Random Preset. It can go five levels deep. | *GUI only* |
| **Fruit DAW** | Workspace | A pattern-based song arranging workspace on one card, in four windows, every sound running on its own inner Aquanode engine. **Channel rack:** 99 lanes for any synth module or synth plugin; tap a lane to load or open it, long-press to replace or remove it. **Piano roll:** 99 patterns, any lane in any pattern, with **Rec** to play notes straight in on a 1/16 grid. **Playlist:** 99 tracks for patterns and audio files of any length, MP3/FLAC/WAV supported with tempo detection and stretching to the song's tempo, a tool list for drawing, cutting, trimming, fading and slipping clips, a loop region that **Save Region** exports as a seamless FLAC, and **Knob Record** clips that move any knob along a drawn curve. **Mixer:** 99 inserts and a master, each with up to 10 effects, fader, pan, polarity inverter, a latency readout and up to nine sends (a send at 0 % is a sidechain only). Render to File plays the song too. **To Patch** splits the four windows into four separate cards, handy on a phone. | the four windows as four cards |
</details>

<details>
<summary><strong>Nordic (164)</strong></summary>

In Plugin Modules > Nordic, each Nordic module is named *Nordic - Module*. The knobs are kept like in the original, so its patches map one to one and compatibility with the original is preserved. The sound engine is remade completely by ear, no original code of the synthesizer that inspired Nordic is inside Aquanode Modular, everything is remade from scratch. If they need too much CPU, use the CPU > Process 96 kHz modules at 48 kHz function in the top bar (which may also sound a little darker).

| Kind | Modules |
| :--- | :--- |
| In and Out | Device Controls, Effects In, Keyboard, Mono Keyboard, Note Detector, Quad In, Quad Out, Status, Stereo In, Stereo Out |
| Oscillators | DX Operator, DX Router, Drum Synthesizer, Dual Oscillator, Master Oscillator, Metallic Noise, Noise, Noise Oscillator, Oscillator A, Oscillator B, Oscillator C, Oscillator D, Percussion, Phase Mod Oscillator, Shape Oscillator A, Shape Oscillator B, String Oscillator |
| Filters | Equalizer 2 Band, Equalizer 3 Band, Equalizer Peak, Filter Classic, Filter Comb, Filter High Pass, Filter Low Pass, Filter Multi, Filter Nordic, Filter Phase, Filter Static, Filter Voice, Vocoder, Wah Wah |
| Shapers | Clip, Overdrive, Rectifier, Saturate, Shape Exponential, Shape Static, Wave Wrapper |
| Envelopes | Envelope ADDSR, Envelope ADR, Envelope ADSR, Envelope ADSR Mod, Envelope AHD, Envelope AHD Mod, Envelope Decay, Envelope Hold, Envelope Multi |
| LFOs | LFO A, LFO B, LFO C, LFO Shape A |
| Mixers | Crossfade, Fade 1 to 2, Fade 2 to 1, Mixer 1-1 A, Mixer 1-1 Stereo, Mixer 2-1 A, Mixer 2-1 B, Mixer 4-1 A, Mixer 4-1 B, Mixer 4-1 C, Mixer 4-1 Stereo, Mixer 6 Pans, Mixer 8 Faders, Mixer 8-1 A, Mixer 8-1 B, Pan |
| Levels | Constant, Constant Switch M, Constant Switch T, Envelope Follower, Level Add, Level Amplifier, Level Converter, Level Modulator, Level Multiplier, Minimum Maximum, Modulation Amount, Noise Gate |
| Delays | Clocked Delay, Delay A, Delay B, Delay Dual, Delay Eight Taps, Delay Quad, Delay Single A, Delay Single B, Delay Stereo, Shift Register |
| Effects | Compressor, Digitizer, Flanger, Frequency Shifter, Phaser, Pitch Shifter, Reverb, Scratch, Stereo Chorus |
| Logic | Analog to Digital, Binary Counter, Clock Divider, Compare Signals, Compare to Level, Counter 8, Digital to Analog, Flip Flop, Logic Delay, Logic Gates, Logic Inverters, Logic Pulse |
| Switches | Multiplexer 1 to 8, Multiplexer 8 to 1, Multiplexer 8 to 1 X, Sample and Hold, Switch 1 to 2, Switch 1 to 2 M, Switch 1 to 4, Switch 1 to 8, Switch 2 to 1, Switch 2 to 1 M, Switch 4 to 1, Switch 8 to 1, Switch On Off M, Switch On Off T, Track and Hold, Value Switch 1 to 2, Value Switch 2 to 1, Window Switch |
| Sequencers | Clock Generator, Sequencer Controlled, Sequencer Event, Sequencer Levels, Sequencer Notes, Sequencer Values |
| Notes | Glide, Key Quantizer, Level Scaler, Note Quantizer, Note Scaler, Partial Quantizer, Pitch Tracker, Zero Crossing Counter |
| Random | Random A, Random B, Random Clocked A, Random Clocked B, Random Pattern, Random Trigger |
| Whole Patch | Morph Dials, Morph Pad, Mutator, Preset Generator, Variations, Voice Mode |
</details>

<details>
<summary><strong>Effects (59)</strong></summary>

| Module | Description |
| :--- | :--- |
| 3-Band Compressor | Upward and downward compression in three bands. |
| ADSR Delay | Delay with a shapeable envelope per repeat. |
| Align | Sub-sample delay, volume and polarity per channel. |
| AquaChorus | Liquid chorus / flanger. |
| AquaReverb | 8-line FDN reverb with Freeze. |
| Band Splitter | Splits audio into 2 - 7 bands (Linkwitz-Riley, summing back flat). |
| Bitcrush | Bit-depth reduction. |
| Chorus | Stereo chorus. |
| Circulator | Deep phaser of up to 64 allpass stages around a centre frequency, note or played key, with focus, feedback, spread and stagger. |
| Clip Drive | Clipper that folds back the detail it cuts, so transients survive. |
| Clip Preserve | Nothing clipped away: what would pass 0 dBFS (or the Ceiling) is mirrored back down or wrapped round from the floor, again and again however loud. Anti-aliased. Its Graph shows the spectrum or the waveform (Wave: the input times Drive against the Ceiling lines, and the folded output). |
| Compressor | Stereo-linked compressor. |
| Convolver | Loads any impulse response file (reverb, cabinet, anything) and convolves with it, true stereo; Length, Reverse, Normalize, Pre-Delay, cuts, Width. The IR is saved in the patch. |
| Delay | Tempo-synced stereo delay. |
| Drive | Tube, tape, fuzz or crush distortion with auto gain. |
| Dub Echo | Two-head tape echo: dark, saturating repeats, wow, flutter and tape noise, runs into self-oscillation, with a playback hiss and Echo Noise recorded into the repeats. |
| Tape Echo | Dusk Audio's Tape Echo 2: a component-modelled three-head tape echo with a spring reverb, 12 head and spring modes, a motor that glides, Intensity into self-oscillation, Bass / Treble on the echoes, Wow & Flutter, Tape Age, Noise, Sync to the patch's tempo. |
| Echo | Tape-style delay with wobble. |
| Ensemble | Chorus, phase and three-phase ensemble. |
| FET Compressor | A FET limiting compressor: Input into a fixed threshold, Output, Attack 20 to 800 microseconds, Release 50 ms to 1.1 s, Ratio 4, 8, 12, 20 or All (every button in: the curve turns over and it smashes, dirtier). The FET adds second harmonic as it works. Mix, Side In; a needle meter shows the gain reduction. |
| Flanger | Classic flanger. |
| FM | Cross-modulates two signals. |
| Free Delay | Any delay time from a fraction of a sample to 10 seconds, from combs to echoes. |
| Granulation | The Granulator's engine as a live effect. |
| Impulse Response Foundry | Turns a recording or file into an impulse response and convolves with it. |
| Limiter | Zero-latency peak limiter. |
| Trance Gate | A step gate in time with the tempo: up to 32 steps on or off (tap or drag on the card; Connect joins steps into one long one), Rate, Attack, Release, Length, Depth and Mix; quick patterns and shifts on the card. Reset In and the host starting put it on step 1; Gate Out carries the gate. |
| Noise Exciter | Band-passed noise that follows the sound - bright crunch on a sub bass, air on a pad, not distortion: Follow (envelope or waveform), Squash (OTT-like evening out), Freq (1 kHz by default), Width, Track. |
| Opto Compressor | An optical leveling compressor: smooth, slow to grab, with a release that remembers (after a short peak it lets go quickly, after long hard compression half goes at once and the rest drifts back over seconds). Peak Reduction, Compress (about 3:1) or Limit (about 10:1), Emphasis for the sidechain's highs, Gain through a gentle tube-like stage, Mix, Side In; a needle meter shows the gain reduction. |
| Phaser | 2-12 stage phaser. |
| Resonator | One resonator with all of Resonate's engines. |
| Reverb | Algorithmic reverb. |
| Reverser | Plays each window (1/2 to 1/32 bar, or free ms) backwards, smoothly crossfaded; its latency (one window) is reported. |
| Rotary | Rotating speaker cabinet adapted from Paul Kellett's Leslie (MIT licence): drum and horn with their own speeds and inertia (Stop / Slow / Fast), throb, width and the horn's Doppler. |
| Sidechain Comp | Ducks the input by the level of Side In. |
| Sidechain Limiter | Holds input A down by what Side In B plays: Limit under a ceiling, Compress with ratio and knee, or Make Room so that both together stay under the ceiling. Its graph shows both sounds, the gain and the threshold to drag. |
| Sine Filterbank Retuner | A bank of band-pass filters (55 Hz - 5 kHz, sixth-tone spacing) whose levels drive sines - a classic additive resynthesis - retuned by a note matrix or by MIDI, every partial pulled to the nearest allowed note. |
| Smooth Hall | Smooth FDN hall. |
| Spline Folder | A wavefolder you draw: points joined by a smooth spline or, with Curve Linear (or Tension 0), straight lines (piecewise linear), and any point can hold a jump, a discontinuity for wraps and steps. Drag points, tap to add or remove, hold a point for a jump; Shapes has ready folds, steps, wraps and random curves, and Make Odd. Outside folds, wraps or holds what passes the edges. Anti-aliased (the spline's exact integral), DC-blocked; Bias In sweeps the fold. |
| Shimmer Reverb | Bloom Reverb with a pitch shifter in its feedback: the tail climbs (or sinks) an interval with every pass; Shift -24..+24 st, Cents. |
| Spring Reverb | Physically modelled spring reverb fitted to measured tanks: the Tank model's dispersive springs give the classic drippy chirps bending up to the springs' top end (Chirp Tone moves it, like a thicker or thinner spring), Blur Rate blurs the later passes into the wash, Drip adds the bright falling chirps; the older Coils model is still there. |
| SR Reduce | Sample-rate reduction. |
| Stereo Delay | Stereo / cross delay. |
| Stereo Phaser | Stereo phaser with resonance. |
| Stereo Width | Mid/side widener with bass mono. |
| Stutter | Catches a slice (1 bar to 1/64, or free ms) and repeats it while Stutter is on; Gate, Decay, Ramp (pitch per repeat), Smooth. |
| Tape Stop | The tape slows to a halt (Stop Time, Curve) and spins up again (Start Time) - an on/off for a lane or a button. |
| Tape Wobble | Wow, flutter, saturation and dropouts. |
| Vocoder | Classic vocoder. Quality High is smoother and clearer and reaches up to 16 kHz. |
| Wah | Auto, LFO or pedal wah. |
| Waveshaper | Distortion with selectable curves. |
| Beat Stretcher | Time and volume bent over a bar: a Time curve says how far behind the sound plays (Half Speed, Tape Stop, Stutter, Repeat Beat, Reverse, Scratch... or Drawn on the card), a Volume curve gates, pumps and fades it, at the patch's tempo over 1/4 bar to 2 bars; it jumps back to the live sound at every cycle, crossfaded. Engage for a lane or a MIDI knob, Start With the Beat or On Engage, Trig In. |
| Beat Repeat | Catches a slice on the beat and stutters it: every Interval (at the Offset sixteenth) it rolls Chance, then repeats a Grid-long slice for Gate sixteenths, each repeat Decay quieter and Pitch lower. |
| Multiband Delay | Three bands (Low, Mid, High, split where the X knobs say), each echoing on its own: its own time, feedback and level - a bass that repeats on the beat under highs that scatter. |
| Modal Body | Plays any sound into a resonating object: up to 24 tuned modes shaped like a bar, a plate, a drum skin, a glass, a tube or a wooden box. |
| Bloom Reverb | A reverb that opens like a flower: Bloom smears the sound through long diffusers before it reaches the room, so the reverb grows instead of answering at once. |
| Spring Tank | Four springs in a tank, after smiarx's AELAPSE: each a loop through a long chain of all-passes that turns every echo into the spring's chirp, the springs passing sound to one another on every round trip. |
| Nyquist Folder | A lower Nyquist for any sound, as FM12's Nyquist Limit: what lies above it folds back under it, mirrored. |
| Quadrature Stereo | Stereo that folds back to mono cleanly: left and right are the same sound 90 degrees apart at every frequency (two all-pass chains), so their sum keeps the same level everywhere - no comb filtering. |
</details>

<details>
<summary><strong>Filters (28)</strong></summary>

| Module | Description |
| :--- | :--- |
| 3-Bell EQ | Three bells on a draggable curve. |
| Bandpass | One band, Q 0.3 to 150, 12-48 dB/oct, its centre free or locked to the notes of a scale (with glide and keytracking, which its graph follows). |
| Bell | A single peaking band. |
| Center Comb | Peaking filters spread around a centre frequency. |
| Comb Filter | Delay-line comb that rings at a pitch, tuned in Hz or by Note (and Fine in cents); Key Track tunes it to the note played (or to the notes patched into its Midi In: an Arp's, a Piano Roll's), Vel Track lets softer notes ring less. |
| Comb Filter Stereo | Up to 16 combs tuned (in Hz or by Note) and spread (Detune, Harmonics, Odd Harmonics, Octaves, Fifths or a Chord's notes) across the stereo field, self-resonating past 100 % Feedback; Damping, Low Cut, Stiffness, Mod, Freeze, Key Track. |
| Dual Filter | HPF into LPF with self-oscillating peaks. |
| Formant Filter | The vowel bank applied to any audio. |
| Highpass | 12 or 24 dB highpass. |
| Ladder Filter | Transistor-ladder filter with drive. |
| Lowpass | 12 or 24 dB lowpass. |
| Multimode Drive Filter | The AquaFilter plugin's core: a saturating ladder (12/24 dB, and a hotter 24+) and an SVF band/highpass, with Drive before it. |
| Notch | Narrow band cut. |
| Playable EQ | Up to 12 bell, band-pass or notch bands tuned to the notes you play (and their harmonics); MPE slides each peak with its note. |
| Pitch Lock Filter | Dampens every note not in the chosen pitch classes. |
| Resonance Suppressor | Finds and cuts resonances as they happen, with no latency; optional sidechain and a drawable sensitivity curve. |
| Shelf EQ | Low shelf, mid peak and high shelf. |
| SVF Filter | State-variable LP / BP / HP. |
| Tube Program EQ | A passive tube program EQ with its famous low-end trick: Boost and Atten at the same low frequency (20, 30, 60, 100 Hz) do not cancel, the very lows rise with a bump and a dip opens right above (at 60 Hz, both at 5: about +3.6 dB at 48 Hz, -2.7 dB at 110 Hz). A high boost bell (3 to 16 kHz, Bandwidth sharp to broad) and a high attenuation shelf (5, 10, 20 kHz), a tube make-up stage, Output, EQ In/Out. Its curve shows from the start, worked out from the very filters it runs. |
| Warm Ladder | A warm 24 dB ladder. |
| Filter Table EQ | A wavetable of EQ curves: eight frames per table (vowels, dark to bright, petals opening, a walking comb ...), and Position glides through them - put an LFO or an envelope on Position and the sound's colour travels. |
| Equal Loudness | An EQ from the ear's equal-loudness contours (the Fletcher-Munson curves, as ISO 226:2003 has them), convolved as an impulse response. |
| Graphic 7 EQ | Seven filters, a dot for each on the graph: drag a dot sideways for its frequency, up and down for its volume, the wheel (or a right-drag) for its Q; the dots glide, and Key Track moves them all with the keys. |
| Ripple EQ | An EQ curve shaped like a wave packet: ripples that build up towards Center and die away again (Width octaves wide, Ripples per octave, Depth dB tall). |
| FM Filter | Two-operator FM whose spectrum is the filter: a carrier at Pitch and a modulator at Pitch x Ratio with Index - the curve has a peak wherever that FM tone has a partial, as tall as the partial is loud, Width cents wide, with Floor ... |
| Audio to Filter | The spectrum of a sound becomes the filter: every 2048 samples of Shape In are measured, and where that sound is loud Audio In passes, where it is quiet Audio In goes down (to Floor). |
| Tilt EQ | Tilts the whole spectrum around Pivot: Tilt dB per octave, + brightens (the highs up, the lows down), - darkens. |
| Pan Filter | Splits the sound with a filter - a band, the lows or the highs - into that part and the rest (the original with the part phase-inverted out), and gives each its own pan and level. |
</details>

<details>
<summary><strong>Spectral (13)</strong></summary>

| Module | Description |
| :--- | :--- |
| Pitch Shifter | Grain-based pitch shifter, ±2 octaves. |
| Live Pitch & Formant | The incoming sound at another pitch (±2 octaves, cents) with its formants moved on their own (Keep or Follow Pitch, ±12 st): Rubber Band's live R3 shifter, Quality Live or Fine; its delay (about 55 / 65 ms) is reported, Mix delays the dry sound to match. |
| Cepstral Morph | Cross-synthesis: the carrier takes on the modulator's spectral envelope. |
| Spectral Delay | A drawn delay time per FFT bin. |
| Spectral Enhance | Pushes bins toward a drawn target curve. |
| Spectral Filter | A drawn per-bin gain curve. |
| Spectral Freeze | Freezes the sound in place. |
| Spectral Gate | Per-bin gate against a drawn threshold. |
| Spectral Morph | Morphs one spectral envelope toward another. |
| Spectral Pitch Quantizer | Polyphonic FFT pitch mapper built on published pitch-estimation research (Klapuri). Moves every partial to the note a 12 x 12 matrix says, with Dry/Wet, Wet Gain and Air; Root and Scale stamp the matrix with a scale. Tapping a column twice deletes that pitch class (its partials removed, in every engine); tapping it again brings it back. **Fizzle** leaves a deleted pitch class's quiet partials behind, a fine top instead of silence. Engines: **Multi** (the default), **Mono**, **Bright** (with Pass Quiet, Flicker, Snap and a MIDI In whose held notes pass unquantized), and two that find whole notes and move each with its harmonics (up to **Note Limit** at once). **MIDI In** takes the notes held on its MIDI In instead of guessing what polyphonic input it might be, **Measure Notes** learns each note's spectrum (detune, stretch, harmonic levels) from what comes in, many notes at once, into a table kept with the patch until it is pressed again, **Learn Template** takes the template from a held note, **Shape Gain** (off by default, my own design) scales each harmonic of every note by the template's level for it, and **Match** sets how a note's harmonics are estimated, using distance measures like Bhattacharyya (the default) or Itakura-Saito. The default matrix sends C to G#, C# D D# to A#, E F F# to C#, G G# A to D# and A# B to F#, a setting that sounded really smooth on a track of mine. **Klapuri** sums each candidate's harmonics in a whitened spectrum (after A. Klapuri, ISMIR 2006). |
| Spectral Volume Imprint | Input A keeps its sound but gets the loudness of input B, band by band: Copy, Follow or Duck, in 4 to 1024 bands. FFT sets how finely it hears (longer) against how quickly it reacts (shorter). |
| Paulstretch | Live Paulstretch: whatever comes in is caught and stretched, softened into a slow, smooth pad, endless with Freeze. |
| Spectral Difference | Two sounds in, their difference out, bin by bin: A - B is what A has more of than B (at A's phase), B - A the other way round, Both Ways wherever they differ (at the louder one's phase). |
</details>

<details>
<summary><strong>Input / Output (5)</strong></summary>

| Module | Description |
| :--- | :--- |
| Audio In | The host's audio input, with a level knob. |
| Audio Out | The patch's output, with Level and Soft Clip, an oversampled soft limiter that never passes 0 dBFS (off by default: turn it up for it, at 0.65 ms of latency). |
| MIDI Controls | Pitch bend, mod wheel, aftertouch, any CC and the sustain pedal as cables; sets the bend range. |
| MIDI Learn | One control of your MIDI controller driving any knobs across their range, like a Macro. |
| Keyboard MIDI | The keys you play as a MIDI Out cable: into a Key Track Midi In, or into the drums and Droplets. |
</details>

<details>
<summary><strong>Utilities (72)</strong></summary>

| Module | Description |
| :--- | :--- |
| A/B Fader | Fade smoothly from A to B (the default), or at equal power (Equal Power, the Crossfade module's way), or listen to A, B or their difference - without clicks. |
| ADSR | Per-voice envelope. |
| Always MIDI | Holds one note forever so a generator drones. |
| Analog EG | RC envelope with delay and hold. |
| Arp | Arpeggiator with chance and ratchets. |
| Audio Thru | Passes audio unchanged, as a cable junction. |
| Automation Lanes | Four drawn or rolled automation lanes up to 8 bars, each with its own step, and every step its own shape (ramp, slanted ramp, stairs, sine, random, on/off, spline, draw); four outputs; from the sidebar optionally wired to four random effects. |
| Chord Name | Names the chord being played (keys or its MIDI In): Cmaj7, F#m7b5, Gsus4/D, with the notes and bass. |
| Clock | Tempo-synced pulses with swing. |
| Crossfade | Equal-power A/B mixer. |
| Curve CV | A drawn control curve, looped or one-shot. |
| Curve Env | DAHDSR envelope with curves. |
| DAW Mod | A host-automatable parameter as a modulation source (24 slots). |
| DC Blocker | Removes DC offset. |
| DC Offset | Shifts and scales a signal. |
| Discard MIDI | Blocks chosen note classes, or all notes; Global Mode keeps every played key to a key and scale. |
| Draw LFO | An LFO you draw by hand. |
| Env Follow | Turns audio into a modulation signal. |
| Euclid | Euclidean rhythm generator with chance and ratchets. |
| Formula Control | A control signal written as a formula of x, y, z, w, knobs a to d to influence them, and time, with a list of all functions: choose one and it goes into the formula around what is selected. |
| Fruit Arranger | The playlist of a song made in the patch: every piano roll with its synths and their effects is a numbered pattern; pills of patterns, knob automation (Modulate Parameter) and samples go on any track, each clip with its own tools (draw, cut, trim, fade, mute, slip) and audio files of any length, MP3/FLAC/WAV included. **Rec** writes knob movements into automation clips. Only linear input patterns play (lanes that do not intersect with others). Latency compensation is added inside, in its own transport or the host's. |
| Gate | 1 while a note is held. |
| Inertia | If used, module knobs of the patch follows your live movements smoothly and a bit delayed by the Time set here; a switch extends it to knobs moved by cables. |
| Inspector | Measures any module's frequency response: one Inspector before it as the generator, one after it as the analyzer - magnitude and phase, with the latency found or set by hand. |
| KeyTrack | The note's pitch as modulation; after the voices are mixed it follows one key (Source: last, lowest or highest held) with Glide; Mode Mono gives that gliding key to every voice; or the notes patched into its Midi In. |
| L/R Splitter | Splits stereo into left and right. |
| Latency | Delays a chain by milliseconds (to the hundredth) or by blocks, to line it up with another; reported to the host. |
| LFO | Per-voice LFO; free-running when it only feeds global modules (a 303 playing its grid, effects). |
| Logic | Boolean and comparison logic on gates. |
| Macro | One knob that turns many. |
| MIDI Add | Adds up to seven notes (a chord menu, Show Visuals for the keyboard); MPE notes keep their bend, pressure and slide. |
| Microtuning | Historical, world and equal tunings or a Scala file, for the whole patch or one MIDI chain. |
| Midi Trigger | A modulation curve you draw (freely or in steps, or one of 17 shapes), started by every key: once, looped or back and forth, its Length in ms or beats; one curve for all keys or one per note. |
| Mixer | Four-channel mixer. |
| MPE | Each note's Slide, Pressure and Bend as cables; Ignore Default MPE Map makes what it sends into a synth replace that synth's own use of it; Slide > Wavetable sets how far Slide moves a wavetable position each way. |
| Multi LFO | Tempo-synced shape LFO with colour-bass shapes. |
| Note Random | A random value per note or per key. |
| Panning | Stereo balance. |
| Piano Periodogram | The sound over 88 keys: each tone a spike placed where its pitch lies, the keys that sound lit; Low / High, Quality, Smoothing, Floor. |
| Periodogram | x = frequency, y = amplitude. Up to three sounds over each other (Cyan, Pink, Yellow), or with Delta Yellow becomes Cyan minus Pink; Graph or Bars, Reassign for every partial at its true frequency, Speed from Very Fast to Slow, a faint slow Envelope (or Hold). The init patch has one listening to the output. |
| MPE Piano Roll | A looping roll of MPE notes drawn as lines in any direction (On Notes or Between Notes, a Slope for straight sweeps, A4 420 - 460 Hz), bent with Curve, joined with Join (line or spline), moved with Move, copied with Copy, each with its own Pressure or Slide drawn in green, with a loop interval drawn on the ruler and a Scale Lock (the level stretches of the notes go to the scale, the slides between keep their shape); its MPE Out connects only to modules and plugins that play MPE (listed in its description; the plugins are Vita, Aquatique, VirtualDX7's native engine, AlphaBeta, Aqua Vibrio, AM-20, AliasSynth, Aquanova, Phizmo, PhizmOsc, Reflex, Additive Keys, FM12, Tidebreeze and Bassmaker). |
| Piano Roll | Resizable looping note sequencer, up to 256 bars, with MIDI file import/export, Rec for what you play, copy / paste / duplicate, a loop interval drawn on the ruler and a Scale Lock (a root and a scale every note lands on). |
| Polyphony Sum | Scales the level to the number of voices reaching it so chords don't get louder. |
| Quantize | Snaps a pitch signal to a scale. |
| Random LFO | Smooth, stepped or chaotic random modulation. |
| Record | Records whatever reaches it; the take is saved with the patch. |
| Reroute Send / Reroute Return | Audio across the patch on eight buses, without a cable. |
| Ring Mod | Multiplies two signals, or In A with a sine of its own that Key Track can tune to the note. |
| S&H | Clocked sample & hold. |
| Skew LFO | Skew-morph LFO. |
| Slew Limiter | Limits how fast a signal changes. |
| Piano Spectrogram | The sound over 88 keys as traces rising from each key, as bright as they are loud; Low / High, Quality, Speed, Smoothing, Floor. |
| Spectrogram | x = time, y = frequency, brightness = amplitude. Three inputs (Cyan, Pink, Yellow) whose colours add up like light, or with Delta Yellow shows where Cyan and Pink differ; Reassign on or off (Accuracy: how far a reassigned point may move and still be drawn, stricter the higher), Draw Sharp or Smooth, a faint slow average spectrum (Envelope) at the right edge. Decimate (Off by default) trades time for finer frequencies; Speed Lock keeps the scroll speed while it does. |
| MIDI Bloom | Lush chord progressions from one held note (it sets the key) or Autoplay, in eight characters from Mellow 7ths to Quartal & Penta; Extra Bass, Transpose; Rec to .mid. |
| MIDI Rain | Short notes falling around the played notes, moving as the Bandpass Modulator does, locked to pentatonics, held or chosen notes; Rec to .mid. |
| MIDI Stamp | Ready-made MIDI clips behind eight stamps (Pad, Chord Stab, Lead, Bells, Arp, Bass, Acid Line, Beat), varied each time; To Piano Roll, Save MIDI. |
| Step Seq | 16-step pitch and gate sequencer with chance and ratchets. |
| Tempo | The patch's tempo as a knob, so it can be automated; the top bar's BPM shows it and turns it (only shows it while the knob is modulated). Tempo Out gives a lane its own tempo (into Tempo Ins). |
| Text | A note on the patch: type anything, kept as typed in the patch and its presets. |
| Tuner | Shows the note, cents and frequency of the input. |
| Vector | Vector-synth joystick mixing four sources. |
| Velocity | Note velocity as modulation. |
| Volume | Level control with a modulation input. |
| VST3 Plugin | Loads one of your VST3 plugins into the patch, with its own window and a Block Size choice (32 samples by default). Windows and Linux only. On Android and the web page, a patch's VST3 Plugin is not available there, so the module simply passes the sound through. |
| Waveform Viewer | An oscilloscope, no FFT: x = time, y = amplitude (+-1 = full scale). Up to three sounds (Cyan, Pink, Yellow), or with Delta Yellow becomes Cyan minus Pink; Time 0.5 ms to 2 s, Zoom, Trigger (Free, Rising, Falling) at Level holds a periodic wave still, Channel Mid / Left / Right, Freeze, Thru. |
| CPU / RAM | How much the patch costs. |
| XY | A pad for two sources: X is how much of A, Y how much of B - bottom left both silent, top right both full, along the bottom only A, up the left only B. |
| State Morph | One knob from a stored state of the whole patch (Store A) to another (Store B): every knob that differs moves - frequencies in equal ratios, stepped knobs in their steps, choices switching halfway. Cable an LFO or envelope into Morph to travel between the two sounds (the Mutator strip has the same A <-> B as a slider). |
| Super MIDI | Unison for any synth: each note played as several slightly detuned copies, as the Super oscillator stacks its saws. Only works when MPE is active. |
| Phase Inverter | The sound upside down: every sample times -1, on both channels. |
| Random Sweep | Sample and hold where each hold is a sweep: every step picks a new range (From, To) and a new speed, and an LFO sweeps between them at that speed until the next - sometimes slow, sometimes fast. |
| Audio LFO | An LFO from very slow up to audio rates (20 kHz): on a cutoff or a pitch it makes AM- and FM-like sounds; Random S&H holds a new random step every cycle. |
</details>

For Limiting RAM usage, the Sampler Modules (Sampler, Multipart Sampler, Sample Foundry, Paulstretch Sampler and Multi Sample) only load the first 10 to 20 Minutes of any sound file (depending on OS). This limits RAM usage to at most a few hundred MB. Fruit DAW does not have this limitation by using buffers.

## How to build directly on GitHub

Compiling Aquanode Modular on GitHub directly is possible, free for public repositories and will compile:
  Windows    Standalone .exe, VST3 synth, VST3 effect
  Linux      Standalone, VST3 synth, VST3 effect
  Mac        Standalone .app, VST3 synth, VST3 effect (Apple chips and Intel in one file)
  Web        one .html page

Android (.apk) is ready in the build file too, but switched off as I sign this one locally with my .jks keystore authentification.
These names and places have to stay as they are, next to the "Source" folder:

  .github/workflows/build.yml           
  Aquanode_Modular_Windows_Synth.jucer  
  Aquanode_Modular_Windows_FX.jucer
  Aquanode_Modular_Linux_Synth.jucer
  Aquanode_Modular_Linux_FX.jucer
  Aquanode_Modular_Mac_Synth.jucer     
  Aquanode_Modular_Mac_FX.jucer         
  Aquanode_Modular_Android.jucer        

Build it by going to Your repository > Actions > "Build" on the left > "Run workflow" on the right
When it is done, the files are at the bottom of that page under "Artifacts" for 90 days, copy them to the release.
JUCE is fetched as JUCE_VERSION: 9.0.6, the web version has its own in Source/Web/build.py.

Mac files are not signed or notarized, as only certified Apple Developers can do this.
If you download them, allow them in System Settings > Privacy & Security > "Open Anyway". 
For the VST3 you may need to run: xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/Aquanode*.vst3

Android needs a key to sign the app. The key goes into GitHub's "secrets":
  a) Turn the .jks file into text. Windows, in PowerShell, in the folder with the file:
       [Convert]::ToBase64String([IO.File]::ReadAllBytes("$pwd\aquanode_release.jks")) | Set-Clipboard
     Linux:  base64 -w0 aquanode_release.jks
     Mac:    base64 -i aquanode_release.jks | pbcopy
  b) On GitHub: your repository > Settings > Secrets and variables > Actions > New repository secret
       Name: ANDROID_KEYSTORE_BASE64       Secret: paste the text from a)
       Name: ANDROID_KEYSTORE_PASSWORD     Secret: the password of the key
       
---

## Credits

Aquanode Modular was created with heavy assistance by Claude, the AI by Anthropic.

A few of the plugins inside Aquanode Modular are modelled after other instruments, by ear or by measuring their sound from the outside. Other than the open source plugins like Vita, none of the remodelled plugins contain original code, wavetables or samples of the instruments they are modelled after; what they play is generated by their own recipes, or loaded from the user's own files.

For example, measuring and studying from the outside should be allowed in the EU by the Software Directive 2009/24/EC, which protects a program's code but not the ideas and principles behind it, including its interfaces (Art. 1(2)). A lawful user may observe, study and test how a program works to find those ideas and principles (Art. 5(3)), and any licence term that forbids this is void (Art. 8). Each country has this in its own law, Germany for example in §§ 69a-69g UrhG.

Product names mentioned in this README belong to their owners and only say what a file format or a plugin relates to.

- **Additive Keys** is loosely inspired by a 90s hardware additive synthesizer.
- **AM-20** (AM simply as acronym for "Aquanode Modular") is modelled after measurements of a classic 1978 semimodular mono synth. All presets except part of one (Vaporizing Pad) of a larger patch I love, are original.
- **AlphaBeta** is a tribute to LinPlug Alpha 3, a classic smooth-filter freeware synth of the 2000s; it reads and writes presets in that synth's `.fxp` / `.fxb` format (worked out from the structure of preset files). Its own presets are mine; its randomizer draws on generalized settings per sound category, not on any preset.
- **Aqua Vibrio** is a virus-style classic virtual-analog hardware synth. None of its wavetables are remade or included.
- **Aquatique** is modelled after a classic big-wavetable software synth. Its wavetables are not included; similar ones are generated by its own recipes instead. No preset of it has been remade, but classic dub techno chords found their way, in a generalized form, into Aquatique's Dub Techno chord generator.
- **AudioStretcher**, Fruit DAW (stretching a sample to the song's tempo), Live Pitch & Formant and Sample Foundry (its Complex modes) use the **Rubber Band Library** by Breakfast Quay (https://breakfastquay.com/rubberband/), under the GNU GPL v2 or (at your option) any later version (`Source/Plugins/AudioStretcher/Code/Rubberband/COPYING`).
- **Bassmaker** is modelled after recordings of a mid-1990s analogue bass module. It contains no part of its ROM and none of its presets.
- **Dual VCO** (its Synth engine and most of its presets) and **Rotary** are adapted from **JX10** and **Leslie** by Paul Kellett, under the MIT licence: Copyright (c) 2008 Paul Kellett. The notice is also in the sources (`Source/Modules/Shared/RotaryCabinet.h`, `DualVcoAnalogModule.cpp`).
- **Fruit DAW** and **Fruit Arranger** are an hommage to my favourite DAW. They cannot load the files of the DAW that inspired them; their design idea was adapted from a single screenshot, in my own colour theme.
- **Growl** and the growl presets and random generators of **Vita** are inspired by well-established colour bass presets. They are built from recipes, not from measured or copied preset values.
- **Nordic** rebuilds a Swedish virtual-analogue modular of 2003 by listening only: test patches played in its freely available demo, recorded and measured; its program was never opened. The modules the demo keeps switched off (DX Operator, DX Router, Vocoder, the audio inputs) follow its manual and the published laws of the classic six-operator FM synth. None of its factory patches are included; the 70 sounds are Aquanode Modular's own. `.pch2` files are read and written from the structure of the files.
- The **303** module's engine "Lemus" (Legacy Electronic Music Systems) is the circuit simulation of **ro-mono-303 / Lemus** (https://github.com/lemus-dev/lemus, https://lemusdev.org), under the GNU AGPL v3 (`Source/Modules/SoundGeneration/Oscillators/Lemus303`). Only what works without a ROM was taken over; the sequencer stays the 303 module's own. Thank you, Lemus!
- **Paulstretch** and the **Paulstretch Sampler** follow the published idea of **Paul's Extreme Sound Stretch**, who gave its method to the public; the code is Aquanode Modular's own implementation.
- **Phizmo** and **PhizmOsc**: the original wavetables of the synth they are modelled after are not included. They are remade closely from recordings from the wavetables, but only as coarse harmonic descriptions (each table's partial levels at a few keyframes, without phases) from which band-limited tables are rebuilt when the plugin loads. The tables carry names of their own. Phizmo's presets of the group "Gizmo" are its own takes on factory sounds of the Gizmo synthesizer by zerosize-audio that emulates a Fizmo and Nilamox who recorded the waves, but again neither its ROM was used, nor are any sounds extracted or similar.
- **Reflex** is a by-ear recreation of a famous oldschool VST synth, and loads that synth's presets crudely. Its own presets and wavetables are generated.
- **Resonate** was modelled by ear after a famous resonator effect of a certain DAW.
- **Sine Filterbank Retuner** is a generic filterbank resynthesizer (band-pass filters driving sines), with its constants derived from its own design, inspired by colorbass plugins.
- **SpectralCompress** is inspired by the Spectral Compressor in [nih-plug](https://github.com/robbert-vdh/nih-plug) by Robbert van der Helm (no code taken).
- **Spectral Pitch Quantizer** follows the sound style of the pitch quantizer plugins I love; its harmonic content filtering and polyphonic note finding is textbook template matching after A. Klapuri's published papers.
- **Tape Echo** is **Tape Echo 2 by Dusk Audio** (https://github.com/dusk-audio/dusk-audio-plugins): its DSP core, unchanged, under the GNU GPL v3 or later (`Source/Modules/Effects/Delays/DuskTapeEcho/NOTICE.md`). Thank you, Dusk Audio!
- **Spring Tank** is the spring reverb of **ÆLAPSE by smiarx** (https://github.com/smiarx/aelapse, its Springs processor in https://github.com/smiarx/dsp), carried over to scalar C++ under the GNU GPL v3. Thank you, smiarx!
- **Circulator**'s Engine called "Original" is **Circulate by GullDSP (Anis Dadou)** (https://github.com/GullDSP/Circulate-VST): its effect and all-pass carried over into the module, under the GNU GPL v3. Thank you, GullDSP!
- **TapElectric** remakes the tape noise ambiance that can be found in my most favourite album *Infinite Cycles* by Ekhozone. I highly recommend this album and its lovely sounds.
- **Tidebreeze** is loosely modelled after a classic 2000s hardware rompler. It only remakes its pads, crudely, from measurement: every wave is a spectral recipe rendered into band-limited mip levels when the plugin loads. No original sounds are included, only the feel.
- **VirtualDX7**'s *Infinite Cycles* patches are handmade remakes, tuned to sound a little like the album *Infinite Cycles* by Ekhozone. Its VDX7 emulation is VDX7 by chiaccona, under the GNU GPL v3, and needs your own firmware ROM. It uses **libsamplerate** by Erik de Castro Lopo (BSD) and the **MTS-ESP** client library by ODDSound, whose licences are in `Source/Plugins/VirtualDX7/Code/Source/External`. Thank you, chiaccona!
- **Vita's Aquanode Soundscapes** are presets by me, the "remake" patches are crude remakes inspired by the named artists, not copies, and carry no audio of theirs.
- **Vita** is adapted from the Vital synthesizer by Matt Tytel, under the GNU GPL v3 (`Source/Plugins/Vita/Code/VITAL_LICENSE`). Its bundled libraries (kissfft, concurrentqueue and others) carry their own licences. Vital's name, logo and everything online are removed. The card draws with `juce::Graphics` instead of OpenGL.

### Licence

Aquanode Modular (the synth, the FX version, the Android app and their source code) is licensed under the GNU AGPL v3, in line with JUCE’s open-source licence (see LICENSE). It includes Vita, adapted from Vital by Matt Tytel, VirtualDX7’s VDX7 emulation by chiaccona, the Tape Echo's DSP by Dusk Audio, the Spring Tank after ÆLAPSE by smiarx and the Circulator's Original engine after Circulate by GullDSP, all under the GNU GPL v3, the 303's circuit engine by Lemus under the GNU AGPL v3, the Rubber Band Library (GPL v2 or later, used here under v3), and code adapted from JX10 and Leslie by Paul Kellett under the MIT licence. Those parts keep their licence, which permits combining them with AGPL v3 code (GPL v3, section 13). You may use, share and change it under the same licence. If you build your own programs using code from this repository, please pass on the source code with it.

Thank you very much for trying and using Aquanode Modular!
