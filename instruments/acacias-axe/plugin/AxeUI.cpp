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
#include "DialogWatch.hpp"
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

constexpr float kW = 1144.0f, kH = 600.0f;     // the faders' rows plus 20 at each side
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

constexpr float kPotD = 32.0f, kPotLabelH = 15.0f;   // a pot, and its name above it
constexpr float kPotsPad = 8.0f;                     // the pots' box: above and below
constexpr float kWheelKeyW = 38.0f, kWheelKeyH = 22.0f;   // M.WHEEL OSC / VCF under the pots
constexpr float kWheelGap = 6.0f;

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
	Rect pots;                      ///< the column of pots left of the first row
	Rect pot[kNumPots];
	Rect wheel[2];                  ///< M.WHEEL OSC, M.WHEEL VCF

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
		// The first row ends where the second does; the pots take the room it leaves.
		const float dx = x[1] - x[0];
		for (int s = 0; s < kNumSections; s ++)
			if (kSections[s].row == kRow0)
			{
				section[s].x += dx;
				for (int g = 0; g < kSections[s].count; g ++)
				{
					group[s][g].x += dx;
					for (int i = 0; i < kSections[s].groups[g].count; i ++)
						fader[kSections[s].groups[g].params[i] - 1].x += dx;
				}
			}
		pots = { 20.0f, kRow0, dx - 14.0f, kRowH };
		// Four pots, then the unit's two M.WHEEL keys side by side (a red frame instead of
		// the unit's LED beside each key: the column is too narrow for it).
		const float keysH = kWheelKeyH + 8.0f;
		const float slot = (kRowH - 2 * kPotsPad - keysH) / float(kNumPots);
		for (unsigned k = 0; k < kNumPots; k ++)
			pot[k] = { pots.x + (pots.w - kPotD) / 2, pots.y + kPotsPad + slot * float(k) + kPotLabelH, kPotD, kPotD };
		const float wx = pots.x + (pots.w - 2 * kWheelKeyW - kWheelGap) / 2;
		const float wy = pots.y + pots.h - kPotsPad - kWheelKeyH;
		for (int w = 0; w < 2; w ++)
			wheel[w] = { wx + float(w) * (kWheelKeyW + kWheelGap), wy, kWheelKeyW, kWheelKeyH };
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
const Rect kProgDisplay { kW / 2 - 145.0f, 16.0f, 290.0f, 44.0f };   // centred, the arrows beside it
constexpr float kProgNumberW = 96.0f;
const Rect kProgName    { kProgDisplay.x + kProgNumberW, kProgDisplay.y, kProgDisplay.w - kProgNumberW, kProgDisplay.h };
const Rect kProgDown    { kProgDisplay.x - 34.0f, 24.0f, 28.0f, 28.0f };
const Rect kProgUp      { kProgDisplay.x + kProgDisplay.w + 6.0f, 24.0f, 28.0f, 28.0f };
const Rect kBrowse      { kW - 20.0f - 96.0f, 25.0f, 96.0f, 26.0f };   // flush with the rows
const Rect kWrite       { kBrowse.x - 8.0f - 84.0f, 25.0f, 84.0f, 26.0f };

// The program browser lies over the faders: sources on the left, the programs in two
// columns of 16 (as the unit's number keys), what can be done on the right.
const Rect kBrowser   { 20.0f, 70.0f, kW - 40.0f, 494.0f };
const Rect kBrSearch  { kBrowser.x + 236.0f, kBrowser.y + 12.0f, 300.0f, 28.0f };
const Rect kBrClose   { kBrowser.x + kBrowser.w - 14.0f - 96.0f, kBrowser.y + 12.0f, 96.0f, 28.0f };
const Rect kBrSources { kBrowser.x + 14.0f, kBrowser.y + 54.0f, 210.0f, kBrowser.h - 68.0f };
const Rect kBrActions { kBrowser.x + kBrowser.w - 14.0f - 220.0f, kBrowser.y + 54.0f, 220.0f, kBrowser.h - 68.0f };
const Rect kBrList    { kBrSources.x + kBrSources.w + 12.0f, kBrowser.y + 54.0f,
                        kBrActions.x - 12.0f - (kBrSources.x + kBrSources.w + 12.0f), kBrowser.h - 68.0f };
constexpr int kBrRows = 16, kBrCols = 2;
constexpr float kBrRowH = 25.0f;

// The browser's colours: a little lighter than the panel, red for what is chosen.
const Color kBrBack(25, 26, 30), kBrPane(32, 34, 39), kBrEdge(62, 64, 71), kBrHover(42, 44, 51);
const Color kBrPick(70, 26, 22), kBrPickInk(255, 222, 216), kBrAccent(255, 90, 70);

// The factory programs' groups, as printed on the panel.
struct FactoryType { unsigned first, count; const char *name; };
constexpr FactoryType kFactoryTypes[] = {
	{ 0, 6, "Percussive keyboard" }, { 6, 4, "Brass" }, { 10, 3, "Woodwind" }, { 13, 3, "Strings" },
	{ 16, 3, "Bass" }, { 19, 5, "Organ" }, { 24, 6, "Synth" }, { 30, 2, "Effect" },
};
constexpr int kNumFactoryTypes = int(sizeof(kFactoryTypes) / sizeof(kFactoryTypes[0]));

// Small line icons for the browser's buttons.
enum Icon { kIconNone, kIconWrite, kIconBrowse, kIconRename, kIconOpen, kIconSave, kIconPin,
            kIconTape, kIconVerify, kIconStop, kIconSearch, kIconClose };

// The bar: MIDI IN and BUFFER (the standalone) at the right, the status line takes the rest.
constexpr float kBarBtnH = 18.0f, kBarBtnY = kBarY + (kBarH - kBarBtnH) / 2;
const Rect kMidiIn    { kW - 16.0f - 240.0f, kBarBtnY, 240.0f, kBarBtnH };
const Rect kBufferBtn { kMidiIn.x - 8.0f - 150.0f, kBarBtnY, 150.0f, kBarBtnH };

// While ROM images are missing they take the place of the faders.
const Rect kRomBox    { (kW - 1000.0f) / 2, 140.0f, 1000.0f, 260.0f };
const Rect kRomChoose { kRomBox.x + 30.0f, 330.0f, 160.0f, 28.0f };

constexpr double kFollowAfterSeconds = 0.6;     // a fader let go follows the firmware again
constexpr int kShownPot = 100;                  // m_shown: a pot's value (100 + its index)
constexpr int kShowSeconds = 5;                 // a fader's value stays in the display after it

constexpr const char *kSettingsName = "LOGAN Interplanetary/Acacias Axe";   // as AxePlugin.cpp

} // anonymous namespace


