// SPDX-License-Identifier: GPL-3.0-or-later
//
// Acacia's Axe -- the Akai AX-80 as a plugin.  The DSP half: ROMs, the machine (AX80Core
// runs the unit's firmware, AX80Voices models the analog voices), MIDI in, the faders into
// the firmware, the panel out to the UI, the battery RAM and the edit buffer into the
// host's session.
//
// The faders do not write the sound; they work the unit's own edit mode, as a hand on the
// panel would: EDIT, a parameter, the PARA pot (analysis/HARDWARE.md, "Panel").  The
// firmware then computes and sends everything that follows from the value.

#include "DistrhoPlugin.hpp"
#include "DistrhoPluginUtils.hpp"
#include "AxeShared.hpp"

#include "ax80_core.h"
#include "ax80_tape.h"
#include "ax80_voice.h"
#include "../../../shared/plugin/FileIO.hpp"
#include "../../../shared/plugin/Folders.hpp"
#include "../../../shared/plugin/StandaloneMidi.hpp"
#include "../../../shared/plugin/ZipReader.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <vector>

START_NAMESPACE_DISTRHO

namespace {

namespace fs = std::filesystem;
using namespace axe;
using ostrich::pstr;
using ostrich::upath;
using ostrich::readFile;
using ostrich::writeFile;

constexpr const char *kFolderName = "LOGAN Interplanetary/Acacias Axe";
std::vector<fs::path> romDirs() { return ostrich::romDirs("ACACIAS_AXE_ROMS", { kFolderName }); }
std::vector<fs::path> installDirs() { return ostrich::installDirs(kFolderName); }

// ---- the ROM images, by CRC32 (MAME's akaiax80.cpp lists them) --------------------------

enum RomSlot { kSlotMask = 0, kSlotProgram = 1, kRomSlots = 2 };
struct KnownImage { uint32_t crc; uint32_t size; int slot; const char *what; };
// The program EPROM revisions in the order they are tried: K first, the one the voice model
// was calibrated with.
const KnownImage kKnown[] = {
	{ 0x241c078f, 0x1000, kSlotMask,    "mask ROM" },
	{ 0xa2f95ccf, 0x2000, kSlotProgram, "rev. K" },
	{ 0xbc3d21bd, 0x2000, kSlotProgram, "rev. L" },
	{ 0xd616e435, 0x2000, kSlotProgram, "rev. I" },
};
constexpr int kNumKnown = int(sizeof(kKnown) / sizeof(kKnown[0]));

/// What the ROM folders (or a picked file's folder) hold.
struct RomScan
{
	struct Image { fs::path from; std::string member; std::vector<uint8_t> data; };
	std::array<Image, kNumKnown> found;
	fs::path where;

	bool has(int k) const { return !found[size_t(k)].data.empty(); }
	/// The program image to run, or -1.
	int program() const
	{
		for (int k = 0; k < kNumKnown; k ++)
			if (kKnown[k].slot == kSlotProgram && has(k))
				return k;
		return -1;
	}
	bool complete() const { return has(0) && program() >= 0; }
	std::string missing() const
	{
		std::string m;
		if (!has(0)) m = "the CPU mask ROM (IC2)";
		if (program() < 0) m += std::string(m.empty() ? "" : " and ") + "the program EPROM (IC4)";
		return m;
	}

	void scan(const fs::path &dir)
	{
		std::error_code ec;
		if (!fs::is_directory(dir, ec))
			return;
		std::vector<fs::path> zips;
		for (const auto &e : fs::directory_iterator(dir, ec))
		{
			std::error_code ec2;
			const auto sz = e.is_regular_file(ec2) ? e.file_size(ec2) : 0;
			if (ec2)
				continue;
			std::string ext = pstr(e.path().extension());
			for (char &c : ext) c = char(std::tolower(static_cast<unsigned char>(c)));
			if (ext == ".zip")
				zips.push_back(e.path());
			else if (sz == 0x1000 || sz == 0x2000)
			{
				std::vector<uint8_t> d = readFile(e.path());
				const uint32_t crc = ostrich::zip::crc32(d.data(), d.size());   // before the move
				take(crc, std::move(d), e.path(), std::string(), dir);
			}
		}
		std::sort(zips.begin(), zips.end());
		for (const fs::path &z : zips)
			for (const ostrich::zip::Entry &e : ostrich::zip::list(z))
			{
				if (e.size != 0x1000 && e.size != 0x2000)
					continue;
				bool known = false;
				for (int k = 0; k < kNumKnown; k ++)
					known = known || (kKnown[k].crc == e.crc && !has(k));
				if (!known)
					continue;
				std::vector<uint8_t> d;
				if (ostrich::zip::extract(z, e, d))
				{
					const size_t cut = e.name.find_last_of("/\\");
					take(e.crc, std::move(d), z, cut == std::string::npos ? e.name : e.name.substr(cut + 1), dir);
				}
			}
	}

private:
	void take(uint32_t crc, std::vector<uint8_t> d, const fs::path &from, const std::string &member, const fs::path &dir)
	{
		for (int k = 0; k < kNumKnown; k ++)
			if (kKnown[k].crc == crc && d.size() == kKnown[k].size && !has(k))
			{
				found[size_t(k)] = { from, member, std::move(d) };
				if (where.empty())
					where = dir;
				return;
			}
	}
};

// ---- the machine ---------------------------------------------------------------------

/// Firmware addresses the edit path uses (main CPU; analysis/HARDWARE.md, "Panel").
constexpr uint16_t kVvProgram = 0xFF00;    ///< VV:00, the current program
constexpr uint16_t kVvParam   = 0xFF02;    ///< VV:02, the parameter edit mode works on
constexpr uint16_t kVvMode    = 0xFF09;    ///< VV:09, bit 3 = edit mode
constexpr uint16_t kVvParaOld = 0xFF45;    ///< VV:45, the PARA pot's previous reading
constexpr uint16_t kVvParaDiv = 0xFF49;    ///< VV:49, counts down to the next PARA reading
constexpr uint16_t kEditBuffer = 0xC342;   ///< the 45 bytes of the sound being played
constexpr uint16_t kVvDisplay = 0xFF04;    ///< VV:04..07, the LED display (segments gfedcba)
constexpr uint16_t kVvTape    = 0xFF1C;    ///< VV:1C, the tape routines' state (0 when done)
constexpr uint8_t  kKeyTape = 0x29;        ///< the TAPE key's 8279 code
constexpr uint16_t kTapeFrom  = 0xB800;    ///< what goes to tape: the banks, one more byte
constexpr size_t   kTapeBytes = 0xC342 - kTapeFrom;   ///< and the checksum (0xB800..0xC341)
constexpr uint8_t  kKeyEdit = 0x2E;        ///< the EDIT key's 8279 code
constexpr int      kAnPara = 6;            ///< IC2 AN6: the PARA pot
constexpr int      kAnTune = 7;            ///< IC2 AN7: the TUNE pot
constexpr int      kAnBendWidth = 2;       ///< IC2 AN2: the PITCH BEND pot (the bend's range)
constexpr int      kAnModWidth = 5;        ///< IC2 AN5: the MODULATION pot (its range)
constexpr int      kAnModWheel = 3;        ///< IC2 AN3: the mod lever, read inverted (0xFF: at rest)
constexpr uint16_t kVvWheel   = 0xFF0A;    ///< VV:0A, bit 7 M.WHEEL OSC, bit 6 M.WHEEL VCF
constexpr uint16_t kVvWheelOsc = 0xFF4C;   ///< VV:4C, the wheel's share of the DCOs' LFO depth
constexpr uint16_t kVvWheelVcf = 0xFF4D;   ///< VV:4D, its share of the VCF's LFO depth

/// The PITCH BEND pot's reading for a range in semitones: the firmware bends linearly up to
/// an octave at 0xFF (measured, rev. K: 0x40 3 semitones, 0x80 6).
inline uint8_t bendReading(float semitones)
{
	return uint8_t(std::clamp(std::lround(semitones * (255.0f / 12.0f)), 0L, 255L));
}
inline uint8_t modReading(float percent)
{
	return uint8_t(std::clamp(std::lround(percent * 2.55f), 0L, 255L));
}

/// The TUNE pot's A/D reading for `cents`.  Measured on the firmware (rev. K, DCO1's
/// divisor for C4): 0x00 gives -50.0 cent, 0x80 -0.1, 0xFF +49.2, in steps of 0.4 to 0.9
/// cent (it takes them in pairs).
inline uint8_t tuneReading(float cents)
{
	return uint8_t(std::clamp(std::lround(128.0f + cents * (255.0f / 99.2f)), 0L, 255L));
}
/// DUAL: the first unit this much flat, the second this much sharp (owner, 15.11.2026).
constexpr float kDualDetuneCents = 3.0f;

/// Where program n is stored (0x4AE5): the EPROM, or the battery RAM.
inline uint16_t programAddress(unsigned n) { return uint16_t((n < 0x20 ? 0x5A60 : 0xB260) + 45 * n); }

// ---- bank files (AxeShared.hpp) ------------------------------------------------------------

/// Banks A and B: the user programs, 64 x 45 bytes from the start of the battery RAM (0xB800).
constexpr size_t kBankBytes = size_t(kNumUserPrograms) * kNumProgParams;
static_assert(kBankBytes <= alesias::AX80Core::kNvramBytes, "the banks are in the battery RAM");

/// The banks a new instance starts with, when the user saved some.
fs::path defaultBankFile()
{
	const fs::path d = ostrich::configDir(kFolderName);
	return d.empty() ? d : d / upath(std::string("default") + kBankExtension);
}

std::vector<uint8_t> encodeBank(const uint8_t *banks, const std::string *names)
{
	std::vector<uint8_t> f(kBankHeaderBytes, 0);
	std::memcpy(f.data(), kBankMagic, 8);
	f[8] = uint8_t(kBankVersion);
	f[9] = uint8_t(kNumUserPrograms);
	f.insert(f.end(), banks, banks + kBankBytes);
	std::string t = kBankNamesTag;
	for (unsigned i = 0; i < kNumUserPrograms; i ++)
		t += cleanName(names[i]) + "\n";
	f.insert(f.end(), t.begin(), t.end());
	return f;
}

/// A bank file's programs into `banks` (kBankBytes) and their names into `names` (64); only
/// the first `count` are written, names that the file lacks as "".  Also takes a whole
/// battery-RAM image (tools/make_patch_nvram.py).  Else false and why.
bool decodeBank(const std::vector<uint8_t> &f, uint8_t *banks, std::string *names, unsigned &count, std::string &why)
{
	const uint8_t *data;
	size_t end;
	if (f.size() == alesias::AX80Core::kNvramBytes)
	{
		data = f.data();
		count = kNumUserPrograms;
		end = f.size();
	}
	else
	{
		if (f.size() < kBankHeaderBytes || std::memcmp(f.data(), kBankMagic, 8) != 0)
		{
			why = "is no bank file";
			return false;
		}
		if (f[8] != kBankVersion)
		{
			why = "is a bank file of a newer version";
			return false;
		}
		count = f[9];
		end = kBankHeaderBytes + size_t(count) * kNumProgParams;
		const size_t tag = std::strlen(kBankNamesTag);
		if (count < 1 || count > kNumUserPrograms || f.size() < end
			|| (f.size() > end && (f.size() < end + tag || std::memcmp(f.data() + end, kBankNamesTag, tag) != 0)))
		{
			why = "is damaged (its length does not match)";
			return false;
		}
		data = f.data() + kBankHeaderBytes;
	}
	// The firmware stores 0..99 divided by the parameter's step: anything larger is no program.
	for (size_t i = 0; i < size_t(count) * kNumProgParams; i ++)
		if (data[i] > 99)
		{
			why = "holds values no AX-80 program has";
			return false;
		}
	std::memcpy(banks, data, size_t(count) * kNumProgParams);
	for (unsigned i = 0; i < count; i ++)
		names[i].clear();
	if (f.size() > end)
	{
		std::string line;
		unsigned i = 0;
		for (size_t k = end + std::strlen(kBankNamesTag); k < f.size() && i < count; k ++)
			if (f[k] == '\n')
			{
				names[i ++] = cleanName(line);
				line.clear();
			}
			else
				line += char(f[k]);
	}
	return true;
}

/// The firmware's step for a parameter (table 0x4826): value = ((PARA >> 1) - 14) / step.
inline int paramStep(unsigned p)
{
	switch (kProg[p].max)
	{
	case 1: return 50;
	case 2: return 40;
	case 3: return 30;
	case 49: return 2;
	default: return 1;
	}
}

struct Machine
{
	alesias::AX80Core core;
	std::unique_ptr<alesias::AX80Voices> voices;
	double rate = 48000.0;
	double now() const { return voices->time(); }
	uint8_t peek(uint16_t a) const { return core.peek(0, a); }
	void poke(uint16_t a, uint8_t v) { core.poke(0, a, v); }

