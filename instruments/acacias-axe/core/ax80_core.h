// license:BSD-3-Clause
// copyright-holders:Helge Thorsten Kautz
/***************************************************************************************
    AX80Core -- the Akai AX-80's control side, with no MAME framework around it

    MAME's uPD7811 core, compiled against compat/ (copied from Ostrich 220 and extended),
    runs both CPUs on the original mask ROM and program EPROM.  Everything the firmware
    sends to the analog voice board is captured as events:
      - the 40 sample-and-hold CVs (16-bit D/A value, mux and channel),
      - the 18 counters of the six 8253s (mode and divisor),
      - the waveform switches (IC9 port C) and the other port writes.
    The analog voice itself is NOT here; it consumes these events (phase 3).

    The hardware this mirrors: analysis/HARDWARE.md.  The 8279 panel controller is modelled
    as far as its key FIFO goes (key_in); its display writes come out as KDC events.  The
    cassette interface is two bits of IC2's port C: tape_play() feeds the input, the output
    comes out as TAPE_OUT events.

    THREADING: run_until(), midi_in(), key_in() and set_analog() allocate nothing and take
    no locks, so they may run on the audio thread.  Call them all from one thread.
***************************************************************************************/

#ifndef ALESIAS_AXE_AX80_CORE_H
#define ALESIAS_AXE_AX80_CORE_H

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>

namespace alesias {

inline constexpr size_t kMaskRomBytes    = 0x1000;  ///< uPD7811 internal ROM, both CPUs
inline constexpr size_t kProgramRomBytes = 0x2000;  ///< IC4, revision I, K or L
inline constexpr double kCpuClockHz      = 12.0e6;

/// One thing the firmware did to the analog side.
struct Event
{
	enum Kind : uint8_t
	{
		CV,         ///< index = mux * 8 + channel (mux 0..4), value = 16-bit D/A word
		COUNTER,    ///< index = chip * 3 + counter (0..17), value = 16-bit divisor
		COUNTER_MODE, ///< index as COUNTER, value = control word
		WAVE_SWITCH,///< IC9 port C (HARD, SOFT, DCO1 saw/pulse, DCO2 saw/pulse, SUB)
		PORT,       ///< index = 0x1070..0x1073 (IC10) or 0x2200/0x2201 (IC9 C/ctl), value = byte
		KDC,        ///< 8279 write, index = A0, value = byte
		CLOCK,      ///< IC2 port B: DCO clock select, one-hot (bits 0-2 DCO1, 4-6 DCO2;
		            ///< bit 0/4 = master/2 (4'), 1/5 = /4 (8'), 2/6 = /8 (16'))
		TAPE_OUT,   ///< IC2 PC7, the cassette output, changed: value = new level (0/1);
		            ///< time to the CPU cycle
	};
	double   time;      ///< seconds since power-on
	Kind     kind;
	uint16_t index;
	uint16_t value;
};

class AX80Core
{
public:
	AX80Core();
	~AX80Core();
	AX80Core(const AX80Core &) = delete;
	AX80Core &operator=(const AX80Core &) = delete;

	/// Both images are required before power_on().
	bool loadMaskRom(const uint8_t *data, size_t len);
	bool loadProgramRom(const uint8_t *data, size_t len);

	/// Battery-backed RAM (IC5 then IC6, 2 KB each).  Load before power_on() to keep patches.
	static constexpr size_t kNvramBytes = 0x1000;
	bool loadNvram(const uint8_t *data, size_t len);
	void saveNvram(uint8_t *data) const;

	void power_on();

	/// Queue a MIDI byte to arrive at `time` (seconds).  Bytes arrive in order, one per
	/// 384 us at most (the receiver's 8N2 frame, see ax80_core.cpp).
	void midi_in(double time, uint8_t byte);

	/// Queue a panel key for the 8279 at `time`: 0x00-0x1F the 32 number keys, 0x20-0x2F
	/// the function keys (firmware table at 0x40F9).  Keys arrive in order.
	void key_in(double time, uint8_t code);

	/// IC2's A/D inputs (0..255): AN0 bend up, AN1 bend down, AN2 bend width, AN3/AN4
	/// modulation, AN5 modulation width, AN6 PARA (data-entry pot), AN7 TUNE.
	void set_analog(int channel, uint8_t value);
	uint8_t analog(int channel) const;

	/// Run the machine until `time` (seconds since power-on).
	void run_until(double time);
	double now() const;

	/// The cassette input (IC2 PC2): a tape whose level changes at `edges` (seconds from
	/// the tape's start, ascending; low at the start), started at machine time `offset`.
	/// The array stays the caller's and must live until tape_stop() or the next tape_play().
	void tape_play(const double *edges, size_t count, double offset);
	void tape_stop();
	/// Seconds into the tape playing, or -1.  The output (PC7) comes as Event::TAPE_OUT.
	double tape_position() const;

	/// Every captured event goes here, in time order.
	void set_event_sink(std::function<void(const Event &)> sink);
	/// Everything logerror() says, and the core's own notes.
	void set_log_sink(std::function<void(const char *)> sink);

	/// Debugging: called before every instruction of CPU 0 (IC2, main) or 1 (IC1, keys).
	void set_pc_hook(int cpu, std::function<void(uint16_t pc)> hook);
	/// Debugging: read a byte as CPU 0 or 1 sees it (internal RAM included).
	uint8_t peek(int cpu, uint16_t address) const;
	void poke(int cpu, uint16_t address, uint8_t value);

	/// Last value written to each CV / counter, for quick checks.
	uint16_t cv(int mux, int channel) const;
	uint16_t counter(int index) const;

private:
	struct Impl;
	std::unique_ptr<Impl> m;
};

} // namespace alesias

#endif // ALESIAS_AXE_AX80_CORE_H
