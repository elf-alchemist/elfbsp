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

#include "core.hpp"
#include "local.hpp"
#include <algorithm>
#include <map>
#include <ranges>
#include <span>
#include <vector>

static constexpr auto BlockMap_GridSize = 128;
static constexpr auto BlockMap_GridMask = BlockMap_GridSize - static_cast<int32_t>(OFF_BY_ONE);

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
  BlockmapFormat format = BlockmapFormat::DoomBSP;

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
  double block_compression = 0.0;

  [[nodiscard]]
  size_t BlockCount() const
  {
    return this->columns * this->rows;
  }

  // This accounts for the blockmap header
  [[nodiscard]]
  size_t InitialIndex() const
  {
    return 4 + this->BlockCount();
  }

  void FindLimits(const Level &level);
  void Init(const Level &level, byte offset_x, byte offset_y);
  void Free();

  void AddLineToBlock(size_t blk_num, size_t line_index);
  void AddLine(const Linedef &L);
  void Create(Level &level);

  void FlattenUncompressed();
  void Deduplicate();
  void FlattenDeduplicated();
  void SortCells();
  void FlattenSorted();

  void CheckFormatBlockMap();
  void Write_DoomBSP(WadIO &io);
  void Write_XBM1(WadIO &io);
};

/* ----- create blockmap ------------------------------------ */

void BlockMap::FindLimits(const Level &level)
{
  double mid_x = 0;
  double mid_y = 0;
  int16_t block_mid_x = 0;
  int16_t block_mid_y = 0;

  this->minx = this->miny = Limits<int16_t>::max();
  this->maxx = this->maxy = Limits<int16_t>::min();

  for (auto &L : level.linedefs)
  {
    if (HAS_BIT(L->effects, FX_NoBlockmap))
    {
      continue;
    }

    const double x1 = L->start->x;
    const double y1 = L->start->y;
    const double x2 = L->end->x;
    const double y2 = L->end->y;

    const int16_t lx = FloatToShort(floor(std::min(x1, x2)));
    const int16_t ly = FloatToShort(floor(std::min(y1, y2)));
    const int16_t hx = FloatToShort(ceil(std::max(x1, x2)));
    const int16_t hy = FloatToShort(ceil(std::max(y1, y2)));

    this->minx = std::min(lx, this->minx);
    this->miny = std::min(ly, this->miny);
    this->maxx = std::max(hx, this->maxx);
    this->maxy = std::max(hy, this->maxy);

    // compute middle of cluster
    mid_x += (lx + hx) >> 1;
    mid_y += (ly + hy) >> 1;
  }

  if (!level.linedefs.empty())
  {
    block_mid_x = FloatToShort(floor(mid_x / static_cast<double>(level.linedefs.size())));
    block_mid_y = FloatToShort(floor(mid_y / static_cast<double>(level.linedefs.size())));
  }

  if (HAS_BIT(config.debug, DEBUG_BLOCKMAP))
  {
    PrintLine(Log::DEBUG, "[{}] Blockmap lines centered at ({},{})", __func__, block_mid_x, block_mid_y);
  }
}

void BlockMap::Init(const Level &level, byte offset_x, byte offset_y)
{
  // find limits of linedefs, and store as map limits
  this->FindLimits(level);

  this->origin_x = static_cast<int16_t>(this->minx - offset_x);
  this->origin_y = static_cast<int16_t>(this->miny - offset_y);

  this->columns = static_cast<size_t>(this->maxx - this->origin_x) / BlockMap_GridSize + OFF_BY_ONE;
  this->rows = static_cast<size_t>(this->maxy - this->origin_y) / BlockMap_GridSize + OFF_BY_ONE;

  this->cells.reserve(this->BlockCount());
  for (const auto i : std::views::iota(0uz, this->BlockCount()))
  {
    this->cells.emplace_back(i);
  }

  this->deduped_offsets.reserve(this->BlockCount());
  this->unpacked_offsets.reserve(this->BlockCount());
  this->sorted_offsets.reserve(this->BlockCount());

  if (config.verbose)
  {
    PrintLine(Log::NORMAL, "[{}] Map limits: ({},{}) to ({},{})", __func__, this->minx, this->miny, this->maxx, this->maxy);
    PrintLine(Log::NORMAL, "[{}] Origins are at ({},{})", __func__, this->origin_x, this->origin_y);
    PrintLine(Log::NORMAL, "[{}] There are {} columns and {} rows, totalling {} cells", __func__, this->columns, this->rows,
              this->BlockCount());
  }
}

