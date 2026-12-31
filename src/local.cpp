//------------------------------------------------------------------------------
//
//  ELFBSP
//
//------------------------------------------------------------------------------
//
//  Copyright 2025-2026 Guilherme Miranda
//  Copyright 2000-2018 Andrew Apted, et al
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

#include <algorithm>
#include <charconv>

#include "core.hpp"
#include "dlight.hpp"
#include "local.hpp"

static bool ValidateLumpASCII(const char *lumpname)
{
  for (size_t index = 0; index < 8; index++)
  {
    const char c = lumpname[index];

    // Is it a control character? Or is it a DEL-or-beyond?
    // Then it cannot be an actual ASCII lump string
    if ((c > '\0' && c < ' ') || c >= 127 || c < '\0')
    {
      return false;
    }

    if (c == '\0') break;
  }

  return true;
}

static bool CorruptedRead_Doom(WadIO &io, const Level &level)
{
  const auto sec = io.ReadLump<MapSectorDoom>(level.lumps.sectors);
  const auto side = io.ReadLump<MapSidedefDoom>(level.lumps.sidedefs);

  auto failure = false;

  failure |= std::ranges::any_of(sec, [&](const auto &s)
  {
    return (not ValidateLumpASCII(s.ceil_tex)       //
            or not ValidateLumpASCII(s.floor_tex)); //
  });

  failure |= std::ranges::any_of(side, [&](const auto &s)
  {
    return (s.sector > sec.size() and s.sector < NO_INDEX_INT16) //
           or not ValidateLumpASCII(s.upper_tex)                 //
           or not ValidateLumpASCII(s.lower_tex)                 //
           or not ValidateLumpASCII(s.mid_tex);                  //
  });

  return failure;
}

static bool CorruptedRead_PSXDoom(WadIO &io, const Level &level)
{
  const auto sec = io.ReadLump<MapSectorPSXDoom>(level.lumps.sectors);
  const auto side = io.ReadLump<MapSidedefDoom>(level.lumps.sidedefs);

  auto failure = false;

  failure |= std::ranges::any_of(sec, [&](const auto &s)
  {
    return (not ValidateLumpASCII(s.ceil_tex)       //
            or not ValidateLumpASCII(s.floor_tex)); //
  });

  failure |= std::ranges::any_of(side, [&](const auto &s)
  {
    return (s.sector > sec.size() and s.sector < NO_INDEX_INT16) //
           or not ValidateLumpASCII(s.upper_tex)                 //
           or not ValidateLumpASCII(s.lower_tex)                 //
           or not ValidateLumpASCII(s.mid_tex);                  //
  });

  return failure;
}

static bool CorruptedRead_PSXFinalDoom(WadIO &io, const Level &level)
{
  const auto sec = io.ReadLump<MapSectorPSXFinalDoom>(level.lumps.sectors);
  const auto side = io.ReadLump<MapSidedefPSXFinalDoom>(level.lumps.sidedefs);

  auto failure = false;

  failure |= std::ranges::any_of(side, [&](const auto &s)
  {
    return (s.sector > sec.size() and s.sector < NO_INDEX_INT16); //
  });

  return failure;
}

