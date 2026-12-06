# BBD-104: the build's facts for this pedal (sourced by build.sh and tests/run.sh).
NAME="Analog Delay BBD-104"              # the released name; the beta is "$NAME Beta"
UID4=B104                   # the released VST uid: never change
BETA_UID4=B10B
SLUG=bbd104                 # the .so and the presets file are named after it
SOURCES=(src/Bbd104Plugin.cpp)
