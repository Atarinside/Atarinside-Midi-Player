# Atarinside Midi Player 1.0

(c) 2026 - Atarinside.com. Licensed under the GNU GPL v2 or later.

*Version française : [LISEZMOI.md](LISEZMOI.md)*

MIDI file player for stock Atari ST, STE, Mega STE, TT and Falcon, with a synthesizer plugged into the MIDI port:
Roland MT-32, CM-32L, CM-64, [mt32-pi](https://github.com/dwhinham/mt32-pi), or any General MIDI synth.

<p align="center">
<img src="screenshots/main.png" width="49%" alt="Main window and instruments window">
<img src="screenshots/karaoke.png" width="49%" alt="Full-screen karaoke">
</p>
<p align="center"><i>Main window with the instruments window, and full-screen karaoke with the channel meters
(Atari TT, 640×480 in 16 colours, Hatari emulator; song: “À la claire fontaine”, traditional).</i></p>

Music is played under interrupt: you can keep working while it plays, including with the accessory.

Two versions, built from the same sources:
- `AMPLAY.PRG`: regular program;
- `AMPLAY.ACC`: desk accessory. Its window floats over the desktop or another GEM program,
  and the music goes on when you close it.

On first run the interface uses the TOS language (English if it is not available). The language button (**EN**, **FR**...) or the **L** key switches
to the next language; the choice is remembered (see "Languages").

## Installation

`AMPLAY.PRG`, `AMPLAY.ACC` and the `AMPLANG` folder are in the repository's `bin/` folder, and can be downloaded
from the *Releases* page.

**Program**
1. Copy `AMPLAY.PRG` and the `AMPLANG` folder (languages) to a **writable** drive (settings and playlist are saved
   next to it), with the `AMPLANG` folder next to the program.
2. Run it. If the saved playlist is not empty, the first song starts automatically.
3. Optional: to play a file by double-clicking it, use *Options > Install Application* on `AMPLAY.PRG`
   with the document type `MID` (then `KAR`).

**Accessory**
1. Copy `AMPLAY.ACC` and the `AMPLANG` folder to the root of the boot drive (for example `C:\`), then reboot.
2. Open it from the *Desk > Midi Player* menu. On first opening, if the playlist is not empty,
   the first song starts automatically.
3. Closing the window does not stop the music: use Stop for that.

Both versions can be installed at the same time, but they cannot play together
(same MIDI port, same Timer A). The second one refuses to play and shows a message.
Stopping playback in one of them is enough to play with the other.

## First run: the synthesizer

On the first run on a machine, a question asks which synthesizer is plugged into the MIDI port:
- **MT-32**: Roland MT-32 (all models), CM-32L, CM-64.
  - SysEx messages are spaced by 40 ms (required by the first-generation MT-32, harmless on the others).
  - For a General MIDI file, the MT-32 parts are moved to channels 1 to 8 (instead of 2 to 9).
    For a file made for the MT-32, the original assignment is restored.
  - General MIDI instruments do not match the MT-32 sounds: a GM file is translated on the fly
    (see "GM → MT-32 translation" below).
- **mt32-pi**: the player switches the mt32-pi to MT-32 mode for a file made for the MT-32
  (a file with Roland MT-32 SysEx), and to SoundFont mode (General MIDI) for the others. The command is sent at the
  start of every song (about 0.3 s wait), even if the mode was changed by hand on the mt32-pi.
- **Other GM**: any other synth (Roland SC-55, Yamaha MU, General MIDI keyboard...).

The synth button (or the **Y** key) changes this at any time; the current song restarts from the beginning.
It cycles through: **GM** → **GM>MT-32** (MT-32, GM files translated) → **MT-32** (no translation) → **mt32-pi** → **GM**.

## GM → MT-32 translation

The MT-32 predates General MIDI: its sounds are not in the same order, it only has 8 parts plus drums, and it reads
some settings differently. When a General MIDI file is sent to an MT-32, the player translates it on the fly,
message by message (the file is not modified, the CPU cost is negligible):
- **instruments**: each GM sound is replaced by the closest MT-32 sound (ScummVM table, slightly adjusted);
- **drums**: GM sounds missing on the MT-32 are replaced by the closest one (cymbals, guiro, wood block...) or dropped;
- **channels**: the 8 channels playing the most notes go to the 8 MT-32 parts. An extra channel is folded onto a part
  of the same instrument family (notes only), otherwise it is dropped;
- **pan** reversed (the MT-32 uses it the other way round);
- **pitch bend** rescaled (the MT-32 expects 12 semitones, General MIDI uses 2 by default; the old MT-32 ignores RPN);
- messages the MT-32 ignores, or that would slow playback down, are filtered (bank select, per-channel reverb and chorus,
  GS/XG/GM SysEx).

It is on by default. **GM>MT-32** on the synth button = translation; one click (or the **T** key) switches to **MT-32** =
file sent as is. The switch happens while playing, without restarting the song. A file made for the MT-32 is never
translated. With an mt32-pi, translation is not needed: it switches to General MIDI SoundFont mode.

The result is still approximate: some GM sounds do not exist on the MT-32, and its polyphony is limited.

**More faithful option: Roland's MTGM.MID.** In 1993 Roland released "MT-32 to General MIDI": SysEx data that replaces
64 MT-32 sounds with sounds close to General MIDI, redoes the drums, puts the parts on channels 1 to 8 and 10 and spreads
the polyphony. The archive (`MT-TO-GM.EXE`, self-extracting DOS program) is available from Roland:
[MT-32 to General MIDI](https://www.roland.com/us/support/by_product/all/general_apps_tools/508451ba-ab7a-44bb-979c-a4097dfe1142).
It does not run on a recent Windows, but the archive opens with a decompression tool. The useful file is **`MTGM.MID`** (the others are drum-only sets and documentation).

The player cannot distribute it, but uses it if it is copied as is next to the program (at the root of the boot drive
for the accessory). It is sent once, before the first translated GM file (about 15 seconds, message on the status line);
instruments and drums are then no longer converted, since the MT-32 now has the General MIDI layout (channels, pan and
pitch bend still are). It is sent again after a synth change in the player (the MT-32 forgets it when switched off) and
after a file made for the MT-32, which loads its own sounds. The MT-32 SysEx unit number must be 17 (factory setting;
check with MASTER VOLUME + SOUND). A `GM2MT.SYX` file (raw SysEx, F0 ... F7) is also accepted instead of `MTGM.MID`.

## Several Ataris, one folder

Several Ataris can share the same applications folder (network drive, CosmosEx...).
- On first run, each machine gets an identifier, written to `AMPLAY.ID` at the root of its boot drive.
- `AMPLAY.INF`, next to the program, holds one section per machine: synth, volume, language, window positions...
- Each machine has its own playlist: `<identifier>.M3U`, next to the program.
- If the boot drive is write-protected, the machine is recognized by its hardware
  (two identical machines then share their settings).

The accessory saves its settings and playlist at the root of the boot drive.

**CosmosEx and network share**: with the stock CosmosEx program (2019 release), a folder of more than about 75
files on a Samba share does not always open ("folder not found"): the CosmosEx opens every file to read its DOS
attributes and answers too slowly. The fix was merged into the
[original repository](https://github.com/atarijookie/ce-atari/pull/213) on 2026-12-14; it is also offered to the
[cosmosex-redux](https://github.com/planeturban/cosmosex-redux/pull/1) project. Until your CosmosEx runs a release that
includes it, keep folders smaller. The same fix solves a second bug: while browsing the folders of a share (seen on a TT), the CosmosEx may beep
and restart, because it crashes when the Atari asks for the rest of a listing past its end.

## The window

- **Line 1**: "Artist - Title" when the file gives the artist, otherwise the title (read from the file), otherwise the file name.
  Scrolls if too long. A MIDI file has no "artist" field: it is only known for karaoke files
  (.KAR: first `@T` line = title, second `@T` line = artist) and .RMI files (INFO chunk: INAM title, IART artist).
  The playlist shows the same.
- **Line 2**: lyrics of karaoke files (.KAR); otherwise file type (GM, GS, XG, MT-32), number of tracks and file name.
- **Line 3**: state, elapsed time / length, song number, then the type of the current song (karaoke files too):
  `GM>MT-32` (or `GS>MT-32`, `XG>MT-32`) when it is translated for the MT-32, `MT-32` when it is made for the MT-32
  and played as is, otherwise `GM`, `GS` or `XG`. A file that announces nothing in particular counts as GM.
- **Buttons**: previous, play/pause (one button), stop, next, instruments window, full-screen karaoke (microphone),
  then volume (`-` / bar / `+`).
  Volume has 20 steps; you can click directly in the bar. It scales each channel's volume (controller 7),
  so it works with every synth.
- **Shuffle**, **Rep** (off / all / one), **synth** (GM / GM>MT-32 / MT-32 / mt32-pi), **language** (code of the
  current language, click = next language), **?** (About: version, date, www.atarinside.com, licence;
  **Credits** and **System** buttons for the synth, machine and MIDI output).
- **List**: click = select, double-click = play. The current song is marked with an arrow;
  a small microphone before the title marks a karaoke file (lyrics found in the file).
  The window scroll bar scrolls the list.
- **+File** adds a file. **+Dir** adds all MIDI files of a folder, then those of its subfolders
  (8 levels at most, up to 300 songs); pick any file in the folder.
  For a folder the file selector cannot open (very large folder), stay in the parent folder, type the folder name
  on the "Selection" line and press OK: the player reads that folder directly.
  If the folder could not be read entirely (system error, abnormally long or looping reading, full playlist),
  a message says so with the number of files added.
  **Del** removes the selected line. **Clear** empties the list. **Open** and **Save** load and save an M3U playlist.
- **Height**: the grip at the end of the bottom row sets the number of list lines. Remembered.

Titles are read from the files in the background, visible lines first, then saved in the playlist:
on the next run they show up immediately.

## Full-screen karaoke

The microphone button (or the **K** key) shows the lyrics full screen, for songs that have lyrics:
`.KAR` files and MIDI files with lyrics. It also works without lyrics: the screen then shows the title,
"No lyrics in this song" (or "Playback stopped") and the meter.

- In colour: navy / violet gradient background, lighter in the middle; the line to sing is in the middle,
  in white, and words turn gold as they are sung. Text with a drop shadow.
- In monochrome: white background, black bars at the top and bottom; the line to sing sits in a rounded black
  frame, and its words go from grey to white as they are sung.
- Lines already sung stay above, dimmed; the next ones are below.
- When the line changes, everything slides up smoothly.
- At the top: "Artist - Title", elapsed time / length and a progress bar. At the bottom: 16-channel meter
  (number, level, instrument; **V** key), then a key reminder in small print (or PAUSE).
- Lines too long for the screen are split between words; a new verse leaves an empty line.
- When the playlist moves on to a song without lyrics, the screen shows its title and "No lyrics in this song".

Keys in full screen: **Esc**, **Return**, **K** or a click to go back to the window; **Space** pause;
left / right arrows (or **P** / **N**) previous / next song; **+** / **-** volume; **S** stop; **V** shows or hides the 16-channel meter under the lyrics
(number, level, instrument; kept in AMPLAY.INF, `KVU=`). On a small screen (ST low or medium resolution) the
meter only shows if there is still room for at least two lines of lyrics.

Lyrics understood:

- `.KAR` ("Soft Karaoke"): lyrics in text events; `/` = new line, `\` = new verse;
- MIDI files with lyrics (Lyric meta event); line ends with a carriage return;
- Latin-1 / Windows-1252 text (the usual case), UTF-8 or the DOS / Atari character set (é = 0x82, files made
  under DOS): detected automatically.

Full screen covers the whole desktop (the menu bar stays visible) and works in every resolution, colour or
monochrome. In colour, full screen sets its own colours (except the white and black of the menu bar) and puts
the original palette back when leaving, or as soon as another window comes in front. In 4 colours (medium
resolution), the background is plain navy. The text uses
a font drawn for the purpose (from DejaVu Sans), in two sizes depending on the screen height.

The microphone in the list comes from a quick read of the beginning of each track, in the background. A file
whose lyrics start late may only be recognised when it is played.

Hardware used depending on the machine:

- STE, Mega STE (and Mega ST): line sliding uses the blitter, in slices of about 1 ms so MIDI interrupts get
  through (about 20 % faster than the CPU, measured under emulation); the blitter is also switched on for the
  VDI during full screen, then restored;
- Falcon: the blitter brings nothing there (measured under emulation), the 68030 does the copy;
- TT (no blitter): text line images and the background pattern sit in TT-RAM, faster for the 68030;
- ST without blitter: CPU copy (68000 block move instructions).

Under emulation, sliding one line takes about half a second in a dozen steps on an 8 MHz ST, with a screen
copy of about 8 ms (STE, blitter), 11 ms (ST) or 13 ms (TT at 640 x 480). Not yet measured on real machines.

## Instruments window

The button with small bars (or the **V** key) opens a window with one row per MIDI channel:
- channel number;
- level bar: strength of the notes played, with a slow fall-off;
- instrument name: General MIDI names (in the chosen language, English where not translated), or MT-32 names when the MT-32 plays a file made for it
  or without translation (with translation, the file's original instruments are shown).
  Channel 10: drum kit name.

It opens docked to the right of the main window and follows it when moved (magnet). Move it away to undock it.
Bars are green in colour modes and black in monochrome. It works on every machine, plain ST included.

A **click in the window** (or the **M** key) switches to the next view: instruments → notes → staves → instruments.
The choice is remembered.

In the notes and staves views, the top line shows what is displayed: **All channels**, or one channel with its
instrument (for example "1 Grand Piano"), updated when the instrument changes. A click on the **<** at the left of
this line goes to the previous channel, a click elsewhere on the line to the next one (**C** key: next).
Only the channels used by the song are offered. With a single channel, the pitch range adapts to that channel:
notes are bigger and the staff is readable. The choice is remembered.

## Notes and staves

- **Notes** ("piano roll" view, as in a sequencer): one row per pitch, bar length follows the note duration.
  Horizontal dotted lines mark the Cs, vertical ones the beats and bars (from the file's time signature).
  A strip at the bottom shows drum hits. The pitch range adapts to the song.
- **Staves**: notes on a treble staff and a bass staff, with sharps and ledger lines, and a line showing the duration.
  There are no rhythm symbols (quavers, rests): a MIDI file does not say how to write them, and guessing would often
  give an unreadable score.

The picture does not scroll: a vertical "now" line sweeps it from left to right, then starts again on the left, like an
oscilloscope. To its right, the coming notes (about two thirds of the window), then a blank gap; to its left, the notes
just played. Only a few columns are redrawn at each frame: scrolling the whole window would be too heavy for an 8 MHz ST.

In colour, each channel has its own colour (5 colours in 16 colours and more, 3 in medium resolution), and the channel
number in the instruments view takes the same colour. In monochrome everything is black. In the Falcon's 16-bit
(True Color) mode, notes are shown in black and white.

CPU load measured under emulation with a busy General MIDI file (12 channels), on top of playback itself:
about 20 to 25 % on an 8 MHz ST (2 to 3 frames per second), 13 % on a Falcon, 4 % on a TT (10 frames per second).
The instruments view remains the lightest. The picture is written directly into screen memory (ST, STE, TT, Falcon
in 2 to 256 colours or monochrome), clipped to the visible parts of the window; with a graphics card, or if this causes
trouble, the line `NOTEFAST=0` in the machine's section of `AMPLAY.INF` makes everything go through the VDI (slower).

## Keyboard

| Key | Action |
|---|---|
| Space | Play / pause |
| S | Stop |
| N or right arrow | Next song |
| P or left arrow | Previous song (or start of the song after 3 s) |
| Up / down arrows | Move the selection |
| Return / Enter | Play the selected song |
| Delete | Remove the selected song |
| + / - | Volume |
| A | Shuffle |
| R | Repeat |
| Y | Next synth |
| T | GM → MT-32 translation on / off (MT-32 synth) |
| M | Next view: instruments, notes, staves |
| C | Next channel in the notes and staves views |
| V | Instruments window (in karaoke: meter under the lyrics) |
| K | Full-screen karaoke |
| F / D | Add a file / a folder |
| O / E | Open / save a playlist |
| L | Next language |
| Help | About |
| Q | Quit (program) or close the window (accessory) |


## Languages

All interface texts are in text files, one per language, in the `AMPLANG` folder next to the program (at the root of
the boot drive for the accessory). The file name is the code shown on the button: `EN.TXT` (English, reference),
`FR.TXT`, `ES.TXT`, `DE.TXT`, `IT.TXT`, `PT.TXT` (Brazilian Portuguese), `NL.TXT`, `SV.TXT`, `DA.TXT`, `ID.TXT` (Indonesian).

- On first run the interface uses the TOS language (`_AKP` cookie, otherwise the TOS country): German, French, Spanish,
  Italian, Swedish, Danish or Dutch; English for the others. The last language chosen is then kept in `AMPLAY.INF` (`LANG=`).
- One line per text: `KEY=text`. Lines starting with `#` are comments; text in quotes keeps its leading and trailing spaces.
- Encoding detected automatically: UTF-8, Latin-1 or the Atari character set. Atari fonts only have the Latin alphabet
  (with accents), Greek and Hebrew: no Chinese, Russian, Arabic or Japanese.
- A text missing from a file is taken from `EN.TXT`. The 128 General MIDI instrument names and the drum kits are
  translated into all 10 languages.
- To add a language: copy `EN.TXT` under the language code (for example `PL.TXT`) and translate the texts. Keep the
  `%s`, `%d`, `%u`, `%ld`, `%.30s` and the `[ ] |` of alert boxes (30 characters max per line, 10 per button): a text
  that does not is ignored and replaced by English.
- Translations other than French and English have not been reviewed by native speakers yet.
- MT-32 sound names stay Roland's (not translated), like synth and machine names.

## Supported files

- Standard MIDI files `.MID` (and `.SMF`), formats 0, 1 and 2, any number of tracks;
- `.RMI` (Windows MIDI files), `.KAR` (karaoke, lyrics shown and full screen);
- lyrics of MIDI files (Lyric meta event): line 2 and full screen;
- musical (PPQ) or SMPTE timing;
- damaged files (truncated, wrong lengths): played up to the readable part.

Size: limited by free memory for the program. The accessory reserves 160 KB at startup
(an accessory cannot reserve memory later). To change it: `ACCMEM=` line (in KB) in the machine's section
of `AMPLAY.INF`, then reboot.

## Limits

- The MIDI port sends 3,125 bytes per second: a very busy file may lag behind.
- Playback uses MFP Timer A. If another program already uses it, playback is refused with a message.
- CPU load (measured under emulation): on an 8 MHz ST, about 3% for a light file and up to about 20%
  for a busy General MIDI file; half that on a 16 MHz Mega STE.
- Accessory: to be safe, stop playback before changing resolution (the system reloads accessories).
- The **?** button shows how MIDI bytes are sent: "interrupt" (normal) or "polling (slow)",
  a fallback used if the system does not let the transmit interrupt through (about 1,000 bytes per second).

## Building

[`m68k-atari-mint-gcc` toolchain](http://vincent.riviere.free.fr/soft/m68k-atari-mint/) (Vincent Rivière) and [gemlib](https://github.com/freemint/gemlib): `make` at the root of the repository.

## Credits

- Interface taken from CEMPLAY (CosmosEx Media Player, Atarinside.com).
- [mt32-pi](https://github.com/dwhinham/mt32-pi) by Dale Whinham: MT-32 / SoundFont switch commands.
- MT-32 timbre names: [Polyphone documentation, "MIDI standards"](https://www.polyphone.io/en/documentation/manual/annexes/midi-standards).
- General MIDI → MT-32 instrument table: [ScummVM](https://www.scummvm.org/) (file `audio/mididrv.cpp`, version 2.0, GPL v2 or later).
- MT-32 drums (for the GM → MT-32 translation): Roland MT-32 manual and the GM / MT-32 comparison table by Battle of the Bits, ["Specification of General MIDI and Roland MT-32 patches"](https://battleofthebits.com/lyceum/View/Specification+of+General+MIDI+and+Roland+MT-32+patches).
- Full-screen karaoke fonts: derived from DejaVu Sans Bold (Bitstream Vera licence, see `LICENSE-DEJAVU.txt`).
- MT-32 reprogramming to General MIDI: `MTGM.MID` file by Roland Corp U.S. ("MT-32 to General MIDI", 1993), not included, download from Roland (link above).
