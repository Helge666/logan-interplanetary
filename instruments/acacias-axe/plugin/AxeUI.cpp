// SPDX-License-Identifier: GPL-3.0-or-later
//
// Acacia's Axe -- the panel.  The AX-80 shows each parameter as a bar of fluorescent
// segments, picked with a key and set with one data knob; here every parameter is a fader
// of its own whose slot is such a bar.  The faders move the firmware's own edit mode
// (AxePlugin.cpp), and follow what the firmware has: another program moves them all.
// Under the panel a bar for what the unit does not have (status line, the standalone's
// MIDI IN).  Size handling, the bar and the ROM setup follow the Ostrich panels.

#include "DistrhoUI.hpp"
#include "DistrhoStandaloneUtils.hpp"
#include "AxeShared.hpp"
#include "../../../shared/plugin/Folders.hpp"
#include "../../../shared/plugin/PanelSize.hpp"
#include "../../../shared/plugin/StandaloneBar.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

START_NAMESPACE_DISTRHO

namespace {

using namespace axe;
using Rect = ostrich::BarRect;
using Clock = std::chrono::steady_clock;

constexpr float kW = 1240.0f, kH = 600.0f;
constexpr float kBarH = 30.0f, kBarY = kH - kBarH;

// ---- colours -----------------------------------------------------------------------------

const Color kBody(28, 29, 32), kBodyEdge(60, 62, 68), kInk(222, 224, 228), kInkDim(140, 143, 150);
const Color kSection(20, 21, 24), kSectionEdge(52, 54, 60);
// The fluorescent display: the unit's cyan when lit, a dark trace of it when not; the
// program number in red LEDs (as on the owner's panel photo).
const Color kVfd(80, 210, 240), kVfdDim(16, 44, 54), kVfdGlass(7, 11, 14);
const Color kVfdRed(255, 70, 45), kVfdRedDim(52, 16, 12);     // the selected parameter's mark
const Color kLed(255, 50, 40), kLedDim(60, 12, 10), kLedGlass(18, 6, 6);

// ---- the faders --------------------------------------------------------------------------

constexpr float kColW = 40.0f, kGroupGap = 18.0f, kSectionPad = 10.0f;
constexpr float kFaderTop = 34.0f;              // below the section's titles
constexpr float kRowH = 236.0f;
constexpr float kRow0 = 76.0f, kRow1 = kRow0 + kRowH + 10.0f;

struct Group { const char *title; uint8_t params[6]; uint8_t count; };
struct Section { const char *title; float row; Group groups[4]; uint8_t count; };

// Parameter numbers (1-based, the unit's); a section's groups side by side.
const Section kSections[] = {
	{ "OSC-1", kRow0, { { "", { 1, 2, 3, 4, 5, 6 }, 6 } }, 1 },
	{ "OSC-2", kRow0, { { "", { 7, 8, 9, 10, 13 }, 5 }, { "EG", { 11, 12 }, 2 } }, 2 },
	{ "VCF",   kRow0, { { "", { 14, 15, 16, 17, 18 }, 5 }, { "", { 19 }, 1 } }, 2 },
	{ "VCA",   kRow0, { { "", { 31, 32 }, 2 } }, 1 },
	{ "LFO",   kRow1, { { "OSC-1", { 20, 21, 22, 23 }, 4 }, { "OSC-2", { 33, 34, 35, 36 }, 4 },
	                    { "VCF", { 37, 38, 39, 40 }, 4 }, { "", { 24 }, 1 } }, 4 },
	{ "EG",    kRow1, { { "EG-1", { 25, 26, 27, 28, 29 }, 5 }, { "EG-2", { 41, 42, 43, 44, 45 }, 5 },
	                    { "", { 30 }, 1 } }, 3 },
};
constexpr int kNumSections = int(sizeof(kSections) / sizeof(kSections[0]));

/// Where each section and fader sits, computed once.
struct Layout
{
	Rect section[kNumSections];
	Rect group[kNumSections][4];
	Rect fader[kNumProgParams];

