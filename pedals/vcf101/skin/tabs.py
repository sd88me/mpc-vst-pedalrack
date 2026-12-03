"""VCF-101's tabs for the MPC's 1280x628 plugin area: the monosynth's panel as Analog Spice draws it (the Blender plate, the Mono-101 port's
orange-striped fader caps: MODULATOR and VCF sections, the MODE slide) along the bottom, the series' face above it with MIX
(common/skin/spice_tabs.py)."""
import spice_tabs as st
from parts import *  # noqa: F401,F403 (make_tui.py uses the parts through this module)


def mix_knob(t):
    K(t, "mix", X0 + 330, st.ROW, 40, "ten", "MIX", ring=58, bw=110, name_dy=-74)


ALL, QBLOCKS = st.tabs(
    model="VCF-101", what="FILTER", panel="mono",
    keys={"K7": "lfo_rate", "K1": "cutoff", "K2": "resonance", "K6": "env_amount", "K8": "lfo_depth", "K9": "mode"},
    pedal_keys=["cutoff", "resonance", "env_amount", "mix", "lfo_rate", "lfo_depth", "mode"], extra=mix_knob, quality=["x4 BEST", "x2 LIGHT"],
    notes=[("CIRCUIT", "The SH-101's IR3109 filter with its resonance loop and clamp, solved per sample (Lemus's model)."),
           ("INPUT", "The DRIVE into the cells: the level stays put (scaled back), only how hard the cells are pushed changes."),
           ("MODE", "The four stages' pole mixes (not on the original): LP 24 is the instrument's filter. MOD: the LFO's depth."),
           ("QUALITY", "x4 runs the circuit at four times the rate (as the SH-101 model does); x2: about half the CPU."),
           ("PRESETS", "Hold the panel, MIX and INPUT: not OUTPUT, BYPASS, QUALITY or CHANNELS. BYPASS is true bypass.")])

PRESET_FILE = "vcf101-presets.dat"
PRESET_HOLDS = "The panel, MIX and INPUT: not OUTPUT, BYPASS, QUALITY or CHANNELS."
TILE_BOX = (330, 330, 770, 501)


def nameplate(t):
    st.nameplate(t, "VCF-101", "FILTER")