void BlockMap::Free()
{
  for (auto cell : this->cells)
  {
    cell.lines.clear();
  }

  this->cells.clear();

  this->unpacked_list.clear();
  this->unpacked_offsets.clear();

  this->deduped_list.clear();
  this->deduped_offsets.clear();

  this->sorted_list.clear();
  this->sorted_offsets.clear();
}

void BlockMap::AddLineToBlock(size_t blk_num, size_t line_index)
{
  if (HAS_BIT(config.debug, DEBUG_BLOCKMAP))
  {
    PrintLine(Log::DEBUG, "[{}] Linedef {} is being added to block {}", __func__, line_index, blk_num);
  }

  if (blk_num >= this->BlockCount())
  {
    throw RuntimeException("BlockAdd: bad block number {}", blk_num);
  }

  auto &blk = this->cells[blk_num];

  // compute new checksum
  blk.sum.Compute(line_index);
  blk.lines.push_back(line_index);
}

void BlockMap::AddLine(const Linedef &L)
{
  auto x1 = FloatToShort(L.start->x);
  auto y1 = FloatToShort(L.start->y);
  auto x2 = FloatToShort(L.end->x);
  auto y2 = FloatToShort(L.end->y);

  size_t line_index = L.index;

  if (HAS_BIT(config.debug, DEBUG_BLOCKMAP))
  {
    PrintLine(Log::DEBUG, "[{}] {} ({},{}) -> ({},{})", __func__, line_index, x1, y1, x2, y2);
  }

  const auto bx1 = static_cast<size_t>(std::min(x1, x2) - this->origin_x) / BlockMap_GridSize;
  const auto by1 = static_cast<size_t>(std::min(y1, y2) - this->origin_y) / BlockMap_GridSize;
  const auto bx2 = static_cast<size_t>(std::max(x1, x2) - this->origin_x) / BlockMap_GridSize;
  const auto by2 = static_cast<size_t>(std::max(y1, y2) - this->origin_y) / BlockMap_GridSize;

  // Case 1: Single block only
  if (by1 == by2 && bx1 == bx2)
  {
    const auto blk_num = by1 * this->columns + bx1;
    this->AddLineToBlock(blk_num, line_index);
    return;
  }

  // Case 2: Fully horizontal
  if (by1 == by2)
  {
    for (auto bx = bx1; bx <= bx2; bx++)
    {
      const auto blk_num = by1 * this->columns + bx;
      this->AddLineToBlock(blk_num, line_index);
    }
    return;
  }

  // Case 3: Fully vertical
  if (bx1 == bx2)
  {
    for (auto by = by1; by <= by2; by++)
    {
      const auto blk_num = by * this->columns + bx1;
      this->AddLineToBlock(blk_num, line_index);
    }
    return;
  }

  // Case 4: Diagonals, check every block
  for (auto by = by1; by <= by2; by++)
  {
    for (auto bx = bx1; bx <= bx2; bx++)
    {
      const auto blk_num = by * this->columns + bx;

      const auto block_minx = this->origin_x + BlockMap_GridSize * static_cast<int16_t>(bx);
      const auto block_miny = this->origin_y + BlockMap_GridSize * static_cast<int16_t>(by);
      const auto block_maxx = block_minx + BlockMap_GridMask;
      const auto block_maxy = block_miny + BlockMap_GridMask;

      if (CheckLinedefInsideBox(block_minx, block_miny, block_maxx, block_maxy, x1, y1, x2, y2))
      {
        this->AddLineToBlock(blk_num, line_index);
      }
    }
  }
}

// initial phase: create internal blockmap containing the index of
// all lines in each block.
void BlockMap::Create(Level &level)
{
  /**
   **  Important bullshit to note:
   **  1. The original DoomBSP code wrote an extra 0-value at the start of every block list.
   **  2. TeamTNT, in their infinite Boom-designing wisdom, choose to always skip the erroneous value, where vanilla does not.
   **  3. We provide an option to not write down the zero, this was used in BTSX (with ZokumBSP) due to vanilla EXE limits.
   **  4. Due to item number 2, we are forced to include the zero header by default, lest Boom-based ports shit the bed.
   **  5. In MBF21 ports, there exists a smart check to decide to skip or not, this only matters if an user wants to play a
   **     header-less map in MBF21 demo compatibility mode. See BTSX MAP20.
   **/

  if (!config.skip_bmap_zero)
  {
    for (const auto blk_num : std::views::iota(0uz, this->BlockCount()))
    {
      this->AddLineToBlock(blk_num, 0);
    }
  }

  for (const auto &L : level.linedefs)
  {
    if (HAS_BIT(L->effects, FX_NoBlockmap))
    {
      continue;
    }

    this->AddLine(*L);
  }

  // Force extended format
  if (this->format == BlockmapFormat::DoomBSP && level.linedefs.size() > LIMIT_LINE)
  {
    PrintLine(Log::WARN, "[{}] Blockmap line index overflow. Forcing XBM1 format.", __func__);
    config.total_warnings++;
    RaiseValue(this->format, BlockmapFormat::XBM1);
  }
}

