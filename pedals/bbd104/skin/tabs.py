"""BBD-104's tabs for the MPC's 1280x628 plugin area (screen pixels, y from the top of the plugin area), after photos of
the MF-104M: a black face between oak cheeks (rendered in Blender, tools/blender/panel.py), white legends, white-outlined
sections under white title plates, the lamp row and the two footswitches below. The unit is portrait; here it is laid out
landscape, in the hardware's order, and the LEVEL column of the hardware is a section of its own with its three knobs in
the same row as the others, each named directly above it, so nothing is small or ambiguous. Every knob has a recessed
display for its value. Notes are label chips (white plates, as the panel's titles) with a description beside them, never
loose text. Every control is an existing picture (CA-72's knobs, pointer knob, toggles, rockers, jewel, jack and push
button, via skin/make_skin.py): nothing is modelled again."""
import make_skin as m
from parts import *  # noqa: F401,F403

# ---------------------------------------------------------------------------------------------------------------- tabs
ROW = 252      # the knobs' row on the DELAY tab
NAME_DY = -88  # every knob's name on one line, 88 px above the row's centre


def nameplate(t):
    t.text(X0 + 30, 46, "sd88me", 34, True, INK, "lm")
    italic(t, X1 - 28, 38, "BBD-104", 26, True)
    italic(t, X1 - 28, 62, "ANALOG DELAY", 16, True)


def delay_tab(params, out):
    t = Tab("DELAY", ["time", "range", "feedback", "drive", "output", "mix", "lfo_wave", "lfo_rate", "lfo_amount", "tap", "effect",
                      "spillover"])
    nameplate(t)
    # the three sections side by side: DELAY 366, LEVEL 340, LFO 446 wide, 12 apart
    d0, d1 = X0, X0 + 366
    l0, l1 = d1 + 12, d1 + 12 + 340
    f0, f1 = l1 + 12, X1
    plate_box(t, d0, d1, 78, 428, "DELAY")
    K(t, "time", d0 + 98, ROW, 50, "mf_time", "TIME", kind="big", ring=70, bw=140, name_dy=NAME_DY)
    K(t, "feedback", d1 - 98, ROW, 50, "ten", "FEEDBACK", kind="big", ring=70, bw=140, name_dy=NAME_DY)
    chip(t, d0 + 18, 402, "RANGE", 14, "solid", pad=11)
    rocker(t, "range", d0 + 232, 402, "ivory", 92, "SHORT", "LONG")
    # LEVEL: DRIVE, OUTPUT LEVEL, MIX in a row, each named above its knob
    plate_box(t, l0, l1, 78, 428, "LEVEL")
    lc = (l0 + l1) // 2
    K(t, "drive", lc - 102, ROW, 38, "ends", "DRIVE", ring=56, bw=100, name_dy=NAME_DY)
    K(t, "output", lc, ROW, 38, "ends", "OUTPUT\nLEVEL", ring=56, bw=100, name_dy=NAME_DY)
    K(t, "mix", lc + 102, ROW, 38, "drywet", "MIX", ring=56, bw=100, name_dy=NAME_DY)
    # LFO: waveform, RATE, AMOUNT (the legends of each inside the section)
    plate_box(t, f0, f1, 78, 428, "LFO")
    wx, rx, ax = f0 + 82, f0 + 224, f1 - 74
    m.add_selector(t, "lfo_wave", wx, ROW, 36, ["sine", "tri", "sq", "rev", "saw", "sh", "smooth"], "WAVE", name_dy=NAME_DY)
    K(t, "lfo_rate", rx, ROW, 44, "mf_rate", "RATE", ring=58, bw=124, name_dy=NAME_DY)
    K(t, "lfo_amount", ax, ROW, 44, "ten", "AMOUNT", ring=58, bw=124, name_dy=NAME_DY)
    static_lamp(t, rx - 50, ROW - 112, (240, 50, 40), "")   # the rate lamp, bracketed to the name as on the hardware
    t.line(rx - 50, ROW - 100, rx - 50, ROW - 88, 2)
    t.line(rx - 50, ROW - 88, rx - 28, ROW - 88, 2)
    # the lamp row, the footswitches, the spillover toggle
    static_lamp(t, 330, 466, (240, 50, 40), "TIME")
    static_lamp(t, 640, 466, (240, 200, 40), "LEVEL")
    bypass_lamp(t, 950, 466, "BYPASS")
    footswitch(t, "tap", 330, 556, "TAP TEMPO")
    footswitch(t, "effect", 950, 556, "BYPASS")
    toggle(t, "spillover", 1130, 552, "ON", "OFF", "SPILLOVER")
    name_plate(t, 640, 556, 250, 56, "BUCKET BRIGADE DELAY", "CIRCUIT MODEL")
    return t


