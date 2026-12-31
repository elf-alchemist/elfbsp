//------------------------------------------------------------------------------
//
//  ELFBSP
//
//------------------------------------------------------------------------------
//
//  Copyright 2025-2026 Guilherme Miranda
//  Copyright 2001-2022 Andrew Apted
//  Copyright 1994-1998 Colin Reed
//  Copyright 1997-1998 Lee Killough
//
//  This program is free software; you can redistribute it and/or
//  modify it under the terms of the GNU General Public License
//  as published by the Free Software Foundation; either version 2
//  of the License, or (at your option) any later version.
//
//  This program is distributed in the hope that it will be useful,
//  but WITHOUT ANY WARRANTY; without even the implied warranty of
//  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//  GNU General Public License for more details.
//
//------------------------------------------------------------------------------

#include "core.hpp"
#include "dlight.hpp"
#include "info.hpp"
#include "local.hpp"
#include "wad.hpp"

#include <cstring>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

static bool opt_help = false;
static bool opt_version = false;

static std::string_view opt_output;

static std::vector<std::string> wad_list;

static size_t total_failed_files = 0;
static size_t total_empty_files = 0;
static size_t total_built_maps = 0;
static size_t total_failed_maps = 0;
static size_t total_empty_maps = 0;

struct map_range_t
{
  std::string low;
  std::string high;
};

static std::vector<map_range_t> map_list;

BuildInfo config;
ConfigDLight dlight;

//------------------------------------------------------------------------

//------------------------------------------------------------------------
// FILE MANAGEMENT
//------------------------------------------------------------------------

static bool FileExists(std::string_view filename)
{
  return std::filesystem::exists(filename);
}

static bool CheckMapInRange(const map_range_t &range, std::string_view name)
{
  if (name.size() != range.low.size())
  {
    return false;
  }

  if (name < range.low)
  {
    return false;
  }

  if (name > range.high)
  {
    return false;
  }

  return true;
}

static bool CheckMapInMapList(std::string_view name)
{
  // when --map is not used, allow everything
  if (map_list.empty())
  {
    return true;
  }

  return std::ranges::any_of(map_list, [&](const auto &map) { return CheckMapInRange(map, name); });
}

static void VisitFile(std::string_view filename)
{
  const auto mark = Benchmarker(__func__);
  auto in_file = std::string(filename);
  auto out_file = std::string();

  // handle the -o option
  // by this point, we are guaranteed to have an opt_output that is different than wad_list[0]
  bool is_same_file = false;
  if (opt_output.empty())
  {
    is_same_file = true;
    out_file = in_file + ".x";
  }
  else
  {
    is_same_file = false;
    out_file = opt_output;
  }

  if (config.analysis_bsp) AnalysisSetup_BSP(in_file);
  if (config.analysis_blockmap) AnalysisSetup_Blockmap(in_file);

  PrintLine(Log::NORMAL, "[{}] Building {}", __func__, in_file.c_str());
  {
    config.total_warnings = 0;
    auto wad = WadIO(in_file, out_file);
    size_t current = 0;
    const size_t max = wad.NumLumps();

    size_t levels_visited = 0;
    size_t levels_failed = 0;

    while (current < max)
    {
      if (wad.IsLevel(current) && CheckMapInMapList(wad.LumpName(current)))
      {
        auto level = Level(wad, current);

        levels_visited += 1;
        const auto result = BuildLevel(wad, level, in_file);

        // handle a failed map (due to lump overflow)
        switch (result)
        {
        case BuildResult::Overflow:
          levels_failed += 1;
          break;
        case BuildResult::Ok:
          total_built_maps += 1;
          break;
        case BuildResult::Empty:
          total_empty_maps += 1;
          break;
        }

        current = wad.LevelLastLump(current) + 1;

        // Skip GlBsp lumps
        if (wad.LumpName(current) == wad.GlBspHeaderName(level.lumps.label))
        {
          current = wad.GlBspLastLump(current) + 1;
        }

        // Skip DLight lumps
        if (wad.LumpName(current) == wad.DLightHeaderName(level.lumps.label))
        {
          current = wad.DLightLastLump(current) + 1;
        }
      }
      else
      {
        wad.CopyLump(current);
        current++;
      }
    }

    wad.WriteDirectory();

    if (levels_visited == 0)
    {
      PrintLine(Log::NORMAL, "[{}] No matching levels found", __func__);
      total_empty_files += 1;
    }

    total_failed_maps += levels_failed;

    if (levels_failed > 0)
    {
      PrintLine(Log::WARN, "[{}] Failed maps: {} (out of {})", __func__, levels_failed, levels_visited);

      // allow building other files
      total_failed_files += 1;
    }

    PrintLine(Log::WARN, "[{}] Serious warnings: {}", __func__, config.total_warnings);
  }

  if (is_same_file)
  {
    remove(in_file.c_str());
    if (rename(out_file.c_str(), in_file.c_str()))
    {
      throw RuntimeException("Failed to rename output file ({}) to input file ({})", out_file, in_file);
    }
  }
}

