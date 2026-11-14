// license:BSD-3-Clause
// copyright-holders:Helge Thorsten Kautz
/***************************************************************************************
    AX80Core -- see ax80_core.h.  The wiring follows the service manual (CPU schematic
    850313A) and MAME's src/mame/akai/akaiax80.cpp; analysis/HARDWARE.md has the details.
***************************************************************************************/

#include "ax80_core.h"

#include "emu.h"
#include "cpu/upd7810/upd7810.h"

#include <algorithm>
#include <cstring>
#include <vector>

namespace alesias {

namespace {

/// The uPD7811 with one window into it: whether its internal RAM (0xff00-0xffff) is on.
/// The view is MAME's; the core builds the CPU's space itself and asks on each access.
class ax80_cpu : public upd7811_device
{
public:
	ax80_cpu(const machine_config &mconfig, const char *tag)
		: upd7811_device(mconfig, tag, nullptr, u32(kCpuClockHz)) { }
	bool internal_ram_on() const { return m_ram_view.selected() == 0; }
	void set_line(int line, int state) { set_input_line(line, state); }
	auto an(int i) { return m_an_func[i].bind(); }
};

/// The 8253's write side, as far as the firmware uses it: mode and 16-bit divisor.
/// (The voice board counts; the core only records what was programmed.)
struct pit8253
{
	u8  mode[3] = {};
	u8  rl[3] = {};          // read/load: 1 = LSB, 2 = MSB, 3 = LSB then MSB
	bool msb_next[3] = {};
	u16 value[3] = {};
};

// MIDI (31250 baud).  MAME's receiver samples RXD once per bit time (with this firmware's
// settings) and calls rxd_func() exactly once per sample.  It takes a byte as: one sample
// that sees the start bit (the 1 -> 0 change), then eleven more for 8N2: eight data bits,
// two stop bits, and one more that must be 1 (measured: with a second start sample every
// byte arrived shifted left by one).  The real chip samples 64 times per bit and finds the
// middle of the start bit; MAME does not.  So rxd() does not model the line in time: each
// call returns the next sample of that sequence (12 per byte, 384 us), which is exact for
// every phase of the CPU clock.  Bytes wait in the queue until their time has come.
constexpr int kMidiSamplesPerByte = 12;

/// A fixed queue of bytes stamped with the time they become due; it never allocates.
/// push() drops the byte when full (4096 entries: seconds of dense MIDI).
struct timed_queue
{
	struct item { double time; u8 data; };
	static constexpr int kSize = 4096;
	item buf[kSize];
	int head = 0, count = 0;

	bool empty() const { return count == 0; }
	const item &front() const { return buf[head]; }
	const item &back() const { return buf[(head + count - 1) % kSize]; }
	void pop() { head = (head + 1) % kSize; count--; }
	bool push(double t, u8 d)
	{
		if (count == kSize) return false;
		buf[(head + count) % kSize] = { t, d };
		count++;
		return true;
	}
	void clear() { head = count = 0; }
};

} // namespace


struct AX80Core::Impl
{
	Impl()
		: mconfig(machine)
		, maincpu(mconfig, "maincpu")
		, subcpu(mconfig, "subcpu")
	{ }

	running_machine machine;
	machine_config mconfig;
	ax80_cpu maincpu;   // IC2: the EPROM program
	ax80_cpu subcpu;    // IC1: the key assigner, mask ROM only

	address_space main_space{ 0x10000, 8 };
	address_space sub_space{ 0x10000, 8 };

	std::vector<u8> mask = std::vector<u8>(kMaskRomBytes, 0xff);
	std::vector<u8> program = std::vector<u8>(kProgramRomBytes, 0xff);
	std::vector<u8> nvram = std::vector<u8>(kNvramBytes, 0);   // IC5 0x000-0x7ff, IC6 0x800-
	u8 main_iram[0x100] = {};
	u8 sub_iram[0x100] = {};
	bool have_mask = false, have_program = false, started = false;

