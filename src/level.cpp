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

#include "bsp.hpp"
#include "core.hpp"
#include "info.hpp"
#include "local.hpp"

#include <algorithm>
#include <cstring>
#include <vector>

bool CheckLinedefInsideBox(int xmin, int ymin, int xmax, int ymax, int x1, int y1, int x2, int y2)
{
  int count = 2;

  for (;;)
  {
    if (y1 > ymax)
    {
      if (y2 > ymax) return false;

      x1 = x1 + ((x2 - x1) * (ymax - y1) / (y2 - y1));
      y1 = ymax;

      count = 2;
      continue;
    }

    if (y1 < ymin)
    {
      if (y2 < ymin) return false;

      x1 = x1 + ((x2 - x1) * (ymin - y1) / (y2 - y1));
      y1 = ymin;

      count = 2;
      continue;
    }

    if (x1 > xmax)
    {
      if (x2 > xmax) return false;

      y1 = y1 + ((y2 - y1) * (xmax - x1) / (x2 - x1));
      x1 = xmax;

      count = 2;
      continue;
    }

    if (x1 < xmin)
    {
      if (x2 < xmin) return false;

      y1 = y1 + ((y2 - y1) * (xmin - x1) / (x2 - x1));
      x1 = xmin;

      count = 2;
      continue;
    }

    count--;

    if (count == 0)
    {
      break;
    }

    // swap end points
    using std::swap;
    swap(x1, x2);
    swap(y1, y2);
  }

  // linedef touches block
  return true;
}

//------------------------------------------------------------------------
// LEVEL : Level structure read/write functions.
//------------------------------------------------------------------------

/* ----- reading routines ------------------------------ */

static void ValidateLinedef(Linedef &line)
{
  if (line.left && line.right && line.left->sector == line.right->sector)
  {
    line.effects |= FX_SelfReferential;
  }

  if (config.effects                                  // Effects enabled ...
      && line.left                                    // ... side exists ...
      && line.left->tex_lower[0] != '-'               // ... lower texture isn't empty ...
      && StringCmp(line.left->tex_lower, "BSPNOSEG")) // ... lower texture is BSPNOSEG
  {
    line.effects |= FX_DoNotRenderBack;
  }

  if (config.effects                                   // Effects enabled ...
      && line.right                                    // ... side exists ...
      && line.right->tex_lower[0] != '-'               // ... lower texture isn't empty ...
      && StringCmp(line.right->tex_lower, "BSPNOSEG")) // ... lower texture is BSPNOSEG
  {
    line.effects |= FX_DoNotRenderFront;
  }

  const double deltax = line.start->x - line.end->x;
  const double deltay = line.start->y - line.end->y;

  // check for extremely short lines
  if ((fabs(deltax) < DIST_EPSILON) && (fabs(deltay) < DIST_EPSILON))
  {
    line.effects |= FX_ZeroLength | FX_NoBlockmap;
  }

  // check for extremely long lines
  if (hypot(deltax, deltay) >= 32000)
  {
    PrintLine(Log::WARN, "[{}] Linedef #{} is VERY long, it may cause problems", __func__, line.index);
    config.total_warnings++;
  }
}

static void ValidateSector(Level &level, Sector &sec)
{
  // TODO: make this generic
  //  need lightmap config parsing
  //  need id24 skydefs info for flatmapping
  if (StringCmp(sec.tex_ceil, "F_SKY001"))
  {
    sec.visible_to_sky = true;
  }

  // TODO: also do sunIgnoreTag
  //  need config parsing for that too

  level.high = std::max(level.high, sec.height_ceil);
  level.low = std::min(level.low, sec.height_floor);
}

static bool IsDoomEdNumAllowed(DoomEdNum doomednum)
{
  switch (doomednum)
  {
  case Hexen_PolyObj_Anchor:
  case Hexen_PolyObj_Spawn:
  case Hexen_PolyObj_SpawnCrush:
  case Hexen_PolyObj_SpawnHurt:
  case ZDoom_PolyObj_Anchor:
  case ZDoom_PolyObj_Spawn:
  case ZDoom_PolyObj_SpawnCrush:
  case ZDoom_PolyObj_SpawnHurt:
    return true;
  }

  return false;
}

static void GetVertices_Integral(WadIO &io, Level &level)
{
  const auto lump = io.ReadLump<MapVertexIntegral>(level.lumps.vertexes);

  if (HAS_BIT(config.debug, DEBUG_LOAD))
  {
    PrintLine(Log::DEBUG, "[{}] num = {}", __func__, lump.size());
  }

  for (const auto &raw : lump)
  {
    auto &v = level.NewVertex();
    v.x = ShortToFloat(GetLittleEndian(raw.x));
    v.y = ShortToFloat(GetLittleEndian(raw.y));
  }

  level.num_old_vert = level.vertices.size();
}

