# OPD-308: the build's facts for this pedal (sourced by build.sh).
NAME="OPD-308"              # the released name; the beta is "$NAME Beta"
UID4=O308                   # the released VST uid: never change
BETA_UID4=O30B
SLUG=opd308                 # the .so and the presets file are named after it
SOURCES=(src/Opd308Plugin.cpp src/rat/pedal.cpp src/rat/unit.cpp)