// ----- user information -----------------------------

static bool ValidateMapName(char *name)
{
  if (strlen(name) < 2 || strlen(name) > 8)
  {
    return false;
  }

  if (!isalpha(name[0]))
  {
    return false;
  }

  for (const char *p = name; *p; p++)
  {
    if (!(isalnum(*p) || *p == '_'))
    {
      return false;
    }
  }

  // Ok, convert to upper case
  for (char *s = name; *s; s++)
  {
    *s = static_cast<char>(toupper(*s));
  }

  return true;
}

static void ParseMapRange(char *tok)
{
  char *low = tok;
  char *high = tok;

  // look for '-' separator
  char *p = strchr(tok, '-');

  if (p)
  {
    *p++ = 0;

    high = p;
  }

  if (!ValidateMapName(low))
  {
    throw RuntimeException("illegal map name: '{}'", low);
  }

  if (!ValidateMapName(high))
  {
    throw RuntimeException("illegal map name: '{}'", high);
  }

  if (strlen(low) < strlen(high))
  {
    throw RuntimeException("bad map range ({} shorter than {})", low, high);
  }

  if (strlen(low) > strlen(high))
  {
    throw RuntimeException("bad map range ({} longer than {})", low, high);
  }

  if (low[0] != high[0])
  {
    throw RuntimeException("bad map range ({} and {} start with different letters)", low, high);
  }

  if (strcmp(low, high) > 0)
  {
    throw RuntimeException("bad map range (wrong order, {} > {})", low, high);
  }

  // Ok

  map_range_t range;

  range.low = low;
  range.high = high;

  map_list.push_back(range);
}

static void ParseMapList(const char *arg)
{
  while (*arg != 0)
  {
    if (*arg == ',')
    {
      throw RuntimeException("bad map list (empty element)");
    }

    // copy characters up to next comma / end
    char buffer[64];
    size_t len = 0;

    while (!(*arg == 0 || *arg == ','))
    {
      if (len > sizeof(buffer) - 4)
      {
        throw RuntimeException("bad map list (very long element)");
      }

      buffer[len++] = *arg++;
    }

    buffer[len] = 0;

    ParseMapRange(buffer);

    if (*arg == ',')
    {
      arg++;
    }
  }
}

static void ParseShortArgument(const char *arg)
{
  // skip the leading '-'
  arg++;

  while (*arg)
  {
    char c = *arg++;
    int32_t val = 0;

    switch (c)
    {
    case 'h':
      opt_help = true;
      continue;
    case 'v':
      config.verbose = true;
      continue;
    case 'f':
      config.fast = true;
      continue;

    case 'm':
    case 'o':
    case 't':
      throw RuntimeException("cannot use option '-{}' like that", c);
      return;

    case 'c':
      if (*arg == 0 || !isdigit(*arg))
      {
        throw RuntimeException("missing value for '-c' option");
      }

      // we only accept one or two digits here
      val = *arg - '0';
      arg++;

      if (*arg && isdigit(*arg))
      {
        val = (val * 10) + (*arg - '0');
        arg++;
      }

      if (val < SPLIT_COST_MIN || val > SPLIT_COST_MAX)
      {
        throw RuntimeException("illegal value for '-c' option");
      }

      config.split_cost = val;
      continue;

    default:
      if (isprint(c) && !isspace(c))
      {
        throw RuntimeException("unknown short option: '-{}'", c);
      }
      else
      {
        throw RuntimeException("illegal short option (ascii code {})", static_cast<unsigned char>(c));
      }
      return;
    }
  }
}

static bool ProcessDebugParam(std::string_view param, uint32_t &debug)
{
  if (param == "--debug-blockmap")
  {
    debug |= DEBUG_BLOCKMAP;
  }
  else if (param == "--debug-reject")
  {
    debug |= DEBUG_REJECT;
  }
  else if (param == "--debug-load")
  {
    debug |= DEBUG_LOAD;
  }
  else if (param == "--debug-bsp")
  {
    debug |= DEBUG_BSP;
  }
  else if (param == "--debug-walltips")
  {
    debug |= DEBUG_WALLTIPS;
  }
  else if (param == "--debug-polyobj")
  {
    debug |= DEBUG_POLYOBJ;
  }
  else if (param == "--debug-overlaps")
  {
    debug |= DEBUG_OVERLAPS;
  }
  else if (param == "--debug-picknode")
  {
    debug |= DEBUG_PICKNODE;
  }
  else if (param == "--debug-split")
  {
    debug |= DEBUG_SPLIT;
  }
  else if (param == "--debug-cutlist")
  {
    debug |= DEBUG_CUTLIST;
  }
  else if (param == "--debug-builder")
  {
    debug |= DEBUG_BUILDER;
  }
  else if (param == "--debug-sorter")
  {
    debug |= DEBUG_SORTER;
  }
  else if (param == "--debug-subsec")
  {
    debug |= DEBUG_SUBSEC;
  }
  else if (param == "--debug-wad")
  {
    debug |= DEBUG_WAD;
  }
  else if (param == "--debug-pvs")
  {
    debug |= DEBUG_PVS;
  }
  else if (param == "--debug-dlight")
  {
    debug |= DEBUG_DLIGHT;
  }

  return debug != 0;
}