static void GetVertices_Fractional(WadIO &io, Level &level)
{
  const auto lump = io.ReadLump<MapVertexFractional>(level.lumps.vertexes);

  if (HAS_BIT(config.debug, DEBUG_LOAD))
  {
    PrintLine(Log::DEBUG, "[{}] num = {}", __func__, lump.size());
  }

  for (const auto &raw : lump)
  {
    auto &v = level.NewVertex();

    v.x = static_cast<double>(GetLittleEndian(raw.x)) / FRACFACTOR;
    v.y = static_cast<double>(GetLittleEndian(raw.y)) / FRACFACTOR;
  }

  level.num_old_vert = level.vertices.size();
}

static void GetSectors_Doom(WadIO &io, Level &level)
{
  const auto lump = io.ReadLump<MapSectorDoom>(level.lumps.sectors);

  if (HAS_BIT(config.debug, DEBUG_LOAD))
  {
    PrintLine(Log::DEBUG, "[{}] num = {}", __func__, lump.size());
  }

  for (const auto &raw : lump)
  {
    auto &s = level.NewSector();
    s.height_ceil = GetLittleEndian(raw.ceilh);
    s.height_floor = GetLittleEndian(raw.floorh);
    ValidateSector(level, s);
  }
}

static void GetThings_Doom(WadIO &io, Level &level)
{
  const auto lump = io.ReadLump<MapThingDoom>(level.lumps.things);

  if (HAS_BIT(config.debug, DEBUG_LOAD))
  {
    PrintLine(Log::DEBUG, "[{}] num = {}", __func__, lump.size());
  }

  for (const auto &raw : lump)
  {
    const auto doomednum = static_cast<DoomEdNum>(GetLittleEndian(raw.type));

    if (not IsDoomEdNumAllowed(doomednum)) continue;

    auto &t = level.NewThing();

    t.x = GetLittleEndian(raw.x);
    t.y = GetLittleEndian(raw.y);
    t.type = doomednum;
  }
}

static void GetSidedefs_Doom(WadIO &io, Level &level)
{
  auto lump = io.ReadLump<MapSidedefDoom>(level.lumps.sidedefs);

  if (HAS_BIT(config.debug, DEBUG_LOAD))
  {
    PrintLine(Log::DEBUG, "[{}] num = {}", __func__, lump.size());
  }

  for (auto &raw : lump)
  {
    auto &s = level.NewSidedef();

    s.offset_x = GetLittleEndian(raw.x_offset);
    s.offset_y = GetLittleEndian(raw.y_offset);
    s.sector = level.SafeLookupSector(GetLittleEndian(raw.sector), s.index, NO_INDEX_INT16);

    memcpy(s.tex_upper, raw.upper_tex, 8);
    memcpy(s.tex_lower, raw.lower_tex, 8);
    memcpy(s.tex_middle, raw.mid_tex, 8);
    CStringToUpper(s.tex_upper);
    CStringToUpper(s.tex_lower);
    CStringToUpper(s.tex_middle);
  }
}

static void GetLinedefs_Doom(WadIO &io, Level &level)
{
  const auto lump = io.ReadLump<MapLinedefDoom>(level.lumps.linedefs);

  if (HAS_BIT(config.debug, DEBUG_LOAD))
  {
    PrintLine(Log::DEBUG, "[{}] num = {}", __func__, lump.size());
  }

  for (const auto &raw : lump)
  {
    auto &l = level.NewLinedef();

    l.start = &level.SafeLookupVertex(GetLittleEndian(raw.start), l.index);
    l.end = &level.SafeLookupVertex(GetLittleEndian(raw.end), l.index);
    l.right = level.SafeLookupSidedef(GetLittleEndian(raw.right));
    l.left = level.SafeLookupSidedef(GetLittleEndian(raw.left));
    l.special = GetLittleEndian(raw.special);
    l.id = GetLittleEndian(raw.tag);

    l.start->is_used = true;
    l.end->is_used = true;

    if (HAS_BIT(GetLittleEndian(raw.flags), MLF_TWOSIDED))
    {
      l.effects |= FX_TwoSided;
    }

    ValidateLinedef(l);

    if (!config.effects) continue;

    // Line tags ( 900 <= x <=999 ) are considered "precious" and will, therefore, have a much higher seg split cost
    switch (l.id)
    {
    case Tag_DoNotSplitSegStart ... Tag_DoNotSplitSegEnd:
      l.effects |= FX_DoNotSplitSeg;
      break;
    case Tag_NoReject:
      l.effects |= FX_NoReject | FX_DoNotSplitSeg;
      break;
    case Tag_DoNotRender:
      l.effects |= FX_DoNotRenderFront | FX_DoNotRenderBack | FX_DoNotSplitSeg;
      break;
    case Tag_NoBlockmap:
      l.effects |= FX_NoBlockmap | FX_DoNotSplitSeg;
      break;
    default:
      break;
    }

    switch (l.special)
    {
    case Special_RotateRelativeDegrees:
      l.angle = FX_RotateRelativeDegrees;
      break;
    case Special_RotateAbsoluteDegrees:
      l.angle = FX_RotateAbsoluteDegrees;
      break;
    case Special_RotateRelativeBAM:
      l.angle = FX_RotateRelativeBAM;
      break;
    case Special_RotateAbsoluteBAM:
      l.angle = FX_RotateAbsoluteBAM;
      break;
    case Special_DoNotRenderSegmentBack:
      l.effects |= FX_DoNotRenderBack;
      break;
    case Special_DoNotRenderSegmentFront:
      l.effects |= FX_DoNotRenderFront;
      break;
    case Special_DoNotRenderSegmentBoth:
      l.effects |= FX_DoNotRenderFront | FX_DoNotRenderBack;
      break;
    case Special_DoNotSplitSeg:
      l.effects |= FX_DoNotSplitSeg;
      break;
    default:
      break;
    }
  }
}

