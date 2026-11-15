// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef DISTRHO_PLUGIN_INFO_H_INCLUDED
#define DISTRHO_PLUGIN_INFO_H_INCLUDED

// Acacia's Axe.  The IDs below find the plugin in saved projects: never change them
// (AGENTS.md).  LgIp is the maker code of all LOGAN Interplanetary plugins.
#define DISTRHO_PLUGIN_BRAND   "LOGAN Interplanetary"
#define DISTRHO_PLUGIN_NAME    "Acacia's Axe"
#define DISTRHO_PLUGIN_URI     "urn:logan-interplanetary:acacias-axe"
#define DISTRHO_PLUGIN_CLAP_ID "de.logan-interplanetary.acacias-axe"

#define DISTRHO_PLUGIN_BRAND_ID  LgIp
#define DISTRHO_PLUGIN_UNIQUE_ID LAx8

#define DISTRHO_PLUGIN_HAS_UI           1
#define DISTRHO_PLUGIN_IS_SYNTH         1
#define DISTRHO_PLUGIN_IS_RT_SAFE       1
#define DISTRHO_PLUGIN_NUM_INPUTS       0
#define DISTRHO_PLUGIN_NUM_OUTPUTS      2     // the unit is mono: the same signal on both; DUAL: a second unit right
#define DISTRHO_PLUGIN_WANT_MIDI_INPUT  1
#define DISTRHO_PLUGIN_WANT_MIDI_OUTPUT 0

// The panel goes to the UI through updateStateValue() (our DPF fork gives JACK, CLAP and
// VST3 that path), the battery RAM and the edit buffer into the host's session.
#define DISTRHO_PLUGIN_WANT_STATE       1
#define DISTRHO_PLUGIN_WANT_FULL_STATE  1

#define DISTRHO_UI_USE_NANOVG           1
// Design units 1144 x 600 (AxeUI.cpp), both sides divisible by 4 so that every Windows
// scaling in quarter steps gives whole pixels (Ostrich 220's lesson with Cubase).
#define DISTRHO_UI_DEFAULT_WIDTH        1144
#define DISTRHO_UI_DEFAULT_HEIGHT       600
#define DISTRHO_UI_USER_RESIZABLE       1
#define DISTRHO_UI_FILE_BROWSER         1     // picking the ROM images

#define DISTRHO_PLUGIN_LV2_CATEGORY "lv2:InstrumentPlugin"
#define DISTRHO_PLUGIN_VST3_CATEGORIES "Instrument|Synth"
#define DISTRHO_PLUGIN_CLAP_FEATURES "instrument", "synthesizer", "stereo"

#endif // DISTRHO_PLUGIN_INFO_H_INCLUDED
