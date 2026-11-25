# Baccan Multi-Wave Synth (`baccan-synth`)

First-party 16-voice polyphonic subtractive & unison synthesizer for **Baccan Studio** (and any CLAP 1.2.2 host).

## Features

- **Dual Band-Limited PolyBLEP Oscillators (OSC 1 & OSC 2)**: Sine, Saw, Pulse/Square with PWM, and Triangle waveforms with independent Octave (`-2..+2`), Fine Tune/Detune (`±100 cents`), and Mix.
- **7-Voice Stereo Unison / SuperSaw Stack**: up to 7 unison voices per oscillator with Unison Detune (`0..50 cents`) and Stereo Spread (`0..100 %`).
- **Sub-Oscillator & Noise Generator**: `-1` octave sub-oscillator and white noise generator with dedicated level controls.
- **Multi-Mode Stereo Cytomic SVF Filter**: Low-Pass, High-Pass, Band-Pass, and Notch modes with Cutoff, Resonance, pre-filter Analog Saturation Drive, and bipolar Filter Envelope Amount.
- **Modulation & Glide**: ADSR envelope, LFO modulating Cutoff, Vibrato and PWM, and Portamento Glide (`0..500 ms`).
- **8 Factory Presets**: *Init Classic Saw*, *Wide SuperSaw Lead*, *Warm Analog Pad*, *Reese Sub Bass*, *Pluck Arp*, *80s Synth Brass*, *PWM Hollow Strings*, and *Crystal Bell Keys*.
- **100 % AI / MCP & CLI Controllable**: every parameter and preset is exposed via the Baccan Studio MCP JSON-RPC 2.0 server and `tools/baccan_ctl.py`.

## Baccan Sampler and the sampling engine

`include/baccan_sampler/` holds the Baccan sampling engine and **Baccan Sampler** (`baccan.sampler`), built into Baccan Studio (not part of the CLAP bundle):

- `program.hpp`, `engine.hpp`, `interpolator.hpp`: host-independent engine (zones, loops with crossfade, reverse, round robin, choke groups, envelopes, filter, windowed-sinc interpolation, real-time safe program swaps), to be shared with a future preset player
- `parameters.hpp`: 44 self-describing parameters (envelopes, filter, drive, two LFOs, modulation matrix) and 12 factory presets
- `sampler_device.hpp`: the adapter to the host's device interface and project model

Documentation: `docs/SAMPLER.md` in Baccan Studio.

## License

GPL-3.0-or-later
