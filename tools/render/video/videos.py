#!/usr/bin/env python3
"""Renders the video demos for the website: for every demo, the clip goes through the plugin once per mark of
its slider (five passes), each pass recording the plugin's output AND its window.

    python tools/render/video/videos.py <folder with the source clips> <folder with the built *_vshot tools> [plugin ...]

Source clips (in the source folder): Before_Drumloop.wav, Before_Bassloop.wav, Before_Vocal.wav, Before_Mix.wav,
808test.wav, Pyre_lead_before.wav, Pyre_before.wav, RECALL_DEMO_VOX.wav, RECALL_DEMO_KEYS.wav, RECALL_DEMO_LEAD.wav,
STITCH_DEMO_MASTER.flac (the SNAPLINE demo mix mastered with SNAPLINE: TRANSPARENT, sample peak, GAIN +9 dB, ceiling −1 dB)
and the *.flac files named below.
Writes docs/video/demos/<plugin>/<clip>/{before.mp3, p<i>.mp3, p<i>.mp4, poster.jpg} and scripts/site/videos.json
(which build.py reads for the players). Change DEMOS below and run it again; name plugins to render only those.

Levels: the four shared clips (drums, bass, vocal, mix) are set to TARGET_LUFS first, as for the audio players; the
other clips go in as they were bounced. For plugins whose job is loudness (keepLevel), the real level change is
kept and the player can match it; for the others every pass is matched to "before".
"""
import json
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile

import numpy as np
import pyloudnorm
import soundfile as sf

HERE = pathlib.Path(__file__).resolve().parent
REPO = HERE.parents[2]
DOCS = REPO / "docs"
OUT = DOCS / "video" / "demos"
TARGET_LUFS = -18.5
PEAK_LIMIT_DB = -1.0
SHARED = {"drums": "Before_Drumloop.wav", "bass": "Before_Bassloop.wav", "vocal": "Before_Vocal.wav", "mix": "Before_Mix.wav"}


def ctl(name, values, start, dec=0, suffix="", to_param=None, mark=None, mark_label="", prefix="", names=None, choices=None, boost=None):
    """A slider: what it's called, the five marks (in the units shown), where it starts, how its value reads,
    how a shown value becomes the parameter's value, and an optional mark for the preset's own setting."""
    # names: a word for each mark, shown in place of its value (a choice of settings rather than an amount)
    # boost: dB per pass, added after the plugin and kept out of the player's loudness match (STITCH's DELTA, turned up
    # so it can be heard; the setting text says by how much)
    return {"name": name, "values": values, "start": start, "dec": dec, "suffix": suffix, "prefix": prefix,
            "to_param": to_param or (lambda v: v), "mark": mark, "markLabel": mark_label, "names": names, "choices": choices, "boost": boost}


PCT = dict(dec=0, suffix=" %")
PCT_PLAIN = dict(dec=0)                    # a knob that reads 0 to 100, with no unit
MIX = lambda start=100: ctl("MIX", [0, 25, 50, 75, 100], start, **PCT)

