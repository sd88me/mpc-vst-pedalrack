"""VCF-101's tabs for the MPC's 1280x628 plugin area: one full-height rack plate in the unit's own finish (tools/spice_pages.py with
Analog Spice's skin code and Blender plate): the MODULATOR and VCF panel along the bottom as Analog Spice draws it, above it INPUT and MIX
on the same striped faders, the name printed on the plate, BYPASS on a slide switch and its lamp. SETUP: the same plate."""
import spice_tabs as st
from parts import *  # noqa: F401,F403 (make_tui.py uses the parts through this module)

STYLE = st.Style("plate", (232, 232, 228))

ALL, QBLOCKS = st.page_tabs(
    "mono", style=STYLE, led=(1150, 150),
    keys={"K7": "lfo_rate", "K1": "cutoff", "K2": "resonance", "K6": "env_amount", "K8": "lfo_depth", "K9": "mode",
          "IN": "input", "MIX": "mix", "BYP": "effect"},
    notes=[("CIRCUIT", "The SH-101's IR3109 filter with its resonance loop and clamp, solved per sample (Lemus's model)."),
           ("INPUT", "The DRIVE into the cells: the level stays put (scaled back), only how hard the cells are pushed changes."),
           ("MODE", "The four stages' pole mixes (not on the original): LP 24 is the instrument's filter. MOD: the LFO's depth."),
           ("QUALITY", "x4 runs the circuit at four times the rate (as the SH-101 model does); x2: about half the CPU."),
           ("PRESETS", "Hold the panel, MIX and INPUT: not OUTPUT, BYPASS, QUALITY or CHANNELS. BYPASS: true bypass.")])

PRESET_FILE = "vcf101-presets.dat"
PRESET_HOLDS = "The panel, MIX and INPUT: not OUTPUT, BYPASS, QUALITY or CHANNELS."
TILE_BOX = (40, 300, 580, 520)   # the browser tile


# the PRESETS and KEYBOARD pages (tools/make_tui.py) in the unit's own look: its bare plate or board, its sections and print
def page_face(t):
    st.store_bg(t, "mono_blank")


def nameplate(t):
    pass   # the unit's name is on its hardware


def plate_box(t, x0, x1, y0, y1, title):
    STYLE.box(t, x0, x1, y0, y1, title)


def note_row(t, x, y, label, text, label_w, size=16):
    STYLE.note(t, x, y, label, text, label_w)
