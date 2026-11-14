// SPDX-License-Identifier: BSD-3-Clause
// copyright-holders:Helge Thorsten Kautz
/***************************************************************************************
    The AX-80's cassette signal as audio, both ways, for AX80Core's tape input and output.

    The unit writes a square wave on IC2 PC7 (one long cycle for a 0 bit, two short ones for
    a 1, analysis/HARDWARE.md "Tape") and reads back only the times at which the input
    changes level (PC2, through a comparator).  So:
      - readWav() and tapeEdges(): a recording (a WAV of a tape) into those times;
      - renderTape(): the output's level changes into a WAV that a unit, or this one,
        can load again.
    No allocation-free promises here: call these off the audio thread.
***************************************************************************************/

#ifndef ALESIAS_AXE_AX80_TAPE_H
#define ALESIAS_AXE_AX80_TAPE_H

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace alesias {

/// A digit of the unit's LED display (the firmware's codes at VV:04..VV:07, segments
/// gfedcba, bit 7 the dot) as the letter or number it shows; '?' for other patterns.
inline char sevenSegChar(uint8_t code)
{
	static const struct { uint8_t seg; char c; } kMap[] = {
		{ 0x00, ' ' }, { 0x3F, '0' }, { 0x06, '1' }, { 0x5B, '2' }, { 0x4F, '3' }, { 0x66, '4' },
		{ 0x6D, '5' }, { 0x7D, '6' }, { 0x07, '7' }, { 0x27, '7' }, { 0x7F, '8' }, { 0x6F, '9' },
		{ 0x77, 'A' }, { 0x7C, 'b' }, { 0x39, 'C' }, { 0x58, 'c' }, { 0x5E, 'd' }, { 0x79, 'E' },
		{ 0x71, 'F' }, { 0x3D, 'G' }, { 0x76, 'H' }, { 0x74, 'h' }, { 0x30, 'I' }, { 0x10, 'i' },
		{ 0x0E, 'J' }, { 0x38, 'L' }, { 0x54, 'n' }, { 0x37, 'N' }, { 0x5C, 'o' }, { 0x73, 'P' },
		{ 0x67, 'q' }, { 0x50, 'r' }, { 0x78, 't' }, { 0x3E, 'U' }, { 0x1C, 'u' }, { 0x6E, 'y' },
		{ 0x40, '-' }, { 0x08, '_' }, { 0x48, '=' },
	};
	for (const auto &m : kMap)
		if (m.seg == (code & 0x7F))
			return m.c;
	return '?';
}

/// A recording, its channels mixed to one.
struct TapeAudio
{
	double rate = 0.0;
	std::vector<float> samples;
};

namespace tape_detail {
inline uint32_t le32(const uint8_t *p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }
inline uint16_t le16(const uint8_t *p) { return uint16_t(p[0] | p[1] << 8); }
inline void put32(std::vector<uint8_t> &v, uint32_t x) { for (int i = 0; i < 4; i++) v.push_back(uint8_t(x >> (8 * i))); }
inline void put16(std::vector<uint8_t> &v, uint16_t x) { v.push_back(uint8_t(x)); v.push_back(uint8_t(x >> 8)); }
} // namespace tape_detail

/// A WAV file (PCM 8/16/24/32 bit or 32-bit float, any number of channels).  False and why
/// for anything else.
inline bool readWav(const std::vector<uint8_t> &f, TapeAudio &out, std::string &why)
{
	using namespace tape_detail;
	if (f.size() < 12 || std::memcmp(f.data(), "RIFF", 4) != 0 || std::memcmp(f.data() + 8, "WAVE", 4) != 0)
	{
		why = "is no WAV file";
		return false;
	}
	unsigned format = 0, channels = 0, bits = 0;
	double rate = 0.0;
	const uint8_t *data = nullptr;
	size_t dataBytes = 0;
	for (size_t p = 12; p + 8 <= f.size(); )
	{
		const uint32_t size = le32(f.data() + p + 4);
		const uint8_t *body = f.data() + p + 8;
		const size_t avail = std::min<size_t>(size, f.size() - p - 8);
		if (std::memcmp(f.data() + p, "fmt ", 4) == 0 && avail >= 16)
		{
			format = le16(body);
			channels = le16(body + 2);
			rate = double(le32(body + 4));
			bits = le16(body + 14);
			if (format == 0xFFFE && avail >= 26)
				format = le16(body + 24);       // WAVE_FORMAT_EXTENSIBLE: the sub-format
		}
		else if (std::memcmp(f.data() + p, "data", 4) == 0)
		{
			data = body;
			dataBytes = avail;
		}
		p += 8 + size + (size & 1);
	}
	const bool pcm = format == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32);
	const bool flt = format == 3 && bits == 32;
	if (data == nullptr || channels == 0 || rate < 4000.0 || !(pcm || flt))
	{
		why = "is a WAV file this cannot read (PCM 8-32 bit or 32-bit float only)";
		return false;
	}
	const size_t bps = bits / 8, frame = bps * channels, frames = dataBytes / frame;
	out.rate = rate;
	out.samples.assign(frames, 0.0f);
	for (size_t i = 0; i < frames; i++)
	{
		double sum = 0.0;
		for (unsigned c = 0; c < channels; c++)
		{
			const uint8_t *s = data + i * frame + c * bps;
			double v;
			if (flt) { float x; std::memcpy(&x, s, 4); v = x; }
			else if (bits == 8) v = (double(s[0]) - 128.0) / 128.0;
			else if (bits == 16) v = double(int16_t(le16(s))) / 32768.0;
			else if (bits == 24) v = double(int32_t(uint32_t(s[0]) << 8 | uint32_t(s[1]) << 16 | uint32_t(s[2]) << 24) >> 8) / 8388608.0;
			else v = double(int32_t(le32(s))) / 2147483648.0;
			sum += v;
		}
		out.samples[i] = float(sum / channels);
	}
	return true;
}

