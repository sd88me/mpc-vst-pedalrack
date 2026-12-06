# DST-1: the build's facts for this pedal (sourced by build.sh and tests/run.sh).
NAME="Overdrive TS808"                  # the released name; the beta is "$NAME Beta"
UID4=T808                   # the released VST uid: never change
BETA_UID4=T80B
SLUG=ts808                  # the .so and the presets file are named after it
SOURCES=(src/Ts808Plugin.cpp)