class AxeUI : public UI
{
public:
	AxeUI()
		: UI(DISTRHO_UI_DEFAULT_WIDTH, DISTRHO_UI_DEFAULT_HEIGHT, true)
	{
		loadSharedResources();
		// Arial is not ours to ship: use the system's copy, or Liberation Sans, if there.
		for (const char *path : { "C:\\Windows\\Fonts\\arial.ttf",
		                          "/System/Library/Fonts/Supplemental/Arial.ttf",
		                          "/Library/Fonts/Arial.ttf",
		                          "/usr/share/fonts/truetype/msttcorefonts/Arial.ttf",
		                          "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
		                          "/usr/share/fonts/liberation-sans/LiberationSans-Regular.ttf" })
			if ((m_arial = createFontFromFile("arial", path)) >= 0)
				break;
		std::memset(&m_panel, 0, sizeof(m_panel));
		m_bar.place(kMidiIn, kBufferBtn);
	}

protected:
	void parameterChanged(uint32_t index, float value) override
	{
		if (index == kParamDual)
			m_dual = value > 0.5f;
		else if (index == kParamWheelOsc || index == kParamWheelVcf)
			m_modTo[index == kParamWheelVcf] = value > 0.5f;
		else if (potFor(index) != nullptr)
			m_pot[potFor(index) - kPots] = value;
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
			if (b.tapeJob != kTapeNone)
				m_tapeAsked = false;            // the DSP tells from now on (flags bit 5)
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
			m_tapeAsked = false;                // e.g. a file that is no tape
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
		{
			if (m_tapeAsked)
			{
				m_tapeAsked = false;            // the dialog was cancelled after all
				repaint();
			}
			return;
		}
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
			if (asked != kBrowseTapeSave && !m_tapeAsked)
			{
				// "Rewinding" at once (unless the closed window started it already), until
				// the DSP's job shows (or says why not).
				m_tapeAsked = true;
				m_tapeAskedAt = Clock::now();
				repaint();
			}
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
			if (m_naming >= 0 && !namingRect().contains(x, y))
				endNaming(true);                // a click elsewhere keeps the name
			if (m_bar.press(x, y))
				return true;
			if (dualRect().contains(x, y))
			{
				m_dual = !m_dual;
				editParameter(kParamDual, true);
				setParameterValue(kParamDual, m_dual ? 1.0f : 0.0f);
				editParameter(kParamDual, false);
				repaint();
				return true;
			}
			if (!m_browser && kProgName.contains(x, y) && (m_panel.flags & 1) && m_panel.program >= kFirstUserProgram
				&& m_panel.program < kNumPrograms)
			{
				if (m_naming < 0)
					startNaming(m_panel.program, false);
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
				stepProgram(kProgUp.contains(x, y) ? 1 : -1);
				return true;
			}
			if (kProgDisplay.contains(x, y) || kBrowse.contains(x, y))
			{
				if (m_browser)
					closeBrowser();
				else
					openBrowser(false);
				return true;
			}
			if (kWrite.contains(x, y))
			{
				if (m_browser && m_writeMode)
					m_writeMode = false;
				else
					openBrowser(true);
				repaint();
				return true;
			}
			for (int w = 0; w < 2; w ++)
				if (!m_browser && layout().wheel[w].contains(x, y))
				{
					const uint32_t param = w ? kParamWheelVcf : kParamWheelOsc;
					m_modTo[w] = !m_modTo[w];
					editParameter(param, true);
					setParameterValue(param, m_modTo[w] ? 1.0f : 0.0f);
					editParameter(param, false);
					repaint();
					return true;
				}
			if (const int k = potAt(x, y); k >= 0)
			{
				const auto now = Clock::now();
				if (k == m_potClicked && now - m_potClickAt < std::chrono::milliseconds(350))
				{
					setPot(unsigned(k), kPots[k].def, true);    // a double click: back to its default
					m_potClicked = -1;
					return true;
				}
				m_potClicked = k;
				m_potClickAt = now;
				m_potDrag = k;
				m_dragY = y;
				m_dragStart = m_pot[k];
				editParameter(kPots[k].param, true);
				return true;
			}
			if (m_browser)
				return browserPress(x, y);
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
		if (m_potDrag >= 0)
		{
			editParameter(kPots[m_potDrag].param, false);
			m_shownUntil = Clock::now() + std::chrono::seconds(kShowSeconds);
			m_potDrag = -1;
			return true;
		}
		return false;
	}

	// ---- the pots: TUNE, OUTPUT, PITCH BEND, MODULATION -----------------------------------

	int potAt(float x, float y) const
	{
		if (m_browser || romSetup())
			return -1;
		for (unsigned k = 0; k < kNumPots; k ++)
		{
			const Rect &r = layout().pot[k];
			const float cx = r.x + r.w / 2, cy = r.y + r.h / 2;
			if ((x - cx) * (x - cx) + (y - cy) * (y - cy) <= (r.w / 2 + 4) * (r.w / 2 + 4))
				return int(k);
		}
		return -1;
	}

	/// `alone`: one change (a scroll, a double click), not part of a drag.  The display
	/// shows the value, as for a fader.
	void setPot(unsigned k, float v, bool alone)
	{
		const PotInfo &pi = kPots[k];
		v = m_pot[k] = std::fmax(pi.min, std::fmin(pi.max, v));
		if (alone)
			editParameter(pi.param, true);
		setParameterValue(pi.param, v);
		if (alone)
			editParameter(pi.param, false);
		m_shown = kShownPot + int(k);
		m_shownUntil = Clock::now() + std::chrono::seconds(kShowSeconds);
		repaint();
	}

