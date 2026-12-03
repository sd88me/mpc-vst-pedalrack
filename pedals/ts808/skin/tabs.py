"""TS808's tabs for the MPC's 1280x628 plugin area: the pedal as Analog Spice draws it (tools/blender/overdrive.py there: the green op-amp
overdrive after a photo of a 1979-era unit, its knurled knobs) along the bottom, the series' face above it (common/skin/spice_tabs.py)."""
import spice_tabs as st
from parts import *  # noqa: F401,F403 (make_tui.py uses the parts through this module)

ALL, QBLOCKS = st.tabs(
    model="TS808", what="OVERDRIVE", panel="overdrive", keys={"K3": "drive", "K4": "tone", "K5": "level"},
    pedal_keys=["drive", "tone", "level"], led=(638.2, 50.4), quality=["x4 BEST", "x2", "x1 LIGHT"],
    notes=[("CIRCUIT", "The 1979 TS808 from a traced unit: JRC4558 stage, diode pair in its feedback, tone stage, LEVEL."),
           ("QUALITY", "Oversampling: x4 is cleanest at high DRIVE, x1 is a quarter of the CPU. A change can click."),
           ("INPUT", "0 dB: full scale = a hot guitar pickup. Raise it for line-level drums and synths to hit harder."),
           ("CHANNELS", "STEREO: a circuit per side.  MONO: left + right through one circuit (half the CPU)."),
           ("PRESETS", "Hold the knobs and INPUT: not OUTPUT, BYPASS, QUALITY or CHANNELS. BYPASS is true bypass.")])

PRESET_FILE = "ts808-presets.dat"
PRESET_HOLDS = "The knobs and INPUT: not OUTPUT, BYPASS, QUALITY or CHANNELS."
TILE_BOX = (420, 300, 860, 471)   # the browser tile: the pedal's knobs


def nameplate(t):
    st.nameplate(t, "TS808", "OVERDRIVE")
