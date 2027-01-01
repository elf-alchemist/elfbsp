# ELFBSP CMake Script
cmake_minimum_required(VERSION 3.28)

list(PREPEND CMAKE_MODULE_PATH ${CMAKE_SOURCE_DIR}/cmake)

project(elfbsp
        VERSION "1.3.1"
        LANGUAGES CXX C
        HOMEPAGE_URL "https://elf-alchemist.github.io/elfbsp"
        # SPDX_LICENSE "GPL-2.0+" doesn't work?
        DESCRIPTION "Modern BSP tree builder for idTech1 games and source ports.")

set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)

# Set a default build type if none was specified
set(default_build_type "RelWithDebInfo")
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  message(STATUS "Setting build type to '${default_build_type}' as none was specified.")
  set(CMAKE_BUILD_TYPE "${default_build_type}" CACHE STRING "Choose the type of build." FORCE)
  # Set the possible values of build type for cmake-gui
  set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS "Debug" "Release" "MinSizeRel" "RelWithDebInfo")
endif()

option(ENABLE_WERROR "Treat warnings as errors" OFF)
option(ENABLE_ASAN "Enable ASan" OFF)
option(ENABLE_UBSAN "Enable UBSan" OFF)
option(ENABLE_TSAN "Enable TSan" OFF)
option(ENABLE_HARDENING "Enable hardening flags" OFF)
option(ENABLE_LTO "Enable link time Optimization" OFF)
option(ENABLE_STATIC "Enable static builds" OFF)

# Grabs the git hash and branch a few different ways.
include(GetGitBranch)
include(GetGitRevisionDescription)
include(GetGitRevisionNumber)
get_git_head_revision(HEAD GIT_HASH)
git_describe(GIT_DESCRIBE --all --long --abbrev=8)
git_rev_count(HEAD GIT_REV_COUNT)
git_branch(HEAD GIT_BRANCH)
string(REGEX REPLACE "^(heads\/|tags\/)(.+)(-0-g)([0-9a-f]+)" "\\4" GIT_SHORT_HASH "${GIT_DESCRIBE}")

# Setup Zlib-ng
set(BUILD_TESTING OFF)
set(BUILD_SHARED_LIBS OFF)

if(ENABLE_STATIC)
  set(FETCHCONTENT_TRY_FIND_PACKAGE_MODE NEVER)
endif()

include(FetchContent)

FetchContent_Declare(
  zlib-ng
  SOURCE_DIR "${CMAKE_SOURCE_DIR}/library/zlib-ng"
  SYSTEM
  EXCLUDE_FROM_ALL
  FIND_PACKAGE_ARGS CONFIG
)
FetchContent_MakeAvailable(zlib-ng)

add_subdirectory(library/scanner SYSTEM)

add_library(md5 STATIC)
target_include_directories(md5 PUBLIC library/md5)
target_sources(md5
  PRIVATE
    library/md5/md5.c
  PUBLIC FILE_SET HEADERS FILES
    library/md5/md5.h
)

add_executable(${PROJECT_NAME})
target_include_directories(${PROJECT_NAME} PRIVATE src)
target_sources(${PROJECT_NAME}
  PRIVATE
    src/blockmap.cpp
    src/bsp.cpp
    src/dlight.cpp
    src/info.cpp
    src/level.cpp
    src/local.cpp
    src/main.cpp
    src/math.cpp
    src/misc.cpp
    src/node.cpp
    src/polyobj.cpp
    src/pvs.cpp
    src/reject.cpp
    src/thread.cpp
    src/udmf.cpp
    src/vis.cpp
    src/wad.cpp
)

string(TOUPPER "${PROJECT_NAME}" PROJECT_TITLE)
string(TIMESTAMP PROJECT_DATE "%Y-%m-%d %H:%M:%S UTC" UTC)

set(PROJECT_GENERIC_NAME "idTech1 BSP node builder")
set(PROJECT_CREATOR "elf-alchemist")
set(PROJECT_COPYRIGHT "Copyright \(C\) 1994-2026 - Guilherme Miranda, et al")
set(PROJECT_LICENSE "GNU General Public License, version 2")
set(PROJECT_SPDX_LICENSE "GPL-2.0+")

set(PROJECT_URL "https://github.com/elf-alchemist/elfbsp")
set(PROJECT_WIKI "${PROJECT_URL}/wiki")
set(PROJECT_ISSUES "${PROJECT_URL}/issues")

