<div class="cover">
  <div class="cover-kicker">SUITE · LINUX AUDIO PLUGINS</div>
  <h1 class="cover-title">Suite Drum Factory</h1>
  <p class="cover-tag">One drum instrument. Any kit you can assemble.</p>
  <img class="cover-art" src="manual-images/kit-overview.png" alt="Suite Drum Factory kit view">
  <div class="cover-meta">
    User Manual · 0.1.8<br>
    VST3 + LV2 · Linux x86_64 · GPL-3.0-or-later
  </div>
</div>

<div class="toc-title">Contents</div>

[TOC]

<div class="pagebreak"></div>

# Before you start

Suite Drum Factory is a sample-based acoustic drum instrument. It is not a synth and it does not ship with samples inside the plug-in. The plug-in is the factory; the kits are the raw material.

The usual setup is:

- **Naked Drums** as the base kit (required for factory configurations).
- Optional **shell modules** (Crocell, DRS, Salamander, Monster, or an expansion pack) for the kick, snare and toms.
- An optional **cymbal module** that replaces the whole cymbal group at once.

If you have just installed the plug-in and hear nothing, the most likely reason is that no kit pack has been installed yet. Chapter 2 covers that.

<div class="callout">
<strong>The one idea to remember:</strong> the MIDI notes stay put while the kit changes. A snare is always “the snare,” even if you swap a Naked snare for a Crocell snare. That is why you can audition five kits on the same MIDI part without re-recording anything.
</div>

## What is in the box

- **VST3 and LV2** instrument plug-ins for Linux x86_64.
- **Kit view** with a full studio deck: kit art, source selectors, piece inspector, mix strip and monitor.
- **Factory configurations** that assemble a kit from modules, plus user configurations.
- **Mixer** with one strip per active piece, four inserts per strip, five sums and a Mix bus.
- **MIDI mapping** with up to three notes per hit, learn and editable velocity curves.
- **E-drum setup wizard** with presets for common kits.
- **MIDI loop browser** with drag-to-DAW export.
- **Kick and snare one-shot layer** with pitch, ADSR and phase alignment.
- **Expansion packs** (`.suitefactory`) that install by drag and drop.

## A note on the screenshots

The screenshots were taken from the Linux 0.1.8 build with the Naked Drums factory configuration. Your window may be a different size, and your kit may have different pieces, but the layout and labels are the same.

<div class="pagebreak"></div>

# 1. What Suite Drum Factory is

Suite Drum Factory is built on the Suite Drums Glorp engine, but it is a different product with a different job. Glorp is a complete drum workspace; Drum Factory is a **kit assembler**. It keeps one base kit loaded and lets you swap the shell pieces and the cymbal group around it.

## 1.1 The factory idea

Think of a real drum room:

- The **kick** is one instrument.
- The **snare** is another.
- Each **tom** is another.
- The **cymbals** are a family.
- The **room** is the space around all of them.

Drum Factory lets you choose each of those from a different source kit, then mix the result as one instrument. A typical hybrid might be a Monster kick, a Crocell snare, DRS toms and Naked cymbals.

## 1.2 What makes it different

- **Notes are tied to roles, not sample slots.** Swapping a snare keeps note 38 in the same place.
- **One mixer strip per piece**, not per microphone. A Naked-only kit shows 16 strips; a hybrid shows fewer, because each logical piece is one strip.
- **Module mics are namespaced**, so a Crocell snare's close mic does not collapse into Naked's snare mic.
- **Kit pieces are level-matched by family**: kicks to the Naked kick, snares to the Naked snare, toms to their Naked slot.
- **The whole cymbal group moves together** in this version. You cannot choose a different ride and a different hi-hat from two modules at the same time.
- **Naked Drums is mandatory.** It provides the base, the room and the fallback for any role a module cannot fill.

## 1.3 What it is not