static void GetThings_Hexen(WadIO &io, Level &level)
{
  const auto lump = io.ReadLump<MapThingHexen>(level.lumps.things);

  if (HAS_BIT(config.debug, DEBUG_LOAD))
  {
    PrintLine(Log::DEBUG, "[{}] num = {}", __func__, lump.size());
  }

  for (const auto &raw : lump)
  {
    const auto doomednum = static_cast<DoomEdNum>(GetLittleEndian(raw.type));

    if (not IsDoomEdNumAllowed(doomednum)) continue;

    auto &t = level.NewThing();

    t.x = GetLittleEndian(raw.x);
    t.y = GetLittleEndian(raw.y);
    t.type = doomednum;
  }
}

static void GetLinedefs_Hexen(WadIO &io, Level &level)
{
  const auto lump = io.ReadLump<MapLinedefHexen>(level.lumps.linedefs);

  if (HAS_BIT(config.debug, DEBUG_LOAD))
  {
    PrintLine(Log::DEBUG, "[{}] num = {}", __func__, lump.size());
  }

  for (const auto &raw : lump)
  {
    auto &l = level.NewLinedef();

    l.start = &level.SafeLookupVertex(GetLittleEndian(raw.start), l.index);
    l.end = &level.SafeLookupVertex(GetLittleEndian(raw.end), l.index);
    l.special = raw.special;
    l.right = level.SafeLookupSidedef(GetLittleEndian(raw.right));
    l.left = level.SafeLookupSidedef(GetLittleEndian(raw.left));

    l.start->is_used = true;
    l.end->is_used = true;

    if (HAS_BIT(GetLittleEndian(raw.flags), MLF_HEXEN_TWOSIDED))
    {
      l.effects |= FX_TwoSided;
    }

    ValidateLinedef(l);

    if (!config.effects) continue;

    if (l.special == BSP_SpecialEffects)
    {
      if (raw.args[0]) l.effects |= FX_NoBlockmap;
      if (raw.args[1]) l.effects |= FX_DoNotSplitSeg;
      if (raw.args[2]) l.effects |= FX_DoNotRenderBack;
      if (raw.args[3]) l.effects |= FX_DoNotRenderFront;
      if (raw.args[4]) l.effects |= FX_NoReject;
    }
  }
}

static void GetSectors_PSXDoom(WadIO &io, Level &level)
{
  const auto lump = io.ReadLump<MapSectorPSXDoom>(level.lumps.sectors);

  if (HAS_BIT(config.debug, DEBUG_LOAD))
  {
    PrintLine(Log::DEBUG, "[{}] num = {}", __func__, lump.size());
  }

  for (const auto &raw : lump)
  {
    auto &s = level.NewSector();
    s.height_ceil = GetLittleEndian(raw.ceilh);
    s.height_floor = GetLittleEndian(raw.floorh);
    ValidateSector(level, s);
  }
}

static void GetSectors_PSXFinalDoom(WadIO &io, Level &level)
{
  const auto lump = io.ReadLump<MapSectorPSXFinalDoom>(level.lumps.sectors);

  if (HAS_BIT(config.debug, DEBUG_LOAD))
  {
    PrintLine(Log::DEBUG, "[{}] num = {}", __func__, lump.size());
  }

  for (const auto &raw : lump)
  {
    auto &s = level.NewSector();
    s.height_ceil = GetLittleEndian(raw.ceilh);
    s.height_floor = GetLittleEndian(raw.floorh);
    ValidateSector(level, s);
  }
}

static void GetSidedefs_PSXFinalDoom(WadIO &io, Level &level)
{
  const auto lump = io.ReadLump<MapSidedefPSXFinalDoom>(level.lumps.sidedefs);

  if (HAS_BIT(config.debug, DEBUG_LOAD))
  {
    PrintLine(Log::DEBUG, "[{}] num = {}", __func__, lump.size());
  }

  for (const auto &raw : lump)
  {
    auto &s = level.NewSidedef();

    s.offset_x = GetLittleEndian(raw.x_offset);
    s.offset_y = GetLittleEndian(raw.y_offset);
    // We don't care about texture indexes here
    s.sector = level.SafeLookupSector(GetLittleEndian(raw.sector), s.index, NO_INDEX_INT16);
  }
}

