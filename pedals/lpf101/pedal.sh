# LPF-101: the build's facts for this pedal (sourced by build.sh).
NAME="LPF-101 Lowpass Filter"              # the released name; the beta is "$NAME Beta"
UID4=L101                   # the released VST uid: never change
BETA_UID4=L10B
SLUG=lpf101                 # the .so and the presets file are named after it
SOURCES=(src/Lpf101Plugin.cpp)