	/// Runs `frames` output frames: the firmware first, then the voices it drove.
	void run(float *out, uint32_t frames)
	{
		core.run_until(now() + double(frames) / rate);
		voices->render(out, int(frames));
	}
};

/// Turns wanted parameter values into the firmware's edit mode, one parameter at a time:
/// EDIT if the unit is not in edit mode, the parameter into VV:02 (what its number key
/// would put there), the PARA pot to the value.  The firmware takes the pot only when it
/// moved by 2 or more since its last reading, and reads it every 71 ms; so VV:45 is set far
/// from the new reading and VV:49 to "now", and the value lands within about 15 ms.
/// Only the audio thread (or the boot thread before the machine is published) calls tick().
class Editor
{
public:
	Editor() { for (auto &d : m_want) d.store(0); }

	/// Any thread.
	void want(unsigned p, uint8_t v)
	{
		m_want[p].store(v);
		m_dirty.fetch_or(uint64_t(1) << p);
	}
	uint64_t dirty() const { return m_dirty.load(); }
	uint8_t wanted(unsigned p) const { return m_want[p].load(); }
	void forget() { m_dirty.store(0); restart(); }
	/// A job half done is dropped, the values wanted stay (a new machine, its own clock).
	void restart() { m_job = -1; m_stage = 0; m_next = 0.0; m_keyAt = -1.0; }
	/// Nothing until the machine's time `t` (a program change on its way).
	void holdOff(double t) { m_next = t; }

	/// One step, before the machine runs the next slice.
	void tick(Machine &m)
	{
		const double now = m.now();
		if (m_job < 0)
		{
			if (now < m_next)
				return;
			unsigned p = 0;
			uint8_t v = 0;
			for (int same = 0; ; same ++)   // values the machine has already: done at once
			{
				const uint64_t d = m_dirty.load();
				if (d == 0 || same >= 64)
					return;
				p = 0;
				while (!(d >> p & 1)) p ++;
				v = m_want[p].load();
				if (m.peek(uint16_t(kEditBuffer + p)) != v)
					break;
				finish(p, v);
			}
			m_job = int(p);
			m_value = v;
			m_stage = 0;
			m_tries = 0;
		}
		const unsigned p = unsigned(m_job);
		if (m.peek(uint16_t(kEditBuffer + p)) == m_value && m_stage >= 2)
		{
			finish(p, m_value);
			m_job = -1;
			m_next = now + 0.002;               // the firmware finishes applying it
			return;
		}
		if (m_stage > 0 && !(m.peek(kVvMode) & 0x08))
			m_stage = 0;                        // left edit mode (a program change)
		switch (m_stage)
		{
		case 0:
			if (m.peek(kVvMode) & 0x08)
				m_stage = 1;
			else if (now - m_keyAt > 0.1)
			{
				m.core.key_in(now, kKeyEdit);
				m_keyAt = now;
			}
			break;
		case 1:
		{
			m.poke(kVvParam, uint8_t(p));
			const int step = paramStep(p);
			const int q = std::min(99, int(m_value) * step + step / 2);
			m_raw = uint8_t(2 * (q + 14));
			m.core.set_analog(kAnPara, m_raw);
			m_stage = 2;
			m_at = now;
			break;
		}
		case 2:
			if (now - m_at >= 0.002)            // the A/D has the new value
			{
				m.poke(kVvParaOld, uint8_t(m_raw ^ 0x80));
				m.poke(kVvParaDiv, 0);
				m_stage = 3;
				m_at = now;
			}
			break;
		default:
			if (now - m_at > 0.1)
			{
				if (++ m_tries >= 5)
				{
					finish(p, m_value);         // give up on this one
					m_job = -1;
				}
				else
					m_stage = 0;
			}
			break;
		}
	}

private:
	void finish(unsigned p, uint8_t v)
	{
		const uint64_t bit = uint64_t(1) << p;
		m_dirty.fetch_and(~bit);
		if (m_want[p].load() != v)
			m_dirty.fetch_or(bit);              // moved again meanwhile
	}

	std::atomic<uint8_t> m_want[kNumProgParams];
	std::atomic<uint64_t> m_dirty { 0 };
	int m_job = -1, m_stage = 0, m_tries = 0;
	uint8_t m_value = 0, m_raw = 0;
	double m_at = 0.0, m_keyAt = -1.0, m_next = 0.0;
};

/// The keys held, the sustain pedal and the wheels, per MIDI channel: what a second unit
/// switched on in the middle of playing is told first (DUAL).
struct HeldNotes
{
	uint8_t velocity[16][128] = {};
	uint8_t sustain[16] = {}, modWheel[16] = {};
	uint16_t bend[16];

	HeldNotes() { for (uint16_t &b : bend) b = 0x2000; }

	void see(const uint8_t *d, uint32_t n)
	{
		if (n < 2 || d[0] < 0x80)
			return;
		const unsigned ch = d[0] & 15, k = d[1] & 127;
		const uint8_t v = n > 2 ? uint8_t(d[2] & 127) : 0;
		switch (d[0] & 0xF0)
		{
		case 0x80: velocity[ch][k] = 0; break;
		case 0x90: velocity[ch][k] = v; break;
		case 0xB0:
			if (k == 64) sustain[ch] = v;
			else if (k == 1) modWheel[ch] = v;
			else if (k == 123 || k == 120) std::memset(velocity[ch], 0, sizeof(velocity[ch]));
			break;
		case 0xE0: bend[ch] = uint16_t(k | v << 7); break;
		default: break;
		}
	}

	/// Every message that recreates it, to `send(bytes, count)`.
	template <class F> void replay(F send) const
	{
		for (unsigned ch = 0; ch < 16; ch ++)
		{
			const uint8_t b[3] = { uint8_t(0xE0 | ch), uint8_t(bend[ch] & 127), uint8_t(bend[ch] >> 7) };
			if (bend[ch] != 0x2000) send(b, 3);
			const uint8_t w[3] = { uint8_t(0xB0 | ch), 1, modWheel[ch] };
			if (modWheel[ch] != 0) send(w, 3);
			const uint8_t s[3] = { uint8_t(0xB0 | ch), 64, sustain[ch] };
			if (sustain[ch] != 0) send(s, 3);
			for (unsigned k = 0; k < 128; k ++)
				if (velocity[ch][k] != 0)
				{
					const uint8_t on[3] = { uint8_t(0x90 | ch), uint8_t(k), velocity[ch][k] };
					send(on, 3);
				}
		}
	}
};

} // anonymous namespace


