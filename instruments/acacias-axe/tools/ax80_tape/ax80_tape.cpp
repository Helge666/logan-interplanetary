// SPDX-License-Identifier: BSD-3-Clause
// ax80_tape: the AX-80's own cassette routines, run offline (AX80Core, no voices).
//
//   ax80_tape save   <mask.bin> <program.ic4> <banks> <out.wav> [file 1-29]
//   ax80_tape load   <mask.bin> <program.ic4> <in.wav> <out.axbank> [file 1-29]
//   ax80_tape verify <mask.bin> <program.ic4> <in.wav> <banks> [file 1-29]
//
// save: banks A and B (an .axbank file or a 4 KB battery-RAM image) go to tape as the unit
//       writes them: TAPE, SAVE (key 30), [file number], SAVE.
// load: the firmware loads a recording of a tape (TAPE, LOAD (key 32), [file number], LOAD);
//       what it took into its battery RAM is written as an .axbank file.  Without a file
//       number it takes the first file on the tape.
// verify: the firmware compares a recording with banks A and B (TAPE, VERIFY (key 31), ...).
// <banks> is an .axbank file or a 4 KB battery-RAM image.
// Both print what the unit's display shows at the end ("End", "Err", ...).

#include "ax80_core.h"
#include "ax80_tape.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

using namespace alesias;

