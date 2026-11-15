// SPDX-License-Identifier: BSD-3-Clause
// copyright-holders:Helge Thorsten Kautz
// AX80Voices: see ax80_voice.h.  The hardware it follows: analysis/HARDWARE.md.

#include "ax80_voice.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace alesias {

namespace {

constexpr int kOversample = 4;
constexpr int kVoices = 8;
constexpr int kMaxEdges = 96;              // counter edges within one internal sample
constexpr double kPi = 3.14159265358979323846;

// Waveform switches, IC9 port C (from the parameter handlers at 0x4BC3, 0x4C15, 0x4BE5,
// 0x4C27): DCO1 saw is on when bit 2 is LOW, DCO1 pulse when bit 3 is high; DCO2 the same
// on bits 4/5; the sub is off when bit 6 is high; sync modes on bits 0/1.
struct Switches
{
	bool saw1, pulse1, saw2, pulse2, sub, sync0, sync1;
	static Switches from(uint8_t pc)
	{
		return { !(pc & 0x04), (pc & 0x08) != 0, !(pc & 0x10), (pc & 0x20) != 0,
		         !(pc & 0x40), (pc & 0x01) != 0, (pc & 0x02) != 0 };
	}
};

// polyBLEP: residual of a unit step at distance x (in samples) from the step, |x| < 1.
inline double blep_after(double x)  { return -(1.0 - x) * (1.0 - x) * 0.5; }  // sample after
inline double blep_before(double x) { return (1.0 - x) * (1.0 - x) * 0.5; }   // sample before

// Collects the band-limiting corrections of one signal; output is delayed by one sample.
struct BlepSignal
{
	double held = 0.0;      // naive value of the previous sample plus its corrections
	double corr_next = 0.0; // corrections that belong to the sample being computed

	// A step of `height` at fraction f (0..1) of the current internal sample.
	void step(double f, double height)
	{
		held      += height * blep_before(f);        // previous sample: distance f
		corr_next += height * blep_after(1.0 - f);   // this sample: distance 1 - f
	}
	// Finish the sample: returns the (delayed) output, keeps `naive` for the next one.
	double push(double naive)
	{
		const double out = held;
		held = naive + corr_next;
		corr_next = 0.0;
		return out;
	}
};

// One 8253 counter in mode 3 driving a ramp integrator.
struct Dco
{
	uint32_t n = 0, next = 0;     // divisor (0 = 65536)
	bool loaded = false, reload = false;
	double pos = 0.0;             // counter clocks spent in the current half
	bool high = true;
	double clk = 1.6387e6;        // counter clock, Hz
	double kbcv = 0.0;            // KB-CV, 0..1
	double ramp = 0.0;            // integrator, 1.0 = nominal peak

	int edges = 0;                // rising edges in this sample
	double edge_at[kMaxEdges];

	double half_len() const
	{
		const uint32_t d = n ? n : 65536;
		return high ? double((d + 1) / 2) : double(d / 2);
	}
	void write(uint16_t v)
	{
		if (!loaded) { n = v; loaded = true; pos = 0.0; high = true; return; }
		next = v;
		reload = true;              // mode 3 takes the new count at the end of the half
	}
	// Cross into the next half; returns true for a rising edge.
	bool toggle()
	{
		if (reload) { n = next; reload = false; }
		high = !high;
		pos = 0.0;
		return high;
	}
	// Advance by `clocks` counter clocks; record rising-edge times (fractions of the
	// sample) given the sample started at fraction f0 and lasts `span` fractions.
	void advance(double clocks, double f0, double span)
	{
		if (!loaded) return;
		double left = clocks;
		const double per = span / clocks;
		while (true)
		{
			const double to_edge = half_len() - pos;
			if (to_edge > left) { pos += left; return; }
			left -= to_edge;
			if (toggle() && edges < kMaxEdges)
				edge_at[edges++] = f0 + (clocks - left) * per;
		}
	}
	// Hard sync: the GATE pulse restarts the counter.  If the output was low it goes
	// high at once (a rising edge, the ramp resets); if it was high it stays high and the
	// half starts again, so the ramp keeps rising.
	bool restart()
	{
		if (!loaded) return false;
		if (reload) { n = next; reload = false; }
		const bool rising = !high;
		high = true;
		pos = 0.0;
		return rising;
	}
};

struct OnePole
{
	double a = 1.0, y = 0.0;
	void set(double hz, double fs) { a = 1.0 - std::exp(-2.0 * kPi * hz / fs); }
	double operator()(double x) { y += a * (x - y); return y; }
};

struct Voice
{
	Dco d1, d2;
	double pw = 0.0;               // shared, copied per sample
	bool pulse1 = false, sub = false, pulse2 = false;
	BlepSignal sig_saw1, sig_pulse1, sig_sub, sig_saw2, sig_pulse2;