	Layout()
	{
		float x[2] = { 20.0f, 20.0f };
		for (int s = 0; s < kNumSections; s ++)
		{
			const Section &sec = kSections[s];
			const int r = sec.row == kRow0 ? 0 : 1;
			float gx = x[r] + kSectionPad;
			for (int g = 0; g < sec.count; g ++)
			{
				const Group &grp = sec.groups[g];
				group[s][g] = { gx, sec.row + 20.0f, float(grp.count) * kColW, 14.0f };
				for (int i = 0; i < grp.count; i ++)
					fader[grp.params[i] - 1] = { gx + float(i) * kColW, sec.row + kFaderTop, kColW, kRowH - kFaderTop - 6.0f };
				gx += float(grp.count) * kColW + (g + 1 < sec.count ? kGroupGap : 0.0f);
			}
			section[s] = { x[r], sec.row, gx + kSectionPad - x[r], kRowH };
			x[r] = gx + kSectionPad + 14.0f;
		}
	}
};
const Layout &layout()
{
	static const Layout l;
	return l;
}

// Inside a fader's rect: the name on top, the bar, the value under it.
constexpr float kBarTop = 22.0f, kBarBottom = 26.0f, kSlotW = 12.0f, kSegments = 25.0f;

inline Rect barRect(const Rect &f)
{
	return { f.x + (f.w - kSlotW) / 2, f.y + kBarTop, kSlotW, f.h - kBarTop - kBarBottom };
}

// ---- the header ----------------------------------------------------------------------------

// The display: the number in LEDs, then a factory program's name as the panel prints it.
const Rect kProgDisplay { 470.0f, 16.0f, 290.0f, 44.0f };
constexpr float kProgNumberW = 96.0f;
const Rect kProgName    { kProgDisplay.x + kProgNumberW, kProgDisplay.y, kProgDisplay.w - kProgNumberW, kProgDisplay.h };
const Rect kProgDown    { kProgDisplay.x - 34.0f, 24.0f, 28.0f, 28.0f };
const Rect kProgUp      { kProgDisplay.x + kProgDisplay.w + 6.0f, 24.0f, 28.0f, 28.0f };
const Rect kWrite       { kProgUp.x + kProgUp.w + 22.0f, 26.0f, 70.0f, 24.0f };
const Rect kBank        { kWrite.x + kWrite.w + 8.0f, 26.0f, 70.0f, 24.0f };
const Rect kTape        { kBank.x + kBank.w + 8.0f, 26.0f, 70.0f, 24.0f };
const Rect kKnob        { 1150.0f, 12.0f, 50.0f, 50.0f };

// The bar: MIDI IN and BUFFER (the standalone) at the right, the status line takes the rest.
constexpr float kBarBtnH = 18.0f, kBarBtnY = kBarY + (kBarH - kBarBtnH) / 2;
const Rect kMidiIn    { kW - 16.0f - 240.0f, kBarBtnY, 240.0f, kBarBtnH };
const Rect kBufferBtn { kMidiIn.x - 8.0f - 150.0f, kBarBtnY, 150.0f, kBarBtnH };

// While ROM images are missing they take the place of the faders.
const Rect kRomBox    { 120.0f, 140.0f, 1000.0f, 260.0f };
const Rect kRomChoose { 150.0f, 330.0f, 160.0f, 28.0f };

constexpr double kFollowAfterSeconds = 0.6;
constexpr int kShowSeconds = 5;                 // a fader's value stays in the display after it     // a fader let go follows the firmware again

constexpr const char *kSettingsName = "LOGAN Interplanetary/Acacias Axe";   // as AxePlugin.cpp

} // anonymous namespace


class AxeUI : public UI
{
public:
	AxeUI()
		: UI(DISTRHO_UI_DEFAULT_WIDTH, DISTRHO_UI_DEFAULT_HEIGHT, true)
	{
		loadSharedResources();
		std::memset(&m_panel, 0, sizeof(m_panel));
		m_bar.place(kMidiIn, kBufferBtn);
	}

protected:
	void parameterChanged(uint32_t index, float value) override
	{
		if (index == kParamVolume)
			m_volumeDb = value;
		else if (index >= kParamProgFirst && index < kParamProgEnd)
		{
			const unsigned p = index - kParamProgFirst;
			if (m_drag != int(p))
				m_value[p] = uint8_t(std::clamp(int(std::lround(value)), 0, int(kProg[p].max)));
		}
		repaint();
	}

	void stateChanged(const char *key, const char *value) override
	{
		if (std::strcmp(key, "panel") == 0)
		{
			PanelBlob b;
			if (!decodeHex(value, reinterpret_cast<uint8_t *>(&b), sizeof(b)))
				return;
			m_panel = b;
			// The faders follow the firmware, except one in the hand or just let go.
			const auto now = Clock::now();
			for (unsigned p = 0; p < kNumProgParams; p ++)
				if (m_drag != int(p) && now - m_touched[p] > std::chrono::duration<double>(kFollowAfterSeconds))
					m_value[p] = std::min(b.values[p], kProg[p].max);
			repaint();
		}
		else if (std::strcmp(key, "uisize") == 0)
			m_size.restore(value);
		else if (std::strcmp(key, "status") == 0)
		{
			m_status = value;
			m_romChecking = false;
			repaint();
		}
		else if (std::strcmp(key, "midiports") == 0)
		{
			m_bar.setMidiPorts(value);
			repaint();
		}
		else if (std::strcmp(key, "names") == 0)
		{
			decodeNames(value, m_names);
			repaint();
		}
	}

	void uiFileBrowserSelected(const char *filename) override
	{
		const Browse asked = m_browsing;
		m_browsing = kBrowseNone;
		if (asked == kBrowseNone || filename == nullptr || filename[0] == '\0')
			return;
		if (asked == kBrowseTapeLoad || asked == kBrowseTapeVerify || asked == kBrowseTapeSave)
		{
			std::string path = filename;
			ostrich::rememberFolder(kSettingsName, "tape", dirOf(path));
			if (asked == kBrowseTapeSave)
			{
				const size_t dot = path.find_last_of('.'), cut = path.find_last_of("/\\");
				if (dot == std::string::npos || (cut != std::string::npos && dot < cut))
					path += ".wav";
			}
			sendTape(asked == kBrowseTapeLoad ? "load" : asked == kBrowseTapeVerify ? "verify" : "save", path);
			return;
		}
		if (asked == kBrowseBankLoad || asked == kBrowseBankSave)
		{
			std::string path = filename;
			ostrich::rememberFolder(kSettingsName, "bank", dirOf(path));
			if (asked == kBrowseBankSave)
			{
				const size_t dot = path.find_last_of('.'), cut = path.find_last_of("/\\");
				if (dot == std::string::npos || (cut != std::string::npos && dot < cut))
					path += kBankExtension;
			}
			sendBank(asked == kBrowseBankSave ? "save" : "load", path);
			return;
		}
		m_romDir = dirOf(filename);
		m_romChecking = true;
		m_romAskedAt = Clock::now();
		const std::string msg = std::to_string(++ m_seq) + " " + filename;
		setState("romfile", msg.c_str());
		repaint();
	}

	void onNanoDisplay() override
	{
		// Nothing may escape a draw: under Windows it unwinds through the window procedure,
		// and the panel would never redraw again (Ostrich 220's lesson).
		try
		{
			drawPanel();
		}
		catch (...)
		{
		}
	}