	bool onMotion(const MotionEvent &ev) override
	{
		const float s = m_size.mouseScale();
		const float x = float(ev.pos.getX()) / s, y = float(ev.pos.getY()) / s;
		const Rect dual = dualRect();
		const Rect &w0 = layout().wheel[0], &w1 = layout().wheel[1];
		auto hotAt = [&](float hx, float hy) {
			return kWrite.contains(hx, hy) || kBrowse.contains(hx, hy) || dual.contains(hx, hy)
				|| w0.contains(hx, hy) || w1.contains(hx, hy);
		};
		const bool wasHot = hotAt(m_mx, m_my);
		m_mx = x;
		m_my = y;
		if (wasHot != hotAt(x, y))
			repaint();                              // the header buttons' hover marks
		if (m_bar.motion(x, y))
			return true;
		if (m_drag >= 0)
		{
			setFromY(unsigned(m_drag), y);
			return true;
		}
		if (m_potDrag >= 0)
		{
			// The whole travel in 300 pixels.
			const PotInfo &pi = kPots[m_potDrag];
			setPot(unsigned(m_potDrag), m_dragStart + (m_dragY - y) * (pi.max - pi.min) / 300.0f, false);
			return true;
		}
		if (m_browser)
		{
			repaint();                              // the hover marks
			return kBrowser.contains(x, y);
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
		if (const int k = potAt(x, y); k >= 0)
		{
			setPot(unsigned(k), m_pot[k] + dy * kPots[k].step, true);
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
		if (m_browser)
		{
			if (!kBrowser.contains(x, y))
				return false;
			m_wheel += dy;
			int step = 0;
			for (; m_wheel >= 1.0f; m_wheel -= 1.0f) step ++;
			for (; m_wheel <= -1.0f; m_wheel += 1.0f) step --;
			const int cols = (int(browserItems().size()) + kBrRows - 1) / kBrRows;
			m_scrollCol = std::clamp(m_scrollCol - step, 0, std::max(0, cols - kBrCols));
			repaint();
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
		if ((ev.key == kKeyUp || ev.key == kKeyDown) && !(ev.mod & (kModifierControl | kModifierAlt | kModifierSuper))
			&& (m_panel.flags & 1) && !romSetup())
		{
			// Up and down step through the programs, as the arrows beside the display do (in
			// the browser: through the programs it lists).  Not while a slot is being chosen.
			if (ev.press && !(m_browser && m_writeMode))
				stepProgram(ev.key == kKeyDown ? 1 : -1);
			return true;
		}
		if (m_browser)
		{
			// Esc steps back: the search, then writing, then the browser.  Other keys are the
			// search's only while its field is clicked; else they stay the host's (Space...).
			if (ev.mod & (kModifierControl | kModifierAlt | kModifierSuper))
				return false;
			if (ev.key != kKeyEscape && !m_searching)
				return false;
			if (!ev.press)
				return true;
			if (ev.key == kKeyEscape)
			{
				if (m_searching || !m_search.empty())
				{
					m_search.clear();
					m_searching = false;
				}
				else if (m_writeMode)
					m_writeMode = false;
				else
					closeBrowser();
				m_scrollCol = 0;
			}
			else if (ev.key == kKeyBackspace && !m_search.empty())
			{
				size_t cut = m_search.size() - 1;
				while (cut > 0 && (static_cast<unsigned char>(m_search[cut]) & 0xC0) == 0x80)
					cut --;
				m_search.erase(cut);
				m_scrollCol = 0;
			}
			else if (ev.key == kKeyEnter && !m_writeMode)
			{
				const std::vector<unsigned> items = browserItems();
				if (!items.empty())
					sendProgram(items.front());
			}
			repaint();
			return true;
		}
		return false;
	}

	bool onCharacterInput(const CharacterInputEvent &ev) override
	{
		if (m_naming < 0 && !(m_browser && m_searching))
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
			if (m_naming < 0)
			{
				// The browser: a search.
				if (m_search.size() < 40)
				{
					m_search += typed;
					m_searching = true;
					m_scrollCol = 0;
					repaint();
				}
				return true;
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
		if (m_shown >= 0 && m_drag != m_shown && m_potDrag + kShownPot != m_shown && Clock::now() >= m_shownUntil)
		{
			m_shown = -1;                           // the display back to the firmware's
			repaint();
		}
		if (m_romChecking && Clock::now() - m_romAskedAt > std::chrono::seconds(15))
		{
			m_romChecking = false;
			repaint();
		}
		// Windows' file dialog returns seconds after its window closed (in a folder of WAV
		// files): "rewinding" as soon as the window is gone, before the file name arrives.
		if (m_browsing == kBrowseTapeLoad || m_browsing == kBrowseTapeVerify)
		{
			const int open = dialogWindowOpen(m_dialogTitle.c_str());
			if (open == 1)
				m_dialogSeen = true;
			else if (open == 0 && m_dialogSeen && !m_tapeAsked)
			{
				m_tapeAsked = true;
				m_tapeAskedAt = Clock::now();
				repaint();
			}
		}
		// "Rewinding tape, please wait": one more dot each second.
		const bool rewinding = tapeRewinding();
		if (rewinding && !m_rewindShown)
			m_rewindSince = m_tapeAsked ? m_tapeAskedAt : Clock::now();
		m_rewindShown = rewinding;
		if (m_tapeAsked && Clock::now() - m_tapeAskedAt > std::chrono::seconds(30))
			m_tapeAsked = false;                // the DSP never answered
		if (rewinding && rewindDots() != m_rewindDotsShown)
			repaint();
	}

	bool tapeRewinding() const
	{
		return (m_panel.flags & 1) && (m_tapeAsked || (m_panel.tapeJob != kTapeNone && (m_panel.flags & 32)));
	}

	int rewindDots() const
	{
		if (!m_rewindShown)
			return 1;                           // uiIdle has not started the clock yet
		return 1 + int(std::chrono::duration_cast<std::chrono::seconds>(Clock::now() - m_rewindSince).count());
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

	/// The next or previous program: in the browser the next one it lists, else by number.
	/// Steps quicker than the firmware answers go on from the last one asked for.
	void stepProgram(int dir)
	{
		const auto now = Clock::now();
		const unsigned from = now - m_stepAt < std::chrono::milliseconds(400) ? m_stepTo : m_panel.program;
		unsigned to = unsigned((int(from) + dir + int(kNumPrograms)) % int(kNumPrograms));
		if (m_browser)
		{
			const std::vector<unsigned> items = browserItems();
			const auto at = std::find(items.begin(), items.end(), from);
			if (at != items.end())
				to = items[size_t((int(at - items.begin()) + dir + int(items.size())) % int(items.size()))];
			else if (!items.empty())
				to = dir > 0 ? items.front() : items.back();
			// The list follows: the program stays in the two columns shown.
			const auto pos = std::find(items.begin(), items.end(), to);
			if (pos != items.end())
			{
				const int col = int(pos - items.begin()) / kBrRows;
				if (col < m_scrollCol)
					m_scrollCol = col;
				else if (col >= m_scrollCol + kBrCols)
					m_scrollCol = col - kBrCols + 1;
			}
		}
		m_stepTo = to;
		m_stepAt = now;
		sendProgram(to);
		repaint();
	}

	/// Starts typing a user program's name, in the display or in the browser's list.
	void startNaming(unsigned program, bool inList)
	{
		if (program < kFirstUserProgram || program >= kNumPrograms)
			return;
		m_naming = int(program - kFirstUserProgram);
		m_nameText = m_names[m_naming];
		m_namingInList = inList;
		repaint();
	}

	/// Where the name being typed is: a click outside it keeps the name.
	Rect namingRect() const
	{
		if (m_naming < 0 || !m_namingInList)
			return kProgName;
		const std::vector<unsigned> items = browserItems();
		for (size_t i = 0; i < items.size(); i ++)
			if (items[i] == unsigned(m_naming) + kFirstUserProgram)
				if (const int k = int(i) - m_scrollCol * kBrRows; k >= 0 && k < kBrRows * kBrCols)
					return rowRect(k);
		return Rect { 0, 0, 0, 0 };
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
		m_dialogTitle = opts.title;
		m_dialogSeen = false;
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

		drawHeader();
		drawProgram();
		if (romSetup())
			drawRomSetup();
		else if (m_browser)
			drawBrowser();
		else
		{
			drawPots();
			for (int sct = 0; sct < kNumSections; sct ++)
				drawSection(sct);
		}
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

	/// Left the name, the MIDI lamp between it and the display; right of the display what
	/// is emulated, then WRITE and BROWSE.
	void drawHeader()
	{
		const float midY = kProgDisplay.y + kProgDisplay.h / 2;
		textAlign(ALIGN_LEFT | ALIGN_BASELINE);
		fillColor(kInk);
		fontSize(26);
		text(20, 38, "ACACIA'S AXE", nullptr);
		Rectangle<float> b;
		textBounds(20, 38, "ACACIA'S AXE", nullptr, b);
		const float titleRight = b.getX() + b.getWidth();
		fontSize(9.5f);
		fillColor(kInkDim);
		text(21, 53, "PROGRAMMABLE POLYPHONIC", nullptr);
		text(21, 65, "SYNTHESIZER", nullptr);

		// The MIDI lamp.
		const float lx = (titleRight + kProgDown.x) / 2;
		beginPath();
		circle(lx, midY - 6, 4.5f);
		fillColor((m_panel.flags & 2) ? Color(255, 80, 60) : Color(60, 24, 20));
		fill();
		fontSize(8);
		textAlign(ALIGN_CENTER | ALIGN_BASELINE);
		fillColor(kInkDim);
		text(lx, midY + 12, "MIDI", nullptr);

		// "AX80 Emulation", the A slanted; in Arial where the system has it (or its metric
		// twin Liberation Sans), else in the panel's own font.
		const float ex = (kProgUp.x + kProgUp.w + kWrite.x) / 2;
		if (m_arial >= 0)
			fontFaceId(m_arial);
		fontSize(18);
		textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
		Rectangle<float> bb;
		const float aw = textBounds(0, 0, "A", nullptr, bb);   // the A's advance
		const float rest = textBounds(0, 0, "X80 Emulation", nullptr, bb);
		const float x0 = ex - (aw + rest) / 2;
		fillColor(kInk);
		save();
		translate(x0, midY);
		skewX(-0.21f);
		text(0, 0, "A", nullptr);
		restore();
		text(x0 + aw, midY, "X80 Emulation", nullptr);
		fontFace(NANOVG_DEJAVU_SANS_TTF);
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
		strokeColor(m_browser ? kLed : kSectionEdge);
		strokeWidth(1);
		stroke();
		const bool running = (m_panel.flags & 1) != 0;
		if (running && ((m_panel.flags & 16) || m_panel.tapeJob != kTapeNone || m_tapeAsked))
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
		if (m_naming >= 0 && !m_namingInList)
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
			if (m_naming >= 0 && m_namingInList && m_naming == int(m_panel.program - kFirstUserProgram))
				pname = m_nameText;
			if (pname.empty())
			{
				pname = "CLICK TO NAME";
				hint = true;
			}
		}
		if (m_naming >= 0 && !m_namingInList)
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

		const bool running = (m_panel.flags & 1) != 0;
		actionButton(kWrite, "WRITE", kIconWrite, true, running && m_browser && m_writeMode, false);
		actionButton(kBrowse, "BROWSE", kIconBrowse, false, running && m_browser && !m_writeMode, false);
	}

	/// A fader in the hand (and for a few seconds after): its value where the program number
	/// is, its number and name beside it.
	void drawShownValue(unsigned p)
	{
		if (p >= unsigned(kShownPot))
		{
			const PotInfo &pi = kPots[p - kShownPot];
			char val[16];
			std::snprintf(val, sizeof(val), pi.format, double(m_pot[p - kShownPot]));
			shownValue(val, (std::string(pi.label) + "  " + pi.shown).c_str());
			return;
		}
		const ProgParam &pp = kProg[p];
		const unsigned v = std::min(unsigned(m_value[p]), unsigned(pp.max));
		char val[16];
		if (pp.positions != nullptr)
			std::snprintf(val, sizeof(val), "%s", pp.positions[v]);
		else
			std::snprintf(val, sizeof(val), "%02u", v);
		std::string name = std::to_string(p + 1) + "  ";
		for (const char *c = pp.name; *c != '\0'; c ++)
			name += char(std::toupper(static_cast<unsigned char>(*c)));
		shownValue(val, name.c_str());
	}

	/// A value where the program number is, what it is beside it.
	void shownValue(const char *val, const char *name)
	{
		const float cx = kProgDisplay.x + kProgNumberW / 2, cy = kProgDisplay.y + kProgDisplay.h / 2 + 1;
		fontSize(28);
		Rectangle<float> bounds;
		textBounds(0, 0, val, nullptr, bounds);
		if (bounds.getWidth() > kProgNumberW - 12)
			fontSize(28 * (kProgNumberW - 12) / bounds.getWidth());
		textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
		fillColor(kLed);
		text(cx, cy, val, nullptr);
		fontSize(13);
		textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
		fillColor(kLed);
		text(kProgName.x, kProgName.y + kProgName.h / 2 + 1, name, nullptr);
		drawHeaderButtons();
	}

	/// Tape mode: the unit's four LED digits as it lights them, and what the tape is doing.
	void drawTapeDisplay()
	{
		const float dw = 15.0f, dh = 26.0f, gap = 7.0f;
		const float x0 = kProgDisplay.x + (kProgNumberW - (4 * dw + 3 * gap)) / 2;
		const float y0 = kProgDisplay.y + (kProgDisplay.h - dh) / 2;
		for (int i = 0; i < 4; i ++)
			sevenSegment(x0 + i * (dw + gap), y0, dw, dh, m_panel.tapeJob != kTapeNone ? m_panel.led[i] : 0);
		if (tapeRewinding())
		{
			// Before the tape's data: reading the file, the unit waiting through the leader.
			m_rewindDotsShown = rewindDots();
			fontSize(13);
			textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
			fillColor(kLed);
			text(kProgName.x, kProgName.y + kProgName.h / 2 - 7, "REWINDING TAPE", nullptr);
			fontSize(11);
			fillColor(kLed);
			const std::string wait = "please wait" + std::string(size_t(std::min(m_rewindDotsShown, 20)), '.');
			text(kProgName.x, kProgName.y + kProgName.h / 2 + 9, wait.c_str(), nullptr);
			drawHeaderButtons();
			return;
		}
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

	/// The pots' column, as on the unit's panel: TUNE in its turquoise, the others yellow.
	void drawPots()
	{
		const Rect &box = layout().pots;
		beginPath();
		roundedRect(box.x, box.y, box.w, box.h, 4);
		fillColor(kSection);
		fill();
		strokeColor(kSectionEdge);
		strokeWidth(1);
		stroke();
		for (unsigned k = 0; k < kNumPots; k ++)
		{
			const Rect &r = layout().pot[k];
			const PotInfo &pi = kPots[k];
			const float cx = r.x + r.w / 2, cy = r.y + r.h / 2, rad = r.w / 2;
			fontSize(9);
			textAlign(ALIGN_CENTER | ALIGN_BASELINE);
			fillColor(kInk);
			text(cx, r.y - 5, pi.label, nullptr);
			// The travel's ends.
			for (float t : { 0.0f, 1.0f })
			{
				const float a = float(M_PI) * (0.75f + 1.5f * t);
				beginPath();
				circle(cx + std::cos(a) * (rad + 5), cy + std::sin(a) * (rad + 5), 1.2f);
				fillColor(kInkDim);
				fill();
			}
			beginPath();                    // its shadow
			circle(cx, cy + 1.5f, rad + 1);
			fillColor(Color(0, 0, 0, 110));
			fill();
			const bool tune = pi.param == kParamTune;
			const Color light = tune ? Color(126, 214, 222) : Color(226, 208, 104);
			const Color base = tune ? Color(30, 150, 166) : Color(178, 156, 38);
			beginPath();
			circle(cx, cy, rad);
			fillPaint(radialGradient(cx - rad * 0.35f, cy - rad * 0.4f, rad * 0.1f, rad * 1.25f, light, base));
			fill();
			strokeColor(Color(0, 0, 0, 90));
			strokeWidth(1);
			stroke();
			const float t = (m_pot[k] - pi.min) / (pi.max - pi.min);
			const float a = float(M_PI) * (0.75f + 1.5f * t);
			beginPath();
			moveTo(cx + std::cos(a) * rad * 0.3f, cy + std::sin(a) * rad * 0.3f);
			lineTo(cx + std::cos(a) * rad * 0.88f, cy + std::sin(a) * rad * 0.88f);
			strokeColor(Color(24, 24, 26));
			strokeWidth(2.5f);
			lineCap(ROUND);
			stroke();
		}
		// M.WHEEL OSC and VCF, the unit's membrane keys: where the mod lever (and MIDI's
		// mod wheel) goes.  Light grey keys, framed red when on (where the unit lights an LED).
		for (int w = 0; w < 2; w ++)
		{
			const Rect &r = layout().wheel[w];
			beginPath();
			roundedRect(r.x, r.y, r.w, r.h, 2);
			fillColor(hot(r) ? Color(222, 222, 216) : Color(196, 197, 192));
			fill();
			if (m_modTo[w])
			{
				beginPath();
				roundedRect(r.x - 1.5f, r.y - 1.5f, r.w + 3, r.h + 3, 3);
				strokeColor(Color(255, 70, 50));
				strokeWidth(2);
				stroke();
			}
			fontSize(6.5f);
			textAlign(ALIGN_CENTER | ALIGN_BASELINE);
			fillColor(Color(34, 35, 38));
			text(r.x + r.w / 2, r.y + r.h / 2 - 1, "M.WHEEL", nullptr);
			text(r.x + r.w / 2, r.y + r.h / 2 + 7, w ? "VCF" : "OSC", nullptr);
		}
	}

	/// DUAL (not on the unit: a second AX-80 on the right channel), left of the
	/// standalone's fields.
	Rect dualRect() const
	{
		return { m_bar.leftEdge(kW - 16.0f) - 12.0f - 64.0f, kBarBtnY, 64.0f, kBarBtnH };
	}

	void drawDual()
	{
		const Rect r = dualRect();
		beginPath();
		roundedRect(r.x, r.y, r.w, r.h, 3);
		fillColor(hot(r) ? Color(40, 42, 47) : Color(28, 29, 32));
		fill();
		strokeColor(m_dual ? kBrAccent : Color(60, 62, 68));
		strokeWidth(1);
		stroke();
		beginPath();
		circle(r.x + 11, r.y + r.h / 2, 3.5f);
		fillColor(m_dual ? Color(255, 80, 60) : Color(60, 24, 20));
		fill();
		fontSize(10);
		textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
		fillColor(m_dual ? kInk : kInkDim);
		text(r.x + 21, r.y + r.h / 2 + 1, "DUAL", nullptr);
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
		drawDual();
		const float w = dualRect().x - 16 - 16;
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

// ---- the program browser -----------------------------------------------------------------

	enum Source { kSrcFactory, kSrcBankA, kSrcBankB };
	enum Action { kActWrite, kActRename, kActBankOpen, kActBankSave, kActBankDefault,
	              kActTapeLoad, kActTapeVerify, kActTapeSave, kActTapeStop };
	struct ActionEntry { const char *label; Icon icon; int id; bool primary; bool header; };

	void openBrowser(bool write)
	{
		if (romSetup() || !(m_panel.flags & 1))
			return;
		const unsigned cur = m_panel.program;
		if (!m_browser)
		{
			m_src = cur < kFirstUserProgram ? kSrcFactory : cur < kFirstUserProgram + 32 ? kSrcBankA : kSrcBankB;
			m_type = -1;
			m_search.clear();
			m_searching = false;
			m_scrollCol = 0;
		}
		m_browser = true;
		m_writeMode = write;
		if (write && m_src == kSrcFactory)
			m_src = kSrcBankA;                  // a write goes to bank A or B
		if (write)
		{
			m_search.clear();
			m_scrollCol = 0;
		}
		repaint();
	}

	void closeBrowser()
	{
		if (m_naming >= 0 && m_namingInList)
			endNaming(true);
		m_browser = false;
		m_writeMode = false;
		m_searching = false;
		repaint();
	}

	/// The programs the list shows: a search's matches (all banks), else one source.
	std::vector<unsigned> browserItems() const
	{
		std::vector<unsigned> items;
		if (!m_search.empty())
		{
			std::string want = m_search;
			for (char &c : want) c = char(std::tolower(static_cast<unsigned char>(c)));
			for (unsigned n = 0; n < kNumPrograms; n ++)
			{
				std::string l = programLabel(n);
				for (char &c : l) c = char(std::tolower(static_cast<unsigned char>(c)));
				if (l.find(want) != std::string::npos && (!m_writeMode || n >= kFirstUserProgram))
					items.push_back(n);
			}
			return items;
		}
		if (m_src == kSrcFactory)
		{
			for (int t = 0; t < kNumFactoryTypes; t ++)
				if (m_type < 0 || m_type == t)
					for (unsigned i = 0; i < kFactoryTypes[t].count; i ++)
						items.push_back(kFactoryTypes[t].first + i);
			return items;
		}
		const unsigned first = kFirstUserProgram + (m_src == kSrcBankB ? 32 : 0);
		for (unsigned i = 0; i < 32; i ++)
			items.push_back(first + i);
		return items;
	}

	/// Slot k of the visible list (0..31): two columns of 16, top to bottom.
	Rect rowRect(int k) const
	{
		const float colW = (kBrList.w - 16.0f - 12.0f) / float(kBrCols);
		const int col = k / kBrRows, row = k % kBrRows;
		return { kBrList.x + 8.0f + float(col) * (colW + 12.0f), kBrList.y + 8.0f + float(row) * kBrRowH,
		         colW, kBrRowH - 2.0f };
	}

	static Rect pencilRect(const Rect &r) { return { r.x + r.w - 26.0f, r.y + 2.0f, 22.0f, r.h - 4.0f }; }

	std::vector<ActionEntry> browserActions() const
	{
		std::vector<ActionEntry> a;
		a.push_back({ "THIS SOUND", kIconNone, -1, false, true });
		a.push_back({ m_writeMode ? "Cancel writing" : "Write to slot\xe2\x80\xa6", kIconWrite, kActWrite, !m_writeMode, false });
		if (m_panel.program >= kFirstUserProgram && m_panel.program < kNumPrograms)
			a.push_back({ "Rename", kIconRename, kActRename, false, false });
		a.push_back({ "BANKS A AND B", kIconNone, -1, false, true });
		a.push_back({ "Open bank file\xe2\x80\xa6", kIconOpen, kActBankOpen, false, false });
		a.push_back({ "Save bank file\xe2\x80\xa6", kIconSave, kActBankSave, false, false });
		a.push_back({ "Use for new instances", kIconPin, kActBankDefault, false, false });
		a.push_back({ "TAPE (WAV)", kIconNone, -1, false, true });
		if (m_panel.tapeJob != kTapeNone)
			a.push_back({ "Stop the tape", kIconStop, kActTapeStop, false, false });
		else
		{
			a.push_back({ "Load from tape\xe2\x80\xa6", kIconTape, kActTapeLoad, false, false });
			a.push_back({ "Verify tape\xe2\x80\xa6", kIconVerify, kActTapeVerify, false, false });
			a.push_back({ "Save to tape\xe2\x80\xa6", kIconSave, kActTapeSave, false, false });
		}
		return a;
	}

	/// Where each action entry sits (headers too), top to bottom.
	std::vector<Rect> actionRects(const std::vector<ActionEntry> &a) const
	{
		std::vector<Rect> r;
		float y = kBrActions.y + 10.0f;
		for (const ActionEntry &e : a)
		{
			if (e.header)
			{
				y += r.empty() ? 0.0f : 10.0f;
				r.push_back({ kBrActions.x + 12.0f, y, kBrActions.w - 24.0f, 16.0f });
				y += 20.0f;
			}
			else
			{
				r.push_back({ kBrActions.x + 12.0f, y, kBrActions.w - 24.0f, 30.0f });
				y += 36.0f;
			}
		}
		return r;
	}

	/// The sources column: rows of (source, factory type), -1 for a header.
	struct SourceRow { int src, type; const char *label; unsigned count; bool header; };
	static std::vector<SourceRow> sourceRows()
	{
		std::vector<SourceRow> r;
		r.push_back({ -1, -1, "SOURCES", 0, true });
		r.push_back({ kSrcFactory, -1, "Factory", 32, false });
		r.push_back({ kSrcBankA, -1, "Bank A", 32, false });
		r.push_back({ kSrcBankB, -1, "Bank B", 32, false });
		r.push_back({ -1, -1, "FACTORY TYPES", 0, true });
		for (int t = 0; t < kNumFactoryTypes; t ++)
			r.push_back({ kSrcFactory, t, kFactoryTypes[t].name, kFactoryTypes[t].count, false });
		return r;
	}

	std::vector<Rect> sourceRects(const std::vector<SourceRow> &rows) const
	{
		std::vector<Rect> r;
		float y = kBrSources.y + 10.0f;
		for (const SourceRow &row : rows)
		{
			if (row.header)
			{
				y += r.empty() ? 0.0f : 12.0f;
				r.push_back({ kBrSources.x + 12.0f, y, kBrSources.w - 24.0f, 16.0f });
				y += 20.0f;
			}
			else
			{
				r.push_back({ kBrSources.x + 8.0f, y, kBrSources.w - 16.0f, 26.0f });
				y += 28.0f;
			}
		}
		return r;
	}

	bool browserPress(float x, float y)
	{
		if (!kBrowser.contains(x, y))
			return false;
		if (kBrClose.contains(x, y))
		{
			closeBrowser();
			return true;
		}
		m_searching = kBrSearch.contains(x, y);
		if (m_searching)
		{
			repaint();
			return true;
		}
		const std::vector<SourceRow> rows = sourceRows();
		const std::vector<Rect> srcR = sourceRects(rows);
		for (size_t i = 0; i < rows.size(); i ++)
			if (!rows[i].header && srcR[i].contains(x, y))
			{
				if (m_writeMode && rows[i].src == kSrcFactory)
					return true;                    // nothing to write to there
				m_src = rows[i].src;
				m_type = rows[i].type;
				m_search.clear();
				m_scrollCol = 0;
				repaint();
				return true;
			}
		const std::vector<unsigned> items = browserItems();
		for (int k = 0; k < kBrRows * kBrCols; k ++)
		{
			const size_t i = size_t(m_scrollCol * kBrRows + k);
			if (i >= items.size())
				break;
			const Rect r = rowRect(k);
			if (!r.contains(x, y))
				continue;
			const unsigned n = items[i];
			if (n >= kFirstUserProgram && !m_writeMode && pencilRect(r).contains(x, y))
				startNaming(n, true);
			else if (m_writeMode)
			{
				if (n >= kFirstUserProgram)
				{
					sendWrite(n);
					m_writeMode = false;
				}
			}
			else
				sendProgram(n);
			repaint();
			return true;
		}
		const std::vector<ActionEntry> acts = browserActions();
		const std::vector<Rect> actR = actionRects(acts);
		for (size_t i = 0; i < acts.size(); i ++)
			if (!acts[i].header && actR[i].contains(x, y))
			{
				doAction(acts[i].id);
				repaint();
				return true;
			}
		repaint();
		return true;
	}

	void doAction(int id)
	{
		switch (id)
		{
		case kActWrite:
			if (m_writeMode)
				m_writeMode = false;
			else
				openBrowser(true);
			break;
		case kActRename:
			startNaming(m_panel.program, false);
			break;
		case kActBankOpen: browseBank(false); break;
		case kActBankSave: browseBank(true); break;
		case kActBankDefault: sendBank("default", std::string()); break;
		case kActTapeLoad: browseTape(kBrowseTapeLoad); break;
		case kActTapeVerify: browseTape(kBrowseTapeVerify); break;
		case kActTapeSave: browseTape(kBrowseTapeSave); break;
		case kActTapeStop: sendTape("stop", std::string()); break;
		default: break;
		}
	}

	bool hot(const Rect &r) const { return r.contains(m_mx, m_my); }

	void pane(const Rect &r)
	{
		beginPath();
		roundedRect(r.x, r.y, r.w, r.h, 6);
		fillColor(kBrPane);
		fill();
	}

	void smallHeader(const Rect &r, const char *t)
	{
		fontSize(9);
		textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
		fillColor(kInkDim);
		text(r.x, r.y + r.h / 2, t, nullptr);
	}

	void drawBrowser()
	{
		// The sheet.
		beginPath();
		roundedRect(kBrowser.x, kBrowser.y, kBrowser.w, kBrowser.h, 8);
		fillColor(kBrBack);
		fill();
		strokeColor(kBrEdge);
		strokeWidth(1);
		stroke();

		// Its top: what it is, the search, what writing asks for, Close.
		fontSize(15);
		textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
		fillColor(m_writeMode ? kBrAccent : kInk);
		text(kBrowser.x + 18, kBrSearch.y + kBrSearch.h / 2, m_writeMode ? "Write to\xe2\x80\xa6" : "Programs", nullptr);

		beginPath();
		roundedRect(kBrSearch.x, kBrSearch.y, kBrSearch.w, kBrSearch.h, kBrSearch.h / 2);
		fillColor(Color(17, 18, 21));
		fill();
		strokeColor(m_searching ? kBrAccent : hot(kBrSearch) ? Color(90, 92, 100) : kBrEdge);
		strokeWidth(1);
		stroke();
		icon(kIconSearch, kBrSearch.x + 16, kBrSearch.y + kBrSearch.h / 2, kInkDim);
		fontSize(12);
		textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
		if (m_search.empty())
		{
			fillColor(Color(110, 113, 120));
			text(kBrSearch.x + 30, kBrSearch.y + kBrSearch.h / 2 + 1,
			     m_searching ? "Type a name or a number" : "Search names", nullptr);
		}
		else
		{
			fillColor(kInk);
			text(kBrSearch.x + 30, kBrSearch.y + kBrSearch.h / 2 + 1, (m_search + (m_searching ? "_" : "")).c_str(), nullptr);
		}
		if (m_writeMode)
		{
			fontSize(12);
			fillColor(kBrPickInk);
			text(kBrSearch.x + kBrSearch.w + 20, kBrSearch.y + kBrSearch.h / 2 + 1,
			     "Pick a slot in bank A or B for the sound you hear.  Esc cancels.", nullptr);
		}
		actionButton(kBrClose, "Close", kIconClose, false, false, true);

		drawSources();
		drawList();
		drawActions();
	}

	void drawSources()
	{
		pane(kBrSources);
		const std::vector<SourceRow> rows = sourceRows();
		const std::vector<Rect> r = sourceRects(rows);
		for (size_t i = 0; i < rows.size(); i ++)
		{
			if (rows[i].header)
			{
				smallHeader(r[i], rows[i].label);
				continue;
			}
			const bool chosen = m_search.empty() && rows[i].src == m_src && rows[i].type == m_type;
			const bool off = m_writeMode && rows[i].src == kSrcFactory;
			listRow(r[i], chosen, !off && hot(r[i]));
			fontSize(12);
			textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
			fillColor(off ? Color(85, 88, 95) : chosen ? kBrPickInk : kInk);
			text(r[i].x + (rows[i].type >= 0 ? 22 : 10), r[i].y + r[i].h / 2 + 1, rows[i].label, nullptr);
			char n[8];
			std::snprintf(n, sizeof(n), "%u", rows[i].count);
			textAlign(ALIGN_RIGHT | ALIGN_MIDDLE);
			fillColor(off ? Color(70, 72, 78) : kInkDim);
			text(r[i].x + r[i].w - 10, r[i].y + r[i].h / 2 + 1, n, nullptr);
		}
	}

	/// A row's background: chosen (red, a bar on its left), under the pointer, or nothing.
	void listRow(const Rect &r, bool chosen, bool hover)
	{
		if (!chosen && !hover)
			return;
		beginPath();
		roundedRect(r.x, r.y, r.w, r.h, 4);
		fillColor(chosen ? kBrPick : kBrHover);
		fill();
		if (chosen)
		{
			beginPath();
			rect(r.x, r.y + 3, 2.5f, r.h - 6);
			fillColor(kBrAccent);
			fill();
		}
	}

	void drawList()
	{
		pane(kBrList);
		const std::vector<unsigned> items = browserItems();
		if (items.empty())
		{
			fontSize(13);
			textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
			fillColor(kInkDim);
			text(kBrList.x + kBrList.w / 2, kBrList.y + kBrList.h / 2, "No program matches the search.", nullptr);
			return;
		}
		for (int k = 0; k < kBrRows * kBrCols; k ++)
		{
			const size_t i = size_t(m_scrollCol * kBrRows + k);
			if (i >= items.size())
				break;
			const unsigned n = items[i];
			const Rect r = rowRect(k);
			const bool user = n >= kFirstUserProgram;
			const bool current = n == m_panel.program;
			const bool naming = m_naming >= 0 && m_namingInList && unsigned(m_naming) + kFirstUserProgram == n;
			const bool target = m_writeMode && user && hot(r);
			listRow(r, current && !m_writeMode, hot(r) && (!m_writeMode || user));
			if (target)
			{
				beginPath();
				roundedRect(r.x + 0.5f, r.y + 0.5f, r.w - 1, r.h - 1, 4);
				strokeColor(kBrAccent);
				strokeWidth(1);
				stroke();
			}
			char num[8];
			programName(n, num);
			fontSize(11);
			textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
			fillColor(current && !m_writeMode ? kBrPickInk : kInkDim);
			text(r.x + 10, r.y + r.h / 2 + 1, num, nullptr);

			std::string name;
			bool dim = false;
			if (naming)
				name = m_nameText + "_";
			else if (!user)
			{
				char f[24];
				factoryName(n, f);
				name = f;
			}
			else
			{
				name = m_names[n - kFirstUserProgram];
				if (name.empty())
				{
					name = "no name";
					dim = true;
				}
			}
			if (naming)
			{
				beginPath();
				roundedRect(r.x + 44, r.y + 2, r.w - 50, r.h - 4, 3);
				fillColor(Color(17, 18, 21));
				fill();
				strokeColor(kBrAccent);
				strokeWidth(1);
				stroke();
			}
			fontSize(12);
			fillColor(m_writeMode && !user ? Color(85, 88, 95)
			          : dim ? Color(110, 113, 120) : current && !m_writeMode ? kBrPickInk : kInk);
			text(r.x + 50, r.y + r.h / 2 + 1, name.c_str(), nullptr);
			if (target)
			{
				textAlign(ALIGN_RIGHT | ALIGN_MIDDLE);
				fontSize(11);
				fillColor(kBrAccent);
				text(r.x + r.w - 10, r.y + r.h / 2 + 1, "write here", nullptr);
			}
			else if (user && !m_writeMode && !naming && hot(r))
				icon(kIconRename, pencilRect(r).x + pencilRect(r).w / 2, r.y + r.h / 2,
				     hot(pencilRect(r)) ? kBrAccent : kInkDim);
		}
		const int cols = (int(items.size()) + kBrRows - 1) / kBrRows;
		if (cols > kBrCols)
		{
			char more[64];
			const int from = m_scrollCol * kBrRows + 1;
			const int to = std::min(int(items.size()), (m_scrollCol + kBrCols) * kBrRows);
			std::snprintf(more, sizeof(more), "%d\xe2\x80\x93%d of %d  \xc2\xb7  scroll for more", from, to, int(items.size()));
			fontSize(10);
			textAlign(ALIGN_RIGHT | ALIGN_BASELINE);
			fillColor(kInkDim);
			text(kBrList.x + kBrList.w - 12, kBrList.y + kBrList.h - 5, more, nullptr);
		}
	}

	void drawActions()
	{
		pane(kBrActions);
		const std::vector<ActionEntry> a = browserActions();
		const std::vector<Rect> r = actionRects(a);
		for (size_t i = 0; i < a.size(); i ++)
		{
			if (a[i].header)
				smallHeader(r[i], a[i].label);
			else
				actionButton(r[i], a[i].label, a[i].icon, a[i].primary, a[i].id == kActWrite && m_writeMode, true);
		}
	}

	/// A button: an icon and a word.  `primary`: the red one (there is one per view);
	/// `lit`: what it opens is open; `left`: text after the icon at the left, not centred.
	void actionButton(const Rect &r, const char *label, Icon ic, bool primary, bool lit, bool left)
	{
		const bool h = hot(r);
		beginPath();
		roundedRect(r.x, r.y, r.w, r.h, 5);
		fillColor(primary || lit ? kBrPick : h ? kBrHover : Color(40, 42, 47));
		fill();
		strokeColor(primary || lit || h ? kBrAccent : kBrEdge);
		strokeWidth(1);
		stroke();
		const Color ink = primary || lit ? kBrPickInk : kInk;
		fontSize(left ? 12 : 11);
		textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
		Rectangle<float> b;
		textBounds(0, 0, label, nullptr, b);
		const float iconW = ic == kIconNone ? 0.0f : 20.0f;
		const float x0 = left ? r.x + 12 : r.x + (r.w - iconW - b.getWidth()) / 2;
		if (ic != kIconNone)
			icon(ic, x0 + 7, r.y + r.h / 2, primary || lit || h ? kBrAccent : kInkDim);
		fillColor(ink);
		text(x0 + iconW, r.y + r.h / 2 + 1, label, nullptr);
	}

	/// The line icons, about 12 px, centred on (cx, cy).
	void icon(Icon ic, float cx, float cy, Color c)
	{
		strokeColor(c);
		strokeWidth(1.4f);
		lineCap(ROUND);
		lineJoin(ROUND);
		beginPath();
		switch (ic)
		{
		case kIconWrite:        // a pencil over a line
		case kIconRename:
			moveTo(cx - 5, cy + 4);
			lineTo(cx + 3, cy - 4);
			lineTo(cx + 5, cy - 2);
			lineTo(cx - 3, cy + 6);
			lineTo(cx - 5.5f, cy + 6.5f);
			closePath();
			if (ic == kIconWrite)
			{
				moveTo(cx + 1, cy + 6.5f);
				lineTo(cx + 6, cy + 6.5f);
			}
			break;
		case kIconBrowse:       // a list
			for (int i = -1; i <= 1; i ++)
			{
				moveTo(cx - 6, cy + i * 4.0f);
				lineTo(cx - 5, cy + i * 4.0f);
				moveTo(cx - 2, cy + i * 4.0f);
				lineTo(cx + 6, cy + i * 4.0f);
			}
			break;
		case kIconOpen:         // a folder
			moveTo(cx - 6, cy + 5);
			lineTo(cx - 6, cy - 5);
			lineTo(cx - 2, cy - 5);
			lineTo(cx, cy - 3);
			lineTo(cx + 6, cy - 3);
			lineTo(cx + 6, cy + 5);
			closePath();
			break;
		case kIconSave:         // a disk
			moveTo(cx - 6, cy - 6);
			lineTo(cx + 3, cy - 6);
			lineTo(cx + 6, cy - 3);
			lineTo(cx + 6, cy + 6);
			lineTo(cx - 6, cy + 6);
			closePath();
			moveTo(cx - 3, cy - 6);
			lineTo(cx - 3, cy - 2);
			lineTo(cx + 2, cy - 2);
			lineTo(cx + 2, cy - 6);
			break;
		case kIconPin:          // a star point: the default
			for (int i = 0; i < 5; i ++)
			{
				const float a = float(M_PI) * (-0.5f + 0.4f * float(i)), b = a + float(M_PI) * 0.2f;
				if (i == 0) moveTo(cx + std::cos(a) * 6.5f, cy + std::sin(a) * 6.5f);
				else lineTo(cx + std::cos(a) * 6.5f, cy + std::sin(a) * 6.5f);
				lineTo(cx + std::cos(b) * 2.8f, cy + std::sin(b) * 2.8f);
			}
			closePath();
			break;
		case kIconTape:         // a cassette
			roundedRect(cx - 7, cy - 5, 14, 10, 1.5f);
			stroke();
			beginPath();
			circle(cx - 3, cy - 1, 1.6f);
			circle(cx + 3, cy - 1, 1.6f);
			moveTo(cx - 4, cy + 5);
			lineTo(cx - 3, cy + 3);
			lineTo(cx + 3, cy + 3);
			lineTo(cx + 4, cy + 5);
			break;
		case kIconVerify:       // a tick
			moveTo(cx - 6, cy);
			lineTo(cx - 2, cy + 4);
			lineTo(cx + 6, cy - 5);
			break;
		case kIconStop:
			rect(cx - 4.5f, cy - 4.5f, 9, 9);
			break;
		case kIconSearch:       // a lens
			circle(cx - 1, cy - 1, 4.5f);
			moveTo(cx + 2.3f, cy + 2.3f);
			lineTo(cx + 6, cy + 6);
			break;
		case kIconClose:
			moveTo(cx - 4.5f, cy - 4.5f);
			lineTo(cx + 4.5f, cy + 4.5f);
			moveTo(cx + 4.5f, cy - 4.5f);
			lineTo(cx - 4.5f, cy + 4.5f);
			break;
		default:
			break;
		}
		stroke();
		lineCap(BUTT);
		lineJoin(MITER);
	}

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
	bool m_namingInList = false;                // in the browser's list, not the display
	// A tape load or verify asked for, until the DSP's job shows; the "rewinding" dots.
	bool m_tapeAsked = false, m_rewindShown = false;
	Clock::time_point m_tapeAskedAt {}, m_rewindSince {};
	int m_rewindDotsShown = 0;
	std::string m_dialogTitle;                  // the tape dialog's, watched (DialogWatch)
	bool m_dialogSeen = false;
	unsigned m_stepTo = 0;                      // the program last stepped to, and when
	Clock::time_point m_stepAt {};
	// The program browser.
	bool m_browser = false, m_writeMode = false, m_searching = false;
	int m_src = kSrcBankA, m_type = -1, m_scrollCol = 0;
	std::string m_search;
	float m_mx = -1.0f, m_my = -1.0f;           // the pointer, for the hover marks
	float m_wheel = 0.0f;
	float m_pot[kNumPots] = { kPots[0].def, kPots[1].def, kPots[2].def, kPots[3].def };
	bool m_dual = false;
	bool m_modTo[2] = { true, false };          // M.WHEEL OSC, VCF: where the mod wheel goes
	FontId m_arial = -1;                        // for "AX80"; -1: not on this system
	int m_potDrag = -1, m_potClicked = -1;      // the pot in the hand; the last one clicked
	Clock::time_point m_potClickAt {};
	float m_dragY = 0, m_dragStart = 0;

	std::string m_status;
	enum Browse { kBrowseNone, kBrowseRom, kBrowseBankLoad, kBrowseBankSave, kBrowseTapeLoad, kBrowseTapeVerify, kBrowseTapeSave };
	Browse m_browsing = kBrowseNone;
	bool m_romChecking = false;
	unsigned m_seq = 0;
	std::string m_romDir;
	Clock::time_point m_romAskedAt {};

	ostrich::PanelSize m_size { *this, kW, kH };
	ostrich::StandaloneBar m_bar { *this, kSettingsName, kBarY, kW };

	DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AxeUI)
};

UI *createUI()
{
	return new AxeUI();
}

END_NAMESPACE_DISTRHO
