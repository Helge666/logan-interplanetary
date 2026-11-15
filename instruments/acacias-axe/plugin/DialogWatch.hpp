// SPDX-License-Identifier: GPL-3.0-or-later
//
// Acacia's Axe -- whether a file dialog's window is open (DialogWatch.cpp).

#pragma once

/// 1: a dialog window with this title is open; 0: none; -1: cannot tell on this system.
int dialogWindowOpen(const char *title);