	bool onMouse(const MouseEvent &ev) override
	{
		if (ev.button != 1)
			return false;
		const float s = m_size.mouseScale();
		const float x = float(ev.pos.getX()) / s, y = float(ev.pos.getY()) / s;

		if (ev.press)
		{
			getWindow().focus();
			if (m_naming >= 0 && !kProgName.contains(x, y))
				endNaming(true);                // a click elsewhere keeps the name
			if (m_bar.press(x, y))
				return true;
			if (kProgName.contains(x, y) && (m_panel.flags & 1) && m_panel.program >= kFirstUserProgram
				&& m_panel.program < kNumPrograms)
			{
				if (m_naming < 0)
				{
					m_naming = int(m_panel.program - kFirstUserProgram);
					m_nameText = m_names[m_naming];
					repaint();
				}
				return true;
			}
			if (romSetup())
			{
				if (kRomChoose.contains(x, y))
					browseRom();
				return true;
			}
			if (kProgDown.contains(x, y) || kProgUp.contains(x, y))
			{
				const int n = (int(m_panel.program) + (kProgUp.contains(x, y) ? 1 : -1) + int(kNumPrograms)) % int(kNumPrograms);
				sendProgram(unsigned(n));
				return true;
			}
			if (kProgDisplay.contains(x, y))
			{
				m_bar.open(m_programList, kProgDisplay, 200.0f);
				return true;
			}
			if (kWrite.contains(x, y))
			{
				m_bar.open(m_writeList, kWrite, 200.0f);
				return true;
			}
			if (kBank.contains(x, y))
			{
				m_bar.open(m_bankList, kBank, 300.0f);
				return true;
			}
			if (kTape.contains(x, y))
			{
				m_bar.open(m_tapeList, kTape, 300.0f);
				return true;
			}
			if (kKnob.contains(x, y))
			{
				m_dragKnob = true;
				m_dragY = y;
				m_dragStartDb = m_volumeDb;
				editParameter(kParamVolume, true);
				return true;
			}
			const int p = faderAt(x, y);
			if (p >= 0)
			{
				m_drag = p;
				editParameter(kParamProgFirst + uint32_t(p), true);
				setFromY(unsigned(p), y);
				return true;
			}
			return false;
		}

		if (m_drag >= 0)
		{
			editParameter(kParamProgFirst + uint32_t(m_drag), false);
			m_touched[m_drag] = Clock::now();
			m_shownUntil = m_touched[m_drag] + std::chrono::seconds(kShowSeconds);
			m_drag = -1;
			repaint();
			return true;
		}
		if (m_dragKnob)
		{
			m_dragKnob = false;
			editParameter(kParamVolume, false);
			return true;
		}
		return false;
	}

	bool onMotion(const MotionEvent &ev) override
	{
		const float s = m_size.mouseScale();
		const float x = float(ev.pos.getX()) / s, y = float(ev.pos.getY()) / s;
		if (m_bar.motion(x, y))
			return true;
		if (m_drag >= 0)
		{
			setFromY(unsigned(m_drag), y);
			return true;
		}
		if (m_dragKnob)
		{
			const float db = std::fmax(-40.0f, std::fmin(12.0f, m_dragStartDb + (m_dragY - y) * 0.3f));
			m_volumeDb = db;
			setParameterValue(kParamVolume, db);
			repaint();
			return true;
		}
		const int hover = faderAt(x, y);
		if (hover != m_hover)
		{
			m_hover = hover;
			repaint();
		}
		return false;
	}

	bool onScroll(const ScrollEvent &ev) override
	{
		const float s = m_size.mouseScale();
		const float x = float(ev.pos.getX()) / s, y = float(ev.pos.getY()) / s;
		const float dy = float(ev.delta.getY());
		if (kKnob.contains(x, y))
		{
			const float db = std::fmax(-40.0f, std::fmin(12.0f, m_volumeDb + dy));
			m_volumeDb = db;
			editParameter(kParamVolume, true);
			setParameterValue(kParamVolume, db);
			editParameter(kParamVolume, false);
			repaint();
			return true;
		}
		if (kProgDisplay.contains(x, y))
		{
			m_wheel += dy;
			int step = 0;
			for (; m_wheel >= 1.0f; m_wheel -= 1.0f) step ++;
			for (; m_wheel <= -1.0f; m_wheel += 1.0f) step --;
			if (step != 0)
				sendProgram(unsigned((int(m_panel.program) + step + 96 * int(kNumPrograms)) % int(kNumPrograms)));
			return true;
		}
		const int p = faderAt(x, y);
		if (p < 0 || romSetup())
			return false;
		m_wheel += dy;
		int step = 0;
		for (; m_wheel >= 1.0f; m_wheel -= 1.0f) step ++;
		for (; m_wheel <= -1.0f; m_wheel += 1.0f) step --;
		if (step != 0)
		{
			editParameter(kParamProgFirst + uint32_t(p), true);
			setValue(unsigned(p), int(m_value[p]) + step);
			editParameter(kParamProgFirst + uint32_t(p), false);
			m_touched[p] = Clock::now();
		}
		return true;
	}

	bool onKeyboard(const KeyboardEvent &ev) override
	{
		if (m_naming >= 0)
		{
			if (!ev.press)
				return true;
			if (ev.key == kKeyEnter)
				endNaming(true);
			else if (ev.key == kKeyEscape)
				endNaming(false);
			else if (ev.key == kKeyBackspace && !m_nameText.empty())
			{
				size_t cut = m_nameText.size() - 1;             // the last whole UTF-8 character
				while (cut > 0 && (static_cast<unsigned char>(m_nameText[cut]) & 0xC0) == 0x80)
					cut --;
				m_nameText.erase(cut);
				repaint();
			}
			return true;                        // the host gets no keys while a name is typed
		}
		if (ev.press && ev.key == kKeyEscape && m_bar.escape())
			return true;
		return false;
	}