/// The times (seconds from the recording's start) at which a comparator on the unit's tape
/// input would change level: the signal without its DC, a Schmitt trigger at a fraction of
/// its recent peak (a tape's level wanders), each change placed at the zero crossing that
/// led to it, between samples.
inline std::vector<double> tapeEdges(const TapeAudio &a)
{
	std::vector<double> edges;
	if (a.samples.empty() || a.rate <= 0.0)
		return edges;
	const double hp = std::exp(-2.0 * 3.14159265358979323846 * 30.0 / a.rate);      // DC block at 30 Hz
	const double decay = std::exp(-1.0 / (0.05 * a.rate));        // peak follower, 50 ms
	double x1 = 0.0, y1 = 0.0, env = 0.0, lastCross = 0.0;
	int state = 0;                                                // 0 unknown, +1, -1
	for (size_t i = 0; i < a.samples.size(); i++)
	{
		const double x = a.samples[i];
		const double y = hp * (y1 + x - x1);
		env = std::max(std::fabs(y), env * decay);
		if ((y >= 0.0) != (y1 >= 0.0) && i > 0)
			lastCross = (double(i) - 1.0 + y1 / (y1 - y)) / a.rate;   // where it crossed zero
		const double h = std::max(0.2 * env, 1.0e-3);
		const int want = y > h ? 1 : y < -h ? -1 : state;
		if (want != state)
		{
			if (state != 0)
				edges.push_back(lastCross);
			state = want;
		}
		x1 = x;
		y1 = y;
	}
	return edges;
}

/// The unit's output as a WAV (mono, 16 bit): the level changes at `changes` (seconds from
/// the start, ascending; low at the start), `seconds` long, at +-half scale.  Each sample is
/// the mean level over its time, so the edges stay where they were.
inline std::vector<uint8_t> renderTape(const std::vector<double> &changes, double seconds, double rate = 44100.0)
{
	using namespace tape_detail;
	const size_t n = size_t(std::max(0.0, seconds) * rate);
	std::vector<uint8_t> w;
	w.reserve(44 + n * 2);
	w.insert(w.end(), { 'R', 'I', 'F', 'F' });
	put32(w, uint32_t(36 + n * 2));
	w.insert(w.end(), { 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ' });
	put32(w, 16);
	put16(w, 1);
	put16(w, 1);
	put32(w, uint32_t(rate));
	put32(w, uint32_t(rate * 2));
	put16(w, 2);
	put16(w, 16);
	w.insert(w.end(), { 'd', 'a', 't', 'a' });
	put32(w, uint32_t(n * 2));
	size_t k = 0;
	int level = 0;
	for (size_t i = 0; i < n; i++)
	{
		const double t0 = double(i) / rate, t1 = double(i + 1) / rate;
		double high = 0.0, t = t0;
		while (k < changes.size() && changes[k] < t1)
		{
			const double c = std::max(changes[k], t0);
			if (level) high += c - t;
			t = c;
			level ^= 1;
			k++;
		}
		if (level) high += t1 - t;
		const double v = (high * rate * 2.0 - 1.0) * 0.5;               // -0.5 .. +0.5
		put16(w, uint16_t(int16_t(std::lround(v * 32767.0))));
	}
	return w;
}

} // namespace alesias

#endif // ALESIAS_AXE_AX80_TAPE_H
