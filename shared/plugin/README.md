<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
# shared/plugin

Building blocks for the DPF plugins of LOGAN Interplanetary, copied unchanged from
Ostrich != Emu (`Helge666/ostrich-not-emu`, `shared/plugin/`, commit d4d92123), where they
were written for the Ostrich instruments. They keep their namespace `ostrich`. Changes made
here should go back there too, and the other way round, until both umbrellas share them
from one place.

| File | What |
|---|---|
| `FileIO.hpp` | whole files in and out, wide paths on Windows |
| `Folders.hpp` | where ROM images are searched and copied to; the settings folder and the folders last picked from (added here, from Ostrich 220's panel) |
| `ZipReader.hpp` | ROM images out of zip files (MAME sets) |
| `MidiInput.*`, `StandaloneMidi.hpp` | MIDI IN for the Windows standalone |
| `StandaloneBar.hpp` | the bar under the panel: MIDI IN, BUFFER, lists |
| `PanelSize.hpp` | the panel's size, kept with the host's session |