static MapFormat LevelFormat(WadIO &io, const Level &level)
{
  const auto &ml = level.lumps;

  // UDMF maps definitionally use TEXTMAP, not present in any other format
  if (ml.HasTextMap())
  {
    return MapFormat::UDMF;
  }

  // Certain to be a binary map format, from now on
  // We already checked for base geometry lumps in WadIO::IsLevel()

  // If it has a compiled ACS bytecode lump, even if empty, it is always Hexen
  if (ml.HasBehavior())
  {
    return MapFormat::Hexen;
  }

  // If it has both compiled RGB lighting, AND line special script sequence, it is always Doom 64
  if (ml.HasLights() && ml.HasMacros())
  {
    return MapFormat::Doom64;
  }

  // Has the end user, or tool, provided a specific format as disambuigation?
  // The "I know what I'm doing" button.
  if (config.assumed_map_format != MapFormat::Invalid)
  {
    return config.assumed_map_format;
  }

  // At this point, we don't know what format it can be just from the lumps.
  // There are two tricks, check the lumps for their divisibility and run a validator
  // * Divisibility gets most of the cases, however, such a test will eventually hit edgecases where
  //   lumps of a certain size can be divisible by different values, sooner or later.
  // * If the math isn't on our side, lets run a tester to dry read the lumps and see if nothing's corrupted.
  const auto Match = [&](size_t lump, size_t struct_size) -> bool { return 0 == (io.LumpLength(lump) % struct_size); };

  const auto vertex_int = Match(ml.vertexes, sizeof(MapVertexIntegral));
  const auto vertex_frac = Match(ml.vertexes, sizeof(MapVertexFractional));

  const auto sidedef_d = Match(ml.sidedefs, sizeof(MapSidedefDoom));
  const auto sidedef_psxfd = Match(ml.sidedefs, sizeof(MapSidedefPSXFinalDoom));

  const auto sector_d = Match(ml.sectors, sizeof(MapSectorDoom));
  const auto sector_psxd = Match(ml.sectors, sizeof(MapSectorPSXDoom));
  const auto sector_psxfd = Match(ml.sectors, sizeof(MapSectorPSXFinalDoom));

  const auto matches_d = vertex_int and sidedef_d and sector_d and not ml.HasLeafs();
  const auto matches_psxd = vertex_frac and sidedef_d and sector_psxd;
  const auto matches_psxfd = vertex_frac and sidedef_psxfd and sector_psxfd;

  // Case 1: Unambiguously matches one set of the map formats.
  if (matches_d and not matches_psxd and not matches_psxfd) return MapFormat::Doom;
  if (matches_psxd and not matches_d and not matches_psxfd) return MapFormat::PSX_Doom;
  if (matches_psxfd and not matches_d and not matches_psxd) return MapFormat::PSX_FinalDoom;

  // Case 2: Vertices are a multiple of 4, but not 8, guaranteed to be vanilla Doom
  if (vertex_int and not vertex_frac) return MapFormat::Doom;

  // Case 3: Sidedef matches PSXFD, but not vanilla Doom or PSXD
  if (sidedef_psxfd and not sidedef_d) return MapFormat::PSX_FinalDoom;

  // Case 4: Matches a given sector, but not others
  if (sector_d and not sector_psxd and not sector_psxfd) return MapFormat::Doom;
  if (sector_psxd and not sector_d and not sector_psxfd) return MapFormat::PSX_Doom;
  if (sector_psxfd and not sector_d and not sector_psxd) return MapFormat::PSX_FinalDoom;

  // Case 5: When matching Doom sidedefs, but not PSXFD sidedefs
  // Then guaranteed to be either Doom or PSXD, so test sectors
  if (sidedef_d and not sidedef_psxfd)
  {
    if (sector_d and not sector_psxd) return MapFormat::Doom;
    if (sector_psxd and not sector_d) return MapFormat::PSX_Doom;
  }

  // Case 6:
  // When matching either:
  //  1) Has LEAFS
  //  2) Not matching Doom sectors
  // Then guaranteed to _NOT_ be vanilla Doom. And then matching either:
  //  1) PSXD _xor_ PSXFD sector
  //  2) Doom sidedef but not PSXFD sidedef
  if (ml.HasLeafs() or not sector_d)
  {
    if (sidedef_d and not sidedef_psxfd) return MapFormat::PSX_Doom;
    if (sector_psxd and not sector_psxfd) return MapFormat::PSX_Doom;
    if (sector_psxfd and not sector_psxd) return MapFormat::PSX_FinalDoom;
  }

  // Case 7: If already compiled with normal BSP but not LEAFS, then certainly Doom
  if (matches_d && ml.HasBSP() and not ml.HasLeafs()) return MapFormat::Doom;

  // Case 8: If nothing was proven mathematically, then dry-read
  const auto corrupt_d = CorruptedRead_Doom(io, level);
  const auto corrupt_psxd = CorruptedRead_PSXDoom(io, level);
  const auto corrupt_psxfd = CorruptedRead_PSXFinalDoom(io, level);

  if (matches_d and not corrupt_d and corrupt_psxd and corrupt_psxfd) return MapFormat::Doom;
  if (matches_psxd and not corrupt_psxd and corrupt_d and corrupt_psxfd) return MapFormat::PSX_Doom;
  if (matches_psxfd and not corrupt_psxfd and corrupt_d and corrupt_psxd) return MapFormat::PSX_FinalDoom;

  // All else fails, dont bother, but this should be basically impossible in practice
  return MapFormat::Invalid;
}

