# Building PB-X

PB-X is built with CMake and an open-source C/C++ compiler:

| Target          | Compiler                                    |
|-----------------|---------------------------------------------|
| Linux (64-bit)  | GCC or Clang                                |
| Windows 32-bit  | MinGW-w64 (`i686-w64-mingw32`)              |
| Windows 64-bit  | MinGW-w64 (`x86_64-w64-mingw32`)            |

## Linux

```sh
cmake -S . -B build/linux
cmake --build build/linux
ctest --test-dir build/linux        # run the tests
```

## Windows (cross-compiled from Linux)

```sh
cmake -S . -B build/win32 -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-win32.cmake
cmake --build build/win32

cmake -S . -B build/win64 -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-win64.cmake
cmake --build build/win64
```

On Windows itself, install MSYS2 (https://www.msys2.org), then in the
"MSYS2 MINGW64" shell: `pacman -S mingw-w64-x86_64-gcc mingw-w64-x86_64-cmake make`
and build with `cmake -S . -B build -G "MSYS Makefiles"` and `cmake --build build`.

The version number, and how a release is made: [docs/RELEASES.md](docs/RELEASES.md).

## What is built so far

| Library      | Source            | What it does                                          |
|--------------|-------------------|-------------------------------------------------------|
| `pbx_compat` | `src/compat`      | Portability layer: DOS/Windows runtime calls on Linux, directory scans, file sharing and locking |
| `tslib`      | `src/lib/tslib`   | General library: strings, dates, files, directory scans |
| `husky`      | `src/lib/huskylib`| Husky project's huskylib (LGPL-2.1), used by SMAPI     |
| `smapi`      | `src/lib/smapi`   | Husky SMAPI (LGPL-2.1): Squish, *.MSG and JAM message bases; Scott Dudley's MSGAPI, maintained by the Husky project |
| `pb2`        | `src/pb2`         | ProBoard 2.x compatibility: SDK records as PEX files see them (`pb2_sdk.h`), every 2.x data file record (`pb_lib.hpp`), user files in RemoteAccess format, 2.x TSLIB names with 3-byte Date/Time |

The libraries come from the ProBoard 3.0 source, except huskylib and SMAPI, which are vendored from
github.com/huskyproject (see their CMakeLists.txt for the commits). The ported copies in `src/` were changed only where needed
to build with modern compilers; changes are marked `PB-X`.

Windows builds are linked statically, so the .exe files need no extra DLLs.

## Data file compatibility

ProBoard's data files must read the same on every platform. Records are
packed (no padding) and use fixed 16/32-bit integers. The builds check it:
the size of each ProBoard 2.x record (at the end of `src/pb2/pb_lib.hpp`) and
of each Squish structure (`tests/layout_sizes_sq.c`).

* File and directory names are matched without regard to case, as on DOS
  and Windows (`USERS.PB` is found even if the file is called `users.pb`).
* DOS-style paths with backslashes are accepted and converted.
* DOS file-sharing modes are emulated with advisory locks between PB-X
  processes.

## PEX files

See `docs/PEX-HOST.md` for how PB-X will run 16-bit PEX files with a
built-in x86 emulator.
