//------------------------------------------------------------------------------
//
//  ELFBSP -- Originally based on the program 'BSP', version 2.3.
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

#pragma once

#include "core.hpp"
#include "wad.hpp"

#include <memory>
#include <vector>

//------------------------------------------------------------------------
// LEVEL : Level structures & read/write functions.
//------------------------------------------------------------------------

struct Vertex
{
  // coordinates
  double x, y;

  // vertex index.  Always valid after loading and pruning of unused
  // vertices has occurred.
  size_t index;

  // glbsp trees use a separate index pool, marked by a high bit
  // only valid for (is_new == true), otherwise -1
  size_t index_glbsp = NO_INDEX;

  // vertex is newly created (from a seg split)
  bool is_new;

  // when building normal nodes, unused vertices will be pruned.
  bool is_used;
};

struct Sector
{
  // sector index.  Always valid after loading & pruning.
  size_t index = NO_INDEX;

  // most info (floor_h, floor_tex, etc) omitted.  We don't need to
  // write the SECTORS lump, only read it.

  SectorEffects effects = FX_Sector_None;

  // -JL- non-zero if this sector contains a polyobj.
  bool has_polyobj = false;

  // used when building REJECT table.  Each set of sectors that are
  // isolated from other sectors will have a different group number.
  // Thus: on every 2-sided linedef, the sectors on both sides will be
  // in the same group.  The rej_next, rej_prev fields are a link in a
  // RING, containing all sectors of the same group.
  size_t rej_group = NO_INDEX;

  Sector *rej_next = nullptr;
  Sector *rej_prev = nullptr;
};

struct Sidedef
{
  // adjacent sector.  Can be nullptr (invalid sidedef)
  Sector *sector;

  double offset_x = 0.0;
  double offset_y = 0.0;
  char tex_upper[8] = "-";
  char tex_middle[8] = "-";
  char tex_lower[8] = "-";

  // sidedef index.  Always valid after loading & pruning.
  size_t index;
};

struct Linedef
{
  // link for list
  Linedef *Next;

  Vertex *start; // from this vertex...
  Vertex *end;   // ... to this vertex

  Sidedef *right; // right sidedef
  Sidedef *left;  // left sidedef, or nullptr if none

  int32_t special; //
  int32_t id;      //
  int32_t poly_id; //

  uint32_t effects = FX_Nothing;
  SegmentRotation angle = FX_DoNotRotate;

  // linedef index.  Always valid after loading & pruning of zero
  // length lines has occurred.
  size_t index;

  [[nodiscard]] double MinX() const
  {
    return std::min(start->x, end->x);
  }
};

struct Mobj
{
  double x, y;
  DoomEdNum ednum;
  int16_t polynum;
};

struct Segment
{
  // link for list
  Segment *next;

  Vertex *start; // from this vertex...
  Vertex *end;   // ... to this vertex

  // linedef that this seg goes along, or nullptr if miniseg
  Linedef *linedef;

  // 0 for right, 1 for left
  bool side = false;

  // null if missing or invalid
  Sector *front;
  Sector *back;

  // seg on other side, or nullptr if one-sided.  This relationship is
  // always one-to-one -- if one of the segs is split, the partner seg
  // must also be split.
  Segment *partner;

  // seg index.  Only valid once the seg has been added to a
  // subsector.  A negative value means it is invalid -- there
  // shouldn't be any of these once the BSP tree has been built.
  size_t index = NO_INDEX;

  // angle
  double angle;
  double subsec_angle;

  // Which poly object does this segment belong to?
  size_t poly_loop = NO_INDEX;

  // Collinear segments
  size_t planenum = NO_INDEX;
};

struct Subsector
{
  // list of segs
  Segment *seg_list;

  // count of segs -- only valid after RenumberSegs() is called
  size_t seg_count;

  // subsector index.  Always valid, set when the subsector is
  // initially created.
  size_t index;

  // approximate middle point
  double mid_x;
  double mid_y;
};

struct NodeChild
{
  // child node or subsector (one must be nullptr)
  struct Node *node;
  Subsector *subsec;

  // child bounding box
  MapBoundBox bounds;
};

struct Node
{
  // these coordinates are high precision to support UDMF.
  // in non-UDMF maps, they will actually be integral since a
  // partition line *always* comes from a normal linedef.

  double x, y;   // starting point
  double dx, dy; // offset to ending point

  // right & left children
  NodeChild r;
  NodeChild l;

  // node index.  Only valid once the NODES lump has been created.
  size_t index;
};


struct MapLumps
{
  size_t label = NO_INDEX;

  size_t textmap = NO_INDEX;
  size_t things = NO_INDEX;
  size_t linedefs = NO_INDEX;
  size_t sidedefs = NO_INDEX;
  size_t vertexes = NO_INDEX;
  size_t sectors = NO_INDEX;
  size_t lights = NO_INDEX;

  size_t znodes = NO_INDEX;
  size_t nodes = NO_INDEX;
  size_t ssectors = NO_INDEX;
  size_t segs = NO_INDEX;
  size_t leafs = NO_INDEX;
  size_t reject = NO_INDEX;
  size_t blockmap = NO_INDEX;
  size_t behavior = NO_INDEX;
  size_t macros = NO_INDEX;
  size_t scripts = NO_INDEX;

  [[nodiscard]]
  bool HasBehavior() const
  {
    return this->behavior != NO_INDEX;
  }