	// CEM3372
	double vcf_word = 0.0, vca_word = 0.0;
	OnePole vcf_s, vca_s;
	double s[4] = {};              // filter stage states (TPT integrators)
	double dcA = 0.0, dcB = 0.0;   // input coupling (10 uF into the CEM's 1k/900R)
	uint32_t noise = 1;            // LCG for the circuit noise

	// This voice's tolerances (Tuning::unitSeed); the nominal values leave every sample
	// exactly as it was without them.
	double slope1 = 1.0, slope2 = 1.0;  // ramp slope (KB-CV integrator: R, C, NJM4558)
	double slice = 0.0;            // DCO1's slice comparator offset, of the nominal ramp
	double vcfOct = 0.0;           // CEM3372 cutoff offset, octaves
	double vcaGain = 1.0;          // CEM3372 final VCA gain
};

// splitmix64: the tolerances of a unit from its seed (any seed gives the same unit again).
struct UnitRandom
{
	uint64_t s;
	uint64_t next()
	{
		uint64_t z = (s += 0x9e3779b97f4a7c15ull);
		z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
		z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
		return z ^ (z >> 31);
	}
	double uniform() { return double(next() >> 11) * (1.0 / 9007199254740992.0); }
	/// Normal, sigma 1, cut at +-2.5 (a part outside that would have been sorted out).
	double normal()
	{
		const double u1 = std::max(uniform(), 1e-12), u2 = uniform();
		return std::clamp(std::sqrt(-2.0 * std::log(u1)) * std::cos(2.0 * kPi * u2), -2.5, 2.5);
	}
};

// Spreads at Tuning::tolerance 1 (one sigma).  Guesses, to be judged by ear; whether the
// voice board trims any of them per voice is not checked yet.
constexpr double kSlopeSigma = 0.01;       // 1 % (resistor, capacitor)
constexpr double kSliceSigma = 0.005;      // comparator offset against a 1.0 ramp
constexpr double kVcfOctSigma = 0.03;      // about 2 % of cutoff
constexpr double kVcaDbSigma = 0.2;

} // namespace

struct AX80Voices::Impl
{
	Tuning t;
	double fs_out, fs;             // output and internal rate
	double time_now = 0.0;         // time of the next output sample
	uint64_t internal_n = 0;

	Voice v[kVoices];
	uint16_t cv[5][8] = {};
	uint8_t clock_sel = 0x22;
	Switches sw = Switches::from(0x00);

	OnePole hpf_cv;
	double hp_state = 0.0;

	// Events waiting for their time (fixed ring, no allocation).
	static constexpr int kQueue = 8192;
	std::array<Event, kQueue> queue;
	int q_head = 0, q_tail = 0;

	// Decimation FIR (windowed sinc, 4x -> 1x).
	static constexpr int kTaps = 64;
	double fir[kTaps];
	double hist[kTaps] = {};
	int hist_pos = 0;