# plugin: (tool, keep the level change?, lead text, [demos])
# demo: (clip id, tab label, source, preset, [--set id=value], swept parameter id, slider or None, setting text)
DEMOS = {
    "peakslayer": ("peakslayer", True,
        "Each clip went through PEAKSLAYER five times, at the marks under the slider, with the plugin's window recorded "
        "on every pass. Between two marks you hear a blend of the two nearest passes and see the nearest one. "
        "The level change is real here, since loudness is what it's for; tick Match loudness to compare at equal volume.", [
        ("drums", "Drums", "drums", "Hard Slam", [], "clip",
         ctl("CLIP", [0, 3, 5.5, 8, 11], 8, dec=1, to_param=lambda v: v / 11, mark=8, mark_label="Hard Slam"),
         "DRUMS mode · Preset: Hard Slam"),
        ("bass", "Bass", "PEAKSLAYER_BASS_DRY.flac@-6", "Slay Bass Grit", [], "clip",
         ctl("TOP", [0, -2.5, -5, -7.5, -10], 0, dec=1, suffix=" dB", to_param=lambda v: -v / 15, mark=-10, mark_label="Slay Bass Grit"),
         "SLAY mode · Preset: Slay Bass Grit · the top line from 0 to −10 dB (the bottom 2.5 dB under it) · the bass 6 dB lower in"),
        ("vocal", "Vocal", "vocal", "Soft Glue", [], None, None, "Preset: Soft Glue"),
        ("mix", "Mix", "PEAKSLAYER_MIX_DRY.flac", "Clean Master", [], "clip",
         ctl("CLIP", [0, 1.5, 2.5, 3.5, 5], 3.5, dec=1, to_param=lambda v: v / 11, mark=3.5, mark_label="Clean Master"),
         "CLEAN mode · Preset: Clean Master"),
        # LONG LOWS: the same mix with the clip band at its default and with LONG LOWS at 150 Hz, as two buttons next to
        # Before (the clip line at -10 dB: pushed too hard on purpose, so the difference is easy to hear)
        ("longlows", "Long lows", "PEAKSLAYER_MIX_DRY.flac", None, ["mode=0", "clip=0.66667", "lows=1"], "hpf",
         ctl("CLIP BAND", [0, 1], 0, to_param=lambda v: 20 + 130 * v, choices=["Without LL", "With LL"]),
         "Pushed far too hard on purpose, to make the difference easy to hear · CLEAN mode, the clip line at −10 dB · Without LL: the clip band at its default, everything clipped · With LL: LONG LOWS at 150 Hz, the lows turned down smoothly instead of clipped square"),
    ]),
    "hazmat": ("hazmat", False,
        "The drum loop went through HAZMAT five times, at the marks under the slider, with the plugin's window recorded "
        "on every pass. Between two marks you hear a blend of the two nearest passes and see the nearest one. "
        "Before and after play at the same loudness, so you hear the character, not a volume jump.", [
        ("drums", "Drums", "drums", "BUS · SMASH ROOM", [], "mix", MIX(), "Preset: BUS · SMASH ROOM"),
    ]),
    "spotlight": ("spotlight", False,
        "The vocal went through SPOTLIGHT five times, at the marks under the slider, with the plugin's window recorded on "
        "every pass. Between two marks you hear a blend of the two nearest passes and see the nearest one. "
        "Before and after play at the same loudness, so you hear the chain, not a volume jump.", [
        ("pop", "Pop", "vocal", "MODERN POP AIR", [], "amount",
         ctl("AMOUNT", [0, 25, 50, 75, 100], 50, **PCT_PLAIN), "Preset: MODERN POP AIR"),
        ("soul", "R&B", "AZIMOTH_VOCAL.flac", "SILK PLATE + DOUBLE", [], "amount",
         ctl("AMOUNT", [0, 25, 50, 75, 100], 50, **PCT_PLAIN), "Preset: SILK PLATE + DOUBLE"),
        ("tune", "Hard tune", "vocal", "HARD TUNE MELODIC", [], "amount",
         ctl("AMOUNT", [0, 25, 50, 75, 100], 75, **PCT_PLAIN), "Preset: HARD TUNE MELODIC"),
    ]),
    "tarnish": ("tarnish", False,
        "Every clip went through TARNISH five times, at the marks under the slider, with the plugin's window recorded on "
        "every pass. Between two marks you hear a blend of the two nearest passes and see the nearest one. "
        "Before and after play at the same loudness, so you hear the medium, not a volume jump.", [
        ("mix", "Cassette", "mix", "WORN CASSETTE DEMO", [], "amount",
         ctl("TARNISH", [0, 25, 50, 75, 100], 50, **PCT_PLAIN), "CASSETTE \u00b7 Preset: WORN CASSETTE DEMO"),
        ("keys", "Vinyl", "ALLOY_PIANO.flac", "DUSTY 45", [], "amount",
         ctl("TARNISH", [0, 25, 50, 75, 100], 50, **PCT_PLAIN), "VINYL \u00b7 Preset: DUSTY 45"),
        ("drums", "Sampler", "drums", "12-BIT DRUM BREAK", [], "amount",
         ctl("TARNISH", [0, 25, 50, 75, 100], 75, **PCT_PLAIN), "SAMPLER \u00b7 Preset: 12-BIT DRUM BREAK"),
        ("vocal", "Phone", "vocal", "PHONE VOCAL", [], "amount",
         ctl("TARNISH", [0, 25, 50, 75, 100], 75, **PCT_PLAIN), "PHONE \u00b7 Preset: PHONE VOCAL"),
    ]),
    "quench": ("quench", False,
        "Every clip went through QUENCH five times, at the marks under AMOUNT, with the plugin's window recorded on "
        "every pass. Between two marks you hear a blend of the two nearest passes and see the nearest one. "
        "Before and after play at the same loudness, so you hear the compression, not a volume jump.", [
        ("drums", "Drums", "drums", "DRUM BUS, GLUED", [], "amount",
         ctl("AMOUNT", [0, 25, 50, 75, 100], 50, **PCT_PLAIN), "GLUE \u00b7 WARM \u00b7 Preset: DRUM BUS, GLUED"),
        ("crush", "Crushed", "drums", "ROOM MICS, CRUSHED", [], "amount",
         ctl("AMOUNT", [0, 25, 50, 75, 100], 100, **PCT_PLAIN), "UP FRONT \u00b7 GRIT \u00b7 Preset: ROOM MICS, CRUSHED"),
        ("vocal", "Vocal", "vocal", "LEAD VOCAL, STEADY AND CLOSE", [], "amount",
         ctl("AMOUNT", [0, 25, 50, 75, 100], 75, **PCT_PLAIN), "LEVEL \u00b7 CLEAN \u00b7 Preset: LEAD VOCAL, STEADY AND CLOSE"),
        ("bass", "Bass", "bass", "BASS, EVERY NOTE THE SAME", [], "amount",
         ctl("AMOUNT", [0, 25, 50, 75, 100], 75, **PCT_PLAIN), "LEVEL \u00b7 WARM \u00b7 Preset: BASS, EVERY NOTE THE SAME"),
        ("mix", "Mix", "mix", "MIX BUS, GENTLE", [], "amount",
         ctl("AMOUNT", [0, 25, 50, 75, 100], 50, **PCT_PLAIN), "GLUE \u00b7 CLEAN \u00b7 Preset: MIX BUS, GENTLE"),
    ]),
    "brunt": ("brunt", False,
        "One drum loop, four shapes. The loop went through BRUNT five times for each, at the marks under MIX, with the "
        "plugin's window recorded on every pass. Between two marks you hear a blend of the two nearest passes and see the "
        "nearest one. Before and after play at the same loudness, so you hear the shape of the hits, not a volume jump.", [
        ("punch", "Punchier", "drums", "DRUM LOOP, PUNCHIER", [], "mix", MIX(), "Preset: DRUM LOOP, PUNCHIER"),
        ("room", "Less room", "drums", "DRUM LOOP, LESS ROOM", [], "mix", MIX(), "Preset: DRUM LOOP, LESS ROOM"),
        ("soft", "Softer", "drums", "DRUM LOOP, SOFTER, FURTHER BACK", [], "mix", MIX(), "Preset: DRUM LOOP, SOFTER, FURTHER BACK"),
        ("tail", "Tail cut", "drums", "CUT THE TAIL OFF", [], "mix", MIX(), "Preset: CUT THE TAIL OFF"),
    ]),
    "stitch": ("stitch", True,
        "A loud master made with SNAPLINE, with 313 peaks between the samples over −1 dBTP in 14 seconds. Before and After "
        "should sound the same. DELTA is what STITCH takes away, turned up 20 dB so you can hear it.", [
        ("master", "Master", "STITCH_DEMO_MASTER.flac", None, ["ceiling=-1"], "delta",
         ctl("STITCH", [0, 1], 0, choices=["After", "Delta"], boost=[0, 20]),
         "CEILING −1 dBTP · LENGTH 0.5 ms · LINK on · true peak −0.2 dBTP before (0.8 dB over the ceiling), −1.1 dBTP after · DELTA turned up 20 dB"),
    ]),
    "recall": ("recall", False,
        "Every clip went through RECALL five times, at the marks under the slider, with the plugin's window recorded on "
        "every pass. Between two marks you hear a blend of the two nearest passes and see the nearest one. "
        "Before and after play at the same loudness, so you hear the echoes, not a volume jump.", [
        ("throw", "Vocal throw", "RECALL_DEMO_VOX.wav", "VOCAL: QUIET UNDER, THROW AT THE END", ["bpm=123", "cut=1", "learn"], "level",
         ctl("THROW LEVEL", [0, 15, 30, 45, 60], 45, **PCT), "RACK \u00b7 THROW AUTO after LEARN, with CUT \u00b7 Preset: VOCAL: QUIET UNDER, THROW AT THE END"),
        ("echo", "Old echo", "RECALL_DEMO_VOX.wav", "VOCAL: OLD ECHO", ["bpm=123"], "wet",
         ctl("WET", [0, 15, 30, 45, 60], 45, **PCT), "LOOP \u00b7 Preset: VOCAL: OLD ECHO"),
        # (the keys clip starts inside a note left over from before the cut: the demo starts at the first clean note, 1.95 s)
        ("keys", "Keys", "RECALL_DEMO_KEYS.wav#1.95", "KEYS: NEARLY NEW TAPE", ["bpm=174"], "wet",
         ctl("WET", [0, 15, 30, 45, 60], 45, **PCT), "LOOP \u00b7 Preset: KEYS: NEARLY NEW TAPE"),
        ("lead", "Lead", "RECALL_DEMO_LEAD.wav", "LEAD: RACK QUARTER", ["bpm=175"], "wet",
         ctl("WET", [0, 15, 30, 45, 60], 45, **PCT), "RACK \u00b7 Preset: LEAD: RACK QUARTER"),
    ]),
    "verdict": ("verdict", False,
        "A finished song through VERDICT. The bounce was dropped in and analysed first, then the song played through it once "
        "with the plugin's window recorded. Before and after play at the same loudness, so you hear the balance, not a volume jump.", [
        ("mix", "Mix", "VERDICT_MIX.flac", None,
         ["prop:file={src}/VERDICT_MIX.flac", "prop:view=2", "wait=30000", "bpm=120", "line=75", "balOn=1", "balAmount=51",
          "balEase=100", "balLift=100", "balTilt=0", "balLow=0", "guard=1"], None, None,
         "FULL MIX \u00b7 the bounce analysed \u00b7 act when at least 75 % sure \u00b7 VERDICTS 51 %, EASE and LIFT 100 %, TILT 0, KEEP LOW END off"),
    ]),
    "azimoth": ("azimoth", False,
        "Put on headphones: AZIMOTH places each track around your head. Every clip went through AZIMOTH five times, at the "
        "marks under the slider, with the plugin's window recorded on every pass. Between two marks you hear a blend of the "
        "two nearest passes and see the nearest one. Before and after play at the same loudness.", [
        ("azmoth", "Azimuth", "AZIMOTH_MOTH.wav", None, ["roomUse=2", "mix=100", "dist=2"], "az",
         ctl("AZIMUTH", [-180, -90, 0, 90, 180], 0, suffix="\u00b0"), "TEST IT's moth, 2 m away, placed only (no room): all the way round your head"),
        ("vocal", "Vocal", "AZIMOTH_VOCAL.flac", "PLATE \u00b7 VOCAL GOLD", ["place=1"], "mix", MIX(), "CLASSIC \u00b7 Preset: PLATE \u00b7 VOCAL GOLD"),
        ("drums", "Drums", "drums", "MICS \u00b7 LONDON SCORING ROOM", ["mix=100"], "dist",
         ctl("DISTANCE", [0.5, 1, 2.5, 5, 10], 2.5, dec=1, suffix=" m"), "Preset: MICS \u00b7 LONDON SCORING ROOM \u00b7 MIX 100 % \u00b7 the kit from 0.5 m to 10 m away"),
        # TREE: the same kit in the same room, the tree-shaped stereo from none to full (AMOUNT)
        ("tree", "Tree", "drums", "MICS \u00b7 LONDON SCORING ROOM", ["mix=100", "tree=1"], "treeAmt",
         ctl("TREE AMOUNT", [0, 25, 50, 75, 100], 100, **PCT),
         "Preset: MICS \u00b7 LONDON SCORING ROOM \u00b7 MIX 100 % \u00b7 TREE on, AMOUNT from 0 (the room's own width) to 100 %: the reverb's low mids and upper mids a little wider, its top above 10 kHz closed (the room's lows stay with MONO <)"),
    ]),
    "flashover": ("flashover", True,
        "Bounced through FLASHOVER five times each, at the marks under the slider, with the plugin's window recorded on "
        "every pass. Lead: a synth lead with a little IGNITE and BURN at +3 dB. Mix: a whole track, with a touch of IGNITE "
        "and TILT toward bright. The level change is real here; tick Match loudness to compare at equal volume.", [
        ("pylead", "Lead", "Pyre_lead_before.wav", None, ["ignite=15", "tilt=0", "burn=3", "mix=100"], "heat",
         ctl("HEAT", [0, 4, 8, 12, 15], 15, **PCT), "IGNITE 15% · TILT −6 dB/oct · BURN +3 dB"),
        ("pymix", "Mix", "Pyre_before.wav", None, ["ignite=5", "tilt=100", "burn=0", "mix=100"], "heat",
         ctl("HEAT", [0, 2.5, 5, 7.5, 10], 10, dec=1, suffix=" %"), "IGNITE 5% · TILT −2 dB/oct · BURN 0 dB"),
    ]),
    "shear": ("shear", False,
        "Each clip went through SHEAR five times, at the marks under the MIX slider, with the plugin's window recorded "
        "on every pass. Between two marks you hear a blend of the two nearest passes and see the nearest one. "
        "Before and after play at the same loudness, so you hear the character, not a volume jump.", [
        ("drums", "Drums", "drums", "DRUMS · HIP HOP PUNCH", [], "mix", MIX(), "Preset: DRUMS · HIP HOP PUNCH"),
        ("sh808", "Bass", "808test.wav", "808 · TRAP SATURATION", [], "mix", MIX(), "Preset: 808 · TRAP SATURATION"),
        ("vocal", "Vocal", "vocal", "VOCAL · RASP", [], "mix", MIX(), "Preset: VOCAL · RASP"),
        ("mix", "Mix", "mix", "MASTER · KISS", [], "mix", MIX(), "Preset: MASTER · KISS"),
    ]),
    "snapline": ("snapline", True,
        "One mix, five of SNAPLINE's tricks: four bounced five times at the marks under the slider, and LONG LOWS bounced "
        "off and on, with the plugin's window recorded. All start from the Default preset with the ceiling at −0.1 dB. The level change is real here; "
        "tick Match loudness to compare at equal volume.", [
        ("slmask", "Mask", "SNAPLINE_MIX_DRY.flac", "Default", ["ceiling=-0.1", "clipOn=1", "clipMode=3"], "clipDrive",
         ctl("CLIP (MASK)", [0, 2.5, 5, 7.5, 10], 10, dec=1, suffix=" dB", prefix="+"), "Default · ceiling −0.1 dB · clipper on MASK: the CLIP knob pushed"),
        ("slsnap", "Snap", "SNAPLINE_MIX_DRY.flac", "Default", ["ceiling=-0.1", "style=4", "snapSmart=1"], "gain",
         ctl("GAIN", [0, 2.5, 5, 7.5, 10], 10, dec=1, suffix=" dB", prefix="+"), "Default · ceiling −0.1 dB · SNAP style, SMART on"),
        ("slfocus", "Low focus", "SNAPLINE_MIX_DRY.flac", "Default", ["ceiling=-0.1", "gain=3", "focusPush=2.5"], "lowFocus",
         ctl("LOW FOCUS", [-100, -50, 0, 50, 100], 100, dec=0), "Default · ceiling −0.1 dB · GAIN +3 dB · PUSH +2.5 dB · DENSE ← → TIGHT"),
        ("slglue", "Glue", "SNAPLINE_MIX_DRY.flac", "Default", ["ceiling=-0.1", "gain=3", "glueType=0"], "glue",
         ctl("GLUE", [0, 25, 50, 75, 100], 100, **PCT), "Default · ceiling −0.1 dB · GAIN +3 dB · GLUE type LOUD"),
        # Before (the clipper driven 12 dB at DENSE: pushed too hard on purpose, so the difference is easy to hear)
        ("sllows", "Long lows", "SNAPLINE_MIX_DRY.flac", "Default", ["ceiling=-0.1", "style=2", "gain=2", "clipOn=1", "clipMode=0", "clipDrive=12"], "limLows+clipLows",
         ctl("LONG LOWS", [0, 1], 0, choices=["Without LL", "With LL"]),
         "Pushed far too hard on purpose, to make the difference easy to hear · Default · ceiling −0.1 dB · DENSE · GAIN +2 dB · clipper on CLEAN, DRIVE +12 dB · Without LL: both LONG LOWS off, the bass clipped and limited with the rest · With LL: both on, the lows turned down smoothly and the clipper on the tops"),
    ]),
    "masterfuse": ("masterfuse", True,
        "MASTERFUSE belongs on the master bus, so every tab is the same mix, through one of the three presets. Each went "
        "through MASTERFUSE five times, at the marks under the AMOUNT slider, with the plugin's window recorded on every "
        "pass. The level change is real here, since loudness is what it's for; tick Match loudness to compare at equal "
        "volume.", [
        ("mfmodern", "MODERN WIDE", "mix", None, ["clean=0", "tree=0", "truepeak=1"], "amount", ctl("AMOUNT", [0, 25, 50, 75, 100], 60, **PCT),
         "Mix · Preset: MODERN WIDE, the original: the crossover bands are what you hear · TRUE PEAK on · LEVEL MATCH off"),
        ("mfclean", "CLEAN", "mix", None, ["clean=1", "tree=0", "truepeak=1"], "amount", ctl("AMOUNT", [0, 25, 50, 75, 100], 60, **PCT),
         "Mix · Preset: CLEAN, the crossovers only listen, so the phase hardly turns · TRUE PEAK on · LEVEL MATCH off"),
        ("mftree", "TREE", "mix", None, ["clean=1", "tree=1", "truepeak=0"], "amount", ctl("AMOUNT", [0, 25, 50, 75, 100], 60, **PCT),
         "Mix · Preset: TREE, CLEAN with narrower lows and a closed top · TRUE PEAK off · LEVEL MATCH off"),
    ]),
    "alloy": ("alloy", False,
        "Each clip went through ALLOY five times, at the marks under the circuit's DRIVE, with the plugin's window "
        "recorded on every pass. Between two marks you hear a blend of the two nearest passes and see the nearest one. "
        "Before and after play at the same loudness, so you hear the character, not a volume jump.", [
        ("drums", "Drums", "drums", "BRITISH CHANNEL · DRUM BUS", [], "drive", ctl("DRIVE", [0, 12.5, 25, 37.5, 50], 25, dec=1, suffix=" %"), "Preset: BRITISH CHANNEL · DRUM BUS"),
        ("albass", "Bass", "ALLOY_BASS.flac", "808 · BODY & BITE", [], "drive", ctl("DRIVE", [0, 12.5, 25, 37.5, 50], 25, dec=1, suffix=" %"), "Preset: 808 · BODY & BITE"),
        ("vocal", "Vocal", "vocal", "TUBE PROGRAM · VOCAL AIR", [], "drive", ctl("DRIVE", [0, 12.5, 25, 37.5, 50], 25, dec=1, suffix=" %"), "Preset: TUBE PROGRAM · VOCAL AIR"),
        ("mix", "Mix", "mix", "MASTER · LOUD & CLEAN", ["auto=0"], "drive", ctl("DRIVE", [0, 12.5, 25, 37.5, 50], 25, dec=1, suffix=" %"), "Preset: MASTER · LOUD & CLEAN · AUTO off"),
        ("alpiano", "Piano", "ALLOY_PIANO.flac", "PIANO · CONCERT GRAND", ["auto=0"], "drive", ctl("DRIVE", [0, 12.5, 25, 37.5, 50], 25, dec=1, suffix=" %"), "Preset: PIANO · CONCERT GRAND · AUTO off"),
    ]),
    "spectrakill": ("spectrakill", False,
        "Each clip went through SPECTRAKILL five times, at the marks under the slider, with the plugin's window recorded "
        "on every pass. Between two marks you hear a blend of the two nearest passes and see the nearest one. "
        "Before and after play at the same loudness, so you hear the character, not a volume jump.", [
        ("drums", "Drums", "drums", "Drum Detail", [], "mix", MIX(), "Preset: Drum Detail"),
        ("skbass", "Bass", "SPECTRAKILL_BASS_DRY.flac", "Upward Detail", [], "up", ctl("UP", [0, 25, 50, 75, 100], 100, **PCT), "Preset: Upward Detail"),
        ("vocal", "Vocal", "vocal", "Upward Detail", [], "mix", MIX(), "Preset: Upward Detail"),
        ("mix", "Mix", "mix", "Full Mix Glue", [], "mix", MIX(), "Preset: Full Mix Glue"),
    ]),
    "solid": ("solid", False,
        "Each clip went through SOLID five times, at the marks under the MIX slider, with the plugin's window recorded "
        "on every pass. Between two marks you hear a blend of the two nearest passes and see the nearest one. "
        "Before and after play at the same loudness, so you hear the compression, not a volume jump.", [
        ("drums", "Drums", "drums", "DRUM BUS · PUNCH", [], "mix", MIX(), "Preset: DRUM BUS · PUNCH"),
        ("mix", "Mix", "mix", "MIX · LOUD MASTER BUS", [], "mix", MIX(), "Preset: MIX · LOUD MASTER BUS"),
    ]),
    "bassyncer": ("bassyncer", False,
        "The mix went through BASSYNCER's FOCUS five times, at the marks under CONTRAST, with the plugin's window "
        "recorded on every pass. Between two marks you hear a blend of the two nearest passes and see the nearest one. "
        "Before and after play at the same loudness.", [
        ("bsfocus", "Focus", "BASSYNCER_MAIN.flac", "Glue", [], "contrast",
         ctl("CONTRAST", [0, -25, -50, -75, -100], 0, **PCT), "FOCUS · Preset: Glue"),
    ]),
}


