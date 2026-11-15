// SPDX-License-Identifier: BSD-3-Clause
// copyright-holders:Helge Thorsten Kautz
/***************************************************************************************
    AX80Voices -- the AX-80's analog side, driven by AX80Core's events

    Per voice (analysis/HARDWARE.md, "Voice board"):
      8253 counters (mode 3) -> ramp integrators reset on the rising edge, slope = KB-CV
      -> slice (DCO1 against PW, DCO2 at half its nominal ramp) -> CD4013 sub (DCO1 / 2)
      -> waveform switches -> CEM3372: two mixer VCAs, 4-pole low-pass, final VCA.
    Shared: sum of the 8 voices -> BA6110 high-pass -> output.

    Runs at an internal rate of 4x the output rate; edges are placed with sub-sample
    accuracy and band-limited with polyBLEP.  Everything not measured is a named constant
    in Tuning, to be set by ear (phase 5).

    THREADING: render() allocates nothing; events must arrive in time order.
***************************************************************************************/

#ifndef ALESIAS_AXE_AX80_VOICE_H
#define ALESIAS_AXE_AX80_VOICE_H

#pragma once

#include "ax80_core.h"

#include <cstdint>
#include <memory>

namespace alesias {

/// Analog constants that are guesses until checked by ear.  Defaults are the first guess.
struct Tuning
{
	double masterClockHz   = 6.5548e6;  ///< X2 (rev I-K; later boards 6.5536 MHz)
	// Ramps: 1.0 is the nominal peak the KB-CV table aims at.  The KB-CV is linear in the
	// DCO frequency (C4 at 8': word 2090 for N 6286; full scale is about 8.2 kHz).
	double rampSecondsRef  = (2090.0 / 65535.0) * 6286.0 * 4.0 / 6.5548e6;
	double rampClip        = 1.35;      ///< NJM4558 rail, relative to the nominal peak
	// Mixer inputs, relative to a full DCO ramp (0..1).
	double pulseLevel      = 1.0;       ///< CD4011 pulse into the 15k mixing resistor
	double subLevel        = 0.32;      ///< CD4013 sub through 47k instead of 15k
	double mixerDrive      = 1.6;       ///< CEM3372 mixer input: tanh(drive * x) / drive
	double mixerTaper      = 4.0;       ///< "audio taper": (e^(t x) - 1) / (e^t - 1)
	// CEM3372 filter.
	double vcfLowHz        = 5.61;      ///< cutoff at VCF word 0.  Service manual 7-4: cutoff 50,
	                                    ///< EG depth 50, sustain 99, resonance 99 oscillates at
	                                    ///< 233 Hz; the firmware sends word 32896 for that.
	double vcfOctaves      = 10.71;     ///< over the full word: presets 0x15/0x16 track the keys
	                                    ///< with 6120 per octave, taken as 100 %
	double resMax          = 4.2;       ///< feedback at RES word 0xFFFF (4 = oscillation)
	double resComp         = 1.0;       ///< "constant loudness": input gain 1 + resComp * k
	double filterDrive     = 1.0;       ///< tanh in the filter's input stage
	double noiseLevel      = 1.0e-5;    ///< circuit noise at the filter input (starts oscillation)
	// Final VCA: linear, off below 85 mV of 5 V.
	double vcaOffset       = 0.085 / 5.0;
	double cvSmoothMs      = 1.0;       ///< RC on the VCF/VCA control pins
	// Output high-pass (BA6110): linear in the HPF word above the PNP's threshold.
	double hpfMinHz        = 8.0;       ///< coupling capacitors alone
	double hpfMaxHz        = 2000.0;
	double hpfThreshold    = 0.6 / 5.0;
	double outputGain      = 0.5;
	// A unit of its own (the plugin's DUAL: the second unit).  0 = the nominal unit, as
	// always.  Any other value seeds what differs from one unit to the next: the circuit
	// noise, the CD4013 sub flip-flops' state at power-on, and each voice's component
	// tolerances (ramp slopes, slice level, CEM3372 cutoff and gain), scaled by `tolerance`.
	uint32_t unitSeed      = 0;
	double tolerance       = 1.0;       ///< 1 = a guess at a typical spread (not measured)
};

class AX80Voices
{
public:
	explicit AX80Voices(double sampleRate, const Tuning &t = Tuning());
	~AX80Voices();
	AX80Voices(const AX80Voices &) = delete;
	AX80Voices &operator=(const AX80Voices &) = delete;

	/// Apply one firmware event.  Its time must not lie before the last rendered sample.
	void event(const Event &e);

	/// Render `frames` mono samples at the output rate, starting at the current time.
	void render(float *out, int frames);

	/// Seconds rendered so far (the time of the next sample).
	double time() const;

	Tuning &tuning();

private:
	struct Impl;
	std::unique_ptr<Impl> m;
};

} // namespace alesias

#endif // ALESIAS_AXE_AX80_VOICE_H