// Place the uncompressed data, so we can get compression ratios after
void BlockMap::FlattenUncompressed()
{
  size_t offset = this->InitialIndex();

  for (const auto &cell : this->cells)
  {
    this->unpacked_offsets.push_back(offset);

    for (const auto line : cell.lines)
    {
      this->unpacked_list.push_back(line);
    }
    this->unpacked_list.push_back(NO_INDEX);

    offset += cell.lines.size() + OFF_BY_ONE;
  }

  if (config.verbose)
  {
    const auto p = LargestElement(this->unpacked_offsets);
    PrintLine(Log::NORMAL, "[{}] Largest blocklist {} has offset {}", __func__, p.first, p.second);
  }
}

void BlockMap::Deduplicate()
{
  size_t total_dupes = 0;

  // Sort every block by size, inserting on a list of all blk_nums with same size
  // This lets us cut down on comparisons between duplicate blocks
  std::map<size_t, std::vector<size_t>> SizeMatcher;

  for (const auto &cell : this->cells)
  {
    SizeMatcher[cell.lines.size()].push_back(cell.self_index);
  }

  for (auto [size, dupes] : SizeMatcher)
  {
    // No actual duplicates? skip
    if (dupes.size() < 2) continue;

    for (const auto i : std::views::iota(0uz, dupes.size()))
    {
      auto &cell1 = this->cells[dupes[i]];

      // Already marked?
      if (cell1.dup_index != NO_INDEX) continue;

      for (const auto j : std::views::iota(i + 1, dupes.size()))
      {
        auto &cell2 = this->cells[dupes[j]];

        // Already marked?
        if (cell2.dup_index != NO_INDEX) continue;

        // Differing sizes can't posisbly be dupes, duh
        if (cell1.lines.size() != cell2.lines.size()) continue;

        // Quick out with a hash!
        if (cell1.sum.hash != cell2.sum.hash) continue;

        // Hash matched or collided, now check manually
        if (cell1.lines == cell2.lines)
        {
          cell2.dup_index = cell1.self_index;
          cell1.dup_count++;
          total_dupes++;
        }
      }
    }
  }

  if (config.verbose)
  {
    PrintLine(Log::NORMAL, "[{}] Found and marked {} duplicate blocks", __func__, total_dupes);
    PrintLine(Log::NORMAL, "[{}] Leaving {} unique blocks", __func__, this->BlockCount() - total_dupes);
  }
}

void BlockMap::FlattenDeduplicated()
{
  size_t offset = this->InitialIndex();

  for (const auto &cell : this->cells)
  {
    if (cell.dup_index != NO_INDEX)
    {
      const auto duped_offset = this->deduped_offsets[cell.dup_index];
      this->deduped_offsets.push_back(duped_offset);
      continue;
    }

    this->deduped_offsets.push_back(offset);

    for (const auto line : cell.lines)
    {
      this->deduped_list.push_back(line);
    }
    this->deduped_list.push_back(NO_INDEX);

    offset += cell.lines.size() + OFF_BY_ONE;
  }

  if (config.verbose)
  {
    const auto p = LargestElement(this->deduped_offsets);
    PrintLine(Log::NORMAL, "[{}] Largest blocklist {} has offset {}", __func__, p.first, p.second);
  }
}

//
// Vanilla doesn't actually care about the size of the lump,
// just that the last offset is within bounds, there can be
// a trailing tail on the end.
//
void BlockMap::SortCells()
{
  const auto by_size = [](BlockList &a, BlockList &b) -> auto
  {
    const auto size_a = a.lines.size();
    const auto size_b = b.lines.size();

    if (size_a != size_b)
    {
      return size_a < size_b;
    }

    return a.self_index < b.self_index;
  };

  std::ranges::sort(this->cells, by_size);
}