static int32_t ParseLongArgument(std::string name, const int32_t argc, const char *argv[])
{
  int32_t used = 0;

  if (name == "--help")
  {
    opt_help = true;
  }
  else if (name == "--version")
  {
    opt_version = true;
  }
  else if (name == "--analysis-bsp")
  {
    config.analysis_bsp = true;
  }
  else if (name == "--analysis-bmap")
  {
    config.analysis_blockmap = true;
  }
  else if (name == "--verbose")
  {
    config.verbose = true;
  }
  else if (name == "--fast")
  {
    config.fast = true;
  }
  else if (name == "--no-effects")
  {
    config.effects = false;
  }
  else if (name == "--compress")
  {
    config.compress = true;
  }
  else if (name == "--skip-bsp")
  {
    config.skip_bsp = true;
  }
  else if (name == "--skip-bmap")
  {
    config.skip_bmap = true;
  }
  else if (name == "--skip-reject")
  {
    config.skip_rej = true;
  }
  else if (name == "--bmap-zero")
  {
    config.include_bmap_zero = false;
  }
  else if (name == "--map" || name == "--maps")
  {
    if (argc < 1 || argv[0][0] == '-')
    {
      throw RuntimeException("missing value for '--map' option");
    }

    ParseMapList(argv[0]);

    used = 1;
  }
  else if (name == "--assumed-map-format")
  {
    if (argc < 1 || !isdigit(argv[0][0]))
    {
      throw RuntimeException("missing value for '--assumed-map-format' option");
    }

    const auto val = std::stoi(argv[0]);

    if (val < 0 || val > 2)
    {
      throw RuntimeException("illegal value for '--assumed-map-format' option");
    }

    if (val == 2)
    {
      config.assumed_map_format = MapFormat::PSX_FinalDoom;
    }
    else if (val == 1)
    {
      config.assumed_map_format = MapFormat::PSX_Doom;
    }
    else
    {
      config.assumed_map_format = MapFormat::Doom;
    }

    used = 1;
  }
  else if (name == "--type")
  {
    if (argc < 1 || !isdigit(argv[0][0]))
    {
      throw RuntimeException("missing value for '--type' option");
    }

    const auto val = static_cast<BspFormat>(std::stoi(argv[0]));

    if (val < BspFormat::MIN || val > BspFormat::MAX)
    {
      throw RuntimeException("illegal value for '--type' option");
    }

    config.bsp_format = val;
    used = 1;
  }
  else if (name == "--glbsp-type")
  {
    if (argc < 1 || !isdigit(argv[0][0]))
    {
      throw RuntimeException("missing value for '--glbsp-type' option");
    }

    const auto val = static_cast<GlBspFormat>(std::stoi(argv[0]));

    if (val < GlBspFormat::MIN || val > GlBspFormat::MAX)
    {
      throw RuntimeException("illegal value for '--glbsp-type' option");
    }

    config.glbsp_format = val;
    used = 1;
  }
  else if (name == "--bmap")
  {
    if (argc < 1 || !isdigit(argv[0][0]))
    {
      throw RuntimeException("missing value for '--bmap' option");
    }

    const auto val = static_cast<BlockMapFormat>(std::stoi(argv[0]));

    if (val < BlockMapFormat::MIN || val > BlockMapFormat::MAX)
    {
      throw RuntimeException("illegal value for '--bmap' option");
    }

    config.bmap_format = val;
    used = 1;
  }
  else if (name == "--cost")
  {
    if (argc < 1 || !isdigit(argv[0][0]))
    {
      throw RuntimeException("missing value for '--cost' option");
    }

    const int32_t val = std::stoi(argv[0]);

    if (val < SPLIT_COST_MIN || val > SPLIT_COST_MAX)
    {
      throw RuntimeException("illegal value for '--cost' option");
    }

    config.split_cost = val;
    used = 1;
  }
  else if (name == "--polyobj")
  {
    config.po.anchor = Hexen_PolyObj_Anchor;
    config.po.spawn = Hexen_PolyObj_Spawn;
    config.po.spawn_crush = Hexen_PolyObj_SpawnCrush;
    config.po.spawn_hurt = Hexen_PolyObj_SpawnHurt;
  }
  else if (name == "--output")
  {
    // this option is *only* for compatibility

    if (argc < 1 || argv[0][0] == '-')
    {
      throw RuntimeException("missing value for '--output' option");
    }

    if (!opt_output.empty())
    {
      throw RuntimeException("cannot use '--output' option twice");
    }

    opt_output = argv[0];
    used = 1;
  }
  else if (name == "--dlight")
  {
    if (argc < 1 || argv[0][0] == '-')
    {
      throw RuntimeException("missing value for '--output' option");
    }

    if (!opt_output.empty())
    {
      throw RuntimeException("cannot use '--output' option twice");
    }

    dlight.Parse(std::string(argv[0]));
    used = 1;
  }
  else if (name.starts_with("--debug-"))
  {
    if (!ProcessDebugParam(name, config.debug))
    {
      throw RuntimeException("unknown debug parameter '{}'", name);
    }
  }
  else
  {
    throw RuntimeException("unknown long option: '{}'", name);
  }

  return used;
}