	bool onCharacterInput(const CharacterInputEvent &ev) override
	{
		if (m_naming < 0)
			return false;
		if (ev.character >= 0x20 && ev.character != 0x7F)
		{
			// Through VST3 (Cubase hands keys to the view, IPlugView::onKeyDown) DPF fills only
			// `character`, not `string`: make the UTF-8 from the code point then.
			std::string typed = ev.string;
			if (typed.empty())
			{
				const uint32_t c = ev.character;
				if (c < 0x80)
					typed = char(c);
				else if (c < 0x800)
					typed = { char(0xC0 | c >> 6), char(0x80 | (c & 0x3F)) };
				else if (c < 0x10000)
					typed = { char(0xE0 | c >> 12), char(0x80 | (c >> 6 & 0x3F)), char(0x80 | (c & 0x3F)) };
			}
			const std::string longer = cleanName(m_nameText + typed);
			if (longer.size() > m_nameText.size())
			{
				m_nameText = longer;
				repaint();
			}
		}
		return true;
	}

	void uiIdle() override
	{
		m_size.idle();
		m_bar.idle();
		if (m_shown >= 0 && m_drag != m_shown && Clock::now() >= m_shownUntil)
		{
			m_shown = -1;                           // the display back to the firmware's
			repaint();
		}
		if (m_romChecking && Clock::now() - m_romAskedAt > std::chrono::seconds(15))
		{
			m_romChecking = false;
			repaint();
		}
	}

private:
	// ---- input -------------------------------------------------------------------------

	int faderAt(float x, float y) const
	{
		for (unsigned p = 0; p < kNumProgParams; p ++)
			if (layout().fader[p].contains(x, y))
				return int(p);
		return -1;
	}

	/// The fader under the hand: the value where the bar is pointed at.
	void setFromY(unsigned p, float y)
	{
		const Rect b = barRect(layout().fader[p]);
		const float t = std::clamp((b.y + b.h - y) / b.h, 0.0f, 1.0f);
		setValue(p, int(std::lround(t * float(kProg[p].max))));
	}

	void setValue(unsigned p, int v)
	{
		v = std::clamp(v, 0, int(kProg[p].max));
		m_touched[p] = Clock::now();
		m_shown = int(p);                           // the display shows it (drawShownValue)
		m_shownUntil = m_touched[p] + std::chrono::seconds(kShowSeconds);
		if (m_selected != int(p))
		{
			m_selected = int(p);
			repaint();
		}
		if (v == m_value[p])
			return;
		m_value[p] = uint8_t(v);
		setParameterValue(kParamProgFirst + p, float(v));
		repaint();
	}

	void sendProgram(unsigned n)
	{
		const std::string msg = std::to_string(++ m_seq) + " " + std::to_string(n);
		setState("program", msg.c_str());
	}

	void sendWrite(unsigned n)
	{
		const std::string msg = std::to_string(++ m_seq) + " " + std::to_string(n);
		setState("write", msg.c_str());
	}

	/// "P 7  BRASS 1", "A 3  my strings", "B 9": for the lists.
	std::string programLabel(unsigned n) const
	{
		char num[8], f[24];
		programName(n, num);
		factoryName(n, f);
		const std::string name = n < kFirstUserProgram ? std::string(f)
			: n < kNumPrograms ? m_names[n - kFirstUserProgram] : std::string();
		return name.empty() ? std::string(num) : std::string(num) + "  " + name;
	}

	/// Ends typing a user program's name: kept (to the DSP and the session) or dropped.
	void endNaming(bool keep)
	{
		if (m_naming < 0)
			return;
		if (keep && cleanName(m_nameText) != m_names[m_naming])
		{
			m_names[m_naming] = cleanName(m_nameText);
			setState("names", encodeNames(m_names).c_str());
		}
		m_naming = -1;
		m_nameText.clear();
		repaint();
	}

	void sendBank(const char *verb, const std::string &path)
	{
		const std::string msg = std::to_string(++ m_seq) + " " + verb + (path.empty() ? "" : " " + path);
		setState("bank", msg.c_str());
	}

	void sendTape(const char *verb, const std::string &path)
	{
		const std::string msg = std::to_string(++ m_seq) + " " + verb + (path.empty() ? "" : " " + path);
		setState("tape", msg.c_str());
	}

	void browseTape(int kind)          // a Browse
	{
		if (m_browsing != kBrowseNone)
			return;
		const std::string dir = ostrich::lastFolder(kSettingsName, "tape");
		FileBrowserOptions opts;
		opts.saving = kind == kBrowseTapeSave;
		opts.defaultName = opts.saving ? "AX-80 tape.wav" : nullptr;
		opts.title = kind == kBrowseTapeSave ? "Save banks A and B to tape (.wav)"
		           : kind == kBrowseTapeVerify ? "Verify a tape against banks A and B (.wav)"
		           : "Load banks A and B from a tape (.wav)";
		opts.startDir = dir.empty() ? nullptr : dir.c_str();
		m_browsing = Browse(kind);
		if (!openFileBrowser(opts))
			m_browsing = kBrowseNone;
	}

