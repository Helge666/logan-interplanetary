// SPDX-License-Identifier: GPL-3.0-or-later
//
// Acacia's Axe -- is a file dialog's window still open?  On Windows GetOpenFileNameW (DPF's
// file browser, on a thread of its own) returns only seconds after its window has closed in
// a folder of WAV files; the UI watches the window to tell the player at once.  In its own
// file so that <windows.h> stays away from DGL's names (Rectangle, ...).

#include "DialogWatch.hpp"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <vector>

int dialogWindowOpen(const char *title)
{
	const int n = MultiByteToWideChar(CP_UTF8, 0, title, -1, nullptr, 0);
	if (n <= 0)
		return -1;
	std::vector<wchar_t> w(static_cast<size_t>(n));
	MultiByteToWideChar(CP_UTF8, 0, title, -1, w.data(), n);
	const HWND h = FindWindowW(L"#32770", w.data());     // the common dialogs' class
	return h != nullptr && IsWindowVisible(h) ? 1 : 0;
}
#else
int dialogWindowOpen(const char *)
{
	return -1;                                  // not known: the file browser's answer counts
}
#endif