set(PROJECT_DEVELOPER_IDENTIFIER "io.github.elf-alchemist")
set(PROJECT_IDENTIFIER "${PROJECT_DEVELOPER_IDENTIFIER}.elfbsp")

set(PROJECT_VERSION_RC "${PROJECT_VERSION_MAJOR},${PROJECT_VERSION_MINOR},${PROJECT_VERSION_PATCH},0")
set(PROJECT_ICO "${PROJECT_IDENTIFIER}.windows.ico")
set(PROJECT_SUMMARY "${PROJECT_DESCRIPTION} Based on Andrew Apted's AJBSP, with even more features.")

set(PROJECT_DESKTOP "${PROJECT_IDENTIFIER}.desktop")
set(PROJECT_INFO_PLIST "${PROJECT_IDENTIFIER}.Info.plist")
set(PROJECT_MANIFEST "${PROJECT_IDENTIFIER}.manifest.xml")
set(PROJECT_METAINFO "${PROJECT_IDENTIFIER}.metainfo.xml")
set(PROJECT_RESOURCE_RC "${PROJECT_IDENTIFIER}.version.rc")

set(MACOSX_BUNDLE_EXECUTABLE_NAME "${PROJECT_NAME}")
set(MACOSX_BUNDLE_INFO_STRING "${PROJECT_COPYRIGHT}")
set(MACOSX_BUNDLE_ICON_FILE "${PROJECT_IDENTIFIER}.macosx") # the *.icns extension is implied
set(MACOSX_BUNDLE_GUI_IDENTIFIER "${PROJECT_IDENTIFIER}")
set(MACOSX_BUNDLE_LONG_VERSION_STRING "${PROJECT_VERSION}")
set(MACOSX_BUNDLE_BUNDLE_NAME "${PROJECT_NAME}")
set(MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}")
set(MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}")
set(MACOSX_BUNDLE_COPYRIGHT "${PROJECT_COPYRIGHT}")

if(WIN32)
  configure_file("res/${PROJECT_MANIFEST}.in" "${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_MANIFEST}" @ONLY)
  configure_file("res/${PROJECT_RESOURCE_RC}.in" "${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_RESOURCE_RC}" @ONLY)
  target_sources(${PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_MANIFEST}" "${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_RESOURCE_RC}")
elseif(APPLE)
  configure_file("res/${PROJECT_INFO_PLIST}.in" "${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_INFO_PLIST}" @ONLY)
  set_target_properties(${PROJECT_NAME} PROPERTIES
    MACOSX_BUNDLE FALSE # TODO: GUI
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_INFO_PLIST}"
  )
elseif(UNIX)
  configure_file("res/${PROJECT_DESKTOP}.in" "${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_DESKTOP}"  @ONLY)
  configure_file("res/${PROJECT_METAINFO}.in" "${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_METAINFO}" @ONLY)
endif()

configure_file("elfbsp.cfg.in" "elfbsp.cfg" @ONLY)

target_compile_definitions(${PROJECT_NAME} PRIVATE
  # These are required for SDL
  PROJECT_NAME="${PROJECT_TITLE}"
  PROJECT_VERSION="${PROJECT_VERSION}"
  PROJECT_IDENTIFIER="${PROJECT_IDENTIFIER}"
  PROJECT_CREATOR="${PROJECT_CREATOR}"
  PROJECT_COPYRIGHT="${PROJECT_COPYRIGHT}"
  PROJECT_URL="${PROJECT_URL}"
  PROJECT_TYPE="application"
  # These are extras
  PROJECT_STRING="${PROJECT_TITLE} ${PROJECT_VERSION}"
  PROJECT_DATE="${PROJECT_DATE}"
  PROJECT_SPDX_LICENSE="${PROJECT_SPDX_LICENSE}"
  # Build stuff
  GIT_BRANCH="${GIT_BRANCH}"
  GIT_HASH="${GIT_HASH}"
  GIT_REV_COUNT="${GIT_REV_COUNT}"
  GIT_SHORT_HASH="${GIT_SHORT_HASH}"
)

if(WIN32)
  target_compile_definitions(${PROJECT_NAME} PRIVATE
    # Make windows.h less annoying
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    NODRAWTEXT
  )
endif()

set_target_properties(${PROJECT_NAME} PROPERTIES
  CXX_STANDARD 23
  CXX_STANDARD_REQUIRED ON
  CXX_EXTENSIONS ON
)

include(CheckedFlags)

