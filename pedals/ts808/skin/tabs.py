"""TS808's tabs for the MPC's 1280x628 plugin area: the whole pedal on the pedalboard, its own self-contained page (tools/spice_pages.py from
Analog Spice's Blender pedal, tools/blender/ts808_page.py): its knobs, the LED, the treadle is BYPASS. The plugin's own controls (INPUT, OUTPUT,
QUALITY, CHANNELS) sit beside it on gaffer-tape labels, with + SAVE / - DELETE for the user presets, so one page holds everything. NOTES: the
bare board and a card."""
import spice_tabs as st
from parts import *  # noqa: F401,F403 (make_tui.py uses the parts through this module)

STYLE = st.Style("board", (30, 28, 26))

KEYS = {"K3": "drive", "K4": "tone", "K5": "level", "BYP": "effect", "IN": "input", "OUT": "output", "QUAL": "quality", "CH": "channels"}
NOTES = [("CIRCUIT", "The 1979 TS808 from a traced unit: JRC4558 stage, diode pair in its feedback, tone stage, LEVEL."),
         ("QUALITY", "Oversampling: x4 is cleanest at high DRIVE, x1 is a quarter of the CPU. A change can click."),
         ("INPUT", "0 dB: full scale = a hot guitar pickup. Raise it for line-level drums and synths to hit harder."),
         ("CHANNELS", "STEREO: a circuit per side.  MONO: left + right through one circuit (half the CPU)."),
         ("PRESETS", "Pick one in the PRESET menu. + SAVE names the sound as it is; - DELETE removes the user preset picked."),
         ("A PRESET HOLDS", "The knobs and INPUT: not OUTPUT, BYPASS, QUALITY or CHANNELS. BYPASS: true bypass.")]


def pedal_tab(params, out):
    t = Tab("PEDAL", list(dict.fromkeys(["effect"] + list(KEYS.values()))))
    spice_panel(t, "ts808_main", KEYS, 0, alpha=True)
    t.controls.append(dict(kind="picture", key="effect", cx=638, cy=59, w=44, h=44, n=2,
                           draw=lambda i: st.led_dot((70, 235, 90) if i else (240, 50, 40), 44)))
    return t


def notes_tab(params, out):
    t = Tab("NOTES", [])
    spice_panel(t, "ts808_notes", {}, 0)
    for i, (lab, text) in enumerate(NOTES):
        STYLE.note(t, 150, 150 + 52 * i, lab, text, 190)
    return t


ALL = [pedal_tab, notes_tab]
QBLOCKS = {"PEDAL": [[["drive", "tone", "level", "effect"], ["input", "output"], ["quality", "channels"]]], "NOTES": [[]]}

# tape-coloured keys; + SAVE / - DELETE on the PEDAL page (tools/make_tui.py: no PRESETS page)
KEY = dict(lit=(236, 234, 226), off=(214, 212, 202), edge=(150, 146, 136), ink=(28, 28, 30), ink_lit=(28, 28, 30))
PRESET_BUTTONS = {"fav_add": (980, 572, 160, 46, "+ SAVE"), "fav_del": (1150, 572, 160, 46, "- DELETE")}

PRESET_FILE = "ts808-presets.dat"
PRESET_HOLDS = "The knobs and INPUT: not OUTPUT, BYPASS, QUALITY or CHANNELS."
TILE_BOX = (430, 40, 850, 211)   # the browser tile


# the PRESETS and KEYBOARD pages (tools/make_tui.py) in the unit's own look: its bare plate or board, its sections and print
def page_face(t):
    st.store_bg(t, "ts808_blank")


def nameplate(t):
    pass   # the unit's name is on its hardware


def plate_box(t, x0, x1, y0, y1, title):
    STYLE.box(t, x0, x1, y0, y1, title)


def note_row(t, x, y, label, text, label_w, size=16):
    STYLE.note(t, x, y, label, text, label_w)