class AxePlugin : public Plugin
{
public:
	AxePlugin()
		: Plugin(kParamCount, 0, kStateCount)
	{
		for (auto &s : m_shown) s.store(0);
		m_nvram.assign(alesias::AX80Core::kNvramBytes, 0);
		m_hostRate = getSampleRate() > 0.0 ? getSampleRate() : 48000.0;
		m_bootRate.store(m_hostRate);
		m_publishPeriod = uint32_t(m_hostRate / kPanelRefreshHz);
		m_worker = std::thread([this] { workerLoop(); });
		requestBoot(false);         // the host's rate and a saved session may follow at once
		m_midi.start();
	}

	~AxePlugin() override
	{
		{
			std::lock_guard<std::mutex> lock(m_workLock);
			m_quit = true;
		}
		m_workCv.notify_all();
		if (m_worker.joinable())
			m_worker.join();
	}

protected:
	const char *getLabel() const override { return "AcaciasAxe"; }
	const char *getMaker() const override { return "LOGAN Interplanetary"; }
	const char *getLicense() const override { return "GPL-3.0-or-later"; }
	const char *getHomePage() const override { return "https://github.com/Helge666/logan-interplanetary/tree/main/instruments/acacias-axe"; }
	uint32_t getVersion() const override { return d_version(0, 1, 0); }
	int64_t getUniqueId() const override { return d_cconst('L', 'A', 'x', '8'); }
	const char *getDescription() const override
	{
		return "An emulation of the Akai AX-80: its own firmware on an emulated uPD7811, and a "
		       "model of its analog voices. Requires the user's own ROM images.";
	}

	// ---- parameters ------------------------------------------------------------------

	void initParameter(uint32_t index, Parameter &p) override
	{
		if (const PotInfo *pot = potFor(index))
		{
			p.hints = kParameterIsAutomatable;
			p.name = pot->name;
			p.symbol = pot->symbol;
			p.unit = pot->unit;
			p.ranges.def = pot->def;
			p.ranges.min = pot->min;
			p.ranges.max = pot->max;
			return;
		}
		if (index == kParamWheelOsc || index == kParamWheelVcf)
		{
			// The unit's two keys under the wheels: where the mod wheel goes.
			p.hints = kParameterIsAutomatable | kParameterIsBoolean | kParameterIsInteger;
			p.name = index == kParamWheelOsc ? "Mod wheel to OSC" : "Mod wheel to VCF";
			p.symbol = index == kParamWheelOsc ? "wheel_osc" : "wheel_vcf";
			p.ranges.def = index == kParamWheelOsc ? 1.0f : 0.0f;
			p.ranges.min = 0.0f;
			p.ranges.max = 1.0f;
			return;
		}
		if (index == kParamDual)
		{
			// Not on the unit: a second AX-80 of its own on the right channel.
			p.hints = kParameterIsAutomatable | kParameterIsBoolean | kParameterIsInteger;
			p.name = "Dual";
			p.symbol = "dual";
			p.ranges.def = 0.0f;
			p.ranges.min = 0.0f;
			p.ranges.max = 1.0f;
			return;
		}
		const ProgParam &pp = kProg[index - kParamProgFirst];
		p.hints = kParameterIsAutomatable | kParameterIsInteger;
		p.name = pp.name;
		p.shortName = pp.label;
		p.symbol = pp.symbol;
		p.ranges.def = 0.0f;
		p.ranges.min = 0.0f;
		p.ranges.max = float(pp.max);
		if (pp.positions != nullptr)
		{
			const uint32_t n = uint32_t(pp.max) + 1;
			ParameterEnumerationValue *const v = new ParameterEnumerationValue[n];
			for (uint32_t i = 0; i < n; i ++)
			{
				v[i].label = pp.positions[i];
				v[i].value = float(i);
			}
			p.enumValues.count = n;
			p.enumValues.restrictedMode = true;
			p.enumValues.values = v;
		}
	}

	float getParameterValue(uint32_t index) const override
	{
		if (index == kParamVolume)
			return m_volumeDb;
		if (index == kParamDual)
			return m_dual.load() ? 1.0f : 0.0f;
		if (index == kParamTune)
			return m_tuneCents.load();
		if (index == kParamBend)
			return m_bendRange.load();
		if (index == kParamWheelOsc)
			return m_wheelOsc.load() ? 1.0f : 0.0f;
		if (index == kParamWheelVcf)
			return m_wheelVcf.load() ? 1.0f : 0.0f;
		if (index == kParamMod)
			return m_modRange.load();
		if (index >= kParamProgFirst && index < kParamProgEnd)
			return float(m_shown[index - kParamProgFirst].load());
		return 0.0f;
	}

	void setParameterValue(uint32_t index, float value) override
	{
		if (index == kParamVolume)
		{
			m_volumeDb = value;
			m_gainTarget = std::pow(10.0f, value / 20.0f);
			return;
		}
		if (index == kParamTune)
		{
			m_tuneCents.store(std::clamp(value, -50.0f, 50.0f));
			return;
		}
		if (index == kParamBend)
		{
			m_bendRange.store(std::clamp(value, 0.0f, 12.0f));
			return;
		}
		if (index == kParamWheelOsc || index == kParamWheelVcf)
		{
			(index == kParamWheelOsc ? m_wheelOsc : m_wheelVcf).store(value > 0.5f);
			return;
		}
		if (index == kParamMod)
		{
			m_modRange.store(std::clamp(value, 0.0f, 100.0f));
			return;
		}
		if (index == kParamDual)
		{
			const bool on = value > 0.5f;
			if (m_dual.exchange(on) != on)
			{
				{
					std::lock_guard<std::mutex> lock(m_workLock);
					m_dualChanged = true;
				}
				m_workCv.notify_all();
			}
			return;
		}
		if (index < kParamProgFirst || index >= kParamProgEnd)
			return;
		// While the machine boots, the session's edit buffer is the truth (a host that hands
		// back every parameter then would only repeat it).
		if (!m_running.load())
			return;
		const unsigned p = index - kParamProgFirst;
		const int v = std::clamp(int(std::lround(value)), 0, int(kProg[p].max));
		if (v == m_shown[p].load() && !(m_editor.dirty() >> p & 1))
			return;
		m_editor.want(p, uint8_t(v));
		m_editor2.want(p, uint8_t(v));
		m_shown[p].store(uint8_t(v));
	}

	// ---- state ---------------------------------------------------------------------------

	void initState(uint32_t index, State &state) override
	{
		state.defaultValue = "";
		switch (index)
		{
		case kStatePanel:     state.key = "panel";     state.label = "Panel";          state.hints = kStateIsOnlyForUI; break;
		case kStateStatus:    state.key = "status";    state.label = "Status";         state.hints = kStateIsOnlyForUI; break;
		case kStateNvram:     state.key = "nvram";     state.label = "Battery RAM";    state.hints = 0; break;
		case kStateSession:   state.key = "session";   state.label = "Edit buffer";    state.hints = 0; break;
		case kStateProgram:   state.key = "program";   state.label = "Program";        state.hints = kStateIsOnlyForDSP; break;
		case kStateWrite:     state.key = "write";     state.label = "Write program";  state.hints = kStateIsOnlyForDSP; break;
		case kStateUiSize:    state.key = "uisize";    state.label = "Panel size";     state.hints = 0; break;
		case kStateRomFile:   state.key = "romfile";   state.label = "ROM image file"; state.hints = kStateIsOnlyForDSP; break;
		case kStateMidiIn:    state.key = "midiin";    state.label = "MIDI IN port";   state.hints = kStateIsOnlyForDSP; break;
		case kStateMidiPorts: state.key = "midiports"; state.label = "MIDI IN ports";  state.hints = kStateIsOnlyForUI; break;
		case kStateBank:      state.key = "bank";      state.label = "Bank file";      state.hints = kStateIsOnlyForDSP; break;
		case kStateNames:     state.key = "names";     state.label = "Program names";  state.hints = 0; break;
		case kStateTape:      state.key = "tape";      state.label = "Tape";           state.hints = kStateIsOnlyForDSP; break;
		}
	}

	String getState(const char *key) const override
	{
		if (std::strcmp(key, "status") == 0)
		{
			std::lock_guard<std::mutex> lock(m_statusLock);
			return String(m_status.c_str());
		}
		if (std::strcmp(key, "nvram") == 0)
		{
			std::lock_guard<std::mutex> lock(m_nvramLock);
			if (!m_haveNvram)
				return String();
			std::string hex(m_nvram.size() * 2, '\0');
			encodeHex(m_nvram.data(), m_nvram.size(), hex.data());
			return String(hex.c_str());
		}
		if (std::strcmp(key, "session") == 0)
		{
			if (!m_haveSession.load())
				return String();
			uint8_t b[kNumProgParams];
			for (unsigned p = 0; p < kNumProgParams; p ++)
				b[p] = m_shown[p].load();
			char hex[kNumProgParams * 2 + 1];
			encodeHex(b, kNumProgParams, hex);
			char out[sizeof(hex) + 8];
			std::snprintf(out, sizeof(out), "%02x %s", unsigned(m_program.load()), hex);
			return String(out);
		}
		if (std::strcmp(key, "uisize") == 0)
		{
			std::lock_guard<std::mutex> lock(m_uiSizeLock);
			return String(m_uiSize.c_str());
		}
		if (std::strcmp(key, "midiports") == 0)
			return String(m_midi.portsText().c_str());
		if (std::strcmp(key, "names") == 0)
		{
			std::lock_guard<std::mutex> lock(m_namesLock);
			return String(m_namesText.c_str());
		}
		return String();
	}

