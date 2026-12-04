"""DST-1's tabs for the MPC's 1280x628 plugin area: the whole pedal on the pedalboard, its own self-contained page (tools/spice_pages.py from
Analog Spice's Blender pedal, tools/blender/dst1_page.py): its knobs, the CHECK lamp, the footswitch pad is BYPASS. SETUP: the bare board,
INPUT, OUTPUT, QUALITY and CHANNELS on the pedal's own knobs with gaffer-tape labels, the notes on a card."""
import spice_tabs as st
from parts import *  # noqa: F401,F403 (make_tui.py uses the parts through this module)

STYLE = st.Style("board", (30, 28, 26))

ALL, QBLOCKS = st.page_tabs(
    "dst1", style=STYLE, led=(640.6, 63.2),
    setup_keys={"IN": "input", "OUT": "output", "QUAL": "quality", "CH": "channels"},
    keys={"K3": "dist", "K4": "tone", "K5": "level", "BYP": "effect"},
    notes=[("CIRCUIT", "The 1978 DS-1 from its schematic: booster, op-amp stage, silicon clipping pair, tone network, LEVEL."),
           ("QUALITY", "Oversampling: x4 is cleanest at high DIST, x1 is a quarter of the CPU. A change can click."),
           ("INPUT", "0 dB: full scale = a hot guitar pickup. Raise it for line-level drums and synths to hit harder."),
           ("CHANNELS", "STEREO: a circuit per side.  MONO: left + right through one circuit (half the CPU)."),
           ("PRESETS", "Hold the knobs and INPUT: not OUTPUT, BYPASS, QUALITY or CHANNELS. BYPASS: true bypass.")])

PRESET_FILE = "dst1-presets.dat"
PRESET_HOLDS = "The knobs and INPUT: not OUTPUT, BYPASS, QUALITY or CHANNELS."
TILE_BOX = (430, 20, 850, 191)   # the browser tile


# the PRESETS and KEYBOARD pages (tools/make_tui.py) in the unit's own look: its bare plate or board, its sections and print
def page_face(t):
    st.store_bg(t, "dst1_blank")


def nameplate(t):
    pass   # the unit's name is on its hardware


def plate_box(t, x0, x1, y0, y1, title):
    STYLE.box(t, x0, x1, y0, y1, title)


def note_row(t, x, y, label, text, label_w, size=16):
    STYLE.note(t, x, y, label, text, label_w)
