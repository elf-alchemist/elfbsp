Changes since ELFBSP 1.3.1
==========================

New features:
* Added support for both 'PSX Doom' and 'PSX Final Doom' map formats using LEAFS lump output
  * Added smart auto-detection to try and distinguish between both formats in ambiguious cases
  * Added `--assume-map-format` CLI arg, to force auto-detection into one format or another

Bugfixes:
* Fixed out-of-order LEAFS lump output writing
* Fixed BLOCKMAP builder excluding the zeroth linedef from collision detection
* Fixed BLOCKMAP builder excluding self-referencing lines from collision detection
* Fixed all exceptions being uncaught and resulting in crashes
* Fixed UDMF namespace awareness for polyobjects always selecting Hexen editor numbers
* Fixed UDMF builder only copying a list of known lumps, now copies every lump unconditionally
* Fixed UDMF reader not being aware of sectors in unfathomably large maps (>65k)
* Fixed issues with Doom 64 map format
  * Fixed incorrect endianness of seg counts in Doom 64 LEAFS lumps on big-endian systems
  * Fixed reading from the LINEDEFS lump when loading things
  * Fixed vertex coordinates losing the fractional part during WAD loading
* Removed Unix execute permission from the UDB config file
* [Linux/MacOS] Removed Windows 'exe' suffix from UDB config
* [Windows 10+] Set active code page to UTF-8 to fix Unicode filenames getting garbled
* Fixed remaining platform-specific issues with WAD loading

Build system:
* CMake minimum raised to 3.28
* C++ standard raised to C++23
* Non-static builds will use the system zlib-ng if found
* Fixed CMake build type settings not being applied when using multi-config generators
* Fixed ENABLE_LTO having no effect
* [Linux] Removed both Metainfo and Desktop files

Meta:
* [Linux/Windows] Releases for 64-bit ARM are now available
* Pull requests require passing clang-tidy checks and clang-format formatting
* Enabled many more clang-tidy checks
* Enabled Werror in CI
* Enabled Dependabot for submodule dependencies
* CI workflows use the latest version of CMake
* [Windows 10+] Use the Segment Heap for improved performance and lower memory usage