def sync_tab(params, out):
    t = Tab("SYNC", ["time_sync", "time_div", "lfo_sync", "lfo_div", "tap_target", "out_mode"])
    nameplate(t)
    w = (X1 - X0 - 24) // 3
    cols = [(X0 + i * (w + 12), X0 + i * (w + 12) + w) for i in range(3)]
    for (x0, x1), name in zip(cols, ("TIME SYNC", "LFO SYNC", "TAP & OUTPUTS")):
        plate_box(t, x0, x1, 78, 322, name)
    (a0, a1), (b0, b1), (c0, c1) = cols
    toggle(t, "time_sync", a0 + 90, 218, "ON", "OFF", "SYNC")
    K(t, "time_div", a1 - 130, 214, 46, "none", "DIVISION", ring=66, bw=150)
    toggle(t, "lfo_sync", b0 + 90, 218, "ON", "OFF", "SYNC")
    K(t, "lfo_div", b1 - 130, 214, 46, "none", "DIVISION", ring=66, bw=150)
    toggle(t, "tap_target", c0 + 92, 218, "LFO", "TIME", "TAP SETS")
    toggle(t, "out_mode", c1 - 92, 218, "SPLIT", "MIX", "OUTPUTS")
    # the notes: label chips and their descriptions
    plate_box(t, X0, X1, 338, 596, "NOTES")
    lw = 118
    nx = X0 + 30
    note_row(t, nx, 398, "SYNC", "TIME follows the MPC's tempo at the chosen division, within an octave of the range; the LFO follows the song position.", lw)
    note_row(t, nx, 438, "TAP TEMPO", "Three taps in quarter notes set TIME, or the LFO (see TAP SETS). Turning the knob gives it back.", lw)
    note_row(t, nx, 478, "OUTPUTS", "MIX: the mix on both sides.  SPLIT: the mix on the left, the delay alone on the right.", lw)
    chip(t, nx, 536, "MIDI CC", 14, "solid", w=lw)
    x = nx + lw + 18
    for cc, name in ((7, "OUTPUT"), (12, "TIME"), (13, "FEEDBACK"), (14, "MIX"), (15, "RATE"), (16, "AMOUNT"), (102, "WAVE"), (86, "RANGE"), (80, "BYPASS")):
        x = chip(t, x, 536, "%d  %s" % (cc, name), 12, "outline", pad=9) + 7
    return t


ALL = [delay_tab, sync_tab]

# Q-Link blocks of four (a block = one row of the 16 Q-Links, top row first), per tab, per sub-tab: each a group printed on the panel.
QBLOCKS = {
    "DELAY": [[
        ["time", "feedback", "range"],                                  # DELAY
        ["drive", "output", "mix"],                                     # LEVEL
        ["lfo_wave", "lfo_rate", "lfo_amount"],                         # LFO
        ["tap", "effect", "spillover"],                                 # the footswitches
    ]],
    "SYNC": [[
        ["time_sync", "time_div"],
        ["lfo_sync", "lfo_div"],
        ["tap_target", "out_mode"],
    ]],
}

# the PRESETS page's notes that are this pedal's own
PRESET_FILE = "bbd104-presets.dat"
PRESET_HOLDS = "The whole sound: not OUTPUT LEVEL, BYPASS or the OUTPUTS routing."
