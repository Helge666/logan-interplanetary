// SPDX-License-Identifier: BSD-3-Clause
// The score format of ax80_trace and ax80_render.  One event per line, '#' starts a comment:
//   <time_s> <hex MIDI bytes...>     e.g. "1.0 90 3c 64"
//   <time_s> key <hex code>          a panel key into the 8279 FIFO, e.g. "0.5 key 21"
//   <time_s> an <channel> <hex>      set one of IC2's A/D inputs, e.g. "0.6 an 6 80"
// MIDI and keys are queued in the core; A/D changes are applied while running.
#pragma once

#include "ax80_core.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

struct AnalogChange { double time; int channel; uint8_t value; };

/// Queues the score's MIDI and keys into `core`; returns the A/D changes in time order.
inline std::vector<AnalogChange> load_score(const char *path, alesias::AX80Core &core)
{
	std::vector<AnalogChange> an;
	std::ifstream score(path);
	std::string line;
	while (std::getline(score, line))
	{
		const auto hash = line.find('#');
		if (hash != std::string::npos) line.resize(hash);
		std::istringstream ls(line);
		double t;
		if (!(ls >> t)) continue;
		std::string word;
		if (!(ls >> word)) continue;
		if (word == "key")
		{
			std::string hex;
			if (ls >> hex) core.key_in(t, uint8_t(std::strtoul(hex.c_str(), nullptr, 16)));
		}
		else if (word == "an")
		{
			int ch; std::string hex;
			if (ls >> ch >> hex) an.push_back({ t, ch, uint8_t(std::strtoul(hex.c_str(), nullptr, 16)) });
		}
		else
			do core.midi_in(t, uint8_t(std::strtoul(word.c_str(), nullptr, 16))); while (ls >> word);
	}
	std::stable_sort(an.begin(), an.end(), [](const AnalogChange &a, const AnalogChange &b) { return a.time < b.time; });
	return an;
}

/// Runs `core` to `end`, applying the A/D changes on the way, in `step`-second slices.
template <typename Each>
inline void run_score(alesias::AX80Core &core, const std::vector<AnalogChange> &an, double end, double step, Each each)
{
	size_t next = 0;
	for (double t = step; t <= end + 1e-12; t += step)
	{
		while (next < an.size() && an[next].time < t)
		{
			core.run_until(an[next].time);
			core.set_analog(an[next].channel, an[next].value);
			next++;
		}
		core.run_until(t);
		each(t);
	}
}