	// --- the I/O the firmware writes ---------------------------------------------------
	pit8253 pit[6];
	u8  ic9_pa = 0, ic9_pb = 0, ic9_pc = 0;
	u8  sh_addr = 0;                       // IC12: A1-A6 latched on the high-byte write
	u16 cv[5][8] = {};
	u8  ic10[4] = {};

	// --- CPU-to-CPU ----------------------------------------------------------------------
	u8  latch = 0xff;                      // sub PD -> main PA
	u8  key_sel = 0xff;                    // sub PC -> keyboard rows
	u8  keys[8] = { 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff };

	// --- panel ---------------------------------------------------------------------------
	// IC2's A/D inputs (schematic 850313A, voltages measured with nothing touched):
	// AN0 bend up, AN1 bend down, AN2 bend width, AN3/AN4 modulation (4.5 V at rest),
	// AN5 modulation width, AN6 PARA (the data-entry pot), AN7 TUNE (2.2 V).
	u8  an_main[8] = { 0x00, 0x00, 0x00, 0xe6, 0xe6, 0x00, 0x00, 0x70 };
	// 8279 keyboard FIFO (8 deep in the chip).  Keys wait in `key_queue` until due.
	timed_queue key_queue;
	u8  kdc_fifo[8] = {};
	int kdc_count = 0;
	void kdc_update();

	// --- MIDI in ---------------------------------------------------------------------------
	timed_queue midi;
	int rx_bit = -1;                       // -1: line idle; else the next sample of rx_byte
	u8  rx_byte = 0;

	// --- the cassette interface (TAPE INPUT on PC2, TAPE OUTPUT on PC7) ---------------------
	// The firmware times the input's edges by counting loop passes, and drives the output
	// bit from a timer interrupt; both want the main CPU's own time, to the cycle.
	const double *tape_edges = nullptr;    // the caller's; times of the input's level changes
	size_t tape_count = 0, tape_pos = 0;
	double tape_offset = 0.0;
	int tape_out = -1;                     // PC7 as last written

	double cpu_time() const { return maincpu.cycles_to_attotime(maincpu.total_cycles()).as_double(); }
	u8 tape_in_level()
	{
		if (tape_edges == nullptr)
			return 0;
		const double t = cpu_time() - tape_offset;
		while (tape_pos < tape_count && tape_edges[tape_pos] <= t)
			tape_pos++;
		return u8(tape_pos & 1);
	}

	std::function<void(const Event &)> sink;
	std::function<void(const char *)> log_sink;

	double time() const { return machine.time().as_double(); }
	void emit(Event::Kind k, u16 index, u16 value)
	{ if (sink) sink(Event{ time(), k, index, value }); }
	void note(const char *fmt, ...) ATTR_PRINTF(2, 3);

	void build();
	void install_main();
	void install_sub();
	void wire();