- It runs as a VST3 or LV2 instrument in your host, and also includes a standalone application.
- It does not include the sample library in the plug-in download. Packs are separate.
- It is not a per-microphone mixer in factory mode. It is a per-piece mixer. (If you load a plain `.glorpkit` outside the factory system, you get that kit's own microphone strips instead.)
- It does not have an internal undo stack. Use the host's undo.



# 2. Install, kits and packs

## 2.1 Install the plug-in

The release package includes an installer. The typical result is:

```text
~/.vst3/Suite Drum Factory.vst3
~/.lv2/Suite Drum Factory.lv2
```

If you build from source:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
tools/install_plugins.sh
```

Restart or rescan your host after installing.

## 2.2 Install a kit pack

Factory packs are `.suitefactory` files. To install one:

1. Open Suite Drum Factory in your host.
2. Drag the `.suitefactory` file onto the plug-in window.
3. Watch the **Installing Suite Pack** overlay. A large pack can take several minutes; that is normal.
4. Wait for **Suite Pack Installed**. You do not need to restart the host.

The pack installs its `.glorpkit` files into `~/.config/SuiteDrumFactory/kits/`, its manifest into `~/.config/SuiteDrumFactory/factory_packs/`, and its documentation into `~/.config/SuiteDrumFactory/pack_docs/`.

If a pack is a ZIP larger than 4 GB, the installer will reject it and ask for a tar build. This is a ZIP32 limitation, not a corrupted download.

## 2.3 The three ways to get samples

| Product | What it contains | Who it is for |
|---|---|---|
| **Factory Base** | The plug-in plus the Naked Drums base pack | Start here. Free entry point. |
| **Factory Complete** | The plug-in plus all five kits in one pack (Naked, Crocell, DRS, Salamander, Monster) | The full factory experience. |
| **Monster Cymbals** | A cymbal-only expansion | Add Monster cymbals to an existing factory. |

Naked Drums is the one you cannot skip. If it is missing, the factory cannot assemble a kit and you will see:

```text
Naked Drums is not installed. Add Naked Drums.glorpkit to the kit folder.
```

## 2.4 Where kits are found

The plug-in scans, in order:

1. Paths in `GLORP_KITS_PATH` (colon-separated).
2. `~/.config/SuiteDrumFactory/kits/`.
3. Legacy Suite Drums Glorp folders.
4. `~/Documents/SuiteDrumsGlorpShare/` kit folders.
5. The usual DrumGizmo kit folders.

Use **KIT → Rescan Kit Folders** after adding files by hand.

## 2.5 Licensing, in plain language

The plug-in code is GPL-3.0-or-later. The sample kits have their own licences, which are included with each pack and in `NOTICE.md`. If you publish music made with the kits, you are fine; if you redistribute the samples themselves, check the pack's licence first.



# 3. The five-minute setup

<div class="callout">
<strong>Step 1 — instrument track.</strong> Add Suite Drum Factory as an instrument (VST3i or LV2i) on a track. Arm the track and enable input monitoring, or put a MIDI item on it and press play.
</div>

<div class="callout">
<strong>Step 2 — kit.</strong> Open the <strong>KIT</strong> menu and choose <strong>Naked Drums</strong>, or open <strong>CONFIG</strong> and choose a factory configuration such as <strong>Studio Mix</strong>.
</div>

<div class="callout">
<strong>Step 3 — play.</strong> Hit a few notes. The kick is usually C1 (MIDI 36), the snare D1 (38), and the hi-hat F#1/A#1 (42/46). If you use an e-drum kit, run the E-Drum Setup Wizard.
</div>

<div class="callout">
<strong>Step 4 — balance.</strong> Open <strong>MIXER VIEW</strong>. Each piece has a fader, pan, mute/solo and four insert slots. The five sums and the Mix bus are at the right end of the strip browser.
</div>

<div class="callout">
<strong>Step 5 — glue.</strong> Open <strong>MASTER</strong> on the Mix bus and try a little bus EQ, glue compression and reverb. Keep the limiter on as a safety net.
</div>

## 3.1 The signal flow, in one picture

```text
Kick  ─┐
Snare ─┤   piece strips: inserts → level/pan → route
Toms  ─┤
Cymbals┤
Room  ─┘
        │
        ├── SUMS: Kick, Snare, Toms, Cymbals, Room
        │        │
        │        ▼
        │     Mix bus → master inserts → master FX → Out 1/2
        │
        └── or direct out: piece → Out 3/4, 5/6, …
```

In **Default Stereo**, everything goes through the sums and the Mix bus. In the multi-out modes, the sums or individual pieces go straight to host buses, and the Mix bus is bypassed.



# 4. A tour of the kit view

<figure>
<img src="manual-images/kit-overview.png" alt="Suite Drum Factory kit view">
<figcaption>The kit view with the Naked Drums factory configuration. The header, kit art, piece inspector, mix strip and monitor are all visible.</figcaption>
</figure>

## 4.1 The header

Across the top:

| Button | What it does |
|---|---|
| **MIXER VIEW / KIT VIEW** | Switches between the kit and the mixer. The label flips to show where you will go. |
| **MIDI MAP** | Opens the full note-mapping page. |
| **LOOPS** | Opens the MIDI loop browser. |
| **STOP** | Stops loop audition. |
| **FILE** | Load kits, recent kits, add kit folders, multi-output mode, panic. |
| **PRESETS** | MIDI map presets and MIDI Thru settings. |
| **MIDI** | E-drum wizard, hi-hat mode, panic, clear maps. |
| **SETTINGS** | Appearance, scale, layout, OpenGL, reset, debug log, about. |

## 4.2 CONFIG, KIT and PIECES

- **CONFIG** loads a factory or user configuration. A configuration is a recipe: which module supplies the kick, snare, toms and cymbals, and which pieces are enabled.
- **KIT** loads or browses a kit folder. Use it when you want a specific `.glorpkit` rather than a factory recipe.
- **PIECES** shows the cymbal source and a checklist of every piece. Use it to disable a tom or swap the whole cymbal group.

## 4.3 The kit art

The kit art is a fixed 1420 × 750 illustration. Each shell piece has a small chevron at its edge:

- Kick, snare and each tom have a source dropdown.
- Cymbals do not; they are replaced as a group from **PIECES → Cymbals Source**.
- Disabling a piece does not reflow the art; the piece stays in place and is dimmed or removed from the mixer.

Clicking a drum selects it in the piece inspector. The chevrons are for changing the source, not for selecting.

## 4.4 The studio deck

The bottom row has three cards.

**PIECE INSPECTOR**

- The selected piece (for example `KICK` or `CHINA 1`).
- Articulation buttons for that piece (`center`, `edge`, `bow`, `Rim`, `RimShot`, and so on).
- **NOTE** readout and **LEARN**.
- **TUNE**, **DYN**, **ATTACK**, **DAMP**.
- **CURVE** and an eight-point velocity curve preview.

**MIX STRIP**

- **VOLUME**, **PAN**, **BLEED**.
- **SUMS** or **OUT X/Y** routing.
- **OPEN STRIP** jumps to that strip in the mixer.
- **LAYER** opens the one-shot layer drawer for a kick or snare.
- The footer shows the strip role and insert count.

**MONITOR**

- The current mix preset.
- Stereo L/R meters with peak dB.
- **LIMITER ON/OFF**.
- **REVERB** send percentage.
- **MASTER** volume.

## 4.5 Classic sidebar layout

If you prefer the older layout, open **SETTINGS → Kit View Layout → Classic Sidebar**. The left card becomes a tall instrument/settings panel, with the kit art on the right and a MIDI activity scope at the bottom. Both layouts expose the same controls.



# 5. Kits, configurations and pieces

## 5.1 The KIT menu

**KIT** lists the discovered kits:

- **AVAILABLE KITS** — the valid `.glorpkit` files found in the scan folders.
- **Browse for DrumKit (.glorpkit, .xml)…** — load a kit from anywhere.
- **Rescan Kit Folders** — re-scan after adding files by hand.
- `(No kits found in scan folders)` — the scan did not find anything; check the paths in section 2.4.

Loading a plain `.glorpkit` gives you that kit's own microphone strips. Loading a **factory configuration** gives you the assembled piece strips. The factory workflow is the main event; the direct kit load is useful for auditioning a single library.

## 5.2 The CONFIG menu

<figure>
<img src="manual-images/config-menu.png" alt="CONFIG menu">
<figcaption>The CONFIG menu: factory configurations, user configurations and “Save Current Configuration”.</figcaption>
</figure>

The built-in factory configurations are:

- **Naked Drums**
- **Crocell Shells**
- **DRS Shells**
- **Salamander Shells**
- **Monster Shells**
- **Studio Mix**
- **Vintage Mix**

They choose a sensible combination of shell sources. **Studio Mix** and **Vintage Mix** are mix-oriented starting points; the shell configurations are more literal.

**Save Current Configuration…** stores the current recipe under `~/.config/SuiteDrumFactory/factory_configs/`. User configurations appear in the same menu.

## 5.3 The PIECES menu

<figure>
<img src="manual-images/pieces-menu.png" alt="PIECES menu">
<figcaption>The PIECES menu: cymbal source plus a per-piece enable list.</figcaption>
</figure>

- **Cymbals Source** lists Naked and any installed module with `cymbals=1`.
- Each module section lists its pieces with a checkmark when enabled.
- Turning a piece off removes it from the assembled kit and the mixer. The art stays in place; the piece is dimmed where the layout supports it.
- `No pieces available` means the current module did not expose any pieces, or no module is loaded.

The cymbal group is all-or-nothing in this version. If a module has no China, the assembler falls back to Naked for that role and adds a warning. It does not fail the kit.

## 5.4 Shell source chevrons

The chevrons over the kick, snare and toms open menus titled **KICK SOURCE**, **SNARE SOURCE**, **TOM 1 SOURCE**, and so on.

- **Naked Drums** is always available.
- Snare sources can include **Naked Drums: Snare 1** and **Snare 2** if the kit has two snares.
- Installed shell modules appear by name.
- **Off (no piece)** removes the piece.

Selecting a new source rebuilds the kit immediately. MIDI roles stay the same; loops keep running.

## 5.5 Tom counts and fallbacks

Modules do not all have the same number of toms:

- Naked: 5 toms.
- Crocell: 4.
- DRS: 3.
- Salamander and Monster: 2.

The assembler maps the module's toms to the five slots in playing order. If a module has fewer toms, the extra slots are empty and you get a warning such as:

```text
Salamander has only 2 toms; tom slot 5 is empty.
```

Salamander and Monster have no visual Tom 2; their high and low toms map to slots 1 and 3. This is expected, not a bug.



# 6. The piece inspector

<figure>
<img src="manual-images/kit-overview.png" alt="Piece inspector">
<figcaption>The piece inspector is the fastest way to shape one drum without opening the mixer.</figcaption>
</figure>

## 6.1 Selecting a piece

Click a drum in the kit art, or click the piece selector at the top of the inspector. The list shows every logical piece, including pieces that are currently disabled.

## 6.2 Articulations

The buttons under the piece name are the available zones for that piece. A snare might show `Snare`, `Rest`, `Rim`, `RimShot`; a cymbal might show `edge`, `bow`, `bell`. The exact list comes from the loaded kit.

Clicking an articulation selects it for auditioning and for the note learn target. It does not change the MIDI map by itself.

## 6.3 NOTE and LEARN

The **NOTE** readout shows the note assigned to the selected articulation, or `ARMED` while learning. Click **LEARN**, then hit a pad or key. The next note is assigned to that piece/articulation.

The kit view uses the `Custom` MIDI map preset for learned notes. Changes are saved automatically.

## 6.4 The four sound knobs

| Knob | Range | What it does |
|---|---|---|
| **TUNE** | ±12 semitones | Pitches the whole piece. |
| **DYN** | 0–1 | Velocity response and humanisation. Lower values flatten the dynamics; higher values make soft and hard hits more different. |
| **ATTACK** | −1 to +1 | Soft/sustain at the negative end, punchy at the positive end. |
| **DAMP** | 0–1 | Shortens the tail. |

Double-click a knob to reset it. Hold **Shift** while dragging for fine control.

## 6.5 The velocity curve

The **CURVE** button cycles four response curves:

- **Linear (1:1 Natural)**
- **Logarithmic (Boost Soft Hits)**
- **Exponential (Tight / Hard Hits)**
- **S-Curve (Enhanced Mid-Dynamics)**

The eight-point preview shows the shape. Drag the points in the MIDI MAP page if you want to edit the curve in detail. The piece inspector's curve is a quick choice; the MIDI page gives you the full editor.

## 6.6 Suggested factory notes

The factory map follows the common e-drum layout:

| Piece | Main note | Alternatives |
|---|---|---|
| Kick | 36 (C1) | 35, 34 |
| Snare | 38 (D1) | 37 stick, 39 rest, 40 snare 2, 41 rest 2 |
| Tom 1 | 48 (C2) | |
| Tom 2 | 47 (B1) | |
| Tom 3 | 45 (A1) | |
| Tom 4 | 43 (G1) | |
| Tom 5 | 41 (F1) | |
| Hi-hat | 42 closed, 44 pedal, 46 open | |
| Ride | 51 bow, 53 bell, 59 edge | |
| Crash 1 / 2 | 49 / 57 | |
| China | 52 | |
| Splash | 55 | |

The MIDI MAP page is the final authority for your kit. The factory notes are a starting point, not a rule.



# 7. The one-shot layer drawer

<figure>
<img src="manual-images/layer.png" alt="Kick layer drawer">
<figcaption>The kick layer drawer: blend a one-shot WAV with the kit sample, then shape and align it.</figcaption>
</figure>

The layer drawer is for kick and snare only. It lets you add a one-shot WAV on top of the kit sample — a clicky kick, a clap layer, a sub, a sample you designed — without leaving the instrument.

## 7.1 Opening it

Select a kick or snare, then click **LAYER** in the mix strip. The drawer covers the kit art but leaves the inspector and monitor visible.

## 7.2 Loading a sample

- **LOAD WAV** opens a file chooser. WAV only.
- Drag a WAV onto the sample well to load it.
- **RELINK** appears when the file has moved.
- **CLEAR** removes the layer.
- Imported files are copied to `~/.config/SuiteDrumFactory/user_layers`.

The well shows the filename, or `filename (missing)`. The waveform area shows `NO ONE-SHOT LOADED` or `SAMPLE MISSING - RELINK`.

## 7.3 Shape

| Knob | Range | What it does |
|---|---|---|
| **BLEND** | 0–1 | Mix between the kit sample and the layer. |
| **PITCH** | −24 to +24 semitones | Tunes the layer. |
| **ATTACK** | 0–200 ms | Fade-in. |
| **DECAY** | 0–2000 ms | Decay time. |
| **SUSTAIN** | 0–1 | Sustain level. |
| **RELEASE** | 0–2000 ms | Release time. |

## 7.4 Phase

- **INVERT** flips the layer's polarity.
- **DELAY** 0–20 ms.
- **TRIM** 0–1000 ms.
- **ALIGN** measures the kit's close mic and sets polarity, trim and delay automatically. It reports something like `Aligned: trim 2 ms, delay 0 ms (inverted)`.

The hint is literal: *Align matches polarity and delay to the kit close mic.* If the layer sounds hollow, try **ALIGN** or **INVERT** before reaching for EQ.

## 7.5 Audition

- **PLAY** auditions the layer.
- **KIT** plays only the kit sample.
- **BOTH** plays kit plus layer.
- **LAYER** plays only the layer.

The layer appears in the mixer as a separate strip named `Kick Layer` or `Snare Layer` with a `LAYER` badge. It has its own fader, pan, inserts and routing.



# 8. The mixer

<figure>
<img src="manual-images/mixer-overview.png" alt="Mixer with piece strips">
<figcaption>The mixer shows one strip per active piece. The Kick, Snare and Toms are to the right of the cymbals; scroll the strip browser to reach them.</figcaption>
</figure>

## 8.1 What a piece strip contains

| Control | What it does |
|---|---|
| Piece badge | The logical piece name, for example `KICK`, `SNARE 1`, `TOM 2`, `CRASH 1`. `LAYER` marks a one-shot layer strip. |
| Four insert rows | `+ ADD INSERT` when empty; the effect name, bypass dot and `x` when loaded. |
| Pan bar | `C`, `L…`, `R…`. Double-click centres. |
| **S** / **M** | Solo and mute for that piece. |
| Fader | Vertical level. Double-click resets to 0 dB. |
| Stereo meter | Green/amber/red with a red peak line. |
| dB readout | `-inf` at zero. |
| Routing | `SUMS`, or `OUT 3/4`, `OUT 5/6`, and so on. |
| **BLEED** | Factory pieces only. Splits the piece's room/overhead content between the piece and the Room sum. |
| **Ø / MONO** | External kits instead of BLEED. Phase invert and mono. |

The fader law is 0 = −inf, 0.75 travel = 0 dB, 1.0 = +6 dB.

## 8.2 BLEED, in plain language

Each factory piece carries some room and overhead sound. The **BLEED** knob decides where that room content goes:

- **0** — all of it goes to the shared **ROOM SUM**.
- **1** — all of it stays on the piece strip.
- In between — a crossfade.

The default is 0.15, so most of the room stays in the Room sum and a little travels with the piece. If you want a tighter, more direct kit, lower it. If you want the piece to carry its own space, raise it.

A direct-routed piece forces BLEED to 1, because its room content has to travel with it.

<figure>
<img src="manual-images/mixer-sums.png" alt="Sums and Mix bus">
<figcaption>The five sums and the Mix bus at the right end of the mixer.</figcaption>
</figure>

## 8.3 The five sums

After the piece strips:

- **KICK SUM**
- **SNARE SUM**
- **TOMS SUM**
- **CYMBALS SUM**
- **ROOM SUM**

Each sum has four inserts, pan, mute/solo, fader, meter and dB readout. They feed the Mix bus in Default Stereo mode.

## 8.4 The Mix bus

The right-hand **MIX BUS** strip has:

- **LIMITER** toggle.
- **INS** — opens the Mix bus insert rack.
- **MASTER** — opens the **MIX BUS & REVERB** popup.
- Pan, fader, dual L/R meters and dB readout.

The Mix bus is the fixed master for the instrument. In multi-out modes it is bypassed, and the sums or pieces go straight to the host.

## 8.5 Mixer view controls

| Button | What it does |
|---|---|
| **MIXES** | Opens the mix preset browser. |
| **OUT: STEREO / SUMS / GROUPS / FULL** | Chooses the output mode. |
| **INS** | Mix bus insert rack. |
| **MASTER** | Mix bus and reverb popup. |

The preset label above the Mix bus shows the current mix preset, for example `PRESET: STUDIO GLUE`.



# 9. Inserts

<figure>
<img src="manual-images/inserts.png" alt="Insert rack">
<figcaption>The Mix bus insert rack. Every piece, every sum and the Mix bus have the same four-slot rack.</figcaption>
</figure>

## 9.1 The six inserts

Every strip has four insert slots. Click an empty slot to choose from:

1. **Graphical EQ**
2. **Compressor**
3. **Drive**
4. **Transient Shaper**
5. **Limiter**
6. **Clipper**

<figure>
<img src="manual-images/insert-picker.png" alt="Insert picker">
<figcaption>The insert picker. The colour dot matches the insert type.</figcaption>
</figure>

## 9.2 Workflow

- Click a loaded row to edit it.
- Click the left dot to bypass it.
- Click `x` to remove it.
- Drag a loaded slot onto another slot to reorder.
- Insert order matters: the signal passes through slot 1, then 2, then 3, then 4.

The empty rack says `Choose an insert for the selected slot.` The popup title is `INSERTS | <STRIP>`.

## 9.3 What each insert does

**Graphical EQ** — an eight-band console EQ:

- Bands: `LC`, `LS`, `1`, `2`, `3`, `4`, `HS`, `HC`.
- `BAND ON/OFF`.
- `SLOPE` cycles 6/12/18/24/30 dB/octave for the cuts.
- Per band: `FREQ` 20–20,000 Hz, `GAIN` −18 to +18 dB, `Q` 0.1–18.
- `OUT` −18 to +18 dB.
- Defaults: LC 20 Hz, LS 75 Hz, B1 100 Hz, B2 270 Hz, B3 750 Hz, B4 2500 Hz, HS 4600 Hz, HC 20 kHz, slope 24 dB/oct.

**Compressor** — threshold −40 to 0 dB, ratio 1–20:1, attack 0.5–50 ms, release 20–500 ms, makeup 0–24 dB, live gain-reduction meter.

**Drive** — drive 0–1, output −12 to +12 dB.

**Transient Shaper** — attack −1 to +1, sustain −1 to +1. Positive attack sharpens; negative softens. Positive sustain lengthens; negative tightens.

**Limiter** — ceiling −12 to 0 dB, release 20–500 ms.

**Clipper** — drive 0–1, ceiling −12 to 0 dB, live transfer curve.

## 9.4 Suggested uses

- **Kick:** EQ (low cut, click at 3–5 kHz) → Compressor (slow attack, fast release) → Clipper for weight.
- **Snare:** EQ → Transient Shaper (more attack, less sustain) → Limiter.
- **Toms:** EQ → gentle Compressor.
- **Cymbals:** EQ (high-pass) → very gentle Compressor, or nothing.
- **Room:** EQ → Compressor → Drive for attitude.
- **Mix bus:** EQ → glue Compressor → Limiter.



# 10. Master FX and reverb

<figure>
<img src="manual-images/master-fx.png" alt="Mix bus and reverb">
<figcaption>The MIX BUS &amp; REVERB popup: bus EQ, glue compressor, saturation, reverb and limiter.</figcaption>
</figure>

Click **MASTER** on the Mix bus.

## 10.1 Bus EQ

| Control | Range |
|---|---|
| **LOW** | ±12 dB |
| **MID** | ±12 dB |
| **MID FREQ** | 100–10,000 Hz |
| **HIGH** | ±12 dB |

Broad strokes. If you need surgery, use the graphical EQ in an insert.

## 10.2 Glue compressor

| Control | Range |
|---|---|
| **THRESH** | −30 to 0 dB |
| **RATIO** | 1–8:1 |
| **ATTACK** | 1–100 ms |
| **RELEASE** | 20–500 ms |
| **MAKEUP** | 0–12 dB |
| **PARALLEL** | 0–1 |

Start with 2:1, threshold around −12 dB, attack 30 ms, release 150 ms, parallel 1.0. Aim for 1–3 dB of gain reduction. Use parallel to keep the transients.

## 10.3 Saturation

**DRIVE** 0–1. A little goes a long way on a drum bus. Try 0.1–0.25 for density; above that it becomes an effect.

## 10.4 Reverb

| Control | Range | What it does |
|---|---|---|
| **WET** | 0–1 | Reverb return level. |
| **ROOM SIZE** | 0–1 | Size of the space. |
| **DAMPING** | 0–1 | High-frequency absorption. |
| **WIDTH** | 0–1 | Stereo width. |

The reverb is shared by the kit in Default Stereo mode. Direct-routed pieces and multi-out modes bypass it. The Monitor card shows the current reverb percentage.

## 10.5 Limiter

The **LIMITER** toggle is on the Mix bus. It is a safety net, not a loudness processor. Leave it on and leave headroom.



# 11. Output modes

Click **OUT** in the mixer top bar.

| Mode | What happens |
|---|---|
| **Default Stereo (Mix Bus → Out 1/2)** | Pieces feed the five sums; sums feed the Mix bus; Mix bus goes to Out 1/2. Shared reverb is active. |
| **Multi-Out Easy (Sums only)** | Pieces feed the sums; each sum goes to its own host bus (Out 3/4 through Out 11/12). Mix bus and shared reverb are bypassed. |
| **Multi-Out Advanced (Groups)** | Kick → Out 3/4; snare → Out 5/6; Tom 1–5 → Out 7/8 through Out 15/16; cymbals → Out 17/18; room → Out 19/20. Mix bus and reverb bypassed. |
| **Full Multi-Out (Every piece)** | Each piece goes to its own host bus, starting at Out 3/4. Mix bus and reverb bypassed. |

Use **Default Stereo** for most work. Use **Multi-Out Easy** when you want to mix the five families in the host. Use **Advanced** or **Full** when you want per-tom or per-piece processing in the host.

## 11.1 Direct outs

Every piece strip has a routing button:

- **SUMS** — the piece goes to its family sum.
- **OUT 3/4, 5/6, …** — the piece goes straight to that host bus.

A direct out keeps the strip's inserts and its piece room content, but bypasses the sums, the Mix bus, the master inserts and the shared reverb. That is a feature, not a bug: it gives you a clean, independent channel in the host.

## 11.2 Host side

In your host, create the matching number of output buses. The plug-in caps host output at 18 stereo pairs; instruments past the limit share the final bus. In REAPER, the plug-in's pin/output matrix is where you enable the extra pairs.



# 12. Mix presets

<figure>
<img src="manual-images/presets.png" alt="Preset browser">
<figcaption>The preset browser with the eight factory mix presets and A/B compare.</figcaption>
</figure>

Click **MIXES** in the mixer.

The eight factory presets are:

- **Balanced**
- **Punch**
- **Room**
- **Tight**
- **Studio Glue**
- **Punch Bus**
- **Tape Room**
- **Modern Tight**

They recall the mix, not the kit choice. You can change the kit and keep the mix preset.

## 12.1 User presets

User presets use the `.glorpmix` extension and live in `~/.config/SuiteDrumFactory/mix_presets/`. Favourites are stored in `favourites.txt` and shown with a `*` prefix.

The browser has:

- **FAVOURITE** — mark or unmark the selected preset.
- **A / B** — compare two states.
- **STORE A / STORE B** — capture the current mix into a compare slot.
- **CLOSE**.

## 12.2 A/B compare

A/B is for quick “is this better?” checks. Store the current mix in A, change something, store it in B, then click between them. It is a temporary workspace, not a substitute for saving a preset.



# 13. MIDI mapping

<figure>
<img src="manual-images/midi-map.png" alt="MIDI mapping page">
<figcaption>The MIDI mapping page: three note slots per hit and an editable velocity curve.</figcaption>
</figure>

Open **MIDI MAP** in the header.

## 13.1 Three notes per hit

Each row is one instrument articulation:

- **Row number** and instrument name.
- **NOTE 1**, **NOTE 2**, **NOTE 3** — up to three notes that trigger the same hit.
- **LRN** — learn the next note into that slot.
- **VELOCITY RESPONSE** — an eight-point curve.

## 13.2 Editing notes

- Click a note slot to open the octave menu. Pick a note by name and number.
- Right-click a slot to clear it.
- Click **LRN**, then hit a pad. The slot shows `...` while armed.
- `Clear Note Map` in the MIDI menu clears all note assignments.
- `Clear All MIDI Bindings` clears CC/control bindings.

## 13.3 Velocity curves

Drag the eight points. Double-click resets to linear. Right-click gives the four curve types:

- **Linear**
- **Logarithmic**
- **Exponential**
- **S-Curve**

The curve is per articulation. A snare can have a different response from a ride.

## 13.4 Built-in map presets

**PRESETS** in the header opens the map preset menu. The built-ins include:

- General MIDI
- General MIDI (extended)
- Toontrack / EZdrummer
- GetGood Drums
- Ugritone
- Ugritone KVLT (native)
- Roland V-Drums
- Yamaha DTX
- Alesis (Strike / Nitro / Surge)
- Millenium / 2box
- EFNote (3 / 5 / 7)
- Ableton Push
- ReaperDrummer

Save your own with **Save Current Map As…**. The current map is saved with the project.

## 13.5 Roles survive kit swaps

Notes are attached to stable roles (`kick.main`, `snare.main`, `tom.1`, …), not to sample slots. Swap a Crocell snare for a DRS snare and note 38 stays the snare. This is why you can audition kits on the same MIDI part.



# 14. Hi-hat, choke and articulations

## 14.1 Hi-hat modes

Open **MIDI** in the header:

- **Hi-Hat: Continuous CC#4 (E-Drum Crossfade)**
- **Hi-Hat: Discrete Notes (DAW / Keyboard)**

Continuous mode uses CC#4 to crossfade between closed, semi-open and open hi-hat samples at note-on. The suggested zones are:

| CC#4 | Zone |
|---|---|
| 0–20 | Closed |
| 20–45 | Semi-open |
| 45–75 | Open mid |
| 75–100 | Full open |

**CC#4 = 0 is open; 127 is closed.** This is the opposite of some libraries. If your hi-hat behaves backwards, check the CC direction in your e-drum module.

Discrete mode ignores CC#4 and uses the mapped hi-hat notes. Use it with a keyboard or a DAW part where you draw separate closed/open notes.

## 14.2 Pedal chick and foot splash

In continuous mode:

- A quick pedal-down can trigger a **pedal chick**.
- A quick release after a stomp within about 220 ms can trigger a **foot splash**.
- Closing the pedal chokes open and semi-open hi-hat articulations.

If these extra hits are unwanted, use discrete mode or adjust your e-drum's CC curve.

## 14.3 Choke

- **Polyphonic aftertouch** on a cymbal note chokes that cymbal and its articulations.
- **Channel pressure** chokes all cymbals.
- The fade is 15 ms.
- **Note-off is ignored** so drums and cymbals ring naturally.

This is how a real drummer grabs a crash. It is not a bug that note-off does not stop a drum.

## 14.4 Articulations

Each piece exposes its zones in the piece inspector. The exact zones depend on the kit. A snare might have head, rim, rimshot and cross-stick; a ride might have bow, bell and edge. The MIDI map is where each zone gets its notes.

## 14.5 Snare position

CC#16 is captured as snare position (0 = edge, 1 = centre) but is not used to switch snare articulations in 0.1.8. Treat it as captured data for now; use the note map for edge/centre if your kit provides separate samples.



# 15. The E-Drum Setup Wizard

<figure>
<img src="manual-images/edrum-wizard.png" alt="E-Drum Setup Wizard">
<figcaption>The E-Drum Setup Wizard walks you through each pad and assigns the notes automatically.</figcaption>
</figure>

Open **MIDI → E-Drum Setup Wizard…**.

## 15.1 Presets

The top row has quick presets:

- **ROLAND**
- **YAMAHA**
- **ALESIS**
- **MILLENIUM**
- **EFNOTE**
- **GM**

Pick your module, or start from GM and correct as you go.

## 15.2 The walkthrough

- The wizard shows `Step X of N (<instrument>)`.
- The main prompt says `STRIKE: <PROMPT>`, with a hint such as `Strike your bass drum pedal.`
- It shows the current mapping, for example `Current Mapping: C1 (MIDI #36)`.
- Strike the pad. The status becomes `CAPTURED: <note> - ASSIGNED!` and the wizard advances after about 650 ms.
- **AUDITION SOUND** plays the current piece.
- **PREVIOUS**, **SKIP**, **NEXT** move through the steps.
- **SAVE AS…** stores the map as a preset.
- **DONE** finishes.
- **CANCEL** restores the previous note map and preset.

The steps follow kit order: kick, snare head, rimshot, cross-stick, hi-hat closed/semi-open/open/pedal, toms (head/rim), floor tom, crashes, ride (bow/bell/edge), then any remaining instruments.



# 16. MIDI Thru

MIDI Thru lets Drum Factory act as a mapper for another drum instrument.

Open **PRESETS**:

- **MIDI Thru (No Kit)** — remap incoming notes to the selected destination map without playing the internal kit.
- **MIDI Thru Destination** — choose the target map.
- **Close Kit (MIDI Thru)** — enable Thru and unload the kit.

The plug-in has a real MIDI output bus. The destination default is `Ugritone KVLT (native)`.

<div class="callout">
<strong>Important:</strong> when Thru is off, the plug-in clears its input MIDI buffer. Downstream instruments will not receive the notes. Enable MIDI Thru if you want to chain Drum Factory into another drum plug-in.
</div>



# 17. The MIDI loop browser

<figure>
<img src="manual-images/loops.png" alt="MIDI loop browser">
<figcaption>The loop browser: packs, songs and loops, with source map, speed and drag-to-DAW export.</figcaption>
</figure>

Open **LOOPS** in the header.

## 17.1 Library layout

The browser expects:

```text
<root>/<PACK>/<SONG>/*.mid
```

Use **CHOOSE LIBRARY…** to point at a folder and **RESCAN** after adding files. The chosen path is remembered.

## 17.2 Browsing and auditioning

- Three columns: **PACK**, **SONG**, **LOOP**.
- Double-click a loop to audition it.
- **SOURCE MAP** chooses the map the loop was written for.
- **SPEED** is 0.5×, 1.0× or 2.0×.
- **PLAY**, **PAUSE/RESUME**, **STOP**, **LOOP**.
- **SYNC** shows the host tempo and speed.

## 17.3 Drag MIDI

**DRAG MIDI** exports a remapped `.mid` file to:

```text
~/.cache/SuiteDrumFactory/midi_exports/<pack>_<loop>.mid
```

Drag that file into your DAW. The export resolves each note against the current map, so the loop plays the current kit. MIDI channel is preserved where applicable.



# 18. Settings

<figure>
<img src="manual-images/settings-menu.png" alt="Settings menu">
<figcaption>The SETTINGS menu: appearance, scale, layout, OpenGL, reset and diagnostics.</figcaption>
</figure>

| Menu item | What it does |
|---|---|
| **Appearance** | Dark Theme, Light Theme, dark/light highlight colour. |
| **Window Scale** | 100% (Standard), 125% (Large), 150% (Extra Large). |
| **Text Size (UI Scale)** | 90% (Compact), 100% (Standard), 115% (Large), 130% (Extra Large). |
| **Kit View Layout** | Full Width + Studio Deck, or Classic Sidebar. |
| **GPU Hardware Acceleration (OpenGL)** | Off by default on Linux. Turn it on if the UI feels sluggish; turn it off if you see drawing glitches. |
| **Reset All Instrument Controls** | Resets the instrument controls, not the kit or the mix. |
| **Save / Open Debug Log…** | Writes a diagnostic snapshot. |
| **About Suite Drum Factory** | Version and attribution. |

Theme, accent colours, layout, scale and OpenGL are stored in `settings.txt`, not in the project. Kit selection and mix state are saved with the project.



# 19. Files and state

## 19.1 Where things live

| Path | Contents |
|---|---|
| `~/.config/SuiteDrumFactory/settings.txt` | Global preferences. |
| `~/.config/SuiteDrumFactory/kits/` | Installed `.glorpkit` packs. |
| `~/.config/SuiteDrumFactory/factory_packs/` | Installed expansion manifests. |
| `~/.config/SuiteDrumFactory/factory_configs/` | User kit configurations. |
| `~/.config/SuiteDrumFactory/mix_presets/` | User `.glorpmix` mix presets. |
| `~/.config/SuiteDrumFactory/presets/` | MIDI map presets and `Custom.xml`. |
| `~/.config/SuiteDrumFactory/user_layers/` | Imported kick/snare one-shot WAVs. |
| `~/.config/SuiteDrumFactory/midi_library_path.txt` | Chosen loop library. |
| `~/.config/SuiteDrumFactory/pack_docs/` | Installed pack README/licence files. |
| `~/.cache/SuiteDrumsGlorp/kits/` | Extraction cache for compressed kits. |
| `~/.cache/SuiteDrumFactory/midi_exports/` | Remapped MIDI exports. |

## 19.2 What is saved with the project

The project state includes:

- Current kit path.
- Hi-hat mode, output mode.
- Factory shell/cymbal selection and disabled pieces.
- Mixer state (piece strips, sums, Mix bus).
- Insert racks, bleed matrix state.
- Host parameters, velocity curves, attack/damping tweaks.
- MIDI map and user one-shot layer settings.

Theme, layout and scale are global; they are not saved per project.

## 19.3 Missing modules on reload

- A missing kick, snare or cymbal module falls back to Naked.
- A missing tom module disables that tom slot.
- A missing Naked base means the factory cannot load.

If a project opens with a warning about a missing module, reinstall the pack or choose a different source in **CONFIG** or **PIECES**.



# 20. Expansion packs

## 20.1 What a pack is

A `.suitefactory` is a ZIP or tar containing:

```text
pack.txt
<one or more>.glorpkit
README-FACTORY-PACK.txt
FACTORY-PACK-VERSION.txt    (optional)
LICENSE / LICENCES / NOTICE (optional)
```

`pack.txt` keys:

| Key | Required | Meaning |
|---|---|---|
| `id` | Yes | Unique module id. Lowercase letters, digits, `-` and `_`. |
| `name` | Yes | Display name in **PIECES → Cymbals Source** and the shell selectors. |
| `kit` | Yes | The `.glorpkit` filename supplied by the pack. |
| `folder` | No | Folder under `~/Documents/SuiteDrumsGlorpShare/`. |
| `cymbals` | No | `1` marks the whole-cymbal-group source. |
| `shells` | No | `1` exposes kick/snare/tom pieces. Default on unless `cymbals=1`. |

## 20.2 Installing and using

1. Drag the `.suitefactory` onto the window.
2. Wait for **Suite Pack Installed**.
3. Open **PIECES**; the new module appears in the cymbal source and/or shell selectors.
4. Choose it for the relevant piece.

No restart is needed.

## 20.3 Fallbacks and warnings

The cymbal assembler maps each role in this order:

1. A piece with the same id in the module.
2. An unused piece in the same class.
3. The Naked piece, with a warning.

So a cymbal pack with no China still loads; the China comes from Naked. A module with only two toms leaves the remaining slots empty.

## 20.4 Building a pack

The repository includes:

```sh
PACK_KITS="/path/MyCymbals.glorpkit" \
PACK_MANIFEST="/path/pack.txt" \
tools/make_factory_pack.sh MyCymbals.suitefactory
```

`PACK_FORMAT=zip|tar` forces a format. Use tar for packs over 4 GB.



# 21. Troubleshooting

## 21.1 No sound

- Is the plug-in on an **instrument** track, not an audio track?
- Is the track armed with input monitoring, or is there a MIDI item playing?
- Is a kit loaded? The title bar should show a kit name, not an empty field.
- Is the Mix bus fader up and the limiter not clamping?
- If you use a MIDI keyboard, check the channel and the note map. The kick is C1 (36) by default.

## 21.2 “Naked Drums is not installed”

Naked is required. Install `Naked Drums.glorpkit` into `~/.config/SuiteDrumFactory/kits/` (or drag in the Factory Base pack), then **KIT → Rescan Kit Folders**.

## 21.3 A kit is not in the list

- Check the scan folders in section 2.4.
- Use **KIT → Browse for DrumKit** to load it directly.
- If the kit is a folder, it needs a `drumkit.xml` or a `.glorpkit` wrapper. Use Suite Kit Studio or SuiteKitConverter to convert it.
- **Rescan Kit Folders** after copying files.

## 21.4 A piece is missing after a swap

The module may have fewer pieces than the slot. For example, a two-tom module leaves Tom 4 and 5 empty. The assembler warns in the status area. Choose a different source or accept the gap.

## 21.5 The hi-hat behaves backwards

CC#4 is 0 = open, 127 = closed. If your module sends the opposite, change its CC curve or use **Hi-Hat: Discrete Notes**.

## 21.6 The hi-hat double-triggers or chicks when I don't want them

Use discrete mode, or adjust the pedal CC so it does not cross the chick threshold. The chick/splash detection is intentionally sensitive so it works with light pedals.

## 21.7 Multi-out is silent

- Check that the host has enough output buses enabled.
- In Default Stereo, everything goes to Out 1/2. Switch to **Multi-Out Easy** or another mode.
- In multi-out modes, the Mix bus and shared reverb are bypassed. That is expected.

## 21.8 An insert is missing

The insert picker only shows the six built-in inserts. If you expected a third-party plug-in, it will not appear there; use the host's FX chain.

## 21.9 The layer sounds hollow

Try **ALIGN**, then **INVERT**. Check the layer's **DELAY** and **TRIM**; a few milliseconds of misalignment can cancel the low end. If the layer file is missing, **RELINK** it.

## 21.10 CPU is high

- Reduce the number of active pieces or disable unused toms.
- Avoid 4× oversampling on every strip; use it only where it matters.
- Use a larger host buffer.
- Close the loop browser when not auditioning.
- On Linux, OpenGL is off by default; enabling it can help or hurt depending on your driver.

## 21.11 The UI is too small or too large

Use **SETTINGS → Window Scale** and **Text Size (UI Scale)**. The window scale resizes the whole panel; text size adjusts the type inside it. If the window is clipped by the host, resize the host's plug-in window.

## 21.12 A pack install fails

- Check free disk space. Factory Complete is about 15 GB.
- If the archive is a ZIP over 4 GB, ask for or build a tar pack.
- If the manifest is invalid, the kit may still install but the module will not register. Check `pack.txt` for a valid `id`, `name` and `kit`.
- Read the on-screen **Suite Pack Problem** message; it names the failing step.



# 22. Quick reference

## 22.1 Mouse

| Gesture | Action |
|---|---|
| Drag a knob | Change value; up increases. |
| **Shift** + drag | Fine adjustment. |
| Double-click a knob | Reset to default. |
| Right-click a knob | Reset (or learn, where wired). |
| Mouse wheel over a list | Scroll. |
| Click a loaded insert row | Edit. |
| Click the insert dot | Bypass. |
| Click the insert `x` | Remove. |
| Drag an insert slot | Reorder. |

## 22.2 Handy menu paths

| Task | Path |
|---|---|
| Choose a kit | **KIT** |
| Choose a factory recipe | **CONFIG** |
| Swap cymbals or disable pieces | **PIECES** |
| Map notes | **MIDI MAP** |
| Learn a note | **LEARN** in the piece inspector |
| E-drums | **MIDI → E-Drum Setup Wizard…** |
| Hi-hat mode | **MIDI → Hi-Hat…** |
| MIDI Thru | **PRESETS → MIDI Thru** |
| Loop browser | **LOOPS** |
| Mix presets | **MIXES** in the mixer |
| Output mode | **OUT** in the mixer |
| Master FX | **MASTER** on the Mix bus |
| Settings | **SETTINGS** |

## 22.3 The five things to remember

1. **Naked Drums is the base.** Everything else is a swap.
2. **Notes are roles.** The snare stays the snare when you change the kit.
3. **Factory mode is per piece; direct kit loads are per microphone.**
4. **BLEED** decides how much room sound travels with the piece instead of the Room sum.
5. **The Mix bus is the master.** In multi-out modes it is bypassed on purpose.



# 23. Credits and licence

Suite Drum Factory is part of the Suite series by Tylorismusic. It is built on the Suite Drums Glorp engine and is distributed under GPL-3.0-or-later.

Sample kits have their own licences. Naked Drums, Crocell, DRS, Salamander and Monster are credited in `NOTICE.md` and in the pack documentation installed under `~/.config/SuiteDrumFactory/pack_docs/`.

The manual was written for version 0.1.8. If a control in your build differs, the plug-in is the final authority.