	void setState(const char *key, const char *value) override
	{
		if (value == nullptr)
			return;
		if (std::strcmp(key, "nvram") == 0)
		{
			std::vector<uint8_t> nv(alesias::AX80Core::kNvramBytes);
			if (!decodeHex(value, nv.data(), nv.size()))
				return;
			{
				std::lock_guard<std::mutex> lock(m_nvramLock);
				m_nvram = nv;
				m_haveNvram = true;
			}
			// The session's programs replace the default bank's; their names come with the
			// session (none from a session saved before names existed).
			if (m_namesFromDefault.exchange(false))
				setNames(std::array<std::string, kNumUserPrograms> {}, true);
			requestBoot(false);
			return;
		}
		if (std::strcmp(key, "names") == 0)
		{
			std::array<std::string, kNumUserPrograms> n;
			decodeNames(value, n.data());
			m_namesFromDefault.store(false);
			setNames(n, false);                 // from the UI or the session: no echo
			return;
		}
		if (std::strcmp(key, "session") == 0)
		{
			unsigned prog = 0;
			char hex[kNumProgParams * 2 + 2] = {};
			Session s;
			if (std::sscanf(value, "%x %91s", &prog, hex) != 2 || prog >= kNumPrograms
				|| !decodeHex(hex, s.values.data(), kNumProgParams))
				return;
			s.program = uint8_t(prog);
			s.valid = true;
			{
				std::lock_guard<std::mutex> lock(m_workLock);
				m_session = s;
			}
			requestBoot(false);
			return;
		}
		if (std::strcmp(key, "program") == 0)
		{
			unsigned seq = 0, n = 0;
			if (std::sscanf(value, "%u %u", &seq, &n) == 2 && n < kNumPrograms)
				m_programRequest.store(int(n));
			return;
		}
		if (std::strcmp(key, "write") == 0)
		{
			unsigned seq = 0, n = 0;
			if (std::sscanf(value, "%u %u", &seq, &n) == 2 && n >= kFirstUserProgram && n < kNumPrograms)
			{
				// The written program takes the name of the one it came from (a factory
				// program's too); the user renames it in the display.
				const unsigned from = m_program.load();
				if (from != n)
				{
					std::array<std::string, kNumUserPrograms> names;
					{
						std::lock_guard<std::mutex> lock(m_namesLock);
						names = m_names;
					}
					char f[24];
					factoryName(from, f);
					names[n - kFirstUserProgram] = from < kFirstUserProgram ? std::string(f)
						: from < kNumPrograms ? names[from - kFirstUserProgram] : std::string();
					setNames(names, true);
				}
				m_writeRequest.store(int(n));
			}
			return;
		}
		if (std::strcmp(key, "uisize") == 0)
		{
			std::lock_guard<std::mutex> lock(m_uiSizeLock);
			m_uiSize = value;
			return;
		}
		if (std::strcmp(key, "romfile") == 0)
		{
			unsigned seq = 0;
			int used = 0;
			if (std::sscanf(value, "%u %n", &seq, &used) >= 1 && used > 0 && value[used] != '\0')
				requestRomFile(value + used);
			return;
		}
		if (std::strcmp(key, "midiin") == 0)
		{
			m_midi.setState(value);
			return;
		}
		if (std::strcmp(key, "tape") == 0)
		{
			unsigned seq = 0;
			int used = 0;
			char verb[8] = {};
			if (!m_activated || std::sscanf(value, "%u %7s%n", &seq, verb, &used) < 2)
				return;
			if (std::strcmp(verb, "stop") == 0)
			{
				m_tapeStop.store(true);
				return;
			}
			std::string path = value + used;
			path.erase(0, std::min(path.size(), path.find_first_not_of(' ')));
			if (path.empty() || (std::strcmp(verb, "load") != 0 && std::strcmp(verb, "verify") != 0
				&& std::strcmp(verb, "save") != 0))
				return;
			if (m_tapeBusy.load())
			{
				setStatus("The tape is still running: stop it first (TAPE, Stop).");
				return;
			}
			{
				std::lock_guard<std::mutex> lock(m_workLock);
				m_tapeVerb = verb;
				m_tapePath = path;
			}
			m_workCv.notify_all();
			return;
		}
		if (std::strcmp(key, "bank") == 0)
		{
			// As with the ROMs: only the instance that plays reads and writes files.
			unsigned seq = 0;
			int used = 0;
			char verb[8] = {};
			if (!m_activated || std::sscanf(value, "%u %7s%n", &seq, verb, &used) < 2)
				return;
			std::string path = value + used;
			path.erase(0, std::min(path.size(), path.find_first_not_of(' ')));
			const bool ok = std::strcmp(verb, "default") == 0
				|| ((std::strcmp(verb, "load") == 0 || std::strcmp(verb, "save") == 0) && !path.empty());
			if (!ok)
				return;
			{
				std::lock_guard<std::mutex> lock(m_workLock);
				m_bankVerb = verb;
				m_bankPath = path;
			}
			m_workCv.notify_all();
			return;
		}
	}

	// ---- audio ---------------------------------------------------------------------------

	void sampleRateChanged(double newRate) override
	{
		m_hostRate = newRate > 0.0 ? newRate : 48000.0;
		m_bootRate.store(m_hostRate);
		m_publishPeriod = uint32_t(m_hostRate / kPanelRefreshHz);
		requestBoot(false);
	}

	void activate() override
	{
		m_activated = true;
		m_gain = m_gainTarget;
	}

	void deactivate() override { m_activated = false; }

	void run(const float **, float **outputs, uint32_t frames,
	         const MidiEvent *midiEvents, uint32_t midiEventCount) override
	{
		float *const outL = outputs[0];
		float *const outR = outputs[1];
		flushStateToUi();

		// The worker swaps machines under this lock.  Never wait for it here.
		std::unique_lock<std::mutex> lock(m_machineLock, std::try_to_lock);
		Machine *const m = lock.owns_lock() ? m_machine.get() : nullptr;
		if (m == nullptr || m->rate != m_hostRate)
		{
			std::memset(outL, 0, sizeof(float) * frames);
			std::memset(outR, 0, sizeof(float) * frames);
			m_midi.drop();
			m_dualMix = 0.0f;
			publishPanel(nullptr, frames);
			return;
		}
		// DUAL: a second unit, on the right channel.
		Machine *const m2 = m_unit2 && m_unit2->rate == m_hostRate ? m_unit2.get() : nullptr;
		if (m2 != nullptr && m_unit2Fresh)
		{
			m_unit2Fresh = false;
			joinUnit2(*m, *m2);
		}

		// MIDI goes to the unit's MIDI IN at its time in the block; the firmware reads it
		// from its serial port byte by byte, as from a cable.  SysEx (the stock firmware
		// ignores it) and real-time bytes stay out: they would only hold up the line.
		const double t0 = m->now();
		const double t20 = m2 != nullptr ? m2->now() : 0.0;
		const uint32_t own = m_midi.collect(frames, m_hostRate);
		for (uint32_t i = 0, o = 0; i < midiEventCount || o < own; )
		{
			uint32_t frame, size;
			const uint8_t *data;
			if (o < own && (i >= midiEventCount || m_midi.event(o).frame < midiEvents[i].frame))
			{
				const ostrich::StandaloneMidi::Event e = m_midi.event(o ++);
				frame = e.frame;
				size = e.size;
				data = e.data;
			}
			else
			{
				const MidiEvent &ev = midiEvents[i ++];
				frame = ev.frame;
				size = ev.size;
				data = ev.size > MidiEvent::kDataSize ? ev.dataExt : ev.data;
			}
			if (size == 0 || data == nullptr || data[0] >= 0xF0)
				continue;
			// DPF's CLAP wrapper hands every message over as 3 bytes; the firmware would take
			// the third byte of a program change or channel pressure as one more, by running
			// status (a program change to n, then to 0).
			uint8_t msg[3];
			if (data[0] >= 0x80)
			{
				size = std::min<uint32_t>(size, (data[0] & 0xF0) == 0xC0 || (data[0] & 0xF0) == 0xD0 ? 2 : 3);
				// A data byte of 0x80 or more would be a status byte to the firmware.  DPF's
				// VST3 wrapper makes one of a pitch bend at its very top (normalized 1.0 gives
				// 16384: 00 80); that is the top, 7F 7F.
				std::memcpy(msg, data, size);
				if ((msg[0] & 0xF0) == 0xE0 && size == 3 && msg[2] > 0x7F)
					msg[1] = msg[2] = 0x7F;
				for (uint32_t b = 1; b < size; b ++)
					msg[b] &= 0x7F;
				data = msg;
			}
			const double t = t0 + double(frame) / m_hostRate;
			for (uint32_t b = 0; b < size; b ++)
				m->core.midi_in(t, data[b]);
			if (m2 != nullptr)
				for (uint32_t b = 0; b < size; b ++)
					m2->core.midi_in(t20 + double(frame) / m_hostRate, data[b]);
			m_held.see(data, size);
			m_midiSeen = true;
		}

		if (const int n = m_programRequest.exchange(-1); n >= 0)
		{
			m_editor.forget();
			m_editor2.forget();
			selectProgram(*m, unsigned(n));
			if (m2 != nullptr)
				selectProgram(*m2, unsigned(n));
		}
		if (const int n = m_writeRequest.exchange(-1); n >= 0)
			writeProgram(*m, m2, unsigned(n));
		if (m_bankPending.load())
			applyBank(*m, m2);

		// TUNE: with DUAL, the first unit a little flat and the second a little sharp.
		const float tune = m_tuneCents.load();
		const bool detune = m2 != nullptr && m_dual.load();
		m->core.set_analog(kAnTune, tuneReading(tune - (detune ? kDualDetuneCents : 0.0f)));
		if (m2 != nullptr)
			m2->core.set_analog(kAnTune, tuneReading(tune + kDualDetuneCents));
		for (Machine *u : { m, m2 })
			if (u != nullptr)
			{
				u->core.set_analog(kAnBendWidth, bendReading(m_bendRange.load()));
				u->core.set_analog(kAnModWidth, modReading(m_modRange.load()));
				syncWheel(*u);
			}

		for (uint32_t done = 0; done < frames; )
		{
			const uint32_t n = std::min<uint32_t>(frames - done, kSlice);
			m_editor.tick(*m);
			m->run(outL + done, n);
			if (m2 != nullptr)
			{
				m_editor2.tick(*m2);
				m2->run(outR + done, n);
			}
			done += n;
		}
		// The right channel fades from the first unit to the second and back (0.1 s).
		const float mixTo = m2 != nullptr && m_dual.load() ? 1.0f : 0.0f;
		const float mixStep = float(10.0 / m_hostRate);
		for (uint32_t i = 0; i < frames; i ++)
		{
			m_gain += (m_gainTarget - m_gain) * 0.001f;
			if (m_dualMix != mixTo)
				m_dualMix = mixTo > m_dualMix ? std::min(mixTo, m_dualMix + mixStep) : std::max(mixTo, m_dualMix - mixStep);
			const float l = outL[i], r = m2 != nullptr ? outR[i] : l;
			outL[i] = l * m_gain;
			outR[i] = (l + (r - l) * m_dualMix) * m_gain;
		}

		readBack(*m, frames);
		publishPanel(m, frames);
	}

private:
	static constexpr double kPanelRefreshHz = 30.0;
	static constexpr uint32_t kSlice = 256;         // voice event queue: see ax80_voice.h
	static constexpr double kBootSeconds = 0.6;     // power-on until it listens to MIDI
	static constexpr double kNvramSnapshotSeconds = 0.5;