void BlockMap::FlattenSorted()
{
  size_t offset = this->InitialIndex();

  // Using .reserve() is not enough, since we write the offsets out-of-order,
  // we have to run .resize() to creat empty "slots" to shove the offsets
  // in manually.
  this->sorted_offsets.resize(this->BlockCount());

  // Blocks are sorted by size, so now we need to use .self_index to insert
  // offsets in the proper places
  for (const auto &cell : this->cells)
  {
    if (cell.dup_index != NO_INDEX)
    {
      const auto sorted_offset = this->sorted_offsets[cell.dup_index];
      this->sorted_offsets[cell.self_index] = sorted_offset;
      continue;
    }

    this->sorted_offsets[cell.self_index] = offset;

    for (const auto line : cell.lines)
    {
      this->sorted_list.push_back(line);
    }
    this->sorted_list.push_back(NO_INDEX);

    offset += cell.lines.size() + OFF_BY_ONE;
  }

  if (config.verbose)
  {
    const auto p = LargestElement(this->sorted_offsets);
    PrintLine(Log::NORMAL, "[{}] Largest blocklist {} has offset {}", __func__, p.first, p.second);
  }
}

void BlockMap::CheckFormatBlockMap()
{
  const auto Overflow = [&](size_t final_offset, size_t limit) -> bool
  { return (this->format == BlockmapFormat::DoomBSP && final_offset > limit); };

  const auto unpacked_offset = LargestElement(this->unpacked_offsets).second;
  const auto deduped_offset = LargestElement(this->deduped_offsets).second;
  const auto sorted_offset = LargestElement(this->sorted_offsets).second;

  const auto unpacked_vanilla = Overflow(unpacked_offset, LIMIT_BMAP_INDEX_VANILLA);
  const auto deduped_vanilla = Overflow(deduped_offset, LIMIT_BMAP_INDEX_VANILLA);
  const auto sorted_vanilla = Overflow(sorted_offset, LIMIT_BMAP_INDEX_VANILLA);

  const auto unpacked_limrem = Overflow(unpacked_offset, LIMIT_BMAP_INDEX);
  const auto deduped_limrem = Overflow(deduped_offset, LIMIT_BMAP_INDEX);
  const auto sorted_limrem = Overflow(sorted_offset, LIMIT_BMAP_INDEX);

  const auto meant_for_doombsp = this->format == BlockmapFormat::DoomBSP;

  if (sorted_limrem and meant_for_doombsp)
  {
    config.total_warnings++;
    RaiseValue(this->format, BlockmapFormat::XBM1);
  }

  if (sorted_vanilla and meant_for_doombsp and not config.verbose)
  {
    const auto msg = sorted_limrem ? "Blockmap limit-removing overflow. Forcing XBM1 format."
                                   : "Blockmap vanilla overflow. Map will not run on vanilla EXE.";

    PrintLine(Log::WARN, "[{}] {}", __func__, msg);
  }

  // output for all lists on verbose
  if (config.verbose)
  {
    const auto OverflowMessage = [](auto func, auto limrem, auto type) -> void
    {
      const auto limit = limrem ? "limit-removing" : "vanilla";
      PrintLine(Log::NORMAL, "[{}] Detected {} overflow on the '{}' blockmap.", func, limit, type);
    };

    if (unpacked_vanilla) OverflowMessage(__func__, unpacked_limrem, "unpacked");
    if (deduped_vanilla) OverflowMessage(__func__, deduped_limrem, "deduped");
    if (sorted_vanilla) OverflowMessage(__func__, sorted_limrem, "sorted");
  }
}

void BlockMap::Write_DoomBSP(WadIO &io)
{
  std::vector<uint16_t> lump_data;
  lump_data.reserve(this->InitialIndex() + this->sorted_list.size());

  lump_data.push_back(GetLittleEndian(static_cast<uint16_t>(this->origin_x)));
  lump_data.push_back(GetLittleEndian(static_cast<uint16_t>(this->origin_y)));
  lump_data.push_back(GetLittleEndian(IndexToShort(this->columns)));
  lump_data.push_back(GetLittleEndian(IndexToShort(this->rows)));

  for (const auto offset : this->sorted_offsets)
  {
    lump_data.push_back(GetLittleEndian(IndexToShort(offset)));
  }

  for (const auto block : this->sorted_list)
  {
    lump_data.push_back(GetLittleEndian(IndexToShort(block)));
  }

  io.AddToLump(lump_data.data(), sizeof(uint16_t) * lump_data.size());
}

