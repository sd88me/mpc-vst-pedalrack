"""VCF-PROFIT's tabs for the MPC's 1280x628 plugin area: the filter's rack plate as Analog Spice draws it (the Blender plate, the Profit-5 port's
ribbed knobs and REV switch: FILTER and LFO sections) along the bottom, the series' face above it with MIX (common/skin/spice_tabs.py)."""
import spice_tabs as st
from parts import *  # noqa: F401,F403 (make_tui.py uses the parts through this module)


def mix_knob(t):
    K(t, "mix", X0 + 330, st.ROW, 40, "ten", "MIX", ring=58, bw=110, name_dy=-74)


ALL, QBLOCKS = st.tabs(
    model="VCF-PROFIT", what="FOUR POLE FILTER", panel="four_pole",
    keys={"K1": "cutoff", "K2": "resonance", "K7": "env_amount", "K8": "lfo_rate", "K9": "lfo_depth", "K10": "mode", "K5": "rev"},
    pedal_keys=["cutoff", "resonance", "env_amount", "mix", "lfo_rate", "lfo_depth", "mode", "rev"], extra=mix_knob, quality=["x2 BEST", "x1 LIGHT"],
    notes=[("CIRCUIT", "The Prophet-5's filters from their circuits: REV 1/2 the SSM 2040, REV 3 the CEM 3320, solved per sample."),
           ("INPUT", "The DRIVE into the cells: the level stays put (scaled back), only how hard the cells are pushed changes."),
           ("MODE", "The four stages' pole mixes (not on the original): LP 24 is the instrument's filter."),
           ("QUALITY", "x2 runs the cells at twice the rate (the dry path delayed to match MIX). x1: half the CPU."),
           ("PRESETS", "Hold the panel, MIX and INPUT: not OUTPUT, BYPASS, QUALITY or CHANNELS. BYPASS is true bypass.")])

PRESET_FILE = "vcfprofit-presets.dat"
PRESET_HOLDS = "The panel, MIX and INPUT: not OUTPUT, BYPASS, QUALITY or CHANNELS."
TILE_BOX = (200, 330, 640, 501)


def nameplate(t):
    st.nameplate(t, "VCF-PROFIT", "FOUR POLE FILTER")
