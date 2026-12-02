"""FRQ-107's tabs for the MPC's 1280x628 plugin area, in the series' look (BBD-104's: a black face between oak cheeks, white
legends, white-outlined sections under white title plates, lamps and the footswitch below), laid out landscape in the MF-107's
order: VCO (FREQ, SYNC, WAVEFORM), LEVEL (DRIVE, OUTPUT LEVEL), MODULATION (ENV. AMOUNT, FM AMOUNT, MIX). SETUP: MIDI NOTES
and notes. Every control is an existing picture (CA-72's, via make_skin.py)."""
import make_skin as m
from parts import *  # noqa: F401,F403

ROW = 252
NAME_DY = -88


def nameplate(t):
    t.text(X0 + 30, 46, "sd88me", 34, True, INK, "lm")
    italic(t, X1 - 28, 38, "FRQ-107", 26, True)
    italic(t, X1 - 28, 62, "SYNC OSCILLATOR", 16, True)


def vco_tab(params, out):
    t = Tab("VCO", ["freq", "sync", "wave", "drive", "output", "env", "fm", "mix", "effect"])
    nameplate(t)
    a0, a1 = X0, X0 + 430
    b0, b1 = a1 + 12, a1 + 12 + 220
    c0, c1 = b1 + 12, X1
    plate_box(t, a0, a1, 78, 428, "VCO")
    K(t, "freq", a0 + 110, ROW, 50, "frq_hz", "FREQ.", kind="big", ring=70, bw=140, name_dy=NAME_DY)
    K(t, "wave", a1 - 110, ROW, 50, "frq_wave", "WAVEFORM", kind="big", ring=70, bw=140, name_dy=NAME_DY)
    chip(t, a0 + 18, 402, "SYNC", 14, "solid", pad=11)
    rocker(t, "sync", a0 + 250, 402, "ivory", 92, "OFF", "ON")
    plate_box(t, b0, b1, 78, 428, "LEVEL")
    bc = (b0 + b1) // 2
    K(t, "drive", bc, 196, 34, "ends", "DRIVE", ring=48, bw=100, name_dy=-58)
    K(t, "output", bc, 346, 34, "ends", "OUTPUT LEVEL", ring=48, bw=100, name_dy=-58)
    plate_box(t, c0, c1, 78, 428, "MODULATION")
    w = (c1 - c0) // 3
    K(t, "env", c0 + w // 2, ROW, 42, "ten", "ENV. AMOUNT", ring=58, bw=120, name_dy=NAME_DY)
    K(t, "fm", c0 + w // 2 + w, ROW, 42, "ten", "FM AMOUNT", ring=58, bw=120, name_dy=NAME_DY)
    K(t, "mix", c0 + w // 2 + 2 * w, ROW, 42, "drywet", "MIX", ring=58, bw=120, name_dy=NAME_DY)
    static_lamp(t, 250, 466, (240, 200, 40), "LEVEL")
    bypass_lamp(t, 950, 466, "BYPASS")
    footswitch(t, "effect", 950, 556, "BYPASS")
    name_plate(t, 420, 556, 280, 56, "HARD SYNC VCO", "CIRCUIT MODEL")
    return t


def setup_tab(params, out):
    t = Tab("SETUP", ["notes"])
    nameplate(t)
    plate_box(t, X0, X0 + 300, 78, 322, "MIDI NOTES")
    toggle(t, "notes", X0 + 150, 232, "ON", "OFF", "NOTES")
    plate_box(t, X0 + 312, X1, 78, 322, "PLAYING IT")
    tx = X0 + 340
    for i, line in enumerate(["Single notes sync best: the VCO restarts at each cycle of the note you play.",
                              "Keep FREQ above the note: below it the synced VCO goes quiet (as the hardware).",
                              "Set DRIVE so the playing is strong but clean: the envelope and FM follow it.",
                              "The VCO's level follows your playing; a quiet input shuts it off."]):
        t.text(tx, 132 + 46 * i, line, 16, False, NOTE, "lm")
    plate_box(t, X0, X1, 338, 596, "NOTES")
    lw, nx = 128, X0 + 30
    note_row(t, nx, 392, "SYNC", "The input's zero crossings (after a 271 Hz low-pass, so the fundamental) restart the VCO.", lw)
    note_row(t, nx, 432, "ENV. AMOUNT", "Your playing's envelope sweeps the VCO up, as far as eight octaves.", lw)
    note_row(t, nx, 472, "FM AMOUNT", "The input frequency-modulates the VCO: clangs, gongs and sizzle. Louder = more sidebands.", lw)
    note_row(t, nx, 512, "MIDI NOTES", "A note sets FREQ (the hardware's 1 V/oct input) until FREQ moves.", lw)
    note_row(t, nx, 552, "PRESETS", "Hold the sound: not OUTPUT LEVEL, BYPASS or MIDI NOTES.", lw)
    return t


ALL = [vco_tab, setup_tab]

QBLOCKS = {
    "VCO": [[
        ["freq", "wave", "sync", "mix"],
        ["env", "fm", "drive", "output"],
        ["effect"],
    ]],
    "SETUP": [[
        ["notes"],
    ]],
}

PRESET_FILE = "frq107-presets.dat"
PRESET_HOLDS = "The whole sound: not OUTPUT LEVEL, BYPASS or MIDI NOTES."
TILE_BOX = (52, 30, 592, 250)   # the browser tile: the VCO section