	struct Session
	{
		bool valid = false;
		uint8_t program = 0;
		std::array<uint8_t, kNumProgParams> values {};
	};

	// ---- programs ----------------------------------------------------------------------

	/// A program change on the unit's MIDI IN (channel 1): the firmware loads it as from a
	/// cable, and leaves edit mode.
	static void selectProgram(Machine &m, unsigned n)
	{
		m.core.midi_in(m.now(), 0xC0);
		m.core.midi_in(m.now(), uint8_t(n));
	}

	/// The edit buffer into user program n (what WRITE does on the unit), then that program
	/// selected, so that the firmware's number is n.
	/// The second unit (DUAL) gets the first one's edit buffer: both store the same sound.
	void writeProgram(Machine &m, Machine *m2, unsigned n)
	{
		const uint16_t to = programAddress(n);
		for (Machine *u : { &m, m2 })
			if (u != nullptr)
			{
				for (unsigned p = 0; p < kNumProgParams; p ++)
					u->poke(uint16_t(to + p), m.peek(uint16_t(kEditBuffer + p)));
				selectProgram(*u, n);
			}
		m_editor.forget();
		m_editor2.forget();
		m_snapshotAccum = uint32_t(kNvramSnapshotSeconds * m_hostRate);    // save it soon
	}

	/// A loaded bank file into the battery RAM (of both units, with DUAL).  A user program
	/// being played is loaded again, so that what sounds is what the file holds.
	void applyBank(Machine &m, Machine *m2)
	{
		std::unique_lock<std::mutex> lock(m_bankLock, std::try_to_lock);
		if (!lock.owns_lock())
			return;                             // the worker is filling it: next block
		const uint16_t to = programAddress(kFirstUserProgram);
		size_t n = size_t(m_bankCount) * kNumProgParams;
		if (m_bankIn.size() > kBankBytes)
			n = m_bankIn.size();                // a tape's: one byte more
		const uint8_t current = m.peek(kVvProgram);
		const bool reload = current >= kFirstUserProgram && current < kFirstUserProgram + m_bankCount;
		for (Machine *u : { &m, m2 })
			if (u != nullptr)
			{
				for (size_t i = 0; i < n; i ++)
					u->poke(uint16_t(to + i), m_bankIn[i]);
				if (reload)
					selectProgram(*u, current);
			}
		m_bankPending.store(false);
		if (reload)
		{
			m_editor.forget();
			m_editor2.forget();
		}
		m_snapshotAccum = uint32_t(kNvramSnapshotSeconds * m_hostRate);    // save it soon
	}

	/// A second unit that has just come up (DUAL) takes over what the first one has now:
	/// banks A and B, the program and its edits, the keys held.  It booted from a snapshot
	/// that may be some time old.
	void joinUnit2(Machine &m, Machine &m2)
	{
		const uint16_t to = programAddress(kFirstUserProgram);
		for (size_t i = 0; i < kBankBytes; i ++)
			m2.poke(uint16_t(to + i), m.peek(uint16_t(to + i)));
		m_editor2.restart();
		const uint8_t program = m.peek(kVvProgram);
		if (m2.peek(kVvProgram) != program)
		{
			selectProgram(m2, program);
			m_editor2.holdOff(m2.now() + 0.1);
		}
		// The first unit's edit buffer, or what its editor is still bringing there (m_shown
		// is not filled yet right after a boot).
		const uint64_t dirty = m_editor.dirty();
		for (unsigned p = 0; p < kNumProgParams; p ++)
			m_editor2.want(p, dirty >> p & 1 ? m_editor.wanted(p) : m.peek(uint16_t(kEditBuffer + p)));
		m_held.replay([&m2](const uint8_t *d, uint32_t n) {
			for (uint32_t b = 0; b < n; b ++)
				m2.core.midi_in(m2.now(), d[b]);
		});
	}

	/// M.WHEEL OSC and VCF as the host has them.  On the unit two keys toggle VV:0A's bits
	/// (0x448D, 0x44CC; key codes 0x22 and 0x24); after power-on both are off.  Set here
	/// directly, as a key would (it also clears the wheel's share when it goes off), so
	/// that tape or edit mode cannot swallow it.
	void syncWheel(Machine &u)
	{
		const uint8_t now = u.peek(kVvWheel);
		const uint8_t want = uint8_t((now & 0x3F) | (m_wheelOsc.load() ? 0x80 : 0) | (m_wheelVcf.load() ? 0x40 : 0));
		if (now == want)
			return;
		u.poke(kVvWheel, want);
		if (!(want & 0x80))
			u.poke(kVvWheelOsc, 0);
		if (!(want & 0x40))
			u.poke(kVvWheelVcf, 0);
	}

	/// What the firmware now has: the panel's values, the session, the battery RAM.
	void readBack(Machine &m, uint32_t frames)
	{
		const uint64_t dirty = m_editor.dirty();
		for (unsigned p = 0; p < kNumProgParams; p ++)
			m_shown[p].store(dirty >> p & 1 ? m_editor.wanted(p) : m.peek(uint16_t(kEditBuffer + p)));
		m_program.store(m.peek(kVvProgram));
		m_haveSession.store(true);

		m_snapshotAccum += frames;
		if (m_snapshotAccum >= uint32_t(kNvramSnapshotSeconds * m_hostRate))
		{
			std::unique_lock<std::mutex> lock(m_nvramLock, std::try_to_lock);
			if (lock.owns_lock())
			{
				m.core.saveNvram(m_nvram.data());
				m_haveNvram = true;
				m_snapshotAccum = 0;
			}
		}
	}

	// ---- the panel ---------------------------------------------------------------------

	void flushStateToUi()
	{
		if (m_namesPending.load())
		{
			std::unique_lock<std::mutex> nl(m_namesLock, std::try_to_lock);
			if (nl.owns_lock() && m_namesPending.exchange(false))
				updateStateValue("names", m_namesText.c_str());
		}
		if (!m_statusPending.load() && !m_midi.portsPending())
			return;
		std::unique_lock<std::mutex> sl(m_statusLock, std::try_to_lock);
		if (!sl.owns_lock())
			return;
		if (m_statusPending.exchange(false))
			updateStateValue("status", m_status.c_str());
		m_midi.takePorts([this](const char *t) { updateStateValue("midiports", t); });
	}

	/// New names (never on the audio thread); `tellUi`: they did not come from the panel.
	void setNames(const std::array<std::string, kNumUserPrograms> &names, bool tellUi)
	{
		std::lock_guard<std::mutex> lock(m_namesLock);
		m_names = names;
		m_namesText = encodeNames(m_names.data());
		if (tellUi)
			m_namesPending.store(true);
	}

	void publishPanel(Machine *m, uint32_t frames)
	{
		m_publishAccum += frames;
		if (m_publishAccum < m_publishPeriod)
			return;
		m_publishAccum = 0;

		PanelBlob blob {};
		if (m != nullptr)
		{
			for (unsigned p = 0; p < kNumProgParams; p ++)
				blob.values[p] = m_shown[p].load();
			blob.program = m_program.load();
			blob.flags = 1;
			if (m_midiSeen)
				blob.flags |= 2;
			m_midiSeen = false;
			const uint16_t from = programAddress(blob.program < kNumPrograms ? blob.program : 0);
			for (unsigned p = 0; p < kNumProgParams; p ++)
				if (m->peek(uint16_t(from + p)) != blob.values[p])
					blob.flags |= 4;
			if (m_editor.dirty())
				blob.flags |= 8;
			// A tape job runs on a second unit (tapeJob): its display, while it lasts.
			blob.tapeJob = m_tapeShowJob.load();
			if (blob.tapeJob != kTapeNone)
			{
				blob.flags |= 16;
				const uint32_t led = m_tapeLed.load();
				for (int i = 0; i < 4; i ++)
					blob.led[i] = uint8_t(led >> (8 * i));
				blob.tapeProgress = m_tapeProgress.load();
				if (m_tapeRewinding.load())
					blob.flags |= 32;
			}
		}
		else if (m_running.load())
			blob = m_lastBlob;              // the worker holds the machine for a moment
		// Sent when it changed, and once a second regardless: the queue to the UI drops a
		// push when it is full.
		if (std::memcmp(&blob, &m_lastBlob, sizeof(blob)) != 0 || ++ m_publishesSame >= kPanelRefreshHz)
		{
			encodeHex(reinterpret_cast<const uint8_t *>(&blob), sizeof(blob), m_blobHex);
			if (updateStateValue("panel", m_blobHex))
			{
				m_lastBlob = blob;
				m_publishesSame = 0;
			}
		}
	}

