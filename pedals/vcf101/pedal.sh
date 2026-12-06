# VCF-101: the build's facts for this pedal (sourced by build.sh and tests/run.sh).
NAME="Filter VCF-101"                    # the released name; the beta is "$NAME Beta"
UID4=V101                   # the released VST uid: never change
BETA_UID4=V10B
SLUG=vcf101                 # the .so and the presets file are named after it
SOURCES=(src/Vcf101Plugin.cpp ../../common/src/spice/ir3109/vcf_ir3109.cpp)