def lufs(x, sr):
    return pyloudnorm.Meter(sr).integrated_loudness(x)


def mp3(x, sr, dest):
    tmp = TMP / "encode.wav"
    sf.write(str(tmp), x, sr, subtype="FLOAT")
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", str(tmp), "-ar", "44100", "-c:a", "libmp3lame",
                    "-b:a", "160k", "-id3v2_version", "0", "-map_metadata", "-1", str(dest)], check=True)


TMP = pathlib.Path(tempfile.mkdtemp(prefix="nd-videos-"))


def source(src, name):
    """The clip as a float WAV for the renderer, and as audio: the shared clips set to TARGET_LUFS."""
    name, _, start = name.partition("#")         # "file#1.95": the clip from 1.95 s, faded in over 15 ms (a clean first note)
    name, _, trim = name.partition("@")          # "file@-5.5": the clip turned down 5.5 dB before the plugin
    path = src / (SHARED.get(name, name))
    x, sr = sf.read(str(path), always_2d=True)
    if start:
        x = x[int(float(start) * sr):].copy()
        f = int(0.015 * sr); x[:f] *= np.linspace(0.0, 1.0, f)[:, None]
    if trim:
        x = x * 10 ** (float(trim) / 20)
    if x.shape[1] == 1:
        x = np.repeat(x, 2, axis=1)
    if name in SHARED:
        x = x * 10 ** ((TARGET_LUFS - lufs(x, sr)) / 20)
    wav = TMP / (pathlib.Path(name).stem + ".wav")
    sf.write(str(wav), x, sr, subtype="FLOAT")
    return x, sr, wav