	void setStatus(const std::string &s)
	{
		{
			std::lock_guard<std::mutex> lock(m_statusLock);
			m_status = s;
			m_statusPending.store(true);
		}
		d_stdout("Acacia's Axe: %s", s.c_str());
	}

	// ---- booting, on the worker thread -----------------------------------------------

	/// States arrive one by one (battery RAM, edit buffer, sample rate): the worker waits a
	/// moment for the rest before it boots, so a restored session boots once.
	void requestBoot(bool now)
	{
		{
			std::lock_guard<std::mutex> lock(m_workLock);
			m_bootAt = std::chrono::steady_clock::now() + std::chrono::milliseconds(now ? 0 : 50);
			m_bootWanted = true;
		}
		m_workCv.notify_all();
	}

	void workerLoop()
	{
		std::unique_lock<std::mutex> lock(m_workLock);
		for (;;)
		{
			m_workCv.wait(lock, [this] {
				return m_quit || m_bootWanted || m_dualChanged || !m_romFile.empty() || !m_bankVerb.empty()
					|| !m_tapeVerb.empty();
			});
			if (m_quit)
				return;
			if (m_dualChanged)
			{
				m_dualChanged = false;
				lock.unlock();
				updateUnit2();
				lock.lock();
				continue;
			}
			if (!m_tapeVerb.empty())
			{
				const std::string verb = m_tapeVerb, path = m_tapePath;
				m_tapeVerb.clear();
				lock.unlock();
				tapeJob(verb, upath(path));
				lock.lock();
				continue;
			}
			if (!m_bankVerb.empty())
			{
				const std::string verb = m_bankVerb, path = m_bankPath;
				m_bankVerb.clear();
				lock.unlock();
				if (verb == "load")
					loadBank(upath(path));
				else
					saveBank(verb == "save" ? upath(path) : defaultBankFile(), verb != "save");
				lock.lock();
				continue;
			}
			if (!m_romFile.empty())
			{
				const fs::path picked = upath(m_romFile);
				m_romFile.clear();
				lock.unlock();
				installRoms(picked);
				lock.lock();
				continue;
			}
			if (std::chrono::steady_clock::now() < m_bootAt)
			{
				m_workCv.wait_until(lock, m_bootAt);
				continue;
			}
			m_bootWanted = false;
			const Session session = m_session;
			lock.unlock();
			boot(session);
			lock.lock();
		}
	}

	void boot(const Session &session)
	{
		RomScan r;
		for (const fs::path &dir : romDirs())
			r.scan(dir);
		if (!r.complete())
		{
			std::string dirs;
			for (const fs::path &d : romDirs())
				dirs += (dirs.empty() ? "" : "  |  ") + pstr(d);
			setStatus("Missing " + r.missing() + ". Put MAME's ax80.zip (or the images) into: " + dirs);
			return;
		}
		const int prog = r.program();

		const auto &mask = r.found[0].data;
		const auto &program = r.found[size_t(prog)].data;
		m_romMask = mask;               // for a tape job's unit, and DUAL's
		m_romProgram = program;
		std::vector<uint8_t> nvram;
		std::string banksFrom;
		{
			// No session's battery RAM: a new instance.  It starts with the banks the user
			// made the default, if any.
			std::lock_guard<std::mutex> lock(m_nvramLock);
			if (!m_haveNvram)
			{
				const fs::path f = defaultBankFile();
				std::error_code ec;
				unsigned count = 0;
				std::string why;
				std::array<std::string, kNumUserPrograms> names;
				if (!f.empty() && fs::is_regular_file(f, ec)
					&& decodeBank(readFile(f), m_nvram.data(), names.data(), count, why))
				{
					m_haveNvram = true;
					banksFrom = "  |  Banks from " + pstr(f);
					setNames(names, true);
					m_namesFromDefault.store(true);
				}
			}
			if (m_haveNvram)
				nvram = m_nvram;
		}
		const double rate = m_bootRate.load();
		const bool dual = m_dual.load();
		const float tune = m_tuneCents.load();
		auto m = startUnit(mask, program, nvram, rate, session, alesias::Tuning(), 0.0,
		                   tune - (dual ? kDualDetuneCents : 0.0f));
		std::unique_ptr<Machine> m2;
		if (dual)
		{
			const SecondUnit u = secondUnit();
			m2 = startUnit(mask, program, nvram, rate, session, u.tuning, u.extraSeconds, tune + kDualDetuneCents);
		}

		{
			std::lock_guard<std::mutex> lock(m_machineLock);
			std::swap(m_machine, m);
			std::swap(m_unit2, m2);
			m_unit2Fresh = m_unit2 != nullptr;
			m_editor.forget();
			m_editor2.forget();
			m_running.store(true);
		}
		m.reset();                              // the old machines, outside the lock
		m2.reset();
		setStatus(std::string("AX-80 ") + kKnown[prog].what + " running.  ROMs from " + pstr(r.where) + banksFrom);
	}

	/// One unit, powered on and run flat out in emulated time until it listens to MIDI;
	/// then the session's program and its edits, so that the host's first notes meet the
	/// sound that was saved.  `tuning` and `extraSeconds` (switched on that much earlier)
	/// make DUAL's second unit a unit of its own.
	std::unique_ptr<Machine> startUnit(const std::vector<uint8_t> &mask, const std::vector<uint8_t> &program,
		const std::vector<uint8_t> &nvram, double rate, const Session &session,
		const alesias::Tuning &tuning, double extraSeconds, float cents)
	{
		auto m = std::make_unique<Machine>();
		m->rate = rate;
		m->core.set_analog(kAnTune, tuneReading(cents));
		m->core.set_analog(kAnBendWidth, bendReading(m_bendRange.load()));
		m->core.set_analog(kAnModWidth, modReading(m_modRange.load()));
		m->core.set_analog(kAnModWheel, 0xFF);   // the lever at rest: only MIDI's wheel
		m->core.loadMaskRom(mask.data(), mask.size());
		m->core.loadProgramRom(program.data(), program.size());
		if (!nvram.empty())
			m->core.loadNvram(nvram.data(), nvram.size());
		m->voices = std::make_unique<alesias::AX80Voices>(rate, tuning);
		alesias::AX80Voices *const v = m->voices.get();
		m->core.set_event_sink([v](const alesias::Event &e) {
			if (e.kind != alesias::Event::TAPE_OUT)
				v->event(e);
		});
		m->core.power_on();

		std::vector<float> scratch(kSlice);
		Editor editor;
		auto runFor = [&](double seconds, bool edit) {
			const double end = m->now() + seconds;
			while (m->now() < end)
			{
				if (edit)
					editor.tick(*m);
				m->run(scratch.data(), kSlice);
			}
		};
		runFor(kBootSeconds + extraSeconds, false);
		if (session.valid)
		{
			selectProgram(*m, session.program);
			runFor(0.1, false);
			for (unsigned p = 0; p < kNumProgParams; p ++)
				if (session.values[p] <= kProg[p].max && m->peek(uint16_t(kEditBuffer + p)) != session.values[p])
					editor.want(p, session.values[p]);
			for (int i = 0; i < 400 && editor.dirty(); i ++)
				runFor(0.005, true);
		}
		return m;
	}

	// ---- DUAL: a second unit, on the worker thread -------------------------------------

	/// What makes the second unit another AX-80 and not a copy of the first: switched on at
	/// another moment (the firmware's LFOs, envelope ticks and CV refresh fall elsewhere
	/// against the notes, and with them the counters' phases), its master crystal a little
	/// off (+-15..60 ppm: the two drift slowly against each other), its own parts
	/// (Tuning::unitSeed).  New ones every time it is switched on, as with a real unit.
	struct SecondUnit { alesias::Tuning tuning; double extraSeconds; };

	SecondUnit secondUnit()
	{
		std::random_device rd;
		std::seed_seq seq { rd(), rd(), uint32_t(std::chrono::steady_clock::now().time_since_epoch().count()),
		                    uint32_t(reinterpret_cast<uintptr_t>(this)) };
		std::mt19937 g(seq);
		SecondUnit u;
		u.tuning.unitSeed = uint32_t(g()) | 1u;
		const double ppm = std::uniform_real_distribution<double>(15.0, 60.0)(g) * ((g() & 1) ? 1.0 : -1.0);
		u.tuning.masterClockHz *= 1.0 + ppm * 1e-6;
		u.extraSeconds = std::uniform_real_distribution<double>(0.0, 2.0)(g);
		d_stdout("Acacia's Axe: DUAL's second unit: %+.1f ppm, on %.3f s earlier, parts %08x",
		         ppm, u.extraSeconds, unsigned(u.tuning.unitSeed));
		return u;
	}

