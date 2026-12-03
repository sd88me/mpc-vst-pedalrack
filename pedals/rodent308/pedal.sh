# RODENT-308: the build's facts for this pedal (sourced by build.sh).
NAME="RODENT-308 Distortion"              # the released name; the beta is "$NAME Beta"
UID4=R308                   # the released VST uid: never change
BETA_UID4=R30B
SLUG=rodent308                 # the .so and the presets file are named after it
SOURCES=(src/Rodent308Plugin.cpp src/rat/pedal.cpp src/rat/unit.cpp)