static void GetSectors_Doom64(WadIO &io, Level &level)
{
  const auto lump = io.ReadLump<MapSectorDoom64>(level.lumps.sectors);

  if (HAS_BIT(config.debug, DEBUG_LOAD))
  {
    PrintLine(Log::DEBUG, "[{}] num = {}", __func__, lump.size());
  }

  for (const auto &raw : lump)
  {
    auto &s = level.NewSector();
    s.height_ceil = GetLittleEndian(raw.ceilh);
    s.height_floor = GetLittleEndian(raw.floorh);
    ValidateSector(level, s);

    if (!config.effects) continue;

    if (GetLittleEndian(raw.special) == SS_Doom64_NoReject)
    {
      s.effects = FX_Sector_NoReject;
    }
  }
}

static void GetLinedefs_Doom64(WadIO &io, Level &level)
{
  const auto lump = io.ReadLump<MapLinedefDoom64>(level.lumps.linedefs);

  if (HAS_BIT(config.debug, DEBUG_LOAD))
  {
    PrintLine(Log::DEBUG, "[{}] num = {}", __func__, lump.size());
  }

  for (const auto &raw : lump)
  {
    auto &l = level.NewLinedef();

    l.start = &level.SafeLookupVertex(GetLittleEndian(raw.start), l.index);
    l.end = &level.SafeLookupVertex(GetLittleEndian(raw.end), l.index);
    l.special = GetLittleEndian(raw.special);
    l.id = GetLittleEndian(raw.tag);
    l.right = level.SafeLookupSidedef(GetLittleEndian(raw.right));
    l.left = level.SafeLookupSidedef(GetLittleEndian(raw.left));

    l.start->is_used = true;
    l.end->is_used = true;

    const auto flags = GetLittleEndian(raw.flags);

    if (HAS_BIT(flags, MLF_DOOM64_TWOSIDED))
    {
      l.effects |= FX_TwoSided;
    }

    ValidateLinedef(l);

    if (!config.effects) continue;

    if (HAS_BIT(flags, MLF_DOOM64_NO_BLOCKMAP))
    {
      l.effects |= FX_NoBlockmap;
    }
    if (HAS_ALL(flags, MLF_DOOM64_AUTOMAP_SHOW | MLF_DOOM64_AUTOMAP_HIDE))
    {
      l.effects |= FX_NoBlockmap;
    }
  }
}

static void GetThings_Doom64(WadIO &io, Level &level)
{
  const auto lump = io.ReadLump<MapThingDoom64>(level.lumps.things);

  if (HAS_BIT(config.debug, DEBUG_LOAD))
  {
    PrintLine(Log::DEBUG, "[{}] num = {}", __func__, lump.size());
  }

  for (const auto &raw : lump)
  {
    const auto doomednum = static_cast<DoomEdNum>(GetLittleEndian(raw.type));

    if (not IsDoomEdNumAllowed(doomednum)) continue;

    auto &t = level.NewThing();

    t.x = GetLittleEndian(raw.x);
    t.y = GetLittleEndian(raw.y);
    t.type = doomednum;
  }
}

static void GetVertices_UDMF(Level &level)
{
  level.num_old_vert = level.udmf_vertex.size();
  level.vertices.reserve(level.num_old_vert);

  if (HAS_BIT(config.debug, DEBUG_LOAD))
  {
    PrintLine(Log::DEBUG, "[{}] num = {}", __func__, level.udmf_vertex.size());
  }

  for (const auto &u_vertex : level.udmf_vertex)
  {
    auto &v = level.NewVertex();
    v.x = u_vertex.x;
    v.y = u_vertex.y;
  }
}

static void GetSectors_UDMF(Level &level)
{
  level.sectors.reserve(level.udmf_sector.size());

  if (HAS_BIT(config.debug, DEBUG_LOAD))
  {
    PrintLine(Log::DEBUG, "[{}] num = {}", __func__, level.udmf_sector.size());
  }

  for (const auto &raw : level.udmf_sector)
  {
    auto &s = level.NewSector();
    s.height_ceil = GetLittleEndian(raw.heightceiling);
    s.height_floor = GetLittleEndian(raw.heightfloor);
    ValidateSector(level, s);
  }
}

static void GetSidedefs_UDMF(Level &level)
{
  level.sidedefs.reserve(level.udmf_sidedef.size());

  if (HAS_BIT(config.debug, DEBUG_LOAD))
  {
    PrintLine(Log::DEBUG, "[{}] num = {}", __func__, level.udmf_sidedef.size());
  }

  for (auto &u_sidedef : level.udmf_sidedef)
  {
    auto &s = level.NewSidedef();

    s.offset_x = u_sidedef.offsetx;
    s.offset_y = u_sidedef.offsety;
    memcpy(s.tex_upper, u_sidedef.texturetop, 8);
    memcpy(s.tex_lower, u_sidedef.texturebottom, 8);
    memcpy(s.tex_middle, u_sidedef.texturemiddle, 8);
    s.sector = level.SafeLookupSector(u_sidedef.sector_id, s.index, NO_INDEX_INT32);

    CStringToUpper(s.tex_upper);
    CStringToUpper(s.tex_lower);
    CStringToUpper(s.tex_middle);
  }
}

