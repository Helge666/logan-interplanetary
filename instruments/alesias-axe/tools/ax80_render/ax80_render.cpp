// SPDX-License-Identifier: BSD-3-Clause
// ax80_render: run the AX-80 firmware (AX80Core) and the voice model (AX80Voices) offline
// and write the result as a WAV file.
//
//   ax80_render <mask.bin> <program.ic4> <score.txt> <seconds> <out.wav> [nvram.bin]
//
// score.txt as for ax80_trace: "<time_s> <hex bytes...>" per line, '#' starts a comment.
// Output: 48 kHz, mono, 32-bit float.  AX80_TUNE="name=value,..." overrides Tuning fields.

#include "ax80_core.h"
#include "ax80_voice.h"

#include <cmath>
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

static void put32(FILE *f, uint32_t v) { std::fwrite(&v, 4, 1, f); }
static void put16(FILE *f, uint16_t v) { std::fwrite(&v, 2, 1, f); }

static bool write_wav(const char *path, const std::vector<float> &s, int rate)
{
	FILE *f = std::fopen(path, "wb");
	if (!f) return false;
	const uint32_t bytes = uint32_t(s.size() * 4);
	std::fwrite("RIFF", 1, 4, f); put32(f, 36 + bytes);
	std::fwrite("WAVEfmt ", 1, 8, f); put32(f, 16);
	put16(f, 3); put16(f, 1); put32(f, uint32_t(rate)); put32(f, uint32_t(rate * 4)); put16(f, 4); put16(f, 32);
	std::fwrite("data", 1, 4, f); put32(f, bytes);
	std::fwrite(s.data(), 4, s.size(), f);
	std::fclose(f);
	return true;
}

static void apply_tuning(alesias::Tuning &t, const char *spec)
{
	struct Field { const char *name; double *p; } fields[] = {
		{ "masterClockHz", &t.masterClockHz }, { "rampClip", &t.rampClip },
		{ "pulseLevel", &t.pulseLevel }, { "subLevel", &t.subLevel },
		{ "mixerDrive", &t.mixerDrive }, { "mixerTaper", &t.mixerTaper },
		{ "vcfLowHz", &t.vcfLowHz }, { "vcfOctaves", &t.vcfOctaves },
		{ "resMax", &t.resMax }, { "resComp", &t.resComp }, { "filterDrive", &t.filterDrive },
		{ "vcaOffset", &t.vcaOffset }, { "cvSmoothMs", &t.cvSmoothMs }, { "noiseLevel", &t.noiseLevel },
		{ "hpfMinHz", &t.hpfMinHz }, { "hpfMaxHz", &t.hpfMaxHz },
		{ "hpfThreshold", &t.hpfThreshold }, { "outputGain", &t.outputGain },
	};
	std::istringstream ss(spec);
	std::string item;
	while (std::getline(ss, item, ','))
	{
		const auto eq = item.find('=');
		if (eq == std::string::npos) continue;
		const std::string name = item.substr(0, eq);
		bool found = false;
		for (const Field &fd : fields)
			if (name == fd.name) { *fd.p = std::atof(item.c_str() + eq + 1); found = true; }
		if (!found) std::fprintf(stderr, "unknown tuning field %s\n", name.c_str());
	}
}

int main(int argc, char **argv)
{
	if (argc < 6)
	{
		std::fprintf(stderr, "usage: %s mask.bin program.ic4 score.txt seconds out.wav [nvram.bin]\n", argv[0]);
		return 2;
	}
	constexpr int kRate = 48000, kBlock = 64;

	alesias::AX80Core core;
	const auto mask = read_file(argv[1]);
	const auto prog = read_file(argv[2]);
	if (!core.loadMaskRom(mask.data(), mask.size()) || !core.loadProgramRom(prog.data(), prog.size()))
	{
		std::fprintf(stderr, "bad ROM size (mask %zu, program %zu)\n", mask.size(), prog.size());
		return 1;
	}
	if (argc > 6)
	{
		const auto nv = read_file(argv[6]);
		if (nv.size() == alesias::AX80Core::kNvramBytes) core.loadNvram(nv.data(), nv.size());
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
		while (ls >> hex) core.midi_in(t, uint8_t(std::strtoul(hex.c_str(), nullptr, 16)));
	}

	alesias::Tuning tuning;
	if (const char *spec = std::getenv("AX80_TUNE")) apply_tuning(tuning, spec);
	alesias::AX80Voices voices(kRate, tuning);
	core.set_event_sink([&voices](const alesias::Event &e) { voices.event(e); });

	const double seconds = std::atof(argv[4]);
	std::vector<float> out(size_t(seconds * kRate) / kBlock * kBlock);
	core.power_on();
	for (size_t i = 0; i < out.size(); i += kBlock)
	{
		core.run_until(double(i + kBlock) / kRate);
		voices.render(&out[i], kBlock);
	}

	float peak = 0.0f;
	for (float s : out) peak = std::max(peak, std::fabs(s));
	if (!write_wav(argv[5], out, kRate)) { std::perror(argv[5]); return 1; }
	std::fprintf(stderr, "wrote %s: %.2f s, peak %.3f (%.1f dBFS)\n", argv[5], seconds, peak, 20.0 * std::log10(std::max(peak, 1e-9f)));
	return 0;
}
