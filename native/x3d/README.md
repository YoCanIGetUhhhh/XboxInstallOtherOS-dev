# Direct3D 9 straight to the graphics card (work in progress, not part of the app)

A Windows game in Linux normally goes this way: game > Wine > OpenGL in Linux > virtual graphics card > the app > Direct3D 11.
Almost all of it runs on the slow, emulated processor. Here the game gets a `d3d9.dll` that only writes down what the game wants and
hands the list to the app. The app draws it with Direct3D 11 and puts the picture where the window of the game is.

| File | What it is |
| --- | --- |
| `proto.h` | the commands, and the instruction (CPUID with a number of our own) that hands them over |
| `d3d9.cpp`, `d3d9.def` | the library for Wine (32 and 64 bit, `build.sh`) |
| `host.h`, `host.cpp`, `dxbc.h`, `fixed.h` | the drawing part with Direct3D 11 |
| `conv/` | corrections for Microsoft's shader converter from [D3D9On12](https://github.com/microsoft/D3D9On12) (MIT license), folder `ShaderConverter` at commit 8edda2de8a2118eaeb900a4daaa3a306e4021deb. Copy `ShaderConv`, `ShaderBinary` and `Inc` into `conv/`, then `python3 conv/fix.py conv` and `conv.sh` |
| `local.cpp`, `localbuild.sh`, `localdebug.sh` | both halves in one library, for tests without the virtual machine |
| `engine/` | the part inside QEMU (not compiled and not tested yet) |
| `test/` | the test programs |

State on 2026-12-25:
- The drawing part passes the whole Direct3D 9 test: 124 of 124 in Wine, 126 of 126 on Windows, where Direct3D's own checks found no error.
- A test scene with 1400 draws gives the same picture as the normal way, dot for dot in Wine.
- Measured in the virtual machine: the work of Linux for a picture of that scene went from 55 ms to 0.52 ms (64 bit) and from 59.6 ms to 0.58 ms
  (32 bit). In that measurement nothing was drawn yet, it only shows what the slow processor saves.
- Missing: the part inside the engine, the picture over the desktop, a way to install the library in Linux, Direct3D 8.