	void browseBank(bool save)
	{
		if (m_browsing != kBrowseNone)
			return;
		const std::string dir = ostrich::lastFolder(kSettingsName, "bank");
		FileBrowserOptions opts;
		opts.saving = save;
		opts.defaultName = save ? "AX-80 banks.axbank" : nullptr;
		opts.title = save ? "Save banks A and B (.axbank)" : "Load banks A and B (.axbank)";
		opts.startDir = dir.empty() ? nullptr : dir.c_str();
		m_browsing = save ? kBrowseBankSave : kBrowseBankLoad;
		if (!openFileBrowser(opts))
			m_browsing = kBrowseNone;
	}

	// ---- drawing -----------------------------------------------------------------------

	void drawPanel()
	{
		const float s = getWidth() / kW;
		scale(s, s);

		beginPath();
		rect(0, 0, kW, kH);
		fillColor(kBody);
		fill();
		beginPath();
		rect(0, 0, kW, 3);
		fillColor(kBodyEdge);
		fill();

		fontFace(NANOVG_DEJAVU_SANS_TTF);
		textAlign(ALIGN_LEFT | ALIGN_BASELINE);
		fillColor(kInk);
		fontSize(26);
		text(22, 44, "ACACIA'S AXE", nullptr);
		fontSize(10);
		fillColor(kInkDim);
		text(24, 60, "8-VOICE PROGRAMMABLE POLYPHONIC  \xc2\xb7  AX-80 EMULATION", nullptr);

		drawProgram();
		drawKnob();
		if (romSetup())
			drawRomSetup();
		else
			for (int sct = 0; sct < kNumSections; sct ++)
				drawSection(sct);
		drawBar();
		m_bar.drawList();
	}

	void drawSection(int sct)
	{
		const Section &sec = kSections[sct];
		const Rect &r = layout().section[sct];
		beginPath();
		roundedRect(r.x, r.y, r.w, r.h, 4);
		fillColor(kSection);
		fill();
		strokeColor(kSectionEdge);
		strokeWidth(1);
		stroke();

		fontSize(12);
		textAlign(ALIGN_LEFT | ALIGN_BASELINE);
		fillColor(kInk);
		text(r.x + kSectionPad, r.y + 15, sec.title, nullptr);
		for (int g = 0; g < sec.count; g ++)
		{
			const Rect &gr = layout().group[sct][g];
			if (sec.groups[g].title[0] != '\0')
			{
				// The group's name over a thin rule.
				fontSize(9);
				textAlign(ALIGN_CENTER | ALIGN_BASELINE);
				fillColor(kInkDim);
				text(gr.x + gr.w / 2, gr.y + 8, sec.groups[g].title, nullptr);
				beginPath();
				rect(gr.x + 4, gr.y + 11, gr.w - 8, 1);
				fillColor(kSectionEdge);
				fill();
			}
			for (int i = 0; i < sec.groups[g].count; i ++)
				drawFader(sec.groups[g].params[i] - 1u);
		}
	}

	void drawFader(unsigned p)
	{
		const ProgParam &pp = kProg[p];
		const Rect &f = layout().fader[p];
		const Rect b = barRect(f);
		const bool hot = m_drag == int(p) || m_hover == int(p);

		fontSize(8.5f);
		textAlign(ALIGN_CENTER | ALIGN_BASELINE);
		fillColor(hot ? kInk : kInkDim);
		text(f.x + f.w / 2, f.y + 10, pp.label, nullptr);
		char num[8];
		std::snprintf(num, sizeof(num), "%u", p + 1);
		fontSize(7.5f);
		fillColor(Color(90, 93, 100));
		text(f.x + f.w / 2, f.y + 19, num, nullptr);

		// The glass, then its segments: lit up to the value.  A switch has one segment per
		// position, and only its own is lit.
		beginPath();
		roundedRect(b.x - 3, b.y - 3, b.w + 6, b.h + 6, 2);
		fillColor(kVfdGlass);
		fill();
		const unsigned v = m_value[p];
		const bool sw = pp.positions != nullptr;
		const int n = sw ? pp.max + 1 : int(kSegments);
		const float segH = b.h / float(n);
		for (int lit = 0; lit < 2; lit ++)
		{
			beginPath();
			for (int i = 0; i < n; i ++)
			{
				bool on;
				if (sw)
					on = unsigned(i) == v;
				else
					on = v > 0 && float(i) < float(v) / float(pp.max) * float(n) - 0.001f;
				if (on != (lit != 0))
					continue;
				const float y = b.y + b.h - float(i + 1) * segH;
				rect(b.x, y + 1.0f, b.w, segH - 2.0f);
			}
			fillColor(lit ? kVfd : kVfdDim);
			fill();
		}
		// No cap: as on the unit, a red fluorescent dash under the bar marks the parameter
		// being worked on (the last fader touched); the others show a dark trace of it.
		beginPath();
		rect(b.x - 2, b.y + b.h + 5, b.w + 4, 2.5f);
		fillColor(unsigned(m_selected) == p ? kVfdRed : kVfdRedDim);
		fill();

		char val[16];
		if (sw)
			std::snprintf(val, sizeof(val), "%s", pp.positions[std::min(v, unsigned(pp.max))]);
		else
			std::snprintf(val, sizeof(val), "%u", v);
		fontSize(sw ? 8.0f : 10.0f);
		textAlign(ALIGN_CENTER | ALIGN_BASELINE);
		fillColor(kVfd);
		text(f.x + f.w / 2, f.y + f.h - 8, val, nullptr);
	}

