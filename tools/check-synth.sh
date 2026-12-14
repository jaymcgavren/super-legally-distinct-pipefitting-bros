#!/bin/sh
# Checks the C cart's built-in synth (src/synth.c) against the WAVs that
# tools/make-assets.mjs writes: every sample must match.
set -e
cd "$(dirname "$0")/.."
cc -O2 -ffp-contract=off -o /tmp/check-synth tools/native/check-synth.c -lm
/tmp/check-synth assets/sounds
