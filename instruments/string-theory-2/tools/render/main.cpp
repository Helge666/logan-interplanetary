// Offline renderer: plays a simple note list through the DSP core and writes a 32-bit float WAV.
// Used for A/B comparison against the reference recordings (analysis/).
//
// Score format (one event per line, '#' starts a comment):
//     <start_s> <midi_note> <duration_s>
//
// Usage: logan_render <score.txt> <out.wav> [--sr 48000] [--tail 3.0] [--block 256] [--set name=value ...]
//
// --set names (values like the plugin: drawbars/envelopes 0..10):
//   treble_violin treble_viola treble_cello bass_violin bass_viola bass_cello
//   treble_attack treble_sustain bass_attack bass_sustain tuning(cents) split lowest(MIDI) direct volume(linear) pulse_scale tau_scale
//   mode (0 O, 1 ACC, 2 SOLO, 3 ORCH, 4 ORGAN) bass_bass bass_perc stereo(0/1) line_spread(ms)
//   noise hum drift tolerance (%) mains(Hz) unit gate(0/1) gate_threshold(dB) gate_range(dB) gate_release(s)
//   impedance (%) take (0, 1, ...: independent performance of the same unit)

#include <dsp/LoganEngine.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace
{
struct Event
{
    int64_t sample;
    int note;
    bool on;
};

bool writeWavFloat (const std::string& path, const std::vector<float>& interleaved, int channels, int sampleRate)
{
    std::FILE* f = std::fopen (path.c_str(), "wb");
    if (f == nullptr)
        return false;
    const uint32_t dataBytes = (uint32_t) (interleaved.size() * sizeof (float));
    auto u32 = [f] (uint32_t v) { std::fwrite (&v, 4, 1, f); };
    auto u16 = [f] (uint16_t v) { std::fwrite (&v, 2, 1, f); };
    std::fwrite ("RIFF", 1, 4, f);
    u32 (36 + dataBytes);
    std::fwrite ("WAVEfmt ", 1, 8, f);
    u32 (16);
    u16 (3); // IEEE float
    u16 ((uint16_t) channels);
    u32 ((uint32_t) sampleRate);
    u32 ((uint32_t) (sampleRate * channels * 4));
    u16 ((uint16_t) (channels * 4));
    u16 (32);
    std::fwrite ("data", 1, 4, f);
    u32 (dataBytes);
    std::fwrite (interleaved.data(), sizeof (float), interleaved.size(), f);
    return std::fclose (f) == 0;
}

bool applySetting (logan::EngineParams& p, const std::string& name, double v)
{
    static const char* drawbars[2][3] { { "treble_violin", "treble_viola", "treble_cello" },
                                        { "bass_violin", "bass_viola", "bass_cello" } };
    for (int sec = 0; sec < 2; ++sec)
    {
        for (int f = 0; f < 3; ++f)
            if (name == drawbars[sec][f])
                return p.drawbar[(size_t) sec][(size_t) f] = v / 10.0, true;
        const std::string prefix = sec == 0 ? "treble_" : "bass_";
        if (name == prefix + "attack")
            return p.attack[(size_t) sec] = v / 10.0, true;
        if (name == prefix + "sustain")
            return p.sustain[(size_t) sec] = v / 10.0, true;
    }
    if (name == "tuning") return p.tuningCents = v, true;
    if (name == "split") return p.splitKey = (int) v, true;
    if (name == "lowest") return p.lowestNote = (int) v, true;
    if (name == "direct") return p.directMix = v, true;
    if (name == "volume") return p.masterVolume = (float) v, true;
    if (name == "pulse_scale") return p.pulseScale = v, true;
    if (name == "mode") return p.mode = static_cast<logan::Mode> ((int) v), true;
    if (name == "bass_bass") return p.bassLevel = v / 10.0, true;
    if (name == "bass_perc") return p.percLevel = v / 10.0, true;
    if (name == "stereo") return p.stereo = v > 0.5, true;
    if (name == "line_spread") return p.lineSpread = v / 1000.0, true; // ms
    if (name == "noise") return p.noiseAmount = v / 100.0, true;           // %
    if (name == "hum") return p.humAmount = v / 100.0, true;               // %
    if (name == "mains") return p.mainsHz = v, true;                       // Hz
    if (name == "drift") return p.driftAmount = v / 100.0, true;           // %
    if (name == "tolerance") return p.tolerance = v / 100.0, true;         // %
    if (name == "unit") return p.unitSeed = (uint32_t) v, true;
    if (name == "gate") return p.gate = v > 0.5, true;
    if (name == "gate_threshold") return p.gateThresholdDb = v, true;
    if (name == "gate_range") return p.gateRangeDb = v, true;
    if (name == "gate_release") return p.gateRelease = v, true;
    if (name == "tau_scale") return p.tauScale = v, true;
    if (name == "impedance") return p.impedance = v / 100.0, true;                // %
    if (name == "take") return p.take = (uint32_t) v, true;
    return false;
}
} // namespace

