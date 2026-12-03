"""VCF-JUNO's tabs for the MPC's 1280x628 plugin area: the polysynth's panel as Analog Spice draws it (the Blender plate, the JN-106 port's fader
caps and MODEL rocker: LFO, HPF and VCF sections) along the bottom, the series' face above it with MIX (common/skin/spice_tabs.py)."""
import spice_tabs as st
from parts import *  # noqa: F401,F403 (make_tui.py uses the parts through this module)


def mix_knob(t):
    K(t, "mix", X0 + 330, st.ROW, 40, "ten", "MIX", ring=58, bw=110, name_dy=-74)


ALL, QBLOCKS = st.tabs(
    model="VCF-JUNO", what="FILTER", panel="juno",
    keys={"K8": "lfo_rate", "K11": "hpf", "K1": "cutoff", "K2": "resonance", "K7": "env_amount", "K9": "lfo_depth", "K10": "mode", "K5": "model"},
    pedal_keys=["cutoff", "resonance", "env_amount", "mix", "lfo_rate", "lfo_depth", "hpf", "mode", "model"], extra=mix_knob, quality=["x2 BEST", "x1 LIGHT"],
    notes=[("CIRCUIT", "Four IR3109-style OTA cells with the Juno resonance (inferred: the chip has no published internals)."),
           ("MODEL", "The resonance law: JUNO-6 or JUNO-106 (KR-106's fits to real units). HPF: the 106's switch before the filter."),
           ("INPUT", "The DRIVE into the cells: the level stays put (scaled back), only how hard the cells are pushed changes."),
           ("MODE", "The four stages' pole mixes (not on the original): LP 24 is the instrument's filter. QUALITY x2: twice the rate."),
           ("PRESETS", "Hold the panel, MIX and INPUT: not OUTPUT, BYPASS, QUALITY or CHANNELS. BYPASS is true bypass.")])

PRESET_FILE = "vcfjuno-presets.dat"
PRESET_HOLDS = "The panel, MIX and INPUT: not OUTPUT, BYPASS, QUALITY or CHANNELS."
TILE_BOX = (380, 330, 820, 501)


def nameplate(t):
    st.nameplate(t, "VCF-JUNO", "FILTER")
