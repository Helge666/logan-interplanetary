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
	void forget() { m_dirty.store(0); m_job = -1; }

	/// One step, before the machine runs the next slice.
	void tick(Machine &m)
	{
		const double now = m.now();
		if (m_job < 0)
		{
			if (now < m_next)
				return;
			const uint64_t d = m_dirty.load();
			if (d == 0)
				return;
			unsigned p = 0;
			while (!(d >> p & 1)) p ++;
			const uint8_t v = m_want[p].load();
			if (m.peek(uint16_t(kEditBuffer + p)) == v)
			{
				finish(p, v);
				return;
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
		if (index == kParamVolume)
		{
			p.hints = kParameterIsAutomatable;
			p.name = "Volume";
			p.symbol = "volume";
			p.unit = "dB";
			p.ranges.def = 0.0f;
			p.ranges.min = -40.0f;
			p.ranges.max = 12.0f;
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
			publishPanel(nullptr, frames);
			return;
		}

		// MIDI goes to the unit's MIDI IN at its time in the block; the firmware reads it
		// from its serial port byte by byte, as from a cable.  SysEx (the stock firmware
		// ignores it) and real-time bytes stay out: they would only hold up the line.
		const double t0 = m->now();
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
			if (data[0] >= 0x80)
				size = std::min<uint32_t>(size, (data[0] & 0xF0) == 0xC0 || (data[0] & 0xF0) == 0xD0 ? 2 : 3);
			const double t = t0 + double(frame) / m_hostRate;
			for (uint32_t b = 0; b < size; b ++)
				m->core.midi_in(t, data[b]);
			m_midiSeen = true;
		}

		tapeTick(*m);
		if (m_tapeJob != kTapeNone)
		{
			// The unit is busy with the tape (and deaf to its panel): a program change or a
			// write would break into it, a fader would not be heard.  They are dropped.
			m_programRequest.store(-1);
			m_writeRequest.store(-1);
			m_editor.forget();
		}
		else
		{
			if (const int n = m_programRequest.exchange(-1); n >= 0)
			{
				m_editor.forget();
				selectProgram(*m, unsigned(n));
			}
			if (const int n = m_writeRequest.exchange(-1); n >= 0)
				writeProgram(*m, unsigned(n));
			if (m_bankPending.load())
				applyBank(*m);
		}

		for (uint32_t done = 0; done < frames; )
		{
			const uint32_t n = std::min<uint32_t>(frames - done, kSlice);
			if (m_tapeJob == kTapeNone)
				m_editor.tick(*m);
			m->run(outL + done, n);
			done += n;
		}
		for (uint32_t i = 0; i < frames; i ++)
		{
			m_gain += (m_gainTarget - m_gain) * 0.001f;
			outL[i] *= m_gain;
			outR[i] = outL[i];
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
	void writeProgram(Machine &m, unsigned n)
	{
		const uint16_t to = programAddress(n);
		for (unsigned p = 0; p < kNumProgParams; p ++)
			m.poke(uint16_t(to + p), m.peek(uint16_t(kEditBuffer + p)));
		m_editor.forget();
		selectProgram(m, n);
		m_snapshotAccum = uint32_t(kNvramSnapshotSeconds * m_hostRate);    // save it soon
	}

	/// A loaded bank file into the battery RAM.  A user program being played is loaded
	/// again, so that what sounds is what the file holds.
	void applyBank(Machine &m)
	{
		std::unique_lock<std::mutex> lock(m_bankLock, std::try_to_lock);
		if (!lock.owns_lock())
			return;                             // the worker is filling it: next block
		const uint16_t to = programAddress(kFirstUserProgram);
		for (size_t i = 0; i < size_t(m_bankCount) * kNumProgParams; i ++)
			m.poke(uint16_t(to + i), m_bankIn[i]);
		m_bankPending.store(false);
		const uint8_t current = m.peek(kVvProgram);
		if (current >= kFirstUserProgram && current < kFirstUserProgram + m_bankCount)
		{
			m_editor.forget();
			selectProgram(m, current);
		}
		m_snapshotAccum = uint32_t(kNvramSnapshotSeconds * m_hostRate);    // save it soon
	}

	// ---- the cassette interface, on the audio thread -----------------------------------
	//
	// The unit's own routines do the work (HARDWARE.md "Tape"); this presses its keys as a
	// hand would (TAPE, the function, the function again), plays the recording into its
	// tape input or records its tape output, and watches for the routine to finish.

	enum TapeResult : int { kTapeRunning = 0, kTapeOk, kTapeFailed, kTapeTimeout, kTapeStopped, kTapeNoMode };

	void tapeTick(Machine &m)
	{
		const double now = m.now();
		if (m_tapeJob == kTapeNone)
		{
			if (const int req = m_tapeRequest.exchange(0); req != 0)
				tapeBegin(m, req, now);
			return;
		}
		if (m_tapeStop.exchange(false))
		{
			tapeEnd(m, kTapeStopped);
			return;
		}
		m_tapeProgress = uint8_t(std::clamp((now - m_tapeStart) / m_tapeSeconds * 100.0, 0.0, 100.0));
		switch (m_tapeStage)
		{
		case 0:     // the keys are on their way; the unit goes into tape mode
			if (now >= m_tapeStart)
			{
				if (!(m.peek(kVvMode) & 0x10))
				{
					tapeEnd(m, kTapeNoMode);
					return;
				}
				m_tapeStage = 1;
			}
			break;
		case 1:     // running, until the routine puts the timer back and clears its state
			if (now > m_tapeStart + 0.5 && m.peek(kVvTape) == 0)
			{
				uint8_t led[4];
				for (int i = 0; i < 4; i ++)
					led[i] = uint8_t(m.peek(uint16_t(kVvDisplay + i)) & 0x7F);
				static const uint8_t kEnd[4] = { 0x79, 0x54, 0x5E, 0x00 }, kGood[4] = { 0x6F, 0x5C, 0x5C, 0x5E };
				m_tapeOk = std::memcmp(led, m_tapeJob == kTapeVerify ? kGood : kEnd, 4) == 0;
				if (m_tapeJob == kTapeLoad && !m_tapeOk)
					tapeRestore(m);
				m_tapeStage = 2;
				m_tapeAt = now;
			}
			else if (now > m_tapeLimit)
			{
				tapeEnd(m, kTapeTimeout);
				return;
			}
			break;
		case 2:     // the result on the display for a moment; then TAPE again, out of tape mode
			if (now - m_tapeAt > 1.5)
			{
				m.core.key_in(now, kKeyTape);
				m_tapeStage = 3;
				m_tapeAt = now;
			}
			break;
		default:
			if (!(m.peek(kVvMode) & 0x10) || now - m_tapeAt > 1.0)
				tapeEnd(m, m_tapeOk ? kTapeOk : kTapeFailed);
			break;
		}
	}

	void tapeBegin(Machine &m, int request, double now)
	{
		const uint8_t job = uint8_t(request & 0xFF);
		const int file = request >> 8;
		m_editor.forget();
		m_tapeStop.store(false);
		for (size_t i = 0; i < kTapeBytes; i ++)
			m_tapeBackup[i] = m.peek(uint16_t(kTapeFrom + i));
		// The battery RAM as it is now: what a restart after a stopped job comes back to.
		{
			std::unique_lock<std::mutex> lock(m_nvramLock, std::try_to_lock);
			if (lock.owns_lock())
			{
				m.core.saveNvram(m_nvram.data());
				m_haveNvram = true;
			}
		}
		double t = now;
		// The unit ignores TAPE in edit mode.  A program change leaves it (the edits are
		// gone, as on the unit, which loads the program again after the tape anyway).
		if (m.peek(kVvMode) & 0x08)
		{
			selectProgram(m, m.peek(kVvProgram));
			t += 0.1;
		}
		if (!(m.peek(kVvMode) & 0x10))
			m.core.key_in(t += 0.1, kKeyTape);
		const uint8_t key = job == kTapeSave ? 0x1D : job == kTapeVerify ? 0x1E : 0x1F;    // keys 30, 31, 32
		m.core.key_in(t += 0.1, key);
		if (file > 0)
			m.core.key_in(t += 0.1, uint8_t(file - 1));
		m.core.key_in(t += 0.1, key);
		m_tapeStart = t + 0.1;
		if (job == kTapeSave)
		{
			m_tapeLevel = 0;
			m_tapeRecording.store(true);
		}
		else
			m.core.tape_play(m_tapeEdges.data(), m_tapeEdges.size(), m_tapeStart);
		m_tapeLimit = m_tapeStart + m_tapeSeconds + (job == kTapeSave ? 60.0 : 3.0);
		m_tapeJob = job;
		m_tapeStage = 0;
		m_tapeProgress = 0;
	}

	/// A failed or broken-off load: the battery RAM as it was before.
	void tapeRestore(Machine &m)
	{
		for (size_t i = 0; i < kTapeBytes; i ++)
			m.poke(uint16_t(kTapeFrom + i), m_tapeBackup[i]);
	}

	void tapeEnd(Machine &m, TapeResult result)
	{
		m.core.tape_stop();
		m_tapeRecording.store(false);
		if (m_tapeJob == kTapeLoad && (result == kTapeTimeout || result == kTapeStopped))
			tapeRestore(m);
		m_tapeJob = kTapeNone;
		m_tapeProgress = 0;
		m_snapshotAccum = uint32_t(kNvramSnapshotSeconds * m_hostRate);    // save it soon
		m_tapeResult.store(result);
	}

	/// What the firmware now has: the panel's values, the session, the battery RAM.
	void readBack(Machine &m, uint32_t frames)
	{
		const uint64_t dirty = m_editor.dirty();
		for (unsigned p = 0; p < kNumProgParams; p ++)
			m_shown[p].store(dirty >> p & 1 ? m_editor.wanted(p) : m.peek(uint16_t(kEditBuffer + p)));
		m_program.store(m.peek(kVvProgram));
		m_haveSession.store(true);

		// Not while a tape job runs: a load fills the battery RAM byte by byte, and a stopped
		// or failed one puts back what was there.
		m_snapshotAccum += frames;
		if (m_tapeJob == kTapeNone && m_snapshotAccum >= uint32_t(kNvramSnapshotSeconds * m_hostRate))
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
			if (m->peek(kVvMode) & 0x10)
				blob.flags |= 16;
			for (int i = 0; i < 4; i ++)
				blob.led[i] = m->peek(uint16_t(kVvDisplay + i));
			blob.tapeJob = m_tapeJob;
			blob.tapeProgress = m_tapeProgress;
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
				return m_quit || m_bootWanted || !m_romFile.empty() || !m_bankVerb.empty() || !m_tapeVerb.empty();
			});
			if (m_quit)
				return;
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

		auto m = std::make_unique<Machine>();
		m->rate = m_bootRate.load();
		const auto &mask = r.found[0].data;
		const auto &program = r.found[size_t(prog)].data;
		m->core.loadMaskRom(mask.data(), mask.size());
		m->core.loadProgramRom(program.data(), program.size());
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
				m->core.loadNvram(m_nvram.data(), m_nvram.size());
		}
		m->voices = std::make_unique<alesias::AX80Voices>(m->rate);
		alesias::AX80Voices *const v = m->voices.get();
		// The voices take everything but the cassette output, which a tape save records.
		m->core.set_event_sink([this, v](const alesias::Event &e) {
			if (e.kind != alesias::Event::TAPE_OUT)
				v->event(e);
			else if (m_tapeRecording.load() && int(e.value) != m_tapeLevel && m_tapeRec.size() < m_tapeRec.capacity())
			{
				m_tapeLevel = int(e.value);
				m_tapeRec.push_back(e.time);
			}
		});
		m->core.power_on();

		// Power-on in emulated time, flat out; then the session's program and its edits, so
		// that the host's first notes meet the sound that was saved.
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
		runFor(kBootSeconds, false);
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

		{
			std::lock_guard<std::mutex> lock(m_machineLock);
			std::swap(m_machine, m);
			m_editor.forget();
			// A tape job belonged to the old machine (the worker only boots between jobs,
			// or to end one that hung).
			m_tapeJob = kTapeNone;
			m_tapeProgress = 0;
			m_tapeRecording.store(false);
			m_tapeRequest.store(0);
			m_tapeStop.store(false);
			m_running.store(true);
		}
		m.reset();                              // the old machine, outside the lock
		setStatus(std::string("AX-80 ") + kKnown[prog].what + " running.  ROMs from " + pstr(r.where) + banksFrom);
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

	/// The edit buffer as it is now, for a restart.
	Session currentSession() const
	{
		Session s;
		s.valid = m_haveSession.load();
		s.program = m_program.load();
		for (unsigned p = 0; p < kNumProgParams; p ++)
			s.values[p] = m_shown[p].load();
		return s;
	}

	void tapeJob(const std::string &verb, const fs::path &file)
	{
		const uint8_t job = verb == "load" ? kTapeLoad : verb == "verify" ? kTapeVerify : kTapeSave;
		if (!m_running.load())
		{
			setStatus("The unit is not running yet.");
			return;
		}
		const std::string name = pstr(file.filename());
		m_tapeBusy.store(true);
		if (job == kTapeSave)
		{
			m_tapeRec.clear();
			m_tapeRec.reserve(kTapeMaxChanges);
			m_tapeSeconds = kTapeSaveSeconds;
			setStatus("Saving banks A and B to tape " + name + " (about a minute) ...");
		}
		else
		{
			std::error_code ec;
			const auto size = fs::file_size(file, ec);
			alesias::TapeAudio audio;
			std::string why = ec ? "cannot be read" : "is too large for a tape (over 1 GB)";
			if (ec || size > (uintmax_t(1) << 30) || !alesias::readWav(readFile(file, size_t(1) << 30), audio, why))
			{
				setStatus(name + " " + why + ".");
				m_tapeBusy.store(false);
				return;
			}
			m_tapeEdges = alesias::tapeEdges(audio);
			m_tapeSeconds = std::max(1.0, double(audio.samples.size()) / audio.rate);
			if (m_tapeEdges.size() < 1000)
			{
				setStatus(name + " holds no tape signal.");
				m_tapeBusy.store(false);
				return;
			}
			char len[32];
			std::snprintf(len, sizeof(len), " (%d:%02d) ...", int(m_tapeSeconds) / 60, int(m_tapeSeconds) % 60);
			setStatus((job == kTapeLoad ? "Loading banks A and B from tape " : "Verifying banks A and B against tape ")
				+ name + len);
		}
		m_tapeResult.store(kTapeRunning);
		m_tapeRequest.store(job);       // file number 0: the first file on the tape

		// Wait for the audio thread.  A host that stops calling run() (or never starts) must
		// not hold the worker for ever.
		auto deadline = std::chrono::steady_clock::now() + std::chrono::duration<double>(m_tapeSeconds * 2.0 + 30.0);
		bool stopAsked = false;
		int result = kTapeRunning;
		for (;;)
		{
			{
				std::unique_lock<std::mutex> lock(m_workLock);
				if (m_workCv.wait_for(lock, std::chrono::milliseconds(100), [this] { return m_quit; }))
					return;
			}
			if ((result = m_tapeResult.exchange(kTapeRunning)) != kTapeRunning)
				break;
			if (std::chrono::steady_clock::now() < deadline)
				continue;
			if (m_tapeRequest.exchange(0) != 0)
			{
				setStatus("The tape did not start: the host is not running the plugin.");
				m_tapeBusy.store(false);
				return;
			}
			if (stopAsked)
			{
				result = kTapeStopped;      // no answer: the restart below ends the job
				break;
			}
			m_tapeStop.store(true);
			stopAsked = true;
			deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
		}

		// A stopped or timed-out job leaves the firmware in its tape loop (a load waits for a
		// signal with interrupts off; a save does not look at the keys): as with the unit,
		// only switching it off and on again ends that.
		if (result == kTapeTimeout || result == kTapeStopped)
			boot(currentSession());

		std::string status;
		switch (result)
		{
		case kTapeOk:
			if (job == kTapeLoad)
			{
				// The tape has no names: the old ones would belong to other programs.
				m_namesFromDefault.store(false);
				setNames(std::array<std::string, kNumUserPrograms> {}, true);
				status = "Loaded banks A and B from tape " + name + ".";
			}
			else if (job == kTapeVerify)
				status = "Tape " + name + " holds banks A and B as they are now (the unit shows \"good\").";
			else
				status = saveTapeWav(file);
			break;
		case kTapeFailed:
			status = job == kTapeLoad ? "Tape " + name + " did not load (the unit shows \"Err\": a damaged or "
			                            "noisy recording).  Banks A and B are as they were."
			       : job == kTapeVerify ? "Tape " + name + " does not match banks A and B (the unit shows \"Err\")."
			       : "The unit did not finish saving to tape.";
			break;
		case kTapeTimeout:
			status = "No AX-80 data found in " + name + ".  The unit was restarted; banks A and B are as they were.";
			break;
		case kTapeStopped:
			status = std::string("Tape stopped.  The unit was restarted") + (job == kTapeLoad ? "; banks A and B are as they were." : ".");
			break;
		default:
			status = "The unit did not go into tape mode.";
			break;
		}
		setStatus(status);
		m_tapeBusy.store(false);
	}

	/// The recorded tape output as a WAV file.
	std::string saveTapeWav(const fs::path &to)
	{
		std::vector<double> changes = m_tapeRec;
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

	// The cassette interface.  The worker prepares a job (the recording's level changes, or
	// room for the unit's), the audio thread runs it on the machine and reports back.
	static constexpr double kTapeSaveSeconds = 60.0;        // a save takes 59.5 s
	static constexpr size_t kTapeMaxChanges = 400000;       // a save has about 191000
	std::string m_tapeVerb, m_tapePath;                     // under m_workLock
	std::atomic<bool> m_tapeBusy { false };                 // the worker has a job
	std::vector<double> m_tapeEdges;                        // the worker's until a job starts
	std::vector<double> m_tapeRec;                          // filled by the event sink
	double m_tapeSeconds = 1.0;                             // the recording's length (or a save's)
	std::atomic<int> m_tapeRequest { 0 };                   // worker -> audio: job | file << 8
	std::atomic<int> m_tapeResult { 0 };                    // audio -> worker: a TapeResult
	std::atomic<bool> m_tapeStop { false }, m_tapeRecording { false };
	// The audio thread's.
	uint8_t m_tapeJob = kTapeNone, m_tapeProgress = 0;
	int m_tapeStage = 0, m_tapeLevel = 0;
	bool m_tapeOk = false;
	double m_tapeStart = 0.0, m_tapeLimit = 0.0, m_tapeAt = 0.0;
	std::array<uint8_t, kTapeBytes> m_tapeBackup {};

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