	Impl(double sr, const Tuning &tu) : t(tu), fs_out(sr), fs(sr * kOversample)
	{
		const double fc = 0.45 / kOversample;     // of the internal rate
		double sum = 0.0;
		for (int i = 0; i < kTaps; i++)
		{
			const double x = i - (kTaps - 1) / 2.0;
			const double sinc = x == 0.0 ? 2.0 * fc : std::sin(2.0 * kPi * fc * x) / (kPi * x);
			const double w = 0.42 - 0.5 * std::cos(2.0 * kPi * i / (kTaps - 1)) + 0.08 * std::cos(4.0 * kPi * i / (kTaps - 1));
			fir[i] = sinc * w;
			sum += fir[i];
		}
		for (double &c : fir) c /= sum;
		for (int i = 0; i < kVoices; i++) v[i].noise = 0x9e3779b9u * uint32_t(i + 1);
		if (t.unitSeed != 0)
		{
			UnitRandom r { 0x41583830ull ^ (uint64_t(t.unitSeed) << 32) };
			const double k = t.tolerance;
			for (Voice &vo : v)
			{
				vo.noise = uint32_t(r.next()) | 1u;
				vo.sub = (r.next() >> 40) & 1;         // the flip-flop as it came up
				vo.slope1 = 1.0 + k * kSlopeSigma * r.normal();
				vo.slope2 = 1.0 + k * kSlopeSigma * r.normal();
				vo.slice = k * kSliceSigma * r.normal();
				vo.vcfOct = k * kVcfOctSigma * r.normal();
				vo.vcaGain = std::pow(10.0, k * kVcaDbSigma * r.normal() / 20.0);
			}
		}
		for (Voice &vo : v)
		{
			vo.vcf_s.set(1000.0 / (2.0 * kPi * t.cvSmoothMs), fs);
			vo.vca_s.set(1000.0 / (2.0 * kPi * t.cvSmoothMs), fs);
		}
		hpf_cv.set(1.0 / (2.0 * kPi * 0.24), fs);  // R20 24k / C47 10 uF
		apply_clock();
	}

	double clock_for(int sel) const
	{
		// One-hot select of the 74LS293 taps: bit 0 = /2 (4'), 1 = /4 (8'), 2 = /8 (16').
		for (int b = 0; b < 4; b++)
			if (sel & (1 << b)) return t.masterClockHz / double(2 << b);
		return t.masterClockHz / 4.0;
	}
	void apply_clock()
	{
		const double c1 = clock_for(clock_sel & 0x0f), c2 = clock_for(clock_sel >> 4);
		for (Voice &vo : v) { vo.d1.clk = c1; vo.d2.clk = c2; }
	}

	void apply(const Event &e)
	{
		switch (e.kind)
		{
		case Event::CV:
		{
			const int mux = e.index / 8, ch = e.index % 8;
			if (mux > 4) break;
			cv[mux][ch] = e.value;
			const double x = e.value / 65535.0;
			if (mux == 0) v[ch].d1.kbcv = x;
			else if (mux == 1) v[ch].d2.kbcv = x;
			else if (mux == 3) v[ch].vca_word = x;
			else if (mux == 4) v[ch].vcf_word = x;
			break;
		}
		case Event::COUNTER:
			if (e.index < 16)
			{
				Voice &vo = v[e.index / 2];
				(e.index & 1 ? vo.d2 : vo.d1).write(e.value);
			}
			break;
		case Event::WAVE_SWITCH:
			sw = Switches::from(uint8_t(e.value));
			break;
		case Event::CLOCK:
			clock_sel = uint8_t(e.value);
			apply_clock();
			break;
		default:
			break;
		}
	}

	double mixer_gain(double x) const
	{
		const double k = t.mixerTaper;
		return (std::exp(k * x) - 1.0) / (std::exp(k) - 1.0);
	}