	void drawProgram()
	{
		// ◀ [ P01 ] ▶   WRITE
		arrowButton(kProgDown, false);
		arrowButton(kProgUp, true);
		beginPath();
		roundedRect(kProgDisplay.x, kProgDisplay.y, kProgDisplay.w, kProgDisplay.h, 4);
		fillColor(kLedGlass);
		fill();
		strokeColor(m_bar.isOpen(m_programList) ? kLed : kSectionEdge);
		strokeWidth(1);
		stroke();
		const bool running = (m_panel.flags & 1) != 0;
		if (running && ((m_panel.flags & 16) || m_panel.tapeJob != kTapeNone))
		{
			drawTapeDisplay();
			return;
		}
		if (running && m_shown >= 0 && m_naming < 0)
		{
			drawShownValue(unsigned(m_shown));
			return;
		}
		char name[8] = "---";
		if (running)
			programName(m_panel.program % kNumPrograms, name);
		fontSize(28);
		textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
		fillColor(running ? kLed : kLedDim);
		text(kProgDisplay.x + kProgNumberW / 2, kProgDisplay.y + kProgDisplay.h / 2 + 1, name, nullptr);
		// The name: a factory program's as printed on the panel, a user program's as the user
		// typed it (a click on it types a new one; Enter keeps it, Esc drops it).
		std::string pname;
		bool hint = false;
		if (m_naming >= 0)
			pname = m_nameText + "_";
		else if (running && m_panel.program < kFirstUserProgram)
		{
			char f[24];
			factoryName(m_panel.program, f);
			pname = f;
		}
		else if (running && m_panel.program < kNumPrograms)
		{
			pname = m_names[m_panel.program - kFirstUserProgram];
			if (pname.empty())
			{
				pname = "CLICK TO NAME";
				hint = true;
			}
		}
		if (m_naming >= 0)
		{
			beginPath();
			roundedRect(kProgName.x - 4, kProgName.y + 8, kProgName.w - 18, kProgName.h - 16, 2);
			strokeColor(kLed);
			strokeWidth(1);
			stroke();
		}
		if (!pname.empty())
		{
			fontSize(13);
			textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
			fillColor(hint ? kLedDim : kLed);
			text(kProgName.x, kProgName.y + kProgName.h / 2 + 1, pname.c_str(), nullptr);
		}
		// Edited since loaded: a dot, as the unit marks it.
		if (running && (m_panel.flags & 4))
		{
			beginPath();
			circle(kProgDisplay.x + kProgDisplay.w - 14, kProgDisplay.y + 12, 3.0f);
			fillColor(kLed);
			fill();
		}
		drawHeaderButtons();
	}

	void drawHeaderButtons()
	{
		fontSize(9);
		textAlign(ALIGN_CENTER | ALIGN_BASELINE);
		fillColor(kInkDim);
		text(kProgDisplay.x + kProgDisplay.w / 2, kProgDisplay.y - 3, "PROGRAM", nullptr);

		m_bar.button(kWrite, "WRITE\xe2\x80\xa6", m_bar.isOpen(m_writeList));
		m_bar.button(kBank, "BANK\xe2\x80\xa6", m_bar.isOpen(m_bankList));
		m_bar.button(kTape, "TAPE\xe2\x80\xa6", m_bar.isOpen(m_tapeList));

		// The MIDI lamp.
		const float lx = kTape.x + kTape.w + 24, ly = kTape.y + kTape.h / 2;
		beginPath();
		circle(lx, ly, 4);
		fillColor((m_panel.flags & 2) ? Color(255, 80, 60) : Color(60, 24, 20));
		fill();
		fontSize(8);
		textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
		fillColor(kInkDim);
		text(lx + 9, ly + 1, "MIDI", nullptr);
	}

	/// A fader in the hand (and for a few seconds after): its value where the program number
	/// is, its number and name beside it.
	void drawShownValue(unsigned p)
	{
		const ProgParam &pp = kProg[p];
		const unsigned v = std::min(unsigned(m_value[p]), unsigned(pp.max));
		char val[16];
		if (pp.positions != nullptr)
			std::snprintf(val, sizeof(val), "%s", pp.positions[v]);
		else
			std::snprintf(val, sizeof(val), "%02u", v);
		const float cx = kProgDisplay.x + kProgNumberW / 2, cy = kProgDisplay.y + kProgDisplay.h / 2 + 1;
		fontSize(28);
		Rectangle<float> bounds;
		textBounds(0, 0, val, nullptr, bounds);
		if (bounds.getWidth() > kProgNumberW - 12)
			fontSize(28 * (kProgNumberW - 12) / bounds.getWidth());
		textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
		fillColor(kLed);
		text(cx, cy, val, nullptr);

		std::string name = std::to_string(p + 1) + "  ";
		for (const char *c = pp.name; *c != '\0'; c ++)
			name += char(std::toupper(static_cast<unsigned char>(*c)));
		fontSize(13);
		textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
		fillColor(kLed);
		text(kProgName.x, kProgName.y + kProgName.h / 2 + 1, name.c_str(), nullptr);
		drawHeaderButtons();
	}

	/// Tape mode: the unit's four LED digits as it lights them, and what the tape is doing.
	void drawTapeDisplay()
	{
		const float dw = 15.0f, dh = 26.0f, gap = 7.0f;
		const float x0 = kProgDisplay.x + (kProgNumberW - (4 * dw + 3 * gap)) / 2;
		const float y0 = kProgDisplay.y + (kProgDisplay.h - dh) / 2;
		for (int i = 0; i < 4; i ++)
			sevenSegment(x0 + i * (dw + gap), y0, dw, dh, m_panel.led[i]);
		static const char *const kJobs[] = { "TAPE", "LOADING", "VERIFYING", "SAVING" };
		std::string line = kJobs[m_panel.tapeJob < 4 ? m_panel.tapeJob : 0];
		if (m_panel.tapeJob != kTapeNone)
			line += "  " + std::to_string(m_panel.tapeProgress) + " %";
		fontSize(13);
		textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
		fillColor(kLed);
		text(kProgName.x, kProgName.y + kProgName.h / 2 - 5, line.c_str(), nullptr);
		if (m_panel.tapeJob != kTapeNone)
		{
			const float bw = kProgName.w - 24, by = kProgName.y + kProgName.h / 2 + 9;
			beginPath();
			rect(kProgName.x, by, bw, 2);
			fillColor(kLedDim);
			fill();
			beginPath();
			rect(kProgName.x, by, bw * float(m_panel.tapeProgress) / 100.0f, 2);
			fillColor(kLed);
			fill();
		}
		drawHeaderButtons();
	}