// Copyright (C) 2006-2026 Odamex Team
[[nodiscard]] static bool ReadMapNumber(std::string_view name, size_t &pos, size_t &out)
{
  const auto res = std::from_chars(name.data() + pos, name.end(), out);
  if (res.ec != std::errc()) return false;
  pos = static_cast<size_t>(res.ptr - name.data());
  return true;
}

// Copyright (C) 2006-2026 Odamex Team
[[nodiscard]] static bool ParseExMy(std::string_view name, size_t &E, size_t &M)
{
  size_t pos = 1;
  if (name.empty() or toupper(name[0]) != 'E') return false;
  if (!ReadMapNumber(name, pos, E)) return false;
  if (pos >= name.length() or toupper(name[pos]) != 'M') return false;
  pos++;
  return ReadMapNumber(name, pos, M) && pos == name.length();
}

// Copyright (C) 2006-2026 Odamex Team
[[nodiscard]] static bool ParseMAPxy(std::string_view name, size_t &M)
{
  size_t pos = 3;
  if (name.length() < pos or CToUpper(name[0]) != 'M' or CToUpper(name[1]) != 'A' or CToUpper(name[2]) != 'P') return false;
  return ReadMapNumber(name, pos, M) && pos == name.length();
}

[[nodiscard]]
static size_t LevelNum(const std::string_view name)
{
  size_t episode, map;
  if (ParseMAPxy(name, map)) return map;
  if (ParseExMy(name, episode, map)) return ((episode - 1) * 10) + map;
  return NO_INDEX;
}

Level::Level(WadIO &io, size_t i)
{
  auto &ml = this->lumps;

  ml.label = i;

  ml.textmap = io.LevelLookupLump(i, "TEXTMAP");
  ml.things = io.LevelLookupLump(i, "THINGS");
  ml.linedefs = io.LevelLookupLump(i, "LINEDEFS");
  ml.sidedefs = io.LevelLookupLump(i, "SIDEDEFS");
  ml.vertexes = io.LevelLookupLump(i, "VERTEXES");
  ml.sectors = io.LevelLookupLump(i, "SECTORS");
  ml.lights = io.LevelLookupLump(i, "LIGHTS");
  ml.znodes = io.LevelLookupLump(i, "ZNODES");
  ml.nodes = io.LevelLookupLump(i, "NODES");
  ml.ssectors = io.LevelLookupLump(i, "SSECTORS");
  ml.segs = io.LevelLookupLump(i, "SEGS");
  ml.leafs = io.LevelLookupLump(i, "LEAFS");
  ml.reject = io.LevelLookupLump(i, "REJECT");
  ml.blockmap = io.LevelLookupLump(i, "BLOCKMAP");
  ml.behavior = io.LevelLookupLump(i, "BEHAVIOR");
  ml.macros = io.LevelLookupLump(i, "MACROS");
  ml.scripts = io.LevelLookupLump(i, "SCRIPTS");

  this->map_format = LevelFormat(io, *this);
  const auto f = static_cast<size_t>(this->map_format);

  const auto map_name = io.LumpName(ml.label);
  this->level_num = LevelNum(map_name);

  io.MD5_Init();
  if (ml.HasTextMap())
  {
    io.MD5_UpdateLump(ml.textmap);
  }
  else
  {
    io.MD5_UpdateLump(ml.label);
    io.MD5_UpdateLump(ml.things);
    io.MD5_UpdateLump(ml.linedefs);
    io.MD5_UpdateLump(ml.sidedefs);
    io.MD5_UpdateLump(ml.sectors);
  }
  if (ml.HasBehavior()) io.MD5_UpdateLump(ml.behavior);
  if (ml.HasMacros()) io.MD5_UpdateLump(ml.macros);
  const char *digest = io.MD5_Finish();

  constexpr std::string_view format_names[] = {"ERROR", "Doom", "Hexen", "PSX Doom", "PSX Final Doom", "Doom64", "UDMF"};

  const MapLightInfo *mli = nullptr;

  for (const auto &_ : dlight.maps)
  {
    if (this->level_num == _.levelnum)
    {
      this->map_light_info = mli = &_;
      break;
    }
  }

  PrintLine(Log::NORMAL, "[{}] Detected: {} ({})", __func__, map_name, format_names[f]);
  PrintLine(Log::NORMAL, "[{}] MD5 Checksum: {} [Level num: {}] [Lump num: {}]", __func__, digest, this->level_num, ml.label);

  if (mli)
  {
    const auto dir_x = mli->sun_direction[0];
    const auto dir_y = mli->sun_direction[1];
    const auto dir_z = mli->sun_direction[2];
    PrintLine(Log::NORMAL, "[{}] Sun direction: ({}, {}, {})", __func__, dir_x, dir_y, dir_z);

    const auto r = static_cast<byte>(mli->sun_color[0] * 255);
    const auto g = static_cast<byte>(mli->sun_color[1] * 255);
    const auto b = static_cast<byte>(mli->sun_color[2] * 255);
    PrintLine(Log::NORMAL, "[{}] Sun color: #{:02X}{:02X}{:02X}", __func__, r, g, b);
  }
}

