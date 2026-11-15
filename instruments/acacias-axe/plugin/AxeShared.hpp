// SPDX-License-Identifier: GPL-3.0-or-later
//
// Acacia's Axe -- what the DSP and the UI agree on: parameter indices, the program
// parameters' names and ranges, state keys, and the panel blob.

#ifndef ALESIAS_AXE_SHARED_HPP
#define ALESIAS_AXE_SHARED_HPP

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

namespace axe {

/// Host parameters.  Never insert before existing ones: hosts store automation by index.
enum Params : uint32_t
{
	kParamVolume = 0,           ///< dB, after the voice model
	kParamProgFirst,            ///< the 45 program parameters, in the unit's numbering (1..45)
	kParamProgEnd = kParamProgFirst + 45,
	kParamDual = kParamProgEnd, ///< 0/1: a second unit on the right channel (not original)
	kParamTune,                 ///< cents, -50..+50: the unit's TUNE pot
	kParamBend,                 ///< semitones, 0..12: the PITCH BEND pot, the bend's range
	kParamMod,                  ///< percent: the MODULATION pot, the modulation's range
	kParamWheelOsc,             ///< 0/1: M.WHEEL OSC, the mod wheel deepens the DCOs' LFO
	kParamWheelVcf,             ///< 0/1: M.WHEEL VCF, the mod wheel deepens the VCF's LFO
	kParamCount
};

constexpr unsigned kNumProgParams = 45;

/// The four pots left of the faders, as on the unit's panel (OUTPUT is the host's "Volume").
struct PotInfo
{
	uint32_t param;
	const char *label;          ///< on the panel
	const char *name;           ///< for the host
	const char *symbol;
	const char *unit;           ///< for the host
	const char *shown;          ///< in the display, after the value
	const char *format;         ///< the value in the display
	float min, max, def;
	float step;                 ///< one notch of the mouse wheel
};
constexpr unsigned kNumPots = 4;
constexpr PotInfo kPots[kNumPots] = {
	{ kParamTune,   "TUNE",       "Tune",       "tune",   "cent", "CENT",      "%+.1f", -50.0f, 50.0f, 0.0f, 1.0f },
	{ kParamVolume, "OUTPUT",     "Volume",     "volume", "dB",   "DB",        "%+.1f", -40.0f, 12.0f, 0.0f, 1.0f },
	{ kParamBend,   "PITCH BEND", "Bend range", "bend",   "st",   "SEMITONES", "%.1f",  0.0f,  12.0f, 2.0f, 1.0f },
	{ kParamMod,    "MODULATION", "Mod range",  "mod",    "%",    "%",         "%.0f",  0.0f, 100.0f, 50.0f, 5.0f },
};
inline const PotInfo *potFor(uint32_t param)
{
	for (const PotInfo &p : kPots)
		if (p.param == param)
			return &p;
	return nullptr;
}

/// One program parameter: the service manual's numbering and names (spec page 4), the
/// highest value the firmware stores (0..99 divided by its step, table 0x4826), and the names
/// of the positions of a switch.
struct ProgParam
{
	const char *name;           ///< for the host
	const char *label;          ///< on the panel, short
	const char *symbol;
	uint8_t max;
	const char *const *positions;   ///< max + 1 names, or nullptr for 0..max
};

namespace detail {
inline constexpr const char *kRange[] = { "16'", "8'", "4'" };
inline constexpr const char *kWave[] = { "OFF", "SAW", "PULSE", "MIX" };
inline constexpr const char *kOnOff[] = { "OFF", "ON" };
inline constexpr const char *kXmod[] = { "OFF", "1", "2" };
inline constexpr const char *kEgSel2[] = { "VCF", "VCA" };
inline constexpr const char *kLfoWave[] = { "SQR", "SAW DN", "SAW UP", "TRI" };
inline constexpr const char *kLfoSel[] = { "OSC-1", "OSC-2", "VCF" };
inline constexpr const char *kEgSel[] = { "VCA", "VCA/VCF", "VCF" };
} // namespace detail

/// Index = parameter number - 1 = byte in the program.
inline constexpr ProgParam kProg[kNumProgParams] = {
	{ "OSC-1 Freq Range",   "RANGE",   "osc1_range",     2, detail::kRange },     // 1
	{ "OSC-1 Wave",         "WAVE",    "osc1_wave",      3, detail::kWave },      // 2
	{ "OSC-1 PW",           "PW",      "osc1_pw",       99, nullptr },            // 3
	{ "OSC-1 PWM Speed",    "PWM",     "osc1_pwm",      99, nullptr },            // 4
	{ "Sub Osc",            "SUB",     "sub_osc",        1, detail::kOnOff },     // 5
	{ "OSC-1 Level",        "LEVEL",   "osc1_level",    99, nullptr },            // 6
	{ "OSC-2 Freq Range",   "RANGE",   "osc2_range",    49, nullptr },            // 7
	{ "OSC-2 Detune",       "DETUNE",  "osc2_detune",   99, nullptr },            // 8
	{ "OSC-2 Wave",         "WAVE",    "osc2_wave",      3, detail::kWave },      // 9
	{ "Cross Mod",          "X-MOD",   "cross_mod",      2, detail::kXmod },      // 10
	{ "OSC-2 EG Depth",     "EG DEP",  "osc2_eg_depth", 99, nullptr },            // 11
	{ "OSC-2 EG Select",    "EG SEL",  "osc2_eg_sel",    1, detail::kEgSel2 },    // 12
	{ "OSC-2 Level",        "LEVEL",   "osc2_level",    99, nullptr },            // 13
	{ "VCF Cutoff",         "CUTOFF",  "vcf_cutoff",    99, nullptr },            // 14
	{ "VCF Resonance",      "RES",     "vcf_resonance", 99, nullptr },            // 15
	{ "VCF EG Depth",       "EG DEP",  "vcf_eg_depth",  99, nullptr },            // 16
	{ "VCF Key Follow",     "KEY FLW", "vcf_key_follow",99, nullptr },            // 17
	{ "VCF Key Velocity",   "KEY VEL", "vcf_key_vel",   99, nullptr },            // 18
	{ "HPF",                "HPF",     "hpf",           99, nullptr },            // 19
	{ "LFO OSC-1 Depth",    "DEPTH",   "lfo1_depth",    99, nullptr },            // 20
	{ "LFO OSC-1 Speed",    "SPEED",   "lfo1_speed",    99, nullptr },            // 21
	{ "LFO OSC-1 Delay",    "DELAY",   "lfo1_delay",    99, nullptr },            // 22
	{ "LFO OSC-1 Wave",     "WAVE",    "lfo1_wave",      3, detail::kLfoWave },   // 23
	{ "LFO Select",         "LFO SEL", "lfo_select",     2, detail::kLfoSel },    // 24
	{ "EG-1 Attack",        "A",       "eg1_attack",    99, nullptr },            // 25
	{ "EG-1 Decay",         "D",       "eg1_decay",     99, nullptr },            // 26
	{ "EG-1 Sustain",       "S",       "eg1_sustain",   99, nullptr },            // 27
	{ "EG-1 Release",       "R",       "eg1_release",   99, nullptr },            // 28
	{ "EG-1 Key Follow",    "KEY FLW", "eg1_key_follow",99, nullptr },            // 29
	{ "EG Select",          "EG SEL",  "eg_select",      2, detail::kEgSel },     // 30
	{ "VCA Key Velocity",   "KEY VEL", "vca_key_vel",   99, nullptr },            // 31
	{ "Level",              "LEVEL",   "level",         99, nullptr },            // 32
	{ "LFO OSC-2 Depth",    "DEPTH",   "lfo2_depth",    99, nullptr },            // 33
	{ "LFO OSC-2 Speed",    "SPEED",   "lfo2_speed",    99, nullptr },            // 34
	{ "LFO OSC-2 Delay",    "DELAY",   "lfo2_delay",    99, nullptr },            // 35
	{ "LFO OSC-2 Wave",     "WAVE",    "lfo2_wave",      3, detail::kLfoWave },   // 36
	{ "LFO VCF Depth",      "DEPTH",   "lfo3_depth",    99, nullptr },            // 37
	{ "LFO VCF Speed",      "SPEED",   "lfo3_speed",    99, nullptr },            // 38
	{ "LFO VCF Delay",      "DELAY",   "lfo3_delay",    99, nullptr },            // 39
	{ "LFO VCF Wave",       "WAVE",    "lfo3_wave",      3, detail::kLfoWave },   // 40
	{ "EG-2 Attack",        "A",       "eg2_attack",    99, nullptr },            // 41
	{ "EG-2 Decay",         "D",       "eg2_decay",     99, nullptr },            // 42
	{ "EG-2 Sustain",       "S",       "eg2_sustain",   99, nullptr },            // 43
	{ "EG-2 Release",       "R",       "eg2_release",   99, nullptr },            // 44
	{ "EG-2 Key Follow",    "KEY FLW", "eg2_key_follow",99, nullptr },            // 45
};

/// Programs: 0x00-0x1F the 32 factory sounds in the EPROM, 0x20-0x3F bank A, 0x40-0x5F
/// bank B (user programs in the battery-backed RAM).
constexpr unsigned kNumPrograms = 0x60, kFirstUserProgram = 0x20;

/// As the unit's display shows them: "P 1".."P32", "A 1".."A32", "B 1".."B32".
inline void programName(unsigned n, char out[8])
{
	const char bank = n < 0x20 ? 'P' : n < 0x40 ? 'A' : 'B';
	const unsigned k = (n & 0x1F) + 1;
	out[0] = bank;
	out[1] = k < 10 ? ' ' : char('0' + k / 10);
	out[2] = char('0' + k % 10);
	out[3] = 0;
}

/// The factory programs' names, as the panel prints them under the number keys: groups of
/// keys with one name, numbered within the group ("BRASS 1".."BRASS 4" on keys 7-10).
/// User programs have none (the unit stores no names): an empty string.
inline void factoryName(unsigned n, char out[24])
{
	struct Group { unsigned first, count; const char *name; };
	static constexpr Group kGroups[] = {
		{ 0, 6, "PERCUSSIVE KEYBOARD" }, { 6, 4, "BRASS" }, { 10, 3, "WOODWIND" },
		{ 13, 3, "STRINGS" }, { 16, 3, "BASS" }, { 19, 5, "ORGAN" }, { 24, 6, "SYNTH" },
		{ 30, 2, "EFFECT" },
	};
	out[0] = 0;
	for (const Group &g : kGroups)
		if (n >= g.first && n < g.first + g.count)
		{
			std::snprintf(out, 24, "%s %u", g.name, n - g.first + 1);
			return;
		}
}

enum States : uint32_t
{
	kStatePanel = 0,            ///< DSP -> UI: PanelBlob, hex
	kStateStatus,               ///< DSP -> UI: one line of text
	kStateNvram,                ///< host session: the battery-backed RAM (user programs), hex
	kStateSession,              ///< host session: "<program> <45 bytes hex>", the edit buffer
	kStateProgram,              ///< UI -> DSP: "<seq> <n>": select program n
	kStateWrite,                ///< UI -> DSP: "<seq> <n>": store the edit buffer as user program n
	kStateUiSize,               ///< host session: the panel's size, "<w> <h>" unscaled
	kStateRomFile,              ///< UI -> DSP: "<seq> <path>": a file to find the ROM images by
	kStateMidiIn,               ///< UI -> DSP: the standalone's MIDI IN (StandaloneMidi.hpp)
	kStateMidiPorts,            ///< DSP -> UI: its ports (StandaloneMidi.hpp)
	kStateBank,                 ///< UI -> DSP: "<seq> load <path>", "<seq> save <path>" or
	                            ///< "<seq> default": bank files (below)
	kStateNames,                ///< host session, and both ways: the user programs' names,
	                            ///< a line each (encodeNames)
	kStateTape,                 ///< UI -> DSP: "<seq> load <wav>", "<seq> verify <wav>",
	                            ///< "<seq> save <wav>" or "<seq> stop": the cassette interface
	kStateCount
};

/// Bank files (.axbank) hold banks A and B as the battery RAM does:
///
///    0  "AX80BANK"
///    8  1            format version
///    9  n            programs that follow, 1..64, from A 1 on (A 1..A32, then B 1..B32)
///   10  6 bytes 0
///   16  n x 45 bytes, one program each: byte i = parameter i + 1, the firmware's own layout
///   then, optional: "NAMES\n" and n lines, each a program's name in UTF-8 and "\n" (the
///   unit stores no names; they are the plugin's, and travel with the programs)
///
/// Loading one replaces the first n user programs (and their names) and leaves the others.
constexpr char kBankMagic[9] = "AX80BANK";
constexpr unsigned kBankVersion = 1, kBankHeaderBytes = 16;
constexpr unsigned kNumUserPrograms = kNumPrograms - kFirstUserProgram;
constexpr const char *kBankExtension = ".axbank";
constexpr const char *kBankNamesTag = "NAMES\n";

/// User programs' names: at most this many characters, no control characters.
constexpr unsigned kNameChars = 20;

/// A name as it may be stored: control characters out, cut to kNameChars characters
/// (UTF-8 sequences stay whole).
inline std::string cleanName(const std::string &s)
{
	std::string out;
	unsigned chars = 0;
	for (size_t i = 0; i < s.size(); )
	{
		const unsigned char c = static_cast<unsigned char>(s[i]);
		const size_t len = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 1;
		if (c < 0x20 || c == 0x7F || (c >= 0x80 && c < 0xC0) || c >= 0xF8 || i + len > s.size())
		{
			i ++;
			continue;
		}
		if (chars == kNameChars)
			break;
		out.append(s, i, len);
		chars ++;
		i += len;
	}
	return out;
}

/// The names of the 64 user programs as one text: a line each (the "names" state).
inline std::string encodeNames(const std::string *names)
{
	std::string t;
	for (unsigned i = 0; i < kNumUserPrograms; i ++)
		t += cleanName(names[i]) + (i + 1 < kNumUserPrograms ? "\n" : "");
	return t;
}

inline void decodeNames(const char *text, std::string *names)
{
	unsigned i = 0;
	std::string line;
	for (const char *p = text; ; p ++)
		if (*p == '\n' || *p == '\0')
		{
			if (i < kNumUserPrograms)
				names[i ++] = cleanName(line);
			line.clear();
			if (*p == '\0')
				break;
		}
		else if (*p != '\r')
			line += *p;
	for (; i < kNumUserPrograms; i ++)
		names[i].clear();
}

/// Field separator in the status texts (StandaloneBar.hpp uses the same).
constexpr char kFieldSep = '\x1f';

/// What the panel shows.  Sent as hex, when it changed.
struct PanelBlob
{
	uint8_t values[kNumProgParams]; ///< the edit buffer (a fader being moved: its new value)
	uint8_t program;                ///< 0..0x5F
	uint8_t flags;                  ///< bit 0 running, bit 1 MIDI in, bit 2 edited since loaded,
	                                ///< bit 3 edits waiting for the firmware, bit 4 tape mode,
	                                ///< bit 5 a tape load or verify before the tape's data
	uint8_t led[4];                 ///< the unit's LED display (VV:04..07, segments gfedcba)
	uint8_t tapeJob;                ///< a tape job running: 0 none, 1 load, 2 verify, 3 save
	uint8_t tapeProgress;           ///< its progress, 0..100
};

/// Tape jobs (kStateTape, PanelBlob::tapeJob).
enum TapeJob : uint8_t { kTapeNone = 0, kTapeLoad, kTapeVerify, kTapeSave };

inline void encodeHex(const uint8_t *p, size_t n, char *out)
{
	static const char *const d = "0123456789abcdef";
	for (size_t i = 0; i < n; i ++)
	{
		out[i * 2] = d[p[i] >> 4];
		out[i * 2 + 1] = d[p[i] & 15];
	}
	out[n * 2] = 0;
}

inline int hexNibble(char c)
{
	if (c >= '0' && c <= '9') return c - '0';
	if (c >= 'a' && c <= 'f') return c - 'a' + 10;
	if (c >= 'A' && c <= 'F') return c - 'A' + 10;
	return -1;
}

inline bool decodeHex(const char *s, uint8_t *out, size_t n)
{
	if (std::strlen(s) != n * 2)
		return false;
	for (size_t i = 0; i < n; i ++)
	{
		const int hi = hexNibble(s[i * 2]), lo = hexNibble(s[i * 2 + 1]);
		if (hi < 0 || lo < 0)
			return false;
		out[i] = uint8_t((hi << 4) | lo);
	}
	return true;
}

} // namespace axe

#endif // ALESIAS_AXE_SHARED_HPP