static void GetLinedefs_UDMF(Level &level)
{
  level.linedefs.reserve(level.udmf_linedef.size());

  if (HAS_BIT(config.debug, DEBUG_LOAD))
  {
    PrintLine(Log::DEBUG, "[{}] num = {}", __func__, level.udmf_linedef.size());
  }

  for (const auto &u_linedef : level.udmf_linedef)
  {
    auto &l = level.NewLinedef();
    l.start = &level.SafeLookupVertex(u_linedef.v1_id, l.index);
    l.end = &level.SafeLookupVertex(u_linedef.v2_id, l.index);
    l.right = level.SafeLookupSidedef(u_linedef.sidefront);
    l.left = level.SafeLookupSidedef(u_linedef.sideback);
    l.special = u_linedef.special;
    l.id = u_linedef.id;

    l.start->is_used = true;
    l.end->is_used = true;

    if (HAS_BIT(u_linedef.flags, ULF_TwoSided))
    {
      l.effects |= FX_TwoSided;
    }

    ValidateLinedef(l);
  }
}

static void GetThings_UDMF(Level &level)
{
  level.things.reserve(level.udmf_thing.size());

  if (HAS_BIT(config.debug, DEBUG_LOAD))
  {
    PrintLine(Log::DEBUG, "[{}] num = {}", __func__, level.udmf_thing.size());
  }

  for (const auto &u_thing : level.udmf_thing)
  {
    const auto doomednum = static_cast<DoomEdNum>(u_thing.type);

    if (not IsDoomEdNumAllowed(doomednum)) continue;

    auto &t = level.NewThing();
    t.x = u_thing.x;
    t.y = u_thing.y;
    t.type = doomednum;
  }
}

/* ----- writing routines ------------------------------ */

//
// Check Limits
//

static void CheckBinaryFormatLimits(Level &level)
{
  if (level.num_old_vert > LIMIT_VERT)
  {
    PrintLine(Log::WARN, "[{}] Map overflow. Has too many vertices.", __func__);
    level.overflows = true;
  }

  if (level.sectors.size() > LIMIT_SECTOR)
  {
    PrintLine(Log::WARN, "[{}] Map overflow. Has too many sectors.", __func__);
    level.overflows = true;
  }

  if (level.sidedefs.size() > LIMIT_SIDE)
  {
    PrintLine(Log::WARN, "[{}] Map overflow. Has too many sidedefs.", __func__);
    level.overflows = true;
  }

  if (level.linedefs.size() > LIMIT_LINE)
  {
    PrintLine(Log::WARN, "[{}] Map overflow. Has too many linedefs.", __func__);
    level.overflows = true;
  }
}

static BspFormat CheckFormatBSP(const BuildInfo &ctx, Level &level)
{
  BspFormat Levelype = ctx.bsp_format;

  if (level.NeedsLeafs())
  {
    // Clamp the HW console maps to only vanilla and DeePBSPV4 formats.
    // Already hardware friendly, has fixed-point coordinates
    Levelype = BspFormat::DoomBSP;
  }

  if (Levelype == BspFormat::DoomBSP &&       // always allow for a valid map to be produced
      (level.vertices.size() > LIMIT_VERT     // even if it may not run on some older source ports
       || level.nodes.size() > LIMIT_NODE     // or the vanilla EXE
       || level.subsecs.size() > LIMIT_SUBSEC //
       || level.segs.size() > LIMIT_SEG))     //
  {
    PrintLine(Log::WARN, "[{}] BSP overflow. Forcing DeePBSPV4 node format.", __func__);
    config.total_warnings++;
    Levelype = BspFormat::DeePBSPV4;
  }

  return Levelype;
}

static GlBspFormat CheckFormatGLBSP(const BuildInfo &ctx, const Level &level, const BspFormat bsp_format)
{
  // GLBSP formats are only valid in some cases
  GlBspFormat GlBspLevelType = ctx.glbsp_format;

  if (level.NeedsLeafs()                      // HW console ports
      || bsp_format >= BspFormat::XGLN        // Only makes sense in non-HW formats
      || level.map_format == MapFormat::UDMF) // UDMF does not use loose lumps
  {
    GlBspLevelType = GlBspFormat::None;
  }

  if (GlBspLevelType >= GlBspFormat::V1 && GlBspLevelType <= GlBspFormat::V2
      && (level.num_new_vert > LIMIT_GL_VERT        //
          || level.nodes.size() > LIMIT_GL_NODE     //
          || level.subsecs.size() > LIMIT_GL_SUBSEC //
          || level.segs.size() > LIMIT_GL_SEG))     //
  {
    PrintLine(Log::NORMAL, "[{}] GLBSP overflow. Forcing GLBSP V5 node format.", __func__);
    GlBspLevelType = GlBspFormat::V5;
  }

  if (GlBspLevelType >= GlBspFormat::V3 && GlBspLevelType <= GlBspFormat::V4
      && (level.nodes.size() > LIMIT_GL_NODE          //
          || level.subsecs.size() > LIMIT_GL_SUBSEC)) //
  {
    PrintLine(Log::NORMAL, "[{}] GLBSP overflow. Forcing GLBSP V5 node format.", __func__);
    GlBspLevelType = GlBspFormat::V5;
  }

  return GlBspLevelType;
}

