# DST-1: the build's facts for this pedal (sourced by build.sh and tests/run.sh).
NAME="Distortion DST-1"                  # the released name; the beta is "$NAME Beta"
UID4=D001                   # the released VST uid: never change
BETA_UID4=D00B
SLUG=dst1                   # the .so and the presets file are named after it
SOURCES=(src/Dst1Plugin.cpp)