void BlockMap::Write_XBM1(WadIO &io)
{
  std::vector<uint32_t> lump_data;
  lump_data.reserve(this->InitialIndex() + this->sorted_list.size());

  lump_data.push_back(GetLittleEndian(ShortToUFixed(this->origin_x)));
  lump_data.push_back(GetLittleEndian(ShortToUFixed(this->origin_y)));
  lump_data.push_back(GetLittleEndian(IndexToUInt(this->columns)));
  lump_data.push_back(GetLittleEndian(IndexToUInt(this->rows)));

  for (const auto offset : this->sorted_offsets)
  {
    lump_data.push_back(GetLittleEndian(IndexToUInt(offset)));
  }

  for (const auto block : this->sorted_list)
  {
    lump_data.push_back(GetLittleEndian(IndexToUInt(block)));
  }

  io.AddToLump("XBM1\0\0\0\0", 8);
  io.AddToLump(lump_data.data(), sizeof(uint32_t) * lump_data.size());
}

template <size_t NumSize, size_t ExtraBytes>
void PrintStuff1(std::span<const BlockList> c, std::string_view f)
{
  const size_t HeaderSize = 4 * NumSize;
  const size_t OffsetListSize = c.size() * NumSize;
  size_t TotalSize = ExtraBytes + HeaderSize + OffsetListSize;

  PrintLine(Log::NORMAL, "[{}]   Header and offset list take up {} bytes", f, TotalSize);
}

template <size_t NumSize, size_t ExtraBytes>
void PrintStuff2(std::span<const BlockList> c, std::span<const size_t> l, std::string_view f, std::string_view n)
{
  const size_t HeaderSize = 4 * NumSize;
  const size_t OffsetListSize = c.size() * NumSize;
  size_t HeaderAndOffsetListSize = ExtraBytes + HeaderSize + OffsetListSize;

  size_t BlockListSize = l.size() * NumSize;
  size_t TotalSize = HeaderAndOffsetListSize + BlockListSize;

  PrintLine(Log::NORMAL, "[{}]   The {} blockmap takes up ({} + {}) {} total bytes", f, n, HeaderAndOffsetListSize,
            BlockListSize, TotalSize);
}

void PutBlockmap(WadIO &io, Level &level)
{
  if (level.skip_bmap)
  {
    io.CopyLump(level.lumps.blockmap);
    return;
  }

  const auto mark = Benchmarker(__func__);

  BlockMap bmap;
  io.CreateEmptyLump("BLOCKMAP");

  // just leave an empty blockmap lump
  if (level.linedefs.empty())
  {
    return;
  }

  bmap.Init(level, 0, 0);
  bmap.Create(level);
  bmap.FlattenUncompressed();
  bmap.Deduplicate();
  bmap.FlattenDeduplicated();
  bmap.SortCells();
  bmap.FlattenSorted();
  // TODO: bmap.SubBlock();
  // TODO: bmap.FlattenSubBlock();

  RaiseValue(bmap.format, config.bmap_format);
  bmap.CheckFormatBlockMap();

  switch (bmap.format)
  {
  case BlockmapFormat::DoomBSP:
    bmap.Write_DoomBSP(io);
    break;
  case BlockmapFormat::XBM1:
    bmap.Write_XBM1(io);
    break;
  default:
    // how did we get here
    // leave an empty blockmap lump
    PrintLine(Log::WARN, "[{}] Blockmap overflowed (lump will be empty)", __func__);
    config.total_warnings++;
    break;
  }

  if (config.verbose)
  {
    PrintLine(Log::NORMAL, "[{}] Total cells count: {}", __func__, bmap.cells.size());

    PrintLine(Log::NORMAL, "[{}] On the DoomBSP format:", __func__);
    PrintStuff1<sizeof(uint16_t), 0>(bmap.cells, __func__);
    PrintStuff2<sizeof(uint16_t), 0>(bmap.cells, bmap.unpacked_list, __func__, "unpacked");
    PrintStuff2<sizeof(uint16_t), 0>(bmap.cells, bmap.deduped_list, __func__, "deduped");
    PrintStuff2<sizeof(uint16_t), 0>(bmap.cells, bmap.sorted_list, __func__, "sorted");

    PrintLine(Log::NORMAL, "[{}] On the XBM1 format:", __func__);
    constexpr size_t PrefixSize = sizeof("XBM1\0\0\0\0") - OFF_BY_ONE;
    PrintStuff1<sizeof(uint32_t), PrefixSize>(bmap.cells, __func__);
    PrintStuff2<sizeof(uint32_t), PrefixSize>(bmap.cells, bmap.unpacked_list, __func__, "unpacked");
    PrintStuff2<sizeof(uint32_t), PrefixSize>(bmap.cells, bmap.deduped_list, __func__, "deduped");
    PrintStuff2<sizeof(uint32_t), PrefixSize>(bmap.cells, bmap.sorted_list, __func__, "sorted");
  }

  bmap.Free();
}