	// One internal sample of one voice.
	double voice_sample(Voice &vo, double pw_thr)
	{
		const double rate_ref = 1.0 / (t.rampSecondsRef * fs);   // ramp per sample at KB-CV 1
		Dco &a = vo.d1, &b = vo.d2;

		// --- DCO1: counter edges, ramp resets, pulse and sub ------------------------------
		a.edges = 0;
		a.advance(a.clk / fs, 0.0, 1.0);
		const double s1 = a.kbcv * rate_ref * vo.slope1;
		pw_thr += vo.slice;
		double f_prev = 0.0;
		auto ramp1_segment = [&](double f_to) {
			// pulse / sub edges where the ramp crosses the threshold inside [f_prev, f_to)
			if (!vo.pulse1 && s1 > 0.0)
			{
				const double fx = f_prev + (pw_thr - a.ramp) / s1;
				if (a.ramp + s1 * (f_to - f_prev) >= pw_thr && fx < f_to)
				{
					const double fc = std::max(fx, f_prev);
					vo.pulse1 = true;
					vo.sig_pulse1.step(fc, t.pulseLevel);
					vo.sub = !vo.sub;
					vo.sig_sub.step(fc, vo.sub ? t.subLevel : -t.subLevel);
				}
			}
			a.ramp = std::min(a.ramp + s1 * (f_to - f_prev), t.rampClip);
			f_prev = f_to;
		};
		for (int i = 0; i < a.edges; i++)
		{
			const double fe = a.edge_at[i];
			ramp1_segment(fe);
			vo.sig_saw1.step(fe, -a.ramp);
			a.ramp = 0.0;
			if (vo.pulse1) { vo.pulse1 = false; vo.sig_pulse1.step(fe, -t.pulseLevel); }
		}
		ramp1_segment(1.0);

		// --- DCO2: counter edges, hard sync from DCO1, ramp, fixed slice ------------------
		b.edges = 0;
		const bool hard = sw.sync0;            // which bit is HARD is still open
		const double clocks2 = b.clk / fs;
		if (hard && a.edges)
		{
			double f0 = 0.0;
			for (int i = 0; i < a.edges; i++)
			{
				const double fe = a.edge_at[i];
				b.advance(clocks2 * (fe - f0), f0, fe - f0);
				if (b.restart() && b.edges < kMaxEdges) b.edge_at[b.edges++] = fe;
				f0 = fe;
			}
			b.advance(clocks2 * (1.0 - f0), f0, 1.0 - f0);
		}
		else
			b.advance(clocks2, 0.0, 1.0);

		const double s2 = b.kbcv * rate_ref * vo.slope2;
		f_prev = 0.0;
		auto ramp2_segment = [&](double f_to) {
			if (!vo.pulse2 && s2 > 0.0)
			{
				const double fx = f_prev + (0.5 - b.ramp) / s2;
				if (b.ramp + s2 * (f_to - f_prev) >= 0.5 && fx < f_to)
				{
					vo.pulse2 = true;
					vo.sig_pulse2.step(std::max(fx, f_prev), t.pulseLevel);
				}
			}
			b.ramp = std::min(b.ramp + s2 * (f_to - f_prev), t.rampClip);
			f_prev = f_to;
		};
		for (int i = 0; i < b.edges; i++)
		{
			const double fe = b.edge_at[i];
			ramp2_segment(fe);
			vo.sig_saw2.step(fe, -b.ramp);
			b.ramp = 0.0;
			if (vo.pulse2) { vo.pulse2 = false; vo.sig_pulse2.step(fe, -t.pulseLevel); }
		}
		ramp2_segment(1.0);

		const double saw1 = vo.sig_saw1.push(a.ramp);
		const double p1   = vo.sig_pulse1.push(vo.pulse1 ? t.pulseLevel : 0.0);
		const double sb   = vo.sig_sub.push(vo.sub ? t.subLevel : 0.0);
		const double saw2 = vo.sig_saw2.push(b.ramp);
		const double p2   = vo.sig_pulse2.push(vo.pulse2 ? t.pulseLevel : 0.0);

		// --- Mixer: switches, coupling, CEM3372 input VCAs --------------------------------
		double inA = (sw.saw1 ? saw1 : 0.0) + (sw.pulse1 ? p1 : 0.0) + (sw.sub ? sb : 0.0);
		double inB = (sw.saw2 ? saw2 : 0.0) + (sw.pulse2 ? p2 : 0.0);
		const double dc_a = 2.0 * kPi * 16.0 / fs;               // 10 uF into ~1k
		vo.dcA += dc_a * (inA - vo.dcA); inA -= vo.dcA;
		vo.dcB += dc_a * (inB - vo.dcB); inB -= vo.dcB;
		const double dr = t.mixerDrive;
		const double mix = mixer_gain(cv[2][2] / 65535.0) * std::tanh(dr * inA) / dr
		                 + mixer_gain(cv[2][3] / 65535.0) * std::tanh(dr * inB) / dr;

		// --- Filter: 4 TPT one-poles, global feedback, tanh at the input ------------------
		const double vcf = vo.vcf_s(vo.vcf_word);
		const double fc = std::min(t.vcfLowHz * std::exp2(t.vcfOctaves * vcf + vo.vcfOct), 0.42 * fs);
		const double g = std::tan(kPi * fc / fs);
		const double G = g / (1.0 + g);
		const double k = t.resMax * (cv[2][1] / 65535.0);
		// Each stage (TPT): v = (x - s) G, y = v + s, s = y + v, so y = G x + (1 - G) s.
		// Four in a row: y4 = G^4 u + sigma.  Zero-delay feedback u = x - k y4, solved for
		// the linear part; the tanh then acts on that estimate.
		const double G4 = G * G * G * G;
		double sigma = 0.0, gpow = 1.0;
		for (int i = 3; i >= 0; i--) { sigma += gpow * vo.s[i] * (1.0 - G); gpow *= G; }
		const double comp = 1.0 + t.resComp * k;
		vo.noise = vo.noise * 1664525u + 1013904223u;
		const double hiss = t.noiseLevel * (double(vo.noise >> 8) / double(1u << 24) - 0.5);
		const double x_in = comp * (mix + hiss);
		const double u_lin = (x_in - k * sigma) / (1.0 + k * G4);
		const double fd = t.filterDrive;
		double u = std::tanh(fd * u_lin) / fd;
		for (int i = 0; i < 4; i++)
		{
			const double vv = (u - vo.s[i]) * G;
			const double y = vv + vo.s[i];
			vo.s[i] = y + vv;
			u = y;
		}

		// --- Final VCA: linear current gain, off below ~85 mV -----------------------------
		const double vca = vo.vca_s(vo.vca_word);
		const double gain = std::max(0.0, (vca - t.vcaOffset) / (1.0 - t.vcaOffset));
		return u * gain * vo.vcaGain;
	}