int main (int argc, char** argv)
{
    if (argc < 3)
    {
        std::cerr << "usage: logan_render <score.txt> <out.wav> [--sr 48000] [--tail 3.0] [--block 256]\n";
        return 2;
    }
    int sampleRate = 48000;
    double tail = 3.0;
    int block = 256;
    logan::EngineParams params;
    for (int i = 3; i + 1 < argc; i += 2)
    {
        if (std::strcmp (argv[i], "--sr") == 0) sampleRate = std::atoi (argv[i + 1]);
        else if (std::strcmp (argv[i], "--tail") == 0) tail = std::atof (argv[i + 1]);
        else if (std::strcmp (argv[i], "--block") == 0) block = std::atoi (argv[i + 1]);
        else if (std::strcmp (argv[i], "--set") == 0)
        {
            const std::string kv = argv[i + 1];
            const auto eq = kv.find ('=');
            if (eq == std::string::npos || ! applySetting (params, kv.substr (0, eq), std::atof (kv.c_str() + eq + 1)))
            {
                std::cerr << "unknown setting: " << kv << "\n";
                return 2;
            }
        }
    }

    std::ifstream in (argv[1]);
    if (! in)
    {
        std::cerr << "cannot open " << argv[1] << "\n";
        return 1;
    }
    std::vector<Event> events;
    std::string line;
    while (std::getline (in, line))
    {
        line = line.substr (0, line.find ('#'));
        std::istringstream ss (line);
        double start, dur;
        int note;
        if (ss >> start >> note >> dur)
        {
            events.push_back ({ (int64_t) (start * sampleRate), note, true });
            events.push_back ({ (int64_t) ((start + dur) * sampleRate), note, false });
        }
    }
    std::stable_sort (events.begin(), events.end(), [] (const Event& a, const Event& b) { return a.sample < b.sample; });
    const int64_t total = (events.empty() ? 0 : events.back().sample) + (int64_t) (tail * sampleRate);

    logan::LoganEngine engine;
    engine.setParams (params);
    engine.prepare (sampleRate, block);

    std::vector<float> left ((size_t) block), right ((size_t) block), out;
    out.reserve ((size_t) total * 2);
    size_t next = 0;
    for (int64_t pos = 0; pos < total;)
    {
        while (next < events.size() && events[next].sample <= pos)
        {
            events[next].on ? engine.noteOn (events[next].note) : engine.noteOff (events[next].note);
            ++next;
        }
        int64_t end = std::min<int64_t> (pos + block, total);
        if (next < events.size())
            end = std::min<int64_t> (end, events[next].sample);
        const int n = (int) (end - pos);
        engine.process (left.data(), right.data(), n);
        for (int i = 0; i < n; ++i)
        {
            out.push_back (left[(size_t) i]);
            out.push_back (right[(size_t) i]);
        }
        pos = end;
    }

    if (! writeWavFloat (argv[2], out, 2, sampleRate))
    {
        std::cerr << "cannot write " << argv[2] << "\n";
        return 1;
    }
    std::cout << "wrote " << argv[2] << ": " << (double) total / sampleRate << " s @ " << sampleRate << " Hz, "
              << events.size() / 2 << " notes\n";
    return 0;
}
