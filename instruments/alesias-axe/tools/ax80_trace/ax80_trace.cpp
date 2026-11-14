// SPDX-License-Identifier: BSD-3-Clause
// ax80_trace: run the AX-80 firmware on AX80Core, feed it MIDI, write what it sends to the
// voice board as CSV.
//
//   ax80_trace <mask.bin> <program.ic4> <score.txt> <seconds> [out.csv] [nvram.bin]
//
// score.txt: one MIDI message per line, "<time_s> <hex bytes...>", '#' starts a comment,
// e.g. "1.0 90 3c 64".  out.csv: time,kind,index,value (kind: cv, ctr, mode, wave, port, kdc, clock).
// nvram.bin (4 KB): loaded before power-on if it exists, written back at the end.

#include "ax80_core.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

static std::vector<uint8_t> read_file(const char *path)
{
	std::ifstream f(path, std::ios::binary);
	return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

int main(int argc, char **argv)
{
	if (argc < 5)
	{
		std::fprintf(stderr, "usage: %s mask.bin program.ic4 score.txt seconds [out.csv] [nvram.bin]\n", argv[0]);
		return 2;
	}
	alesias::AX80Core core;
	const auto mask = read_file(argv[1]);
	const auto prog = read_file(argv[2]);
	if (!core.loadMaskRom(mask.data(), mask.size()) || !core.loadProgramRom(prog.data(), prog.size()))
	{
		std::fprintf(stderr, "bad ROM size (mask %zu, program %zu)\n", mask.size(), prog.size());
		return 1;
	}
	const char *nvpath = argc > 6 ? argv[6] : nullptr;
	if (nvpath)
	{
		const auto nv = read_file(nvpath);
		if (nv.size() == alesias::AX80Core::kNvramBytes)
			core.loadNvram(nv.data(), nv.size());
	}

	std::ifstream score(argv[3]);
	std::string line;
	while (std::getline(score, line))
	{
		const auto hash = line.find('#');
		if (hash != std::string::npos) line.resize(hash);
		std::istringstream ls(line);
		double t;
		if (!(ls >> t)) continue;
		std::string hex;
		while (ls >> hex)
			core.midi_in(t, uint8_t(std::strtoul(hex.c_str(), nullptr, 16)));
	}

	FILE *out = argc > 5 ? std::fopen(argv[5], "w") : stdout;
	if (!out) { std::perror(argv[5]); return 1; }
	std::fprintf(out, "time,kind,index,value\n");
	static const char *kinds[] = { "cv", "ctr", "mode", "wave", "port", "kdc", "clock" };
	core.set_event_sink([out](const alesias::Event &e) {
		std::fprintf(out, "%.6f,%s,%u,%u\n", e.time, kinds[e.kind], unsigned(e.index), unsigned(e.value));
	});
	core.set_log_sink([](const char *s) { std::fprintf(stderr, "%s", s); });

	// AX80_PCWATCH="0:4028,1:0123": log each time CPU 0/1 reaches one of these addresses.
	if (const char *w = std::getenv("AX80_PCWATCH"))
	{
		static std::vector<std::pair<int, uint16_t>> watch;
		std::istringstream ws(w);
		std::string item;
		while (std::getline(ws, item, ','))
		{
			const auto colon = item.find(':');
			const int cpu = colon == std::string::npos ? 0 : std::atoi(item.c_str());
			watch.push_back({ cpu, uint16_t(std::strtoul(item.c_str() + (colon == std::string::npos ? 0 : colon + 1), nullptr, 16)) });
		}
		for (int cpu = 0; cpu < 2; cpu++)
			core.set_pc_hook(cpu, [cpu, &core](uint16_t pc) {
				for (const auto &x : watch)
					if (x.first == cpu && x.second == pc)
					{
						std::fprintf(stderr, "%.6f cpu%d pc %04x", core.now(), cpu, pc);
						// AX80_PEEK="ff26,ff28": bytes to show with each hit (as that CPU sees them)
						if (const char *p = std::getenv("AX80_PEEK"))
						{
							std::istringstream ps(p);
							std::string a;
							while (std::getline(ps, a, ','))
							{
								const auto addr = uint16_t(std::strtoul(a.c_str(), nullptr, 16));
								std::fprintf(stderr, " [%04x]=%02x", addr, core.peek(cpu, addr));
							}
						}
						std::fprintf(stderr, "\n");
					}
			});
	}

	core.power_on();
	core.run_until(std::atof(argv[4]));

	if (out != stdout) std::fclose(out);
	if (nvpath)
	{
		std::vector<uint8_t> nv(alesias::AX80Core::kNvramBytes);
		core.saveNvram(nv.data());
		if (FILE *f = std::fopen(nvpath, "wb")) { std::fwrite(nv.data(), 1, nv.size(), f); std::fclose(f); }
	}
	return 0;
}