	double hpf_sample(double x)
	{
		const double c = hpf_cv(cv[2][4] / 65535.0);
		const double on = std::max(0.0, (c - t.hpfThreshold) / (1.0 - t.hpfThreshold));
		const double fc = t.hpfMinHz + (t.hpfMaxHz - t.hpfMinHz) * on;
		const double g = std::tan(kPi * fc / fs);
		const double G = g / (1.0 + g);
		const double vv = (x - hp_state) * G;
		const double lp = vv + hp_state;
		hp_state = lp + vv;
		return x - lp;
	}

	void render(float *out, int frames)
	{
		for (int i = 0; i < frames; i++)
		{
			double acc = 0.0;
			for (int o = 0; o < kOversample; o++)
			{
				const double tn = double(internal_n) / fs;
				while (q_head != q_tail && queue[q_head].time <= tn)
				{
					apply(queue[q_head]);
					q_head = (q_head + 1) & (kQueue - 1);
				}
				const double pw_thr = 0.5 + 0.5 * (cv[2][0] / 65535.0);
				double sum = 0.0;
				for (Voice &vo : v) sum += voice_sample(vo, pw_thr);
				const double y = hpf_sample(sum) * t.outputGain;
				hist[hist_pos] = y;
				hist_pos = (hist_pos + 1) % kTaps;
				internal_n++;
				if (o == kOversample - 1)
				{
					for (int k = 0; k < kTaps; k++)
						acc += fir[k] * hist[(hist_pos + k) % kTaps];
				}
			}
			out[i] = float(acc);
		}
		time_now = double(internal_n) / fs;
	}
};

AX80Voices::AX80Voices(double sampleRate, const Tuning &t) : m(new Impl(sampleRate, t)) {}
AX80Voices::~AX80Voices() = default;

void AX80Voices::event(const Event &e)
{
	const int next = (m->q_tail + 1) & (Impl::kQueue - 1);
	if (next == m->q_head) return;            // full: drop (the caller renders too rarely)
	m->queue[m->q_tail] = e;
	m->q_tail = next;
}

void AX80Voices::render(float *out, int frames) { m->render(out, frames); }
double AX80Voices::time() const { return m->time_now; }
Tuning &AX80Voices::tuning() { return m->t; }

} // namespace alesias