	/// DUAL switched: the second unit started from what the first one has, or dropped once
	/// the right channel has faded back to the first.
	void updateUnit2()
	{
		if (!m_dual.load())
		{
			std::this_thread::sleep_for(std::chrono::milliseconds(150));
			if (m_dual.load())
				return;
			std::unique_ptr<Machine> old;
			{
				std::lock_guard<std::mutex> lock(m_machineLock);
				old.swap(m_unit2);
			}
			if (old != nullptr)
				setStatus("DUAL off: the second unit is switched off.");
			return;
		}
		{
			std::lock_guard<std::mutex> lock(m_machineLock);
			if (m_unit2 != nullptr || m_machine == nullptr)
				return;                         // there, or the next boot makes it
		}
		if (!m_running.load() || m_romMask.empty())
			return;
		Session s;
		s.valid = m_haveSession.load();
		s.program = m_program.load();
		for (unsigned p = 0; p < kNumProgParams; p ++)
			s.values[p] = m_shown[p].load();
		std::vector<uint8_t> nvram;
		{
			std::lock_guard<std::mutex> lock(m_nvramLock);
			if (m_haveNvram)
				nvram = m_nvram;
		}
		const SecondUnit u = secondUnit();
		auto m2 = startUnit(m_romMask, m_romProgram, nvram, m_bootRate.load(), s, u.tuning, u.extraSeconds,
		                    m_tuneCents.load() + kDualDetuneCents);
		{
			std::lock_guard<std::mutex> lock(m_machineLock);
			if (m_dual.load() && m_unit2 == nullptr && m_machine != nullptr)
			{
				m_unit2.swap(m2);
				m_unit2Fresh = true;
			}
		}
		if (m2 == nullptr)
			setStatus("DUAL on: a second unit plays on the right channel.");
		m2.reset();     // switched off meanwhile, or a boot made one: outside the lock
	}

	// ---- bank files, on the worker thread ------------------------------------------------

	void loadBank(const fs::path &from)
	{
		std::error_code ec;
		const auto size = fs::file_size(from, ec);
		if (ec || size > 0x10000)
		{
			setStatus(pstr(from.filename()) + (ec ? ": cannot read it." : " is no bank file."));
			return;
		}
		std::vector<uint8_t> banks(kBankBytes);
		unsigned count = 0;
		std::string why;
		std::array<std::string, kNumUserPrograms> names;
		{
			std::lock_guard<std::mutex> lock(m_namesLock);
			names = m_names;
		}
		if (!decodeBank(readFile(from), banks.data(), names.data(), count, why))
		{
			setStatus(pstr(from.filename()) + " " + why + ".");
			return;
		}
		m_namesFromDefault.store(false);
		setNames(names, true);
		{
			std::lock_guard<std::mutex> lock(m_bankLock);
			m_bankIn = banks;
			m_bankCount = count;
			m_bankPending.store(true);
		}
		// Into the snapshot too: a session saved before the next one has the banks.
		{
			std::lock_guard<std::mutex> lock(m_nvramLock);
			std::memcpy(m_nvram.data(), banks.data(), size_t(count) * kNumProgParams);
		}
		char last[8];
		programName(kFirstUserProgram + count - 1, last);
		setStatus("Loaded A 1 to " + std::string(last) + " from " + pstr(from) + "."
			+ (m_running.load() ? "" : "  The unit takes them once it runs."));
	}

	void saveBank(const fs::path &to, bool asDefault)
	{
		if (to.empty())
		{
			setStatus("No settings folder for the default banks.");
			return;
		}
		std::vector<uint8_t> file;
		{
			std::lock_guard<std::mutex> lock(m_nvramLock);
			if (!m_haveNvram)
			{
				setStatus("Nothing to save yet: the unit has not run.");
				return;
			}
			std::lock_guard<std::mutex> nl(m_namesLock);
			file = encodeBank(m_nvram.data(), m_names.data());
		}
		std::error_code ec;
		fs::create_directories(to.parent_path(), ec);
		if (!writeFile(to, file))
		{
			setStatus("Could not write " + pstr(to) + ".");
			return;
		}
		setStatus(asDefault ? "New instances start with banks A and B as they are now (" + pstr(to) + ")."
		                    : "Saved banks A and B to " + pstr(to) + ".");
	}

	// ---- tape jobs, on the worker thread ---------------------------------------------------

	/// A tape job runs the unit's own cassette routines on a second unit (the core alone,
	/// no voices), set up with the playing unit's battery RAM and run flat out: a minute of
	/// tape takes a few seconds, and the playing unit plays on.  A load's programs then go to
	/// the playing unit as a loaded bank file's do.
	enum TapeResult : int { kTapeOk, kTapeFailed, kTapeTimeout, kTapeStopped, kTapeNoMode, kTapeQuit };

	void tapeJob(const std::string &verb, const fs::path &file)
	{
		const uint8_t job = verb == "load" ? kTapeLoad : verb == "verify" ? kTapeVerify : kTapeSave;
		const std::string name = pstr(file.filename());
		std::vector<uint8_t> nv(alesias::AX80Core::kNvramBytes, 0);
		{
			std::lock_guard<std::mutex> lock(m_nvramLock);
			if (!m_running.load() || !m_haveNvram || m_romMask.empty())
			{
				setStatus("The unit is not running yet.");
				return;
			}
			nv = m_nvram;
		}
		m_tapeBusy.store(true);
		m_tapeStop.store(false);

		std::vector<double> edges;
		double seconds = kTapeSaveSeconds;
		double dataAt = 0.0;                    // where the leader ends, on the tape
		if (job != kTapeSave)
		{
			// The display says "rewinding" from now until the tape's data begins.
			m_tapeProgress.store(0);
			m_tapeLed.store(0);
			m_tapeRewinding.store(true);
			m_tapeShowJob.store(job);
			auto fail = [&](const std::string &why) {
				setStatus(why);
				m_tapeShowJob.store(kTapeNone);
				m_tapeRewinding.store(false);
				m_tapeBusy.store(false);
			};
			std::error_code ec;
			const auto size = fs::file_size(file, ec);
			alesias::TapeAudio audio;
			std::string why = ec ? "cannot be read" : "is too large for a tape (over 1 GB)";
			if (ec || size > (uintmax_t(1) << 30) || !alesias::readWav(readFile(file, size_t(1) << 30), audio, why))
			{
				fail(name + " " + why + ".");
				return;
			}
			edges = alesias::tapeEdges(audio);
			seconds = std::max(1.0, double(audio.samples.size()) / audio.rate);
			if (edges.size() < 1000)
			{
				fail(name + " holds no tape signal.");
				return;
			}
			// The leader is short half-periods (about 260 us); the first long one (about
			// 510 us) after 32 short ones is the start bit of the sync byte.
			for (size_t i = 1, shortRun = 0; i < edges.size(); i ++)
			{
				const double half = edges[i] - edges[i - 1];
				if (half < 385e-6)
					shortRun ++;
				else if (half < 700e-6 && shortRun >= 32)
				{
					dataAt = edges[i - 1];
					break;
				}
				else
					shortRun = 0;
			}
		}

		alesias::AX80Core core;
		core.loadMaskRom(m_romMask.data(), m_romMask.size());
		core.loadProgramRom(m_romProgram.data(), m_romProgram.size());
		core.loadNvram(nv.data(), nv.size());
		std::vector<double> changes;
		if (job == kTapeSave)
			changes.reserve(kTapeMaxChanges);
		int level = 0;
		core.set_event_sink([&](const alesias::Event &e) {
			if (e.kind == alesias::Event::TAPE_OUT && int(e.value) != level)
			{
				level = int(e.value);
				changes.push_back(e.time);
			}
		});
		core.power_on();
		core.run_until(0.8);
		// The keys as a hand presses them: TAPE, the function (keys 30, 31, 32), the function
		// again.  No file number: a load takes the first file on the tape.
		const uint8_t key = job == kTapeSave ? 0x1D : job == kTapeVerify ? 0x1E : 0x1F;
		core.key_in(0.9, kKeyTape);
		core.key_in(1.0, key);
		core.key_in(1.1, key);
		const double start = 1.2;
		if (job != kTapeSave)
			core.tape_play(edges.data(), edges.size(), start);
		const double limit = start + seconds + (job == kTapeSave ? 60.0 : 3.0);

		m_tapeProgress.store(0);
		m_tapeLed.store(0);
		m_tapeShowJob.store(job);
		auto showLed = [&] {
			uint32_t led = 0;
			for (int i = 0; i < 4; i ++)
				led |= uint32_t(core.peek(0, uint16_t(kVvDisplay + i))) << (8 * i);
			m_tapeLed.store(led);
		};
		TapeResult result = kTapeTimeout;
		core.run_until(start);
		if (!(core.peek(0, kVvMode) & 0x10))
			result = kTapeNoMode;
		else
			for (unsigned n = 0; core.now() < limit; n ++)
			{
				core.run_until(core.now() + 0.02);
				showLed();
				m_tapeProgress.store(uint8_t(std::clamp((core.now() - start) / seconds * 100.0, 0.0, 100.0)));
				m_tapeRewinding.store(core.now() < start + dataAt);
				if (core.now() > start + 0.5 && core.peek(0, kVvTape) == 0)
				{
					static const uint8_t kEnd[4] = { 0x79, 0x54, 0x5E, 0x00 }, kGood[4] = { 0x6F, 0x5C, 0x5C, 0x5E };
					uint8_t led[4];
					for (int i = 0; i < 4; i ++)
						led[i] = uint8_t(core.peek(0, uint16_t(kVvDisplay + i)) & 0x7F);
					result = std::memcmp(led, job == kTapeVerify ? kGood : kEnd, 4) == 0 ? kTapeOk : kTapeFailed;
					break;
				}
				if (m_tapeStop.exchange(false))
				{
					result = kTapeStopped;
					break;
				}
				if (n % 16 == 0)
				{
					std::lock_guard<std::mutex> lock(m_workLock);
					if (m_quit)
					{
						result = kTapeQuit;
						break;
					}
				}
			}
		m_tapeRewinding.store(false);
		if (result == kTapeQuit)
		{
			m_tapeShowJob.store(kTapeNone);
			m_tapeBusy.store(false);
			return;
		}

		std::string status;
		switch (result)
		{
		case kTapeOk:
			if (job == kTapeLoad)
			{
				core.saveNvram(nv.data());
				applyTapeBanks(nv);
				status = "Loaded banks A and B from tape " + name + ".";
			}
			else if (job == kTapeVerify)
				status = "Tape " + name + " holds banks A and B as they are now (the unit shows \"good\").";
			else
				status = saveTapeWav(file, changes);
			break;
		case kTapeFailed:
			status = job == kTapeLoad ? "Tape " + name + " did not load (the unit shows \"Err\": a damaged or "
			                            "noisy recording).  Banks A and B are as they were."
			       : job == kTapeVerify ? "Tape " + name + " does not match banks A and B (the unit shows \"Err\")."
			       : "The unit did not finish saving to tape.";
			break;
		case kTapeTimeout:
			status = "No AX-80 data found in " + name + ".  Banks A and B are as they were.";
			break;
		case kTapeStopped:
			status = "Tape stopped.";
			break;
		default:
			status = "The unit did not go into tape mode.";
			break;
		}
		setStatus(status);
		// The second unit's display for a moment ("End", "good", "Err-"), then the playing
		// unit's again.
		for (int i = 0; i < 15 && result != kTapeStopped; i ++)
		{
			std::unique_lock<std::mutex> lock(m_workLock);
			if (m_workCv.wait_for(lock, std::chrono::milliseconds(100), [this] { return m_quit; }))
				break;
		}
		m_tapeShowJob.store(kTapeNone);
		m_tapeBusy.store(false);
	}