_checked_add_config_compile_option("Release;RelWithDebInfo" -O3)
_checked_add_config_compile_option("Release;RelWithDebInfo" -ffunction-sections)
_checked_add_config_compile_option("Release;RelWithDebInfo" -fdata-sections)
_checked_add_config_link_option("Release;RelWithDebInfo" LINKER:--gc-sections)

if(ENABLE_STATIC AND NOT APPLE)
  target_link_options(${PROJECT_NAME} PRIVATE -static)
endif()

_checked_add_compile_option(-Wextra)
_checked_add_compile_option(-Wshadow)
_checked_add_compile_option(-Wconversion)
_checked_add_compile_option(-Wsign-conversion)
_checked_add_compile_option(-Wno-unused-parameter)

_checked_add_compile_option(-fno-rtti)
_checked_add_compile_option(-Wold-style-cast)

# The reject builder uses standard C++ threads, which some platforms need a flag for.
find_package(Threads REQUIRED)

target_link_libraries(${PROJECT_NAME} PRIVATE
  md5
  scanner
  zlib-ng::zlib
  Threads::Threads
)

# Actually apply the collected COMMON_COMPILE_OPTIONS / COMMON_LINK_OPTIONS.
# Must come after every _checked_add_* call and after the targets exist.
target_settings(${PROJECT_NAME} scanner md5)
target_errors(${PROJECT_NAME})

if(ENABLE_LTO)
  include(CheckIPOSupported)
  check_ipo_supported(RESULT ipo_supported OUTPUT ipo_error)
  if(ipo_supported)
    set_property(TARGET ${PROJECT_NAME} PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
  else()
    message(WARNING "LTO not supported: ${ipo_error}")
  endif()
endif()

target_include_directories(${PROJECT_NAME} PRIVATE ${CMAKE_BINARY_DIR})

set(CPACK_GENERATOR ZIP)
if(WIN32)
  install(FILES LICENSE.txt DESTINATION .)
  install(FILES "${CMAKE_CURRENT_BINARY_DIR}/elfbsp.cfg" DESTINATION .)
  install(FILES docs/changelog.md DESTINATION .)
  install(FILES docs/command_line.md DESTINATION .)
  install(FILES docs/special_effects.md DESTINATION .)
  install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION .)
else()
  include(GNUInstallDirs)
  install(FILES LICENSE.txt DESTINATION "${CMAKE_INSTALL_DOCDIR}")
  install(FILES "${CMAKE_CURRENT_BINARY_DIR}/elfbsp.cfg" DESTINATION "${CMAKE_INSTALL_DOCDIR}")
  install(FILES docs/changelog.md DESTINATION "${CMAKE_INSTALL_DOCDIR}")
  install(FILES docs/command_line.md DESTINATION "${CMAKE_INSTALL_DOCDIR}")
  install(FILES docs/special_effects.md DESTINATION "${CMAKE_INSTALL_DOCDIR}")
  # if(NOT APPLE)
  #   install(FILES "${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_DESKTOP}" DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
  #   install(FILES "${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_METAINFO}" DESTINATION "${CMAKE_INSTALL_DATADIR}/metainfo")
  # endif()
  install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()

set(CPACK_PACKAGE_NAME "elfbsp")
set(CPACK_PACKAGE_VENDOR "elfbsp")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}" CACHE STRING "Package version")

string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" _cpack_arch)

if(_cpack_arch MATCHES "^(amd64|x64|x86_64)$")
  set(_cpack_arch x86_64)
elseif(_cpack_arch MATCHES "^(arm64|aarch64)$")
  set(_cpack_arch arm64)
elseif(_cpack_arch MATCHES "^(i[3-6]86|x86)$")
  set(_cpack_arch x86)
else()
  message(WARNING "Unknown architecture: ${CMAKE_SYSTEM_PROCESSOR}")
endif()

if(WIN32)
  set(_cpack_os "windows")
elseif(APPLE)
  set(_cpack_os "macos")
elseif(LINUX)
  set(_cpack_os "linux")
else()
  string(TOLOWER "${CMAKE_SYSTEM_NAME}" _cpack_os)
  message(WARNING "Unknown OS: ${CMAKE_SYSTEM_NAME}")
endif()

set(CPACK_SYSTEM_NAME "${_cpack_os}_${_cpack_arch}")

set(CPACK_PACKAGE_FILE_NAME "${CPACK_PACKAGE_NAME}_${CPACK_PACKAGE_VERSION}_${CPACK_SYSTEM_NAME}")

include(CPack)