def render(slug, tool, keep, demo, src, tools, jobs=1):
    cid, tab, srcname, preset, sets, pid, slider, setting = demo
    x, sr, wav = source(src, srcname)
    folder = OUT / slug / cid
    if folder.exists():
        shutil.rmtree(folder)
    folder.mkdir(parents=True)
    work = TMP / f"{slug}_{cid}"
    exe = tools / (f"{tool}_vshot.exe" if sys.platform == "win32" else f"{tool}_vshot")
    args = [str(exe), str(wav), str(work), "--maxw", "1100", "--fps", "20", "--crf", "33"]
    if preset:
        args += ["--preset", preset]
    for s in sets:
        if s.startswith("bpm="):                 # the song's tempo, for plugins that follow it ("bpm=145" among the settings)
            args += ["--bpm", s[4:]]
        elif s == "learn":                       # RECALL's LEARN: the track is played through once first, as a user would
            args += ["--learn"]
        elif s.startswith("prop:"):              # a property: "prop:file={src}/x.flac" (VERDICT reads that file as a bounce)
            args += ["--prop", s[5:].replace("{src}", str(src.resolve()))]
        elif s.startswith("wait="):              # let background work finish before the window opens (VERDICT's analysis)
            args += ["--wait", s[5:]]
        else:
            args += ["--set", s]
    values = slider["values"] if slider else [None]
    if slider:
        args += ["--sweep", pid + "=" + ",".join(f"{slider['to_param'](v):g}" for v in values)]
    r = subprocess.run(args, capture_output=True, text=True)
    if r.returncode != 0:
        sys.exit(f"{slug}/{cid}: {r.stderr or r.stdout}")
    size = [int(v) for v in r.stdout.strip().splitlines()[-1].split()[3].split("x")]
    before_lufs = lufs(x, sr)
    ys = []
    for i in range(len(values)):
        y, _ = sf.read(str(work / f"pass{i}.wav"), always_2d=True)
        if not keep:
            y = y * 10 ** ((before_lufs - lufs(y, sr)) / 20)
        if slider and slider.get("boost"):
            y = y * 10 ** (slider["boost"][i] / 20)
        ys.append(y)
    # headroom for the MP3s: one gain for "before" and every pass, so their levels stay as the plugin made them
    pk = max(20 * np.log10(np.abs(z).max() + 1e-12) for z in [x] + ys)
    g = 10 ** (min(0.0, PEAK_LIMIT_DB - pk) / 20)
    x = x * g
    before_lufs = lufs(x, sr)
    mp3(x, sr, folder / "before.mp3")
    passes = []
    for i, (v, y) in enumerate(zip(values, ys)):
        y = y * g
        mp3(y, sr, folder / f"p{i}.mp3")
        shutil.copy(work / f"pass{i}.mp4", folder / f"p{i}.mp4")
        passes.append({"v": v, "lufs": round(lufs(y, sr), 2)})
        if slider and slider.get("boost") and slider["boost"][i]:
            passes[-1]["fixed"] = True        # (turned up on purpose: the player doesn't match its loudness)
    # the poster: the pass the slider starts on, from the middle of the clip
    start = slider["start"] if slider else None
    k = int(np.argmin([abs(v - start) for v in values])) if slider else 0
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", str(work / f"pass{k}.png"), "-q:v", "4", str(folder / "poster.jpg")], check=True)
    shutil.rmtree(work, ignore_errors=True)
    entry = {"id": cid, "label": tab, "setting": setting, "w": size[0], "h": size[1], "dur": round(len(x) / sr, 3),
             "beforeLufs": round(before_lufs, 2), "passes": passes}
    if slider:
        entry["control"] = {k2: slider[k2] for k2 in ("name", "start", "dec", "suffix", "prefix", "mark", "markLabel")}
        if slider.get("names"): entry["control"]["names"] = slider["names"]
        if slider.get("choices"): entry["control"]["choices"] = slider["choices"]   # (the player: a button for each pass, no slider)
    print(f"{slug}/{cid}: headroom {20 * np.log10(g):+.1f} dB, {len(values)} passes, {size[0]}x{size[1]}, "
          + ", ".join(f"{p['v']}: {p['lufs'] - before_lufs:+.1f} LU" for p in passes if p["v"] is not None), flush=True)
    return entry


