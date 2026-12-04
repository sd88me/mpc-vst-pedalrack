"""VCF-JUNO's tabs for the MPC's 1280x628 plugin area: one full-height rack plate in the unit's own finish (tools/spice_pages.py with
Analog Spice's skin code and Blender plate): the LFO, HPF and VCF panel along the bottom as Analog Spice draws it, above it INPUT and MIX
on the same faders under a red section bar, the name printed on the plate, BYPASS on the MODEL-style rocker and its lamp. SETUP: the same plate."""
import spice_tabs as st
from parts import *  # noqa: F401,F403 (make_tui.py uses the parts through this module)

STYLE = st.Style("plate", (232, 232, 228))

ALL, QBLOCKS = st.page_tabs(
    "juno", style=STYLE, led=(1150, 150),
    keys={"K8": "lfo_rate", "K11": "hpf", "K1": "cutoff", "K2": "resonance", "K7": "env_amount", "K9": "lfo_depth", "K10": "mode",
          "K5": "model", "IN": "input", "MIX": "mix", "BYP": "effect"},
    notes=[("CIRCUIT", "Four IR3109-style OTA cells with the Juno resonance (inferred: the chip has no published internals)."),
           ("MODEL", "The resonance law: JUNO-6 or JUNO-106 (KR-106's fits to real units). HPF: the 106's switch before the filter."),
           ("INPUT", "The DRIVE into the cells: the level stays put (scaled back), only how hard the cells are pushed changes."),
           ("MODE", "The four stages' pole mixes (not on the original): LP 24 is the instrument's filter. QUALITY x2: twice the rate."),
           ("PRESETS", "Hold the panel, MIX and INPUT: not OUTPUT, BYPASS, QUALITY or CHANNELS. BYPASS: true bypass.")])

PRESET_FILE = "vcfjuno-presets.dat"
PRESET_HOLDS = "The panel, MIX and INPUT: not OUTPUT, BYPASS, QUALITY or CHANNELS."
TILE_BOX = (40, 300, 580, 520)   # the browser tile


# the PRESETS and KEYBOARD pages (tools/make_tui.py) in the unit's own look: its bare plate or board, its sections and print
def page_face(t):
    st.store_bg(t, "juno_blank")


def nameplate(t):
    pass   # the unit's name is on its hardware


def plate_box(t, x0, x1, y0, y1, title):
    STYLE.box(t, x0, x1, y0, y1, title)


def note_row(t, x, y, label, text, label_w, size=16):
    STYLE.note(t, x, y, label, text, label_w)