Vertex &Level::SafeLookupVertex(size_t num, size_t num_line) const
{
  if (num >= vertices.size())
  {
    throw RuntimeException("Illegal map-vertex number {}, on line {}, maximum is {}", num, num_line, vertices.size());
  }
  return *vertices[num];
}

Sector *Level::SafeLookupSector(size_t num, size_t num_side, size_t limit) const
{
  if (num >= limit)
  {
    return nullptr;
  }

  if (num >= sectors.size())
  {
    throw RuntimeException("Illegal sector number {}, on side {}, maximum is {}", num, num_side, sectors.size() - 1);
  }

  return sectors[num].get();
}

Sidedef *Level::SafeLookupSidedef(int32_t num) const
{
  // silently ignore illegal sidedef numbers
  const auto num_as_index = static_cast<size_t>(num);

  if (num < 0 || num_as_index >= sidedefs.size())
  {
    return nullptr;
  }

  return sidedefs[num_as_index].get();
}

/* ----- allocation routines ---------------------------- */

Vertex &Level::NewVertex()
{
  auto *V = this->vertices.emplace_back(std::make_unique<Vertex>()).get();
  V->index = this->vertices.size() - 1;
  return *V;
}

Linedef &Level::NewLinedef()
{
  auto *L = this->linedefs.emplace_back(std::make_unique<Linedef>()).get();
  L->index = this->linedefs.size() - 1;
  return *L;
}

Sidedef &Level::NewSidedef()
{
  auto *S = this->sidedefs.emplace_back(std::make_unique<Sidedef>()).get();
  S->index = this->sidedefs.size() - 1;
  return *S;
}

Sector &Level::NewSector()
{
  auto *S = this->sectors.emplace_back(std::make_unique<Sector>()).get();
  S->index = this->sectors.size() - 1;
  return *S;
}

Mobj &Level::NewThing()
{
  auto *T = this->things.emplace_back(std::make_unique<Mobj>()).get();
  T->index = this->things.size() - 1;
  return *T;
}

Segment &Level::NewSeg()
{
  return *this->segs.emplace_back(std::make_unique<Segment>());
}

Subsector &Level::NewSubsec()
{
  return *this->subsecs.emplace_back(std::make_unique<Subsector>());
}

Node &Level::NewNode()
{
  return *this->nodes.emplace_back(std::make_unique<Node>());
}

WallTip &Level::NewWallTip()
{
  return *this->walltips.emplace_back(std::make_unique<WallTip>());
}

Intersection &Level::NewIntersection()
{
  return *this->intercuts.emplace_back(std::make_unique<Intersection>());
}

/* ----- free routines ---------------------------- */

void Level::FreeVertices()
{
  this->vertices.clear();
}

void Level::FreeLinedefs()
{
  this->linedefs.clear();
}

void Level::FreeSidedefs()
{
  this->sidedefs.clear();
}

void Level::FreeSectors()
{
  this->sectors.clear();
}

void Level::FreeThings()
{
  this->things.clear();
}

void Level::FreeSegs()
{
  this->segs.clear();
}

void Level::FreeSubsecs()
{
  this->subsecs.clear();
}

void Level::FreeNodes()
{
  this->nodes.clear();
}

void Level::FreeWallTips()
{
  this->walltips.clear();
}

void Level::FreeIntersections()
{
  this->intercuts.clear();
}