	/// A loaded tape's programs (and the byte after them, which the tape carries too) to the
	/// playing unit.  The tape has no names: the old ones would belong to other programs.
	void applyTapeBanks(const std::vector<uint8_t> &nv)
	{
		{
			std::lock_guard<std::mutex> lock(m_bankLock);
			m_bankIn.assign(nv.begin(), nv.begin() + kTapeBytes - 1);
			m_bankCount = kNumUserPrograms;
			m_bankPending.store(true);
		}
		{
			std::lock_guard<std::mutex> lock(m_nvramLock);
			std::memcpy(m_nvram.data(), nv.data(), kTapeBytes - 1);
		}
		m_namesFromDefault.store(false);
		setNames(std::array<std::string, kNumUserPrograms> {}, true);
	}

	/// The second unit's tape output as a WAV file.
	std::string saveTapeWav(const fs::path &to, std::vector<double> &changes)
	{
		if (changes.size() < 1000)
			return "The unit wrote nothing to tape.";
		const double t0 = changes.front() - 0.5;           // half a second of silence first
		for (double &c : changes)
			c -= t0;
		const double seconds = changes.back() + 1.0;
		std::error_code ec;
		fs::create_directories(to.parent_path(), ec);
		if (!writeFile(to, alesias::renderTape(changes, seconds)))
			return "Could not write " + pstr(to) + ".";
		char len[32];
		std::snprintf(len, sizeof(len), " (%d:%02d).", int(seconds) / 60, int(seconds) % 60);
		return "Saved banks A and B to tape " + pstr(to) + len;
	}

	// ---- ROMs picked in the panel ----------------------------------------------------

	void requestRomFile(const char *path)
	{
		// Under VST3, DPF runs a second, whole instance for the edit controller, and the
		// panel's state messages reach both: only the instance that plays writes files.
		if (!m_activated)
			return;
		{
			std::lock_guard<std::mutex> lock(m_workLock);
			m_romFile = path;
		}
		m_workCv.notify_all();
	}

	/// Copies the images in the picked file's folder that the ROM folders lack into the
	/// first install folder that takes them, then boots.
	void installRoms(const fs::path &picked)
	{
		RomScan have, found;
		for (const fs::path &dir : romDirs())
			have.scan(dir);
		found.scan(picked.parent_path());
		std::vector<int> copy;
		for (int k = 0; k < kNumKnown; k ++)
			if (found.has(k) && !have.has(k))
				copy.push_back(k);
		if (copy.empty())
		{
			setStatus(found.complete() || found.has(0) || found.program() >= 0
				? "Nothing new in " + pstr(picked.parent_path()) + "."
				: pstr(picked.filename()) + " is no AX-80 ROM image, and its folder holds none either.");
			return;
		}
		std::string target, error;
		for (const fs::path &to : installDirs())
		{
			std::error_code ec;
			fs::create_directories(to, ec);
			bool ok = !ec;
			for (int k : copy)
			{
				if (!ok)
					break;
				const RomScan::Image &img = found.found[size_t(k)];
				const fs::path name = img.member.empty() ? img.from.filename() : upath(img.member);
				fs::path dest = to / name;
				for (int i = 2; fs::exists(dest, ec); i ++)
					dest = to / upath(pstr(name.stem()) + " (" + std::to_string(i) + ")" + pstr(name.extension()));
				ok = writeFile(dest, img.data);
				if (!ok)
					error = pstr(dest) + ": cannot write";
			}
			if (ok)
			{
				target = pstr(to);
				break;
			}
		}
		if (target.empty())
		{
			setStatus("Could not copy the images: " + error);
			return;
		}
		setStatus("Copied " + std::to_string(copy.size()) + " image(s) to " + target + ".");
		requestBoot(true);
	}

	// ---- members ---------------------------------------------------------------------

	std::mutex m_machineLock;
	std::unique_ptr<Machine> m_machine;
	std::atomic<bool> m_running { false }, m_activated { false };
	Editor m_editor;
	// DUAL: the second unit (under m_machineLock, as the first), its editor (the same
	// values wanted, its own progress), the right channel's fade to it.
	std::unique_ptr<Machine> m_unit2;
	bool m_unit2Fresh = false;                  // just started: joinUnit2() first
	Editor m_editor2;
	std::atomic<bool> m_dual { false };
	std::atomic<float> m_tuneCents { 0.0f };
	std::atomic<float> m_bendRange { kPots[2].def }, m_modRange { kPots[3].def };
	std::atomic<bool> m_wheelOsc { true }, m_wheelVcf { false };
	bool m_dualChanged = false;                 // for the worker, under m_workLock
	float m_dualMix = 0.0f;
	HeldNotes m_held;                           // audio thread
	std::atomic<uint8_t> m_shown[kNumProgParams];
	std::atomic<uint8_t> m_program { 0 };
	std::atomic<bool> m_haveSession { false };
	std::atomic<int> m_programRequest { -1 }, m_writeRequest { -1 };

	// The worker: boots, installs ROMs.
	std::thread m_worker;
	std::mutex m_workLock;
	std::condition_variable m_workCv;
	bool m_quit = false, m_bootWanted = false;
	std::chrono::steady_clock::time_point m_bootAt {};
	Session m_session;
	std::string m_romFile;
	std::string m_bankVerb, m_bankPath;         // a bank file job: "load", "save", "default"

	// A loaded bank on its way to the audio thread.
	std::mutex m_bankLock;
	std::vector<uint8_t> m_bankIn;
	unsigned m_bankCount = 0;
	std::atomic<bool> m_bankPending { false };

	// The cassette interface: jobs run on the worker (tapeJob).
	static constexpr double kTapeSaveSeconds = 60.0;        // a save takes 59.5 s
	static constexpr size_t kTapeMaxChanges = 400000;       // a save has about 191000
	std::string m_tapeVerb, m_tapePath;                     // under m_workLock
	std::vector<uint8_t> m_romMask, m_romProgram;           // the worker's, from boot()
	std::atomic<bool> m_tapeBusy { false }, m_tapeStop { false };
	std::atomic<uint8_t> m_tapeShowJob { kTapeNone }, m_tapeProgress { 0 };
	std::atomic<uint32_t> m_tapeLed { 0 };                  // the second unit's display
	std::atomic<bool> m_tapeRewinding { false };            // before the tape's data (its leader)

	// The user programs' names (the plugin's; the unit has none).
	mutable std::mutex m_namesLock;
	std::array<std::string, kNumUserPrograms> m_names;
	std::string m_namesText;                    // encodeNames(m_names), the "names" state
	std::atomic<bool> m_namesPending { false }, m_namesFromDefault { false };

	mutable std::mutex m_nvramLock;
	std::vector<uint8_t> m_nvram;
	bool m_haveNvram = false;
	uint32_t m_snapshotAccum = 0;

	std::string m_status;
	mutable std::mutex m_statusLock;
	std::atomic<bool> m_statusPending { false };
	std::string m_uiSize;
	mutable std::mutex m_uiSizeLock;

	double m_hostRate = 48000.0;                // the audio thread's
	std::atomic<double> m_bootRate { 48000.0 };  // the worker's copy
	float m_volumeDb = 0.0f, m_gainTarget = 1.0f, m_gain = 1.0f;

	uint32_t m_publishPeriod = 1600, m_publishAccum = 0, m_publishesSame = 0;
	PanelBlob m_lastBlob {};
	bool m_midiSeen = false;
	char m_blobHex[sizeof(PanelBlob) * 2 + 1] = {};

	// The Windows standalone's own MIDI IN.
	ostrich::StandaloneMidi m_midi { std::strstr(getPluginFormatName(), "Standalone") != nullptr, kFolderName };

	DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AxePlugin)
};

Plugin *createPlugin()
{
	return new AxePlugin();
}

END_NAMESPACE_DISTRHO