void ParseCommandLine(int32_t argc, const char *argv[])
{
  // skip program name
  argc--;
  argv++;

  bool rest_are_files = false;

  while (argc > 0)
  {
    std::string arg = *argv++;
    argc--;

    if constexpr (MACOS)
    {
      // ignore Mac OS X garbage
      if (strncmp(arg.data(), "-psn_", 5) == 0)
      {
        continue;
      }
    }

    if (arg.empty())
    {
      continue;
    }

    // a normal filename?
    if (arg[0] != '-' || rest_are_files)
    {
      wad_list.push_back(arg);
      continue;
    }

    if (arg == "-")
    {
      throw RuntimeException("illegal option '-'");
    }

    if (arg == "--")
    {
      rest_are_files = true;
      continue;
    }

    // handle short args which are isolate and require a value
    if (arg == "-t")
    {
      arg = "--type";
    }
    if (arg == "-c")
    {
      arg = "--cost";
    }
    if (arg == "-m")
    {
      arg = "--map";
    }
    if (arg == "-o")
    {
      arg = "--output";
    }

    if (arg[1] != '-')
    {
      ParseShortArgument(arg.c_str());
      continue;
    }

    const int32_t count = ParseLongArgument(arg, argc, argv);

    if (count > 0)
    {
      argc -= count;
      argv += count;
    }
  }
}

int32_t main(const int32_t argc, const char *argv[])
{
  try
  {

    ParseCommandLine(argc, argv);

    if (opt_version)
    {
      PrintLine(Log::NORMAL, VERSION_INFO);
      return 0;
    }

    if (opt_help || argc <= 1)
    {
      PrintLine(Log::NORMAL, PRINT_HELP);
      return 0;
    }

    const size_t total_files = wad_list.size();

    if (total_files == 0)
    {
      throw RuntimeException("no files to process");
      return 0;
    }

    if (!opt_output.empty())
    {
      if (total_files > 1)
      {
        throw RuntimeException("cannot use multiple input files with --output");
      }

      if (wad_list[0] == opt_output)
      {
        throw RuntimeException("input and output files are the same");
      }
    }

    // validate all filenames before processing any of them
    for (const auto &filename : wad_list)
    {
      if (!FileExists(filename))
      {
        throw RuntimeException("no such file: {}", filename);
      }
    }

    for (const auto &wad : wad_list)
    {
      VisitFile(wad);
    }

    if (total_empty_maps > 0)
    {
      PrintLine(Log::NORMAL, "EMPTY maps skpped: {}", total_empty_maps);
    }

    if (total_failed_files > 0)
    {
      PrintLine(Log::NORMAL, "FAILURES occurred on {} map{} in {} file{}.", total_failed_maps,
                total_failed_maps == 1 ? "" : "s", total_failed_files, total_failed_files == 1 ? "" : "s");

      if (!config.verbose)
      {
        PrintLine(Log::NORMAL, "Rerun with --verbose to see more details.");
      }

      return 2;
    }
    else if (total_built_maps == 0)
    {
      PrintLine(Log::NORMAL, "NOTHING was built!");

      return 1;
    }
    else if (total_empty_files == 0)
    {
      PrintLine(Log::NORMAL, "Ok, built all files.");
    }
    else
    {
      size_t built = total_files - total_empty_files;

      PrintLine(Log::NORMAL, "Ok, built {} file{}, {} file{} empty.", built, (built == 1 ? "" : "s"), total_empty_files,
                (total_empty_files == 1 ? " was" : "s were"));
    }
  }
  catch (const std::exception &e)
  {
    PrintLine(Log::WARN, "{}", e.what());
    return 1;
  }
  catch (...)
  {
    PrintLine(Log::WARN, "Failed with unknown exception");
    return 1;
  }

  // that's all folks!
  return 0;
}
