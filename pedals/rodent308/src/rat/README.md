The ProCo RAT circuit model from Lemus (https://github.com/lemus-dev/lemus, AGPL-3.0), `machines/rat/core` at commit 65f2da7:
`pedal.h`, `pedal.cpp`, `devices.h`, `unit.h`, `unit.cpp`, unchanged except two places marked "pedalrack": `Channel::prepare(hostRate, factor)`, which
RODENT-308's QUALITY uses, and the op amp's tanh computed through one exp (the same to 1e-15, a few % less CPU). The DK solver and the oversampler are the shared copies in `common/src/lemus/`
(the same as upstream's plus BBD-104's VCCS). Lemus's docs (`docs/circuit.md`, `model.md`) describe the transcription and
its validation against SPICE and recordings of real pedals.