  [[nodiscard]]
  bool HasReject() const
  {
    return this->reject != NO_INDEX;
  }

  [[nodiscard]]
  bool HasBlockmap() const
  {
    return this->blockmap != NO_INDEX;
  }

  [[nodiscard]]
  bool HasLeafs() const
  {
    return this->leafs != NO_INDEX;
  }

  [[nodiscard]]
  bool HasZNodes() const
  {
    return this->znodes != NO_INDEX;
  }

  [[nodiscard]]
  bool HasBSP() const
  {
    return (this->nodes != NO_INDEX) && (this->ssectors != NO_INDEX) && (this->segs != NO_INDEX);
  }

  [[nodiscard]]
  bool HasScript() const
  {
    return this->scripts != NO_INDEX;
  }

  [[nodiscard]]
  bool HasMacros() const
  {
    return this->macros != NO_INDEX;
  }

  [[nodiscard]]
  bool HasLights() const
  {
    return this->lights != NO_INDEX;
  }

  [[nodiscard]]
  bool HasBinaryMap() const
  {
    return (this->vertexes != NO_INDEX)    //
           && (this->linedefs != NO_INDEX) //
           && (this->sidedefs != NO_INDEX) //
           && (this->sectors != NO_INDEX)  //
           && (this->things != NO_INDEX);  //
  }

  [[nodiscard]]
  bool HasTextMap() const
  {
    return this->textmap != NO_INDEX;
  }
};

struct Level
{
  Level(WadIO &io, size_t i);

  MapFormat map_format = MapFormat::Invalid;
  size_t level_num = NO_INDEX;
  MapLumps lumps;
  PolyObject po;
  double minx, miny, maxx, maxy;

  bool overflows = false;
  bool skip_bsp = false;  // Just copy over the lumps, don't build anything ...
  bool skip_bmap = false; // ... if, and only if, the lump already exists ...
  bool skip_rej = false;  // ... for if the lump does not exist, it will be built.

  std::vector<std::unique_ptr<Vertex>> vertices;
  std::vector<std::unique_ptr<Linedef>> linedefs;
  std::vector<std::unique_ptr<Sidedef>> sidedefs;
  std::vector<std::unique_ptr<Sector>> sectors;
  std::vector<std::unique_ptr<Mobj>> things;

  std::vector<UVertexMinimal> udmf_vertex;
  std::vector<ULinedefMinimal> udmf_linedef;
  std::vector<USidedefMinimal> udmf_sidedef;
  std::vector<USectorMinimal> udmf_sector;
  std::vector<UThingMinimal> udmf_thing;

  std::vector<uint8_t> reject_matrix;

  [[nodiscard]]
  bool NeedsLeafs() const
  {
    return (this->map_format == MapFormat::PSX_Doom         //
            || this->map_format == MapFormat::PSX_FinalDoom //
            || this->map_format == MapFormat::Doom64);      //
  }

  [[nodiscard]] Vertex &SafeLookupVertex(size_t num, size_t num_line) const;
  [[nodiscard]] Sector *SafeLookupSector(size_t num, size_t num_side, size_t limit) const;
  [[nodiscard]] Sidedef *SafeLookupSidedef(int32_t num) const;

  Vertex &NewVertex();
  Linedef &NewLinedef();
  Sidedef &NewSidedef();
  Sector &NewSector();
  Mobj &NewThing();

  void FreeVertices();
  void FreeSidedefs();
  void FreeLinedefs();
  void FreeSectors();
  void FreeThings();
};

void ParseUDMF(WadIO &io, Level &level);

//------------------------------------------------------------------------
// SEG : Choose the best Seg to use for a node line.
//------------------------------------------------------------------------

static constexpr double IFFY_LEN = 4.0;

// smallest distance between two points before being considered equal
static constexpr double DIST_EPSILON = (1.0 / 1024.0);

// smallest distance between two points before being considered equal
static constexpr double DIST_EPSILON_HI = (1.0 / FRACFACTOR);

// smallest degrees between two angles before being considered equal
static constexpr double ANG_EPSILON = (1.0 / 1024.0);

//------------------------------------------------------------------------
// NODE : Recursively create nodes and return the pointers.
//------------------------------------------------------------------------

// scan all the linedef of the level and convert each sidedef into a
// seg (or seg pair).  Returns the list of segs.
Segment *CreateSegs(Level &level);

// takes the seg list and determines if it is convex.  When it is, the
// segs are converted to a subsector, and '*S' is the new subsector
// (and '*N' is set to nullptr). Otherwise, the seg list is divided into
// two halves, a node is created by calling this routine recursively,
// and '*N' is the new node (and '*S' is set to nullptr).  Normally
// returns BUILD_OK.

void BuildNodes(Level &level, Segment *seg_list, int depth, MapBoundBox &bounds, Node *&N, Subsector *&S, double split_cost,
                bool fast, bool analysis);

// compute the height of the bsp tree, starting at 'node'.
size_t ComputeBspHeight(const Node *node);

enum class BuildResult
{
  // everything went peachy keen
  Ok = 0,

  // when loading map, one or two pieces of geometry were empty
  Empty,

  // when saving the map, one or more lumps overflowed
  Overflow,
};

// build the nodes of a particular level. otherwise the wad
// is updated to store the new lumps and returns either BUILD_OK or
// BUILD_LumpOverflow if some limits were exceeded.
BuildResult BuildLevel(WadIO &io, Level &level, std::string_view filename);