/* ----- whole-level routines --------------------------- */

static bool LoadLevel(WadIO &io, Level &level)
{
  const auto mark = Benchmarker(__func__);
  auto LEV = io.LumpName(level.lumps.label);

  level.overflows = false;

  PrintLine(Log::NORMAL, "[{}] Reading {}", __func__, LEV);

  // Ordering is important
  switch (level.map_format)
  {
  case MapFormat::Doom:
    GetVertices_Integral(io, level);
    GetSectors_Doom(io, level);
    GetSidedefs_Doom(io, level);
    GetLinedefs_Doom(io, level);
    GetThings_Doom(io, level);
    PruneVerticesAtEnd(level);
    break;
  case MapFormat::Hexen:
    GetVertices_Integral(io, level);
    GetSectors_Doom(io, level);
    GetSidedefs_Doom(io, level);
    GetLinedefs_Hexen(io, level);
    GetThings_Hexen(io, level);
    PruneVerticesAtEnd(level);
    break;
  case MapFormat::PSX_Doom:
    GetVertices_Fractional(io, level);
    GetSectors_PSXDoom(io, level);
    GetSidedefs_Doom(io, level);
    GetLinedefs_Doom(io, level);
    GetThings_Doom(io, level);
    PruneVerticesAtEnd(level);
    break;
  case MapFormat::PSX_FinalDoom:
    GetVertices_Fractional(io, level);
    GetSectors_PSXFinalDoom(io, level);
    GetSidedefs_PSXFinalDoom(io, level);
    GetLinedefs_Doom(io, level);
    GetThings_Doom(io, level);
    PruneVerticesAtEnd(level);
    break;
  case MapFormat::Doom64:
    GetVertices_Fractional(io, level);
    GetSectors_Doom64(io, level);
    GetSidedefs_PSXFinalDoom(io, level);
    GetLinedefs_Doom64(io, level);
    GetThings_Doom64(io, level);
    PruneVerticesAtEnd(level);
    break;
  case MapFormat::UDMF:
    ParseUDMF(io, level);
    GetVertices_UDMF(level);
    GetSectors_UDMF(level);
    GetSidedefs_UDMF(level);
    GetLinedefs_UDMF(level);
    GetThings_UDMF(level);
    break;
  case MapFormat::Invalid:
    throw RuntimeException("[{}] Unknown map format on level {} check your WAD", __func__, LEV);
    break;
  }

  if (config.verbose)
  {
    PrintLine(Log::NORMAL, "[{}] Loaded {} vertices, {} sectors, {} sides, {} lines, {} things", __func__,
              level.vertices.size(), level.sectors.size(), level.sidedefs.size(), level.linedefs.size(), level.things.size());
  }

  if (level.vertices.empty() || level.linedefs.empty() || level.sidedefs.empty() || level.sectors.empty())
  {
    return false;
  }

  DetectOverlappingVertices(level);
  DetectOverlappingLines(level);

  CalculateWallTips(level);

  // -JL- Find sectors containing polyobjs
  switch (level.map_format)
  {
  case MapFormat::Hexen:
  case MapFormat::UDMF:
    DetectPolyobjSectors(config, level);
    break;
  default:
    break;
  }

  return true;
}

//------------------------------------------------------------------------
// Writing stuff
//------------------------------------------------------------------------

static void SaveEmptyLevel(WadIO &io, const Level &level)
{
  if (io.IsLevelTextmapFormat(level.lumps.label))
  {
    size_t l = level.lumps.label;

    while (l < io.NumLumps() && io.LumpName(l) != "ENDMAP")
    {
      io.CopyLump(l);
      l++;
    }

    io.CreateEmptyLump("ENDMAP");
  }
  else
  {
    io.CopyLump(level.lumps.label);
    io.CopyLump(level.lumps.things);
    io.CopyLump(level.lumps.linedefs);
    io.CopyLump(level.lumps.sidedefs);
    io.CopyLump(level.lumps.vertexes);
    io.CreateEmptyLump("SEGS");
    io.CreateEmptyLump("SSECTORS");
    io.CreateEmptyLump("NODES");
    io.CopyLump(level.lumps.sectors);
    io.CreateEmptyLump("REJECT");
    io.CreateEmptyLump("BLOCKMAP");

    if (level.NeedsLeafs())
    {
      io.CreateEmptyLump("LEAFS");
    }

    if (level.map_format == MapFormat::Hexen)
    {
      io.CopyLump(level.lumps.behavior);
      io.CopyLump(level.lumps.scripts);
    }
    else if (level.map_format == MapFormat::Doom64)
    {
      io.CopyLump(level.lumps.lights);
      io.CopyLump(level.lumps.macros);
      io.CopyLump(level.lumps.scripts);
    }
  }
}

//------------------------------------------------------------------------