static std::vector<uint8_t> read_file(const char *path)
{
	std::ifstream f(path, std::ios::binary);
	return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

static bool write_file(const char *path, const std::vector<uint8_t> &d)
{
	FILE *f = std::fopen(path, "wb");
	if (!f) return false;
	const bool ok = std::fwrite(d.data(), 1, d.size(), f) == d.size();
	return std::fclose(f) == 0 && ok;
}

constexpr uint16_t kVvMode = 0xFF09, kVvTape = 0xFF1C, kVvDisplay = 0xFF04;
constexpr uint8_t kKeyTape = 0x29;
constexpr size_t kBankBytes = 64 * 45;

static std::string display(const AX80Core &c)
{
	std::string s;
	for (int i = 0; i < 4; i++)
		s += sevenSegChar(c.peek(0, uint16_t(kVvDisplay + i)));
	return s == "9ood" ? "good" : s;     // g and 9 look the same on seven segments
}

static int usage()
{
	std::fprintf(stderr,
		"usage: ax80_tape save   <mask.bin> <program.ic4> <banks.axbank|nvram.bin> <out.wav> [file 1-29]\n"
		"       ax80_tape load   <mask.bin> <program.ic4> <in.wav> <out.axbank> [file 1-29]\n"
		"       ax80_tape verify <mask.bin> <program.ic4> <in.wav> <banks.axbank|nvram.bin> [file 1-29]\n");
	return 2;
}

static bool read_banks(const char *path, std::vector<uint8_t> &nv)
{
	const std::vector<uint8_t> b = read_file(path);
	if (b.size() == nv.size())
		nv = b;
	else if (b.size() >= 16 + kBankBytes && std::memcmp(b.data(), "AX80BANK", 8) == 0 && b[9] == 64)
		std::memcpy(nv.data(), b.data() + 16, kBankBytes);
	else
	{
		std::fprintf(stderr, "%s: no .axbank with 64 programs, no 4 KB battery-RAM image\n", path);
		return false;
	}
	return true;
}

int main(int argc, char **argv)
{
	if (argc < 6) return usage();
	enum { SAVE, LOAD, VERIFY } mode;
	if (std::strcmp(argv[1], "save") == 0) mode = SAVE;
	else if (std::strcmp(argv[1], "load") == 0) mode = LOAD;
	else if (std::strcmp(argv[1], "verify") == 0) mode = VERIFY;
	else return usage();
	const int file = argc > 6 ? std::atoi(argv[6]) : 0;
	if (file < 0 || file > 29) return usage();

	AX80Core core;
	const std::vector<uint8_t> mask = read_file(argv[2]), prog = read_file(argv[3]);
	if (!core.loadMaskRom(mask.data(), mask.size()) || !core.loadProgramRom(prog.data(), prog.size()))
	{
		std::fprintf(stderr, "cannot use the ROM images\n");
		return 1;
	}

	std::vector<uint8_t> nv(AX80Core::kNvramBytes, 0);
	TapeAudio audio;
	std::vector<double> edges;
	if (mode == SAVE && !read_banks(argv[4], nv))
		return 1;
	if (mode == VERIFY && !read_banks(argv[5], nv))
		return 1;
	if (mode != SAVE)
	{
		std::string why;
		if (!readWav(read_file(argv[4]), audio, why))
		{
			std::fprintf(stderr, "%s %s\n", argv[4], why.c_str());
			return 1;
		}
		edges = tapeEdges(audio);
		std::printf("%s: %.1f s, %zu level changes\n", argv[4], double(audio.samples.size()) / audio.rate, edges.size());
	}
	core.loadNvram(nv.data(), nv.size());

	std::vector<double> changes;
	int level = 0;
	core.set_event_sink([&](const Event &e) {
		if (e.kind == Event::TAPE_OUT && int(e.value) != level)
		{
			level = int(e.value);
			changes.push_back(e.time);
		}
	});
	// AX80_TAPE_DEBUG=1: how often the loader reaches its milestones (0x42CF the sync byte
	// read, 0x42D2 0xAA found, 0x42E1 the file number read, 0x4308 a data byte, 0x43F8 an
	// error, 0x4319 another file's number; revision K).
	static const uint16_t kMarks[] = { 0x42CF, 0x42D2, 0x42E1, 0x4308, 0x43F8, 0x4319 };
	unsigned hits[6] = {};
	const bool debug = std::getenv("AX80_TAPE_DEBUG") != nullptr;
	if (debug)
		core.set_pc_hook(0, [&](uint16_t pc) {
			for (int i = 0; i < 6; i++)
				if (pc == kMarks[i]) hits[i]++;
		});
	core.power_on();
	core.run_until(0.8);

	// The keys, as a hand would press them: TAPE, the function, the file number, the
	// function again (it starts then).
	const uint8_t fn = mode == SAVE ? 0x1D : mode == VERIFY ? 0x1E : 0x1F;
	double t = 0.8;
	core.key_in(t += 0.1, kKeyTape);
	core.key_in(t += 0.1, fn);
	if (file > 0)
		core.key_in(t += 0.1, uint8_t(file - 1));
	core.key_in(t += 0.1, fn);
	const double start = t + 0.1;
	if (mode != SAVE)
		core.tape_play(edges.data(), edges.size(), start);
	core.run_until(start);
	if (!(core.peek(0, kVvMode) & 0x10))
	{
		std::fprintf(stderr, "the unit did not go into tape mode\n");
		return 1;
	}

	// Done when the routine has put the timer back and cleared its state (0x42AE).
	const double limit = mode == SAVE ? 600.0 : start + double(audio.samples.size()) / audio.rate + 3.0;
	while (core.now() < limit)
	{
		core.run_until(core.now() + 0.01);
		if (core.now() > start + 0.5 && core.peek(0, kVvTape) == 0)
			break;
	}
	const bool finished = core.peek(0, kVvTape) == 0;
	std::printf("display: \"%s\"%s after %.1f s\n", display(core).c_str(),
		finished ? "" : " (still waiting for the tape)", core.now() - start);
	if (debug)
		for (int i = 0; i < 6; i++)
			std::printf("  %04X reached %u times\n", kMarks[i], hits[i]);

	if (mode == SAVE)
	{
		if (changes.size() < 100)
		{
			std::fprintf(stderr, "the unit wrote nothing\n");
			return 1;
		}
		const double t0 = changes.front() - 0.5;
		for (double &c : changes) c -= t0;
		if (!write_file(argv[5], renderTape(changes, changes.back() + 1.0)))
		{
			std::fprintf(stderr, "cannot write %s\n", argv[5]);
			return 1;
		}
		std::printf("wrote %s: %.1f s, %zu level changes\n", argv[5], changes.back() + 1.0, changes.size());
		return 0;
	}
	if (mode == VERIFY)
		return finished && display(core) == "good" ? 0 : 1;
	core.saveNvram(nv.data());
	std::vector<uint8_t> out = { 'A', 'X', '8', '0', 'B', 'A', 'N', 'K', 1, 64, 0, 0, 0, 0, 0, 0 };
	out.insert(out.end(), nv.begin(), nv.begin() + kBankBytes);
	if (!write_file(argv[5], out))
	{
		std::fprintf(stderr, "cannot write %s\n", argv[5]);
		return 1;
	}
	std::printf("wrote %s\n", argv[5]);
	return finished ? 0 : 1;
}
