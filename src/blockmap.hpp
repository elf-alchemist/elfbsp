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

#pragma once

#include "core.hpp"
#include "local.hpp"

struct BlockList
{
  size_t self_index = NO_INDEX; // self-index, always valid after being created, even if sorted after
  size_t dup_index = NO_INDEX;  // if not NO_INDEX, then is pointing to another BlockList as canon
  size_t dup_count = 0;         // How many other BlockLists were removed because of this one
  FNV1a<size_t> sum;            // to check against other blocks for duplicates detection
  std::vector<size_t> lines;    // actual line index list

  explicit BlockList(size_t _self_index) : self_index(_self_index)
  {
  }
};

struct BlockMap
{
  // Lump format
  BlockMapFormat format = BlockMapFormat::DoomBSP;

  // Currently running offset testing
  bool logging = true;

  // Does this blockmap forcibly include line index 0 in every blocklist
  bool include_zero = true;

  // Level bounds
  int16_t maxy;
  int16_t miny;
  int16_t minx;
  int16_t maxx;

  // North-western-most corner point, subtracted by offset
  int16_t origin_x = 0;
  int16_t origin_y = 0;

  // Actual blockmap size, from origin
  size_t rows = 0;
  size_t columns = 0;

  // Step 0: Raw 1-to-1 cell-to-blocklist system, in order of placement.
  std::vector<size_t> unpacked_offsets;
  std::vector<size_t> unpacked_list;

  // Step 1: Deuplicate identical blocklists by making each dupe cell's offset
  // point to the first, already-existing blocklist. Simplest and biggest cut down on size.
  std::vector<size_t> deduped_offsets;
  std::vector<size_t> deduped_list;

  // Step 2: Sort blocklists from shortest to longest, stably, to push potentially
  // large blocklists to the end of the lump, and thus giving more chances for trailing
  // tails beyond the offset limit. As vanilla doesn't actually have a lump size limit,
  // as much as it has an offset limit.
  std::vector<size_t> sorted_offsets;
  std::vector<size_t> sorted_list;

  // Can be safely sorted, as each block list contains its own original block index
  std::vector<BlockList> cells;

  // Logged metric
  size_t empty_count = 0;
  size_t total_dupes = 0;

  [[nodiscard]]
  size_t BlockCount() const
  {
    return this->columns * this->rows;
  }

  // This accounts for the blockmap header
  [[nodiscard]]
  size_t InitialIndex() const
  {
    return 4 + this->columns * this->rows;
  }

  [[nodiscard]]
  double ListCompressionRatio() const
  {
    return IndexToFloat(this->unpacked_list.size()) / IndexToFloat(this->sorted_list.size());
  }

  void FindLimits(const Level &level);
  void Init(const Level &level, bool do_zero, byte offset_x, byte offset_y);
  void Free();

  void AddLineToBlock(size_t blk_num, size_t line_index);
  void AddLine(const Linedef &L);
  void Create(const Level &level);

  void FlattenUncompressed();
  void Deduplicate();
  void FlattenDeduplicated();
  void SortCells();
  void FlattenSorted();

  void CheckFormatBlockMap();

  void Write_DoomBSP(WadIO &io);
  void Write_XBM1(WadIO &io);
};