	u8   io_r(offs_t a);
	void io_w(offs_t a, u8 d);
	void pit_w(int chip, int reg, u8 d);
	void ic9_w(offs_t a, u8 d);
	int  rxd();
};

void AX80Core::Impl::note(const char *fmt, ...)
{
	if (!log_sink)
		return;
	char buf[512];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	log_sink(buf);
}


/***************************************************************************************
    Memory maps
***************************************************************************************/

void AX80Core::Impl::install_main()
{
	main_space.install_rom(0x0000, 0x0fff, mask.data());                  // internal ROM
	main_space.install_handler(0x1000, 0x3fff,
			[this](offs_t a) { return io_r(0x1000 + a); },
			[this](offs_t a, u8 d) { io_w(0x1000 + a, d); });
	main_space.install_handler(0x4000, 0x7fff,                           // IC4, mirrored
			[this](offs_t a) { return program[a & 0x1fff]; },
			[](offs_t, u8) { });
	main_space.install_handler(0x8000, 0xbfff,                           // IC5, mirrored
			[this](offs_t a) { return nvram[a & 0x7ff]; },
			[this](offs_t a, u8 d) { nvram[a & 0x7ff] = d; });
	main_space.install_handler(0xc000, 0xffff,                           // IC6, mirrored
			[this](offs_t a) {
				const offs_t full = 0xc000 + a;
				if (full >= 0xff00 && maincpu.internal_ram_on()) return main_iram[full & 0xff];
				return nvram[0x800 | (a & 0x7ff)];
			},
			[this](offs_t a, u8 d) {
				const offs_t full = 0xc000 + a;
				if (full >= 0xff00 && maincpu.internal_ram_on()) { main_iram[full & 0xff] = d; return; }
				nvram[0x800 | (a & 0x7ff)] = d;
			});
}

void AX80Core::Impl::install_sub()
{
	// IC1 has no external memory: only its internal ROM and RAM.
	sub_space.install_rom(0x0000, 0x0fff, mask.data());
	sub_space.install_handler(0xff00, 0xffff,
			[this](offs_t a) { return subcpu.internal_ram_on() ? sub_iram[a] : u8(0xff); },
			[this](offs_t a, u8 d) { if (subcpu.internal_ram_on()) sub_iram[a] = d; });
}


/***************************************************************************************
    I/O at 0x1000-0x3fff
***************************************************************************************/

u8 AX80Core::Impl::io_r(offs_t a)
{
	if (a >= 0x1000 && a < 0x1060)
		return 0x00;                         // counter read-back: not used so far
	if (a >= 0x1060 && a < 0x1070)
	{
		// 8279, keyboard mode: status bits 0-2 = FIFO count; data pops the oldest code.
		kdc_update();
		if (a & 1) return u8(kdc_count);
		if (kdc_count == 0) return 0xff;
		const u8 code = kdc_fifo[0];
		std::memmove(kdc_fifo, kdc_fifo + 1, size_t(--kdc_count));
		return code;
	}
	if (a >= 0x1070 && a < 0x1080)
		return ic10[a & 3];
	if (a >= 0x2000 && a < 0x3000)
	{
		if (a & 0x200) return (a & 1) ? 0xff : ic9_pc;
		return (a & 1) ? ic9_pb : ic9_pa;
	}
	return 0xff;
}

void AX80Core::Impl::io_w(offs_t a, u8 d)
{
	if (a >= 0x1000 && a < 0x1060)
	{
		pit_w((a >> 4) & 7, a & 3, d);
		return;
	}
	if (a >= 0x1060 && a < 0x1070)
	{
		emit(Event::KDC, a & 1, d);
		return;
	}
	if (a >= 0x1070 && a < 0x1080)
	{
		ic10[a & 3] = d;
		emit(Event::PORT, u16(0x1070 + (a & 3)), d);
		return;
	}
	if (a >= 0x2000 && a < 0x3000)
	{
		ic9_w(a, d);
		return;
	}
	if (a >= 0x3000 && a < 0x4000)
	{
		// STROBE: the latched address picks a mux (A4-A6) and channel (A1-A3); the
		// sample-and-hold there follows VA, the D/A word in IC9 ports A and B.
		const int mux = (sh_addr >> 3) & 7, ch = sh_addr & 7;
		const u16 v = u16(ic9_pa | (ic9_pb << 8));
		if (mux < 5)
		{
			cv[mux][ch] = v;
			emit(Event::CV, u16(mux * 8 + ch), v);
		}
		else
			note("strobe to mux %d ch %d (no such S/H)\n", mux, ch);
		return;
	}
	note("write %04x = %02x\n", unsigned(a), d);
}

void AX80Core::Impl::ic9_w(offs_t a, u8 d)
{
	// IC9's A0 is A0 and its A1 is A9: 0x2000 port A, 0x2001 port B, 0x2200 port C,
	// 0x2201 control.  IC12 latches A1-A6 on the port B write (the high byte comes last).
	if (a & 0x200)
	{
		if (a & 1)
		{
			if (!(d & 0x80))                 // bit set/reset on port C
			{
				const int bit = (d >> 1) & 7;
				ic9_pc = (d & 1) ? (ic9_pc | (1 << bit)) : (ic9_pc & ~(1 << bit));
				emit(Event::WAVE_SWITCH, 0, ic9_pc);
			}
			else
				emit(Event::PORT, 0x2201, d);
		}
		else
		{
			ic9_pc = d;
			emit(Event::WAVE_SWITCH, 0, ic9_pc);
		}
		return;
	}
	if (a & 1)
	{
		ic9_pb = d;
		sh_addr = u8((a >> 1) & 0x3f);
	}
	else
		ic9_pa = d;
}

void AX80Core::Impl::pit_w(int chip, int reg, u8 d)
{
	pit8253 &p = pit[chip];
	if (reg == 3)
	{
		const int c = (d >> 6) & 3;
		if (c == 3) return;                  // read-back is 8254 only
		const int rl = (d >> 4) & 3;
		if (rl == 0) return;                 // counter latch
		p.rl[c] = u8(rl);
		p.mode[c] = u8((d >> 1) & 7);
		p.msb_next[c] = (rl == 2);
		emit(Event::COUNTER_MODE, u16(chip * 3 + c), d);
		return;
	}
	const int c = reg;
	switch (p.rl[c])
	{
	case 1: p.value[c] = d; break;
	case 2: p.value[c] = u16(d << 8); break;
	default:
		if (!p.msb_next[c]) { p.value[c] = (p.value[c] & 0xff00) | d; p.msb_next[c] = true; return; }
		p.value[c] = u16((p.value[c] & 0x00ff) | (d << 8));
		p.msb_next[c] = false;
		break;
	}
	emit(Event::COUNTER, u16(chip * 3 + c), p.value[c]);
}


/***************************************************************************************
    MIDI: the line level at RXD, from the queued bytes
***************************************************************************************/

void AX80Core::Impl::kdc_update()
{
	// Due key presses enter the FIFO; a full FIFO keeps them waiting (the chip would set
	// its overrun flag; the firmware polls often enough that this does not happen).
	while (!key_queue.empty() && key_queue.front().time <= time() && kdc_count < 8)
	{
		kdc_fifo[kdc_count++] = key_queue.front().data;
		key_queue.pop();
	}
}

int AX80Core::Impl::rxd()
{
	if (rx_bit < 0)
	{
		if (midi.empty() || midi.front().time > time())
			return 1;
		rx_byte = midi.front().data;
		midi.pop();
		rx_bit = 0;
		return 0;                            // the sample that detects the start bit
	}
	const int b = rx_bit++;
	if (b < 8) return (rx_byte >> b) & 1;    // data, LSB first
	if (b == kMidiSamplesPerByte - 2) rx_bit = -1;
	return 1;                                // stop bits and one idle sample
}


/***************************************************************************************
    Construction and wiring
***************************************************************************************/

void AX80Core::Impl::wire()
{
	machine.set_log_callback([this](const char *s) { if (log_sink) log_sink(s); });

	// Main CPU (IC2).  PC5 low: the mask ROM jumps into the EPROM.  PC2 is TAPE INPUT (the
	// loader at 0x43DA counts until it changes), PC7 TAPE OUTPUT (0x48D8, from the timer).
	maincpu.pc_in_cb().set([this]() -> u8 { return u8(tape_in_level() << 2); });
	maincpu.pc_out_cb().set([this](u8 d) {
		const int level = BIT(d, 7);
		if (level != tape_out)
		{
			tape_out = level;
			if (sink) sink(Event{ cpu_time(), Event::TAPE_OUT, 0, u16(level) });
		}
	});
	maincpu.pa_in_cb().set([this]() -> u8 { return latch; });
	maincpu.pa_out_cb().set([this](u8 d) {
		subcpu.set_line(INPUT_LINE_NMI, BIT(d, 7) ? CLEAR_LINE : ASSERT_LINE);
	});
	// Port B selects the clock of each DCO group (octave), see Event::CLOCK.
	maincpu.pb_out_cb().set([this](u8 d) { emit(Event::CLOCK, 0, d); });
	maincpu.rxd_func().set([this]() { return rxd(); });
	// IC2's A/D: wheels and panel pots, see an_main.
	for (int i = 0; i < 8; i++)
		maincpu.an(i).set([this, i]() -> u8 { return an_main[i]; });

	// Sub CPU (IC1).  PC5 high: it stays in the mask ROM as the key assigner.
	subcpu.pc_in_cb().set([]() -> u8 { return 0x20; });
	subcpu.pc_out_cb().set([this](u8 d) { key_sel = d; });
	auto keys_r = [this]() -> u8 {
		u8 data = 0xff;
		for (int i = 0; i < 8; i++)
			if (!BIT(key_sel, i))
				data &= keys[i];
		return data;
	};
	subcpu.pa_in_cb().set(keys_r);
	subcpu.pb_in_cb().set(keys_r);
	subcpu.pd_out_cb().set([this](u8 d) {
		latch = d;
		maincpu.set_line(UPD7810_INTF2, BIT(d, 7) ? CLEAR_LINE : ASSERT_LINE);
	});
	// IC1's A/D inputs are not connected on the schematic; these values are from phase 2.
	for (int i = 0; i < 8; i++)
		subcpu.an(i).set([i]() -> u8 { return i < 2 || i == 3 ? 0x00 : 0x80; });
}

void AX80Core::Impl::build()
{
	install_main();
	install_sub();
	maincpu.set_space(AS_PROGRAM, &main_space);
	subcpu.set_space(AS_PROGRAM, &sub_space);
	wire();
}

AX80Core::AX80Core() : m(new Impl) { m->build(); }
AX80Core::~AX80Core() = default;

bool AX80Core::loadMaskRom(const uint8_t *data, size_t len)
{
	if (len != kMaskRomBytes) return false;
	std::memcpy(m->mask.data(), data, len);
	m->have_mask = true;
	return true;
}

bool AX80Core::loadProgramRom(const uint8_t *data, size_t len)
{
	if (len != kProgramRomBytes) return false;
	std::memcpy(m->program.data(), data, len);
	m->have_program = true;
	return true;
}

bool AX80Core::loadNvram(const uint8_t *data, size_t len)
{
	if (len != kNvramBytes) return false;
	std::memcpy(m->nvram.data(), data, len);
	return true;
}

void AX80Core::saveNvram(uint8_t *data) const { std::memcpy(data, m->nvram.data(), kNvramBytes); }

void AX80Core::power_on()
{
	if (m->started || !m->have_mask || !m->have_program)
		return;
	// The tape writer's race (HARDWARE.md "Tape"): the byte writer (0x443E, the same in
	// revisions I, K and L) ends with ANIW VV:1C,$FD (table taken) / ORIW VV:1C,$04 (table
	// ready) / RET.  While the timer ISR idles between table entries 0x3E and 0x3F it sets
	// bit 1 (table free) every second tick; if that tick falls between the two instructions,
	// the next byte overwrites the table before it is played.  With this emulation's timing
	// it falls there at the first byte of nearly every save, and the tape loses its sync
	// byte 0xAA; a tape from a real unit has it.  So when the RET finds both bits set and the
	// ISR idling, it does what the ISR does one instruction later: start the table.
	static const u8 kWriterEnd[] = { 0x05, 0x1C, 0xFD, 0x15, 0x1C, 0x04, 0xB8 };
	m->maincpu.watch_pc = ~offs_t(0);
	for (size_t i = 0; i + sizeof(kWriterEnd) <= m->program.size(); i++)
		if (std::memcmp(m->program.data() + i, kWriterEnd, sizeof(kWriterEnd)) == 0)
		{
			m->maincpu.watch_pc = offs_t(0x4000 + i + 6);
			m->maincpu.watch_cb = [this]() {
				address_space &s = m->main_space;
				const u8 state = s.read_byte(0xFF1C);
				if ((state & 0x06) == 0x06 && s.read_byte(0xFF1B) == 0x3E)
				{
					s.write_byte(0xFF1B, 0x00);
					s.write_byte(0xFF1C, u8(state & 0xF9));
				}
			};
			break;
		}
	m->maincpu.start();
	m->subcpu.start();
	m->maincpu.reset();
	m->subcpu.reset();
	m->started = true;
}

void AX80Core::midi_in(double time, uint8_t byte)
{
	// Keep the queue in time order: a byte never arrives before the one queued before it.
	const double start = m->midi.empty() ? time : std::max(time, m->midi.back().time);
	m->midi.push(start, byte);
}

void AX80Core::key_in(double time, uint8_t code)
{
	const double t = m->key_queue.empty() ? time : std::max(time, m->key_queue.back().time);
	m->key_queue.push(t, code);
}

void AX80Core::set_analog(int channel, uint8_t value) { m->an_main[channel & 7] = value; }
uint8_t AX80Core::analog(int channel) const { return m->an_main[channel & 7]; }

void AX80Core::poke(int cpu, uint16_t address, uint8_t value)
{
	(cpu ? m->sub_space : m->main_space).write_byte(address, value);
}

double AX80Core::now() const { return m->time(); }

void AX80Core::tape_play(const double *edges, size_t count, double offset)
{
	m->tape_edges = edges;
	m->tape_count = count;
	m->tape_pos = 0;
	m->tape_offset = offset;
}

void AX80Core::tape_stop() { tape_play(nullptr, 0, 0.0); }

double AX80Core::tape_position() const
{
	return m->tape_edges == nullptr ? -1.0 : m->time() - m->tape_offset;
}

void AX80Core::run_until(double time)
{
	Impl &s = *m;
	if (!s.started)
		return;
	// Both CPUs run in short slices against the same clock, so that the latch, NMI and
	// INTF2 between them land within a slice (8 us) of where the hardware has them.
	const attotime slice = attotime::from_usec(8);
	const attotime end = attotime::from_double(time);
	attotime main_t = s.machine.time(), sub_t = s.machine.time();
	while (s.machine.time() < end)
	{
		const attotime now = s.machine.time();
		attotime target = now + slice;
		const attotime ev = s.machine.scheduler().next_event();
		if (ev < target) target = ev;
		if (end < target) target = end;
		for (int pass = 0; pass < 2; pass++)
		{
			ax80_cpu &cpu = pass ? s.subcpu : s.maincpu;
			attotime &t = pass ? sub_t : main_t;
			while (t < target)
			{
				u64 want = cpu.attotime_to_cycles(target - t);
				if (want == 0) want = 1;
				const int used = cpu.run_cycles(int(want));
				t = t + cpu.cycles_to_attotime(used > 0 ? u64(used) : 1);
			}
		}
		s.machine.scheduler().advance_to(target);
	}
}

void AX80Core::set_event_sink(std::function<void(const Event &)> sink) { m->sink = std::move(sink); }
void AX80Core::set_log_sink(std::function<void(const char *)> sink) { m->log_sink = std::move(sink); }
void AX80Core::set_pc_hook(int cpu, std::function<void(uint16_t)> hook)
{
	ax80_cpu &c = cpu ? m->subcpu : m->maincpu;
	if (hook) c.pc_hook = [hook](offs_t pc) { hook(uint16_t(pc)); };
	else c.pc_hook = nullptr;
}

uint8_t AX80Core::peek(int cpu, uint16_t address) const
{
	return (cpu ? m->sub_space : m->main_space).read_byte(address);
}

uint16_t AX80Core::cv(int mux, int channel) const { return m->cv[mux & 7][channel & 7]; }
uint16_t AX80Core::counter(int index) const { return m->pit[index / 3].value[index % 3]; }

} // namespace alesias