static void HandleBinaryMapBSP(WadIO &io, Level &level, BspFormat bsp_format)
{
  // Option to skip
  if (level.skip_bsp)
  {
    io.CopyLump(level.lumps.vertexes);
    io.CopyLump(level.lumps.segs);
    io.CopyLump(level.lumps.ssectors);
    io.CopyLump(level.lumps.nodes);
    return;
  }

  // Use fractional VERTEXES lump in the HW console maps
  const bool do_fractional = level.NeedsLeafs();

  // Only include BSP-generated vertices in non-ZDBSP lump format
  const bool do_new_vert = bsp_format == BspFormat::DoomBSP || bsp_format == BspFormat::DeePBSPV4;

  // Use Zlib-compressed version of ZDBSP lump formats
  const bool zdbsp_compress = config.compress;

  // Do the four BSP lumps, before promptly doing the other normal lumps
  if (bsp_format == BspFormat::DoomBSP)
  {
    NormaliseBspTree(level);
    if (!do_fractional) RoundOffBspTree(level);
    SortSegs(level);

    PutVertices(io, level, do_fractional, do_new_vert);
    PutSegs_DoomBSP(io, level);
    PutSubsecs_DoomBSP(io, level);
    PutNodes_DoomBSP(io, level);
  }
  else if (bsp_format == BspFormat::DeePBSPV4)
  {
    NormaliseBspTree(level);
    if (!do_fractional) RoundOffBspTree(level);
    SortSegs(level);

    PutVertices(io, level, do_fractional, do_new_vert);
    PutSegs_DeePBSPV4(io, level);
    PutSubsecs_DeePBSPV4(io, level);
    PutNodes_DeePBSPV4(io, level);
  }
  else if (bsp_format == BspFormat::XNOD)
  {
    // ZDBSP formats do not write to VERTEXES
    PutVertices(io, level, false, do_new_vert);
    io.CreateEmptyLump("SEGS");
    io.CreateEmptyLump("SSECTORS");
    PutTree_ZDBSP(io, level, "NODES", bsp_format, zdbsp_compress);
  }
  else if (bsp_format >= BspFormat::XGLN && bsp_format <= BspFormat::XGL3)
  {
    // ZDBSP formats do not write to VERTEXES
    PutVertices(io, level, false, do_new_vert);
    io.CreateEmptyLump("SEGS");
    PutTree_ZDBSP(io, level, "SSECTORS", bsp_format, zdbsp_compress);
    io.CreateEmptyLump("NODES");
  }
}

static void HandleBinaryMapLeafs(WadIO &io, const Level &level, BspFormat bsp_format)
{
  // Option to skip
  if (level.skip_bsp)
  {
    io.CopyLump(level.lumps.leafs);
    return;
  }

  // Generate LEAFS lump
  if (bsp_format == BspFormat::DoomBSP)
  {
    PutLeafs_DoomBSP(io, level);
  }
  else if (bsp_format == BspFormat::DeePBSPV4)
  {
    PutLeafs_DeePBSPV4(io, level);
  }
}

static BuildResult SaveLevelBinary(WadIO &io, Level &level)
{
  const auto mark = Benchmarker(__func__);

  // Normal binary format limits
  CheckBinaryFormatLimits(level);

  // On BSP overflow, bump to DeePBSPV4 from DoomBSP
  const BspFormat bsp_format = CheckFormatBSP(config, level);

  // Check if needed
  const GlBspFormat glbsp_format = CheckFormatGLBSP(config, level, bsp_format);

  // Pre-emptively extract if needed
  ExtractedGlBspLumps glbsp = {};

  if (glbsp_format != GlBspFormat::None)
  {
    GetTree_GLBSP(level, glbsp, glbsp_format);
    GetPvs_GLBSP(level, glbsp);
  }

  // Copy marker wholesale
  io.CopyLump(level.lumps.label);

  // Correct order is paramount
  io.CopyLump(level.lumps.things);
  io.CopyLump(level.lumps.linedefs);
  io.CopyLump(level.lumps.sidedefs);

  HandleBinaryMapBSP(io, level, bsp_format);

  // Why is SECTORS right here? T_T
  io.CopyLump(level.lumps.sectors);

  // Bruh
  PutReject(io, level);
  PutBlockmap(io, level);

  if (level.NeedsLeafs())
  {
    HandleBinaryMapLeafs(io, level, bsp_format);
  }

  // Level scripts and stuff
  if (level.map_format == MapFormat::Hexen)
  {
    io.CopyLump(level.lumps.behavior);
    io.CopyLump(level.lumps.scripts);
  }
  else if (level.map_format == MapFormat::Doom64)
  {
    io.CopyLump(level.lumps.lights);
    io.CopyLump(level.lumps.macros);
    io.CopyLump(level.lumps.scripts);
  }

  // Write out, if needed
  if (glbsp_format != GlBspFormat::None)
  {
    PutTree_GLBSP(io, level, glbsp, glbsp_format);
  }

  return level.overflows ? BuildResult::Overflow : BuildResult::Ok;
}