# clips bounced in a session (not by these tools): (plugin, clip id, tab, before file, after file, renderer args for the
# picture, setting text). The player shows a still of the plugin's window for them.
BOUNCES = [
    ("bassyncer", "bsmix", "Mix", "BASSYNCER_BEFORE.flac", "BASSYNCER_AFTER.flac",
     ["--preset", "Reese stack"], "MIX · Preset: Reese stack · SUB tuned +3, MAIN 1 balance +2 dB, MAIN 2 −3 dB (three tracks linked)"),
]


def bounce(slug, tool, keep, b, src, tools):
    _, cid, tab, bf, af, args, setting = b
    x, sr = sf.read(str(src / bf), always_2d=True)
    y, _ = sf.read(str(src / af), always_2d=True)
    n = min(len(x), len(y)); x, y = x[:n], y[:n]
    folder = OUT / slug / cid
    if folder.exists():
        shutil.rmtree(folder)
    folder.mkdir(parents=True)
    bl = lufs(x, sr)
    if not keep:
        y = y * 10 ** ((bl - lufs(y, sr)) / 20)
    pk = max(20 * np.log10(np.abs(z).max() + 1e-12) for z in (x, y))
    g = 10 ** (min(0.0, PEAK_LIMIT_DB - pk) / 20)
    x, y = x * g, y * g
    bl = lufs(x, sr)
    mp3(x, sr, folder / "before.mp3"); mp3(y, sr, folder / "p0.mp3")
    wav = TMP / f"{cid}.wav"; sf.write(str(wav), x, sr, subtype="FLOAT")
    work = TMP / f"{slug}_{cid}"
    exe = tools / (f"{tool}_vshot.exe" if sys.platform == "win32" else f"{tool}_vshot")
    r = subprocess.run([str(exe), str(wav), str(work), "--maxw", "1100", "--secs", "4"] + args, capture_output=True, text=True)
    if r.returncode != 0:
        sys.exit(f"{slug}/{cid}: {r.stderr or r.stdout}")
    size = [int(v) for v in r.stdout.strip().splitlines()[-1].split()[3].split("x")]
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", str(work / "pass0.png"), "-q:v", "4", str(folder / "poster.jpg")], check=True)
    shutil.rmtree(work, ignore_errors=True)
    print(f"{slug}/{cid}: bounce, {lufs(y, sr) - bl:+.1f} LU", flush=True)
    return {"id": cid, "label": tab, "setting": setting, "w": size[0], "h": size[1], "dur": round(n / sr, 3), "still": True,
            "beforeLufs": round(bl, 2), "passes": [{"v": None, "lufs": round(lufs(y, sr), 2)}]}


