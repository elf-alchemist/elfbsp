Changes since ELFBSP 1.3.1
==========================

Bugfixes:
* Fixed all exceptions being uncaught and resulting in crashes
* Fixed UDMF namespace awareness for polyobjects always selecting Hexen editor numbers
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

Meta:
* [Linux/Windows] Releases for 64-bit ARM are now available
* Pull requests require passing clang-tidy checks and clang-format formatting
* Enabled many more clang-tidy checks
* Enabled Werror in CI
* Enabled Dependabot for submodule dependencies
* CI workflows use the latest version of CMake
* [Windows 10+] Use the Segment Heap for improved performance and lower memory usage