	/// One LED digit: segments a..g in bits 0..6, the dot in bit 7, slanted a little.
	void sevenSegment(float x, float y, float w, float h, uint8_t code)
	{
		const float k = 0.12f * w;                  // slant
		static const float kSeg[7][4] = {           // x0, y0, x1, y1 in 0..1 of the digit
			{ 0.1f, 0.0f, 0.9f, 0.0f },             // a
			{ 1.0f, 0.06f, 1.0f, 0.44f },           // b
			{ 1.0f, 0.56f, 1.0f, 0.94f },           // c
			{ 0.1f, 1.0f, 0.9f, 1.0f },             // d
			{ 0.0f, 0.56f, 0.0f, 0.94f },           // e
			{ 0.0f, 0.06f, 0.0f, 0.44f },           // f
			{ 0.1f, 0.5f, 0.9f, 0.5f },             // g
		};
		lineCap(ROUND);
		strokeWidth(2.6f);
		for (int i = 0; i < 7; i ++)
		{
			beginPath();
			moveTo(x + kSeg[i][0] * w + k * (1.0f - kSeg[i][1]), y + kSeg[i][1] * h);
			lineTo(x + kSeg[i][2] * w + k * (1.0f - kSeg[i][3]), y + kSeg[i][3] * h);
			strokeColor((code >> i) & 1 ? kLed : kLedDim);
			stroke();
		}
		if (code & 0x80)
		{
			beginPath();
			circle(x + w + 3.5f, y + h, 1.6f);
			fillColor(kLed);
			fill();
		}
		lineCap(BUTT);
	}

	void arrowButton(const Rect &r, bool right)
	{
		beginPath();
		roundedRect(r.x, r.y, r.w, r.h, 3);
		fillColor(Color(50, 52, 58));
		fill();
		strokeColor(kSectionEdge);
		strokeWidth(1);
		stroke();
		const float cx = r.x + r.w / 2, cy = r.y + r.h / 2, a = 5.0f;
		beginPath();
		if (right)
		{
			moveTo(cx - a * 0.7f, cy - a);
			lineTo(cx + a * 0.9f, cy);
			lineTo(cx - a * 0.7f, cy + a);
		}
		else
		{
			moveTo(cx + a * 0.7f, cy - a);
			lineTo(cx - a * 0.9f, cy);
			lineTo(cx + a * 0.7f, cy + a);
		}
		closePath();
		fillColor(kInk);
		fill();
	}

	void drawKnob()
	{
		const float cx = kKnob.x + kKnob.w / 2, cy = kKnob.y + kKnob.h / 2, r = kKnob.w / 2;
		beginPath();
		circle(cx, cy, r);
		fillColor(Color(44, 45, 50));
		fill();
		strokeColor(Color(96, 98, 104));
		strokeWidth(2);
		stroke();
		const float t = (m_volumeDb + 40.0f) / 52.0f;
		const float a = float(M_PI) * (0.75f + 1.5f * t);
		beginPath();
		moveTo(cx + std::cos(a) * r * 0.3f, cy + std::sin(a) * r * 0.3f);
		lineTo(cx + std::cos(a) * r * 0.9f, cy + std::sin(a) * r * 0.9f);
		strokeColor(kInk);
		strokeWidth(3);
		stroke();
		fontSize(9);
		textAlign(ALIGN_RIGHT | ALIGN_MIDDLE);
		fillColor(kInkDim);
		text(kKnob.x - 10, cy - 7, "VOLUME", nullptr);
		char buf[32];
		std::snprintf(buf, sizeof(buf), "%+.1f dB", double(m_volumeDb));
		fillColor(kInk);
		text(kKnob.x - 10, cy + 8, buf, nullptr);
	}

	void drawBar()
	{
		beginPath();
		rect(0, kBarY, kW, kBarH);
		fillColor(Color(14, 14, 16));
		fill();
		beginPath();
		rect(0, kBarY, kW, 1);
		fillColor(Color(52, 52, 56));
		fill();
		m_bar.drawFields();
		const float w = m_bar.leftEdge(kW - 16) - 16 - 16;
		fontSize(11);
		textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
		fillColor(m_panel.flags & 1 ? Color(140, 140, 140) : Color(240, 170, 60));
		text(16, kBarY + kBarH / 2 + 1, m_bar.fit(m_status, w, 11).c_str(), nullptr);
	}

	// ---- ROM setup ---------------------------------------------------------------------------

	bool romSetup() const
	{
		return !(m_panel.flags & 1) && m_status.rfind("Missing", 0) == 0;
	}

	void browseRom()
	{
		if (m_romChecking || m_browsing != kBrowseNone)
			return;
		FileBrowserOptions opts;
		opts.title = "Pick ax80.zip or an AX-80 ROM image -- the rest of its folder is searched too";
		opts.startDir = m_romDir.empty() ? nullptr : m_romDir.c_str();
		m_browsing = kBrowseRom;
		if (!openFileBrowser(opts))
			m_browsing = kBrowseNone;
	}