static BuildResult SaveLevelTextMap(WadIO &io, Level &level)
{
  const auto mark = Benchmarker(__func__);

  // Copy marker wholesale
  io.CopyLump(level.lumps.label);

  // duh.
  io.CopyLump(level.lumps.textmap);

  if (!level.skip_bsp)
  {
    // Always use ZGL3 for UDMF maps
    PutTree_ZDBSP(io, level, "ZNODES", BspFormat::XGL3, true);
  }
  else
  {
    io.CopyLump(level.lumps.znodes);
  }

  PutReject(io, level);
  PutBlockmap(io, level);

  // Copy everything else we don't touch
  size_t l = level.lumps.textmap + 1;

  while (l < io.NumLumps() && io.LumpName(l) != "ENDMAP")
  {
    const auto str = io.LumpName(l);
    if (str != "ZNODES" && str != "BLOCKMAP" && str != "REJECT")
    {
      io.CopyLump(l);
    }
    l++;
  }

  // Finish
  io.CreateEmptyLump(UL_ENDMAP);

  return BuildResult::Ok;
}

//------------------------------------------------------------------------
// MAIN STUFF
//------------------------------------------------------------------------

static void SkipBuild(const WadIO &io, Level &level)
{
  const auto l = level.lumps;

  if (config.skip_bsp && (l.HasBSP() || l.HasZNodes()))
  {
    level.skip_bsp = true;
    PrintLine(Log::NORMAL, "[{}] Skip building BSP lump for {}.", __func__, io.LumpName(l.label));
  }

  if (config.skip_bmap && l.HasBlockmap())
  {
    level.skip_bmap = true;
    PrintLine(Log::NORMAL, "[{}] Skip building BLOCKMAP lump for {}.", __func__, io.LumpName(l.label));
  }

  if (config.skip_rej && l.HasReject())
  {
    level.skip_rej = true;
    PrintLine(Log::NORMAL, "[{}] Skip building REJECT lump for {}.", __func__, io.LumpName(l.label));
  }
}

size_t ComputeBspHeight(const Node *node)
{
  if (node == nullptr)
  {
    return 0;
  }

  const size_t right = ComputeBspHeight(node->r.node);
  const size_t left = ComputeBspHeight(node->l.node);

  return std::max(left, right) + 1;
}

/* ----- build nodes for a single level ----- */

BuildResult BuildLevel(WadIO &io, Level &level, std::string_view filename)
{
  // Get default
  level.po = config.po;

  if (!LoadLevel(io, level))
  {
    PrintLine(Log::NORMAL, "[{}] Level {} does not have enough geometry data, skipping.", __func__,
              io.LumpName(level.lumps.label));
    SaveEmptyLevel(io, level);
    return BuildResult::Empty;
  }

  SkipBuild(io, level);

  if (config.analysis_bsp)
  {
    PrintLine(Log::NORMAL, "[{}] Starting analysis loop for {}", __func__, io.LumpName(level.lumps.label));
    AnalysisGenerate_BSP(io, level);
  }

  if (!level.skip_bsp)
  {
    MapBoundBox dummy;
    // recursively create nodes
    Segment *seg_list = CreateSegs(level);
    // recursive function T-T
    const auto mark = Benchmarker("BuildNodes");
    BuildNodes(level, seg_list, 0, dummy, level.root_node, level.root_sub, config.split_cost, config.fast, false);
  }

  if (config.verbose)
  {
    PrintLine(Log::NORMAL, "[{}] Built {} NODES, {} SSECTORS, {} SEGS, {} VERTEXES", __func__, level.nodes.size(),
              level.subsecs.size(), level.segs.size(), level.num_new_vert);
  }

  if (config.verbose && level.root_node != nullptr)
  {
    PrintLine(Log::NORMAL, "[{}] Heights of subtrees: {} / {}", __func__, ComputeBspHeight(level.root_node->l.node),
              ComputeBspHeight(level.root_node->r.node));
  }

  if (!level.skip_bsp)
  {
    ClockwiseBspTree(level);

    if (level.NeedsLeafs())
    {
      PrepareLeafs(level);
    }

    // TODO: add lightmap config stuff
    if (true)
    {
      PrepareTreeBounds(level);
    }
  }

  auto ret = BuildResult::Ok;
  switch (level.map_format)
  {
  case MapFormat::Doom:
  case MapFormat::Hexen:
  case MapFormat::PSX_Doom:
  case MapFormat::PSX_FinalDoom:
  case MapFormat::Doom64:
    ret = SaveLevelBinary(io, level);
    break;
    break;
  case MapFormat::UDMF:
    ret = SaveLevelTextMap(io, level);
    break;
  case MapFormat::Invalid:
    break;
  }

  level.FreeVertices();
  level.FreeSidedefs();
  level.FreeLinedefs();
  level.FreeSectors();
  level.FreeThings();
  level.FreeSegs();
  level.FreeSubsecs();
  level.FreeNodes();
  level.FreeWallTips();
  level.FreeIntersections();

  if (config.analysis_bsp) AnalysisWrite_BSP(filename);
  if (config.analysis_blockmap) AnalysisWrite_Blockmap(filename);

  return ret;
}