MATCH_ON = {"flashover"}      # players that start with Match loudness ticked


def main(src, tools, only):
    src, tools = pathlib.Path(src), pathlib.Path(tools)
    jf = pathlib.Path(os.environ.get("VIDEOS_JSON", REPO / "scripts" / "site" / "videos.json"))
    data = json.loads(jf.read_text()) if jf.exists() else {}
    for slug, (tool, keep, lead, demos) in DEMOS.items():
        picked = {o.split("/")[1] for o in only if o.startswith(slug + "/")}     # "plugin/clip": only that clip again
        if only and slug not in only and not picked:
            continue
        if picked and slug in data:
            old = {c["id"]: c for c in data[slug]["clips"]}
            clips = [render(slug, tool, keep, d, src, tools) if d[0] in picked else old[d[0]] for d in demos]
            clips += [old[b[1]] for b in BOUNCES if b[0] == slug]
        else:
            clips = [render(slug, tool, keep, d, src, tools) for d in demos]
            clips += [bounce(slug, tool, keep, b, src, tools) for b in BOUNCES if b[0] == slug]
        data[slug] = {"keepLevel": keep, "lead": lead, "clips": clips, "matchOn": slug in MATCH_ON}
        jf.write_text(json.dumps(data, ensure_ascii=False, indent=1))
    print("wrote", jf)


if __name__ == "__main__":
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2], set(sys.argv[3:]))
