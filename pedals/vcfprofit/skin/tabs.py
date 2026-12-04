"""VCF-PROFIT's tabs for the MPC's 1280x628 plugin area: one full-height rack plate in the unit's own finish (tools/spice_pages.py with
Analog Spice's skin code and Blender plate): the FILTER and LFO panel along the bottom as Analog Spice draws it, above it INPUT and MIX
on the same ribbed knobs, the name printed on the plate, and BYPASS on the REV-style lit switch. SETUP: the same plate."""
import spice_tabs as st
from parts import *  # noqa: F401,F403 (make_tui.py uses the parts through this module)

STYLE = st.Style("plate", (236, 236, 232))

ALL, QBLOCKS = st.page_tabs(
    "four_pole", style=STYLE, led=None,
    keys={"K1": "cutoff", "K2": "resonance", "K7": "env_amount", "K8": "lfo_rate", "K9": "lfo_depth", "K10": "mode", "K5": "rev",
          "IN": "input", "MIX": "mix", "BYP": "effect"},
    notes=[("CIRCUIT", "The Prophet-5's filters from their circuits: REV 1/2 the SSM 2040, REV 3 the CEM 3320, solved per sample."),
           ("INPUT", "The DRIVE into the cells: the level stays put (scaled back), only how hard the cells are pushed changes."),
           ("MODE", "The four stages' pole mixes (not on the original): LP 24 is the instrument's filter."),
           ("QUALITY", "x2 runs the cells at twice the rate (the dry path delayed to match MIX). x1: half the CPU."),
           ("PRESETS", "Hold the panel, MIX and INPUT: not OUTPUT, BYPASS, QUALITY or CHANNELS. BYPASS: true bypass.")])

PRESET_FILE = "vcfprofit-presets.dat"
PRESET_HOLDS = "The panel, MIX and INPUT: not OUTPUT, BYPASS, QUALITY or CHANNELS."
TILE_BOX = (40, 300, 580, 520)   # the browser tile


# the PRESETS and KEYBOARD pages (tools/make_tui.py) in the unit's own look: its bare plate or board, its sections and print
def page_face(t):
    st.store_bg(t, "four_pole_blank")


def nameplate(t):
    pass   # the unit's name is on its hardware


def plate_box(t, x0, x1, y0, y1, title):
    STYLE.box(t, x0, x1, y0, y1, title)


def note_row(t, x, y, label, text, label_w, size=16):
    STYLE.note(t, x, y, label, text, label_w)
