"""DST-1's tabs for the MPC's 1280x628 plugin area: the pedal as Analog Spice draws it (tools/blender/distortion.py there: the orange compact
pedal after a photo of the 1978 original, its Moog-style knobs) along the bottom, the series' face above it (common/skin/spice_tabs.py)."""
import spice_tabs as st
from parts import *  # noqa: F401,F403 (make_tui.py uses the parts through this module)

ALL, QBLOCKS = st.tabs(
    model="DST-1", what="DISTORTION", panel="distortion", keys={"K3": "dist", "K4": "tone", "K5": "level"},
    pedal_keys=["dist", "tone", "level"], led=(640.6, 39.2), quality=["x4 BEST", "x2", "x1 LIGHT"],
    notes=[("CIRCUIT", "The 1978 DS-1 from its schematic: booster, op-amp stage, silicon clipping pair, tone network, LEVEL."),
           ("QUALITY", "Oversampling: x4 is cleanest at high DIST, x1 is a quarter of the CPU. A change can click."),
           ("INPUT", "0 dB: full scale = a hot guitar pickup. Raise it for line-level drums and synths to hit harder."),
           ("CHANNELS", "STEREO: a circuit per side.  MONO: left + right through one circuit (half the CPU)."),
           ("PRESETS", "Hold the knobs and INPUT: not OUTPUT, BYPASS, QUALITY or CHANNELS. BYPASS is true bypass.")])

PRESET_FILE = "dst1-presets.dat"
PRESET_HOLDS = "The knobs and INPUT: not OUTPUT, BYPASS, QUALITY or CHANNELS."
TILE_BOX = (430, 290, 850, 461)   # the browser tile: the pedal's knobs


def nameplate(t):
    st.nameplate(t, "DST-1", "DISTORTION")