	void drawRomSetup()
	{
		const Rect &b = kRomBox;
		beginPath();
		roundedRect(b.x, b.y, b.w, b.h, 4);
		fillColor(kSection);
		fill();
		strokeColor(kSectionEdge);
		strokeWidth(1);
		stroke();
		textAlign(ALIGN_LEFT | ALIGN_BASELINE);
		fontSize(16);
		fillColor(kVfd);
		text(b.x + 30, b.y + 40, "ROM IMAGES NEEDED", nullptr);
		fontSize(12);
		textLineHeight(1.4f);
		fillColor(kInk);
		textBox(b.x + 30, b.y + 66, b.w - 60,
			"Acacia's Axe runs the AX-80's own firmware and needs dumps of its two chips: the CPU "
			"mask ROM and the program EPROM (revision I, K or L) -- MAME's ax80.zip has both. "
			"Click CHOOSE FILE and pick the zip or one of the images: the rest of that folder is "
			"searched too, by contents, not names, and copied to the plugin's ROM folder.", nullptr);
		textLineHeight(1.0f);
		m_bar.button(kRomChoose, m_romChecking ? "CHECKING\xe2\x80\xa6" : "CHOOSE FILE\xe2\x80\xa6", !m_romChecking);
	}

	static std::string dirOf(const std::string &p)
	{
		const size_t cut = p.find_last_of("/\\");
		return cut == std::string::npos ? std::string() : p.substr(0, cut);
	}

	// ---- the lists ---------------------------------------------------------------------------

	struct ProgramList : ostrich::BarList
	{
		AxeUI &ui;
		explicit ProgramList(AxeUI &u) : ui(u) {}
		int count() const override { return int(kNumPrograms); }
		std::string label(int i) const override
		{
			return ui.programLabel(unsigned(i));
		}
		bool current(int i) const override { return unsigned(i) == ui.m_panel.program; }
		bool ruleAfter(int i) const override { return (i & 31) == 31; }
		void choose(int i) override { ui.sendProgram(unsigned(i)); }
	};

	struct WriteList : ostrich::BarList
	{
		AxeUI &ui;
		explicit WriteList(AxeUI &u) : ui(u) {}
		int count() const override { return int(kNumPrograms - kFirstUserProgram); }
		std::string label(int i) const override
		{
			return "to " + ui.programLabel(unsigned(i) + kFirstUserProgram);
		}
		bool current(int i) const override { return unsigned(i) + kFirstUserProgram == ui.m_panel.program; }
		void choose(int i) override { ui.sendWrite(unsigned(i) + kFirstUserProgram); }
	};

	struct BankList : ostrich::BarList
	{
		AxeUI &ui;
		explicit BankList(AxeUI &u) : ui(u) {}
		int count() const override { return 3; }
		std::string label(int i) const override
		{
			static const char *const items[] = {
				"Load banks A and B\xe2\x80\xa6",
				"Save banks A and B\xe2\x80\xa6",
				"New instances start with these banks",
			};
			return items[i];
		}
		bool current(int) const override { return false; }
		bool ruleAfter(int i) const override { return i == 1; }
		void choose(int i) override
		{
			if (i == 2)
				ui.sendBank("default", std::string());
			else
				ui.browseBank(i == 1);
		}
	};

	struct TapeList : ostrich::BarList
	{
		AxeUI &ui;
		explicit TapeList(AxeUI &u) : ui(u) {}
		int count() const override { return 4; }
		std::string label(int i) const override
		{
			static const char *const items[] = {
				"Load banks A and B from tape (.wav)\xe2\x80\xa6",
				"Verify tape against banks A and B\xe2\x80\xa6",
				"Save banks A and B to tape (.wav)\xe2\x80\xa6",
				"Stop the tape",
			};
			return items[i];
		}
		bool current(int) const override { return false; }
		bool ruleAfter(int i) const override { return i == 2; }
		void choose(int i) override
		{
			if (i == 3)
				ui.sendTape("stop", std::string());
			else
				ui.browseTape(i == 0 ? kBrowseTapeLoad : i == 1 ? kBrowseTapeVerify : kBrowseTapeSave);
		}
	};

	PanelBlob m_panel;
	uint8_t m_value[kNumProgParams] = {};
	Clock::time_point m_touched[kNumProgParams] {};
	int m_drag = -1, m_hover = -1;
	int m_selected = 0;                         // the last fader touched (the red mark)
	int m_shown = -1;                           // the fader whose value the display shows
	Clock::time_point m_shownUntil {};
	std::string m_names[kNumUserPrograms];      // the user programs' names ("names" state)
	int m_naming = -1;                          // the user program whose name is being typed
	std::string m_nameText;
	float m_wheel = 0.0f;
	float m_volumeDb = 0.0f;
	bool m_dragKnob = false;
	float m_dragY = 0, m_dragStartDb = 0;

	std::string m_status;
	enum Browse { kBrowseNone, kBrowseRom, kBrowseBankLoad, kBrowseBankSave, kBrowseTapeLoad, kBrowseTapeVerify, kBrowseTapeSave };
	Browse m_browsing = kBrowseNone;
	bool m_romChecking = false;
	unsigned m_seq = 0;
	std::string m_romDir;
	Clock::time_point m_romAskedAt {};

	ostrich::PanelSize m_size { *this, kW, kH };
	ostrich::StandaloneBar m_bar { *this, kSettingsName, kBarY, kW };
	ProgramList m_programList { *this };
	WriteList m_writeList { *this };
	BankList m_bankList { *this };
	TapeList m_tapeList { *this };

	DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AxeUI)
};

UI *createUI()
{
	return new AxeUI();
}

END_NAMESPACE_DISTRHO
