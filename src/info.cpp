//------------------------------------------------------------------------------
//
//  ELFBSP
//
//------------------------------------------------------------------------------
//
//  Copyright 2026 Guilherme Miranda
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

#include <filesystem>
#include <format>
#include <fstream>

#include "blockmap.hpp"
#include "core.hpp"
#include "local.hpp"

// Some knowledge taken from ZenNode's BSPInfo (C) 1995-2004 Marc Rousseau
struct AnalysisDataBSP
{
  size_t vertex = 0;  // Original set of vertices
  size_t lines = 0;   // Original set of linedefs
  size_t sides = 0;   // Original set of sidedefs
  size_t sectors = 0; // Original set of sectors

  size_t bsp_vertex = 0; // BSP-generated set of vertices
  size_t nodes = 0;      // Each node of BSP tree, bounding box for culling
  size_t subsecs = 0;    // Leaves of the tree, points to a set of segs
  size_t segs = 0;       // Segments, actually used for rendering
  size_t splits = 0;     // Difference between segments and sidedefs

  size_t left_depth = 0;      // Maximum depth on the left side of the tree
  size_t right_depth = 0;     // Maximum depth on the right side of the tree
  double average_depth = 0.0; // Arithmetic mean depth
  size_t optimal_depth = 0;   // Optimal depth for a tree of N leaves
  double tree_balance = 0.0;  // Balance factor

  double worst_case_ratio = 0.0; // Best possible tree
  double tree_quality = 0.0;     // Tree's actual figure of merit
};

struct AnalysisDataBlockmap
{
  bool do_zero = false; // Built using the zero index assumption
  size_t lines = 0;     // Total amount of linedefs in the level

  int16_t min_x = 0; // Level's bounding box lines
  int16_t min_y = 0; //
  int16_t max_x = 0; //
  int16_t max_y = 0; //

  int16_t origin_x = 0; // Level's North-western most point ...
  int16_t origin_y = 0; // ... where min_x and min_y meet
  byte offset_x = 0;    // Negative offset applied to min X,Y ...
  byte offset_y = 0;    // ... bringing the origin a little further out

  size_t num_columns = 0;      // How wide
  size_t num_rows = 0;         // How tall
  size_t num_blocks = 0;       // How many
  size_t num_blocks_empty = 0; // How many had no lines add
  size_t num_dupes = 0;        // How many duplicate block lists were cut down

  size_t unpacked_list_length = 0; // Length of the block list array.
  size_t deduped_list_length = 0;  // Independent of int16 or int32.
  size_t sorted_list_length = 0;   //

  size_t unpacked_largest_offset = 0; // Largest offset in each stage ...
  size_t deduped_largest_offset = 0;  // ... because vanilla cares about offset ...
  size_t sorted_largest_offset = 0;   // ... not actual byte sizes

  size_t unpacked_size_doombsp = 0; // Length of the lump in bytes.
  size_t deduped_size_doombsp = 0;  // Using the original int16-based format ...
  size_t sorted_size_doombsp = 0;   // ... from DoomBSP.

  size_t unpacked_size_xbm1 = 0; // Length of the lump in bytes.
  size_t deduped_size_xbm1 = 0;  // Using the newer int32-based format ...
  size_t sorted_size_xbm1 = 0;   // ... from ELFBSP.

  double compression_ratio = 0; // Compared byte sizes from unpacked to final build
};

//-----------------------------------------------------------------------------

static constexpr auto csv_extension_bsp = "bsp.csv";
static constexpr auto csv_extension_blockmap = "blockmap.csv";

static std::vector<std::string> analysis_csv_bsp;
static std::vector<std::string> analysis_csv_blockmap;

//-----------------------------------------------------------------------------

static void FileClear(const std::filesystem::path &filename)
{
  const std::ofstream file(filename);
}

void AnalysisSetup_BSP(std::string_view filename)
{
  const auto csv_path = std::filesystem::path(filename).replace_extension(csv_extension_bsp);

  FileClear(csv_path);

  const std::string line =
      "map,is_fast,split_cost,old_vertex,lines,sides,sectors,new_vertex,nodes,subsecs,segs,splits,left_depth,"
      "right_depth,average_depth,optimal_depth,tree_balance,worst_case_ratio,tree_quality";
  analysis_csv_bsp.push_back(line);
}

void AnalysisSetup_Blockmap(std::string_view filename)
{
  const auto csv_path = std::filesystem::path(filename).replace_extension(csv_extension_blockmap);

  FileClear(csv_path);

  const std::string line =
      "map,do_zero,lines,min_x,min_y,max_x,max_y,origin_x,origin_y,offset_x,offset_y,num_columns,num_rows,num_blocks,"
      "num_blocks_empty,num_dupes,unpacked_list_length,deduped_list_length,sorted_list_length,unpacked_largest_offset,"
      "deduped_largest_offset,sorted_largest_offset,unpacked_size_doombsp,deduped_size_doombsp,sorted_size_doombsp,"
      "unpacked_size_xbm1,deduped_size_xbm1,sorted_size_xbm1,compression_ratio";
  analysis_csv_blockmap.push_back(line);
}

//-----------------------------------------------------------------------------

// writes out for current file
void AnalysisWrite_BSP(std::string_view filename)
{
  const auto mark = Benchmarker(__func__);
  const auto csv_path_bsp = std::filesystem::path(filename).replace_extension(csv_extension_bsp);
  auto csv_file_bsp = std::ofstream(csv_path_bsp, std::ios::app); // Append to fresh CSV
  if (!csv_file_bsp.is_open())
  {
    PrintLine(Log::WARN, "[{}] Couldn't open file {} for writing.", __func__, csv_path_bsp.string());
    return;
  }

  for (const auto &line_bsp : analysis_csv_bsp)
  {
    csv_file_bsp << line_bsp << '\n';
  }
  csv_file_bsp.close();

  // Flush out from memory
  analysis_csv_bsp.clear();
  PrintLine(Log::NORMAL, "[{}] Successfully wrote BSP analysis data to CSV file {}.", __func__, csv_path_bsp.string());
}

// writes out for current file
void AnalysisWrite_Blockmap(std::string_view filename)
{
  const auto mark = Benchmarker(__func__);
  const auto csv_path_blockmap = std::filesystem::path(filename).replace_extension(csv_extension_blockmap);
  auto csv_file_blockmap = std::ofstream(csv_path_blockmap, std::ios::app); // Append to fresh CSV
  if (!csv_file_blockmap.is_open())
  {
    PrintLine(Log::WARN, "[{}] Couldn't open file {} for writing.", __func__, csv_path_blockmap.string());
    return;
  }

  for (const auto &line_blockmap : analysis_csv_blockmap)
  {
    csv_file_blockmap << line_blockmap << '\n';
  }
  csv_file_blockmap.close();

  // Flush out from memory
  analysis_csv_blockmap.clear();
  PrintLine(Log::NORMAL, "[{}] Successfully wrote Blockmap analysis data to CSV file {}.", __func__,
            csv_path_blockmap.string());
}

//-----------------------------------------------------------------------------

static void ComputeTotalBspHeights(const Node *node, size_t depth, double &leaf_depth_sum)
{
  if (!node)
  {
    return;
  }

  depth++;

  if (!node->l.node)
  {
    leaf_depth_sum += static_cast<double>(depth);
  }
  else
  {
    ComputeTotalBspHeights(node->l.node, depth, leaf_depth_sum);
  }

  if (!node->r.node)
  {
    leaf_depth_sum += static_cast<double>(depth);
  }
  else
  {
    ComputeTotalBspHeights(node->r.node, depth, leaf_depth_sum);
  }
}

void AnalysisGenerate_BSP(const WadIO &io, Level &level)
{
  const auto mark = Benchmarker(__func__);
  const auto generate_analysis_data = [&io, &level](bool is_fast, size_t split_cost) -> auto
  {
    AnalysisDataBSP data;
    Node *analysis_node = nullptr;
    Subsector *analysis_sub = nullptr;
    Segment *analysis_seg = nullptr;

    // Using 'double's to get around strict type casting
    // and implicit conversion warnings
    double left_size = 0.0;
    double right_size = 0.0;
    double total_depth_sum = 0.0;

    double num_leafs = 0.0;
    double optimal_depth = 0.0;
    double expected_leafs_for_optimal_depth = 0.0;

    // external path length
    double min_epl = 0.0;
    double max_epl = 0.0;

    MapBoundBox dummy = {.maxy = 0, .miny = 0, .minx = 0, .maxx = 0};
    analysis_seg = CreateSegs(level);
    BuildNodes(level, analysis_seg, 0, dummy, analysis_node, analysis_sub, static_cast<double>(split_cost), is_fast, true);

    data.vertex = level.num_old_vert;
    data.lines = level.linedefs.size();
    data.sides = level.sidedefs.size();
    data.sectors = level.sectors.size();

    data.bsp_vertex = level.num_new_vert;
    data.nodes = level.nodes.size();
    data.subsecs = level.subsecs.size();
    data.segs = level.segs.size();

    // TODO: sidedef math should account for non-seg-generating sides, actually
    data.splits = level.segs.size() - level.sidedefs.size();
    num_leafs = static_cast<double>(data.subsecs);

    ComputeTotalBspHeights(analysis_node, 0, total_depth_sum);
    data.left_depth = ComputeBspHeight(analysis_node->l.node);
    data.right_depth = ComputeBspHeight(analysis_node->r.node);

    left_size = static_cast<double>(data.left_depth);
    right_size = static_cast<double>(data.right_depth);

    data.average_depth = total_depth_sum / num_leafs;

    optimal_depth = ceil(log2(num_leafs));

    data.optimal_depth = static_cast<size_t>(optimal_depth);
    data.tree_balance = (left_size < right_size) ? left_size / right_size : right_size / left_size;

    // math pulled from Marc Rousseau's BSPInfo utility
    expected_leafs_for_optimal_depth = pow(2, static_cast<double>(data.optimal_depth)); // 2 to the power N
    min_epl = num_leafs * (optimal_depth + 1) - expected_leafs_for_optimal_depth;
    max_epl = num_leafs * ((num_leafs - 1) / 2 + 1) - 1;
    data.worst_case_ratio = min_epl / max_epl;
    data.tree_quality = ((min_epl / total_depth_sum) - data.worst_case_ratio) / (1 - data.worst_case_ratio);

    const std::string line =
        std::format("{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{}", io.LumpName(level.lumps.label), is_fast,
                    split_cost, data.vertex, data.lines, data.sides, data.sectors, data.bsp_vertex, data.nodes, data.subsecs,
                    data.segs, data.splits, data.left_depth, data.right_depth, data.average_depth, data.optimal_depth,
                    data.tree_balance, data.worst_case_ratio, data.tree_quality);
    analysis_csv_bsp.push_back(line);

    level.FreeNodes();
    level.FreeSubsecs();
    level.FreeSegs();
    ClearNewVertices(level);
  };

  // normal mode, and fast mode
  for (size_t is_fast = 0; is_fast <= 1; is_fast++)
  {
    // across all split costs
    for (size_t split_cost = 1; split_cost <= 32; split_cost++)
    {
      generate_analysis_data(is_fast != 0, split_cost);
      PrintLine(Log::NORMAL, "[{}] Analyzed {}, {} mode, split cost factor of {}", __func__, io.LumpName(level.lumps.label),
                is_fast ? "fast" : "normal", split_cost);
    }
  }
}

void AnalysisGenerate_Blockmap(const WadIO &io, const Level &level, byte &best_x, byte &best_y, bool &doing_zero)
{
  const auto mark = Benchmarker(__func__);

  auto bmap = BlockMap();
  bmap.logging = false;

  size_t best_offset = NO_INDEX;

  const auto generate_analysis_data = [&](bool do_zero, byte x, byte y) -> auto
  {
    AnalysisDataBlockmap data;

    bmap.Init(level, do_zero, x, y);
    bmap.Create(level);

    bmap.FlattenUncompressed();
    bmap.Deduplicate();
    bmap.FlattenDeduplicated();
    bmap.SortCells();
    bmap.FlattenSorted();

    data.lines = level.linedefs.size();
    data.offset_x = x;
    data.offset_y = y;
    data.min_x = bmap.minx;
    data.min_y = bmap.miny;
    data.max_x = bmap.maxx;
    data.max_y = bmap.maxy;
    data.origin_x = bmap.origin_x;
    data.origin_y = bmap.origin_y;
    data.num_columns = bmap.columns;
    data.num_rows = bmap.rows;
    data.num_blocks = bmap.BlockCount();
    data.num_blocks_empty = bmap.empty_count;

    data.unpacked_list_length = bmap.unpacked_list.size();
    data.deduped_list_length = bmap.deduped_list.size();
    data.sorted_list_length = bmap.sorted_list.size();

    data.unpacked_largest_offset = LargestElement(bmap.unpacked_offsets).second;
    data.deduped_largest_offset = LargestElement(bmap.deduped_offsets).second;
    data.sorted_largest_offset = LargestElement(bmap.sorted_offsets).second;

    data.unpacked_size_doombsp = (bmap.InitialIndex() + bmap.unpacked_list.size()) * sizeof(uint16_t);
    data.deduped_size_doombsp = (bmap.InitialIndex() + bmap.deduped_list.size()) * sizeof(uint16_t);
    data.sorted_size_doombsp = (bmap.InitialIndex() + bmap.sorted_list.size()) * sizeof(uint16_t);

    data.unpacked_size_xbm1 = (bmap.InitialIndex() + bmap.unpacked_list.size()) * sizeof(uint32_t) + sizeof("XBMA\0\0\0");
    data.deduped_size_xbm1 = (bmap.InitialIndex() + bmap.deduped_list.size()) * sizeof(uint32_t) + sizeof("XBMA\0\0\0");
    data.sorted_size_xbm1 = (bmap.InitialIndex() + bmap.sorted_list.size()) * sizeof(uint32_t) + sizeof("XBMA\0\0\0");

    data.compression_ratio = bmap.ListCompressionRatio();

    if (data.sorted_largest_offset < best_offset)
    {
      best_offset = data.sorted_largest_offset;
      best_x = x;
      best_y = y;
      doing_zero = do_zero;
      PrintLine(
          Log::NORMAL,
          "[AnalysisGenerate_Blockmap] New best blockmap length of {} with last offset of {}! Offset pair found at ({}, {}) {}",
          bmap.InitialIndex() + data.sorted_list_length, //
          best_offset,                                   //
          best_x,                                        //
          best_y,                                        //
          do_zero ? "[Yes Zero]" : "[No Zero]");
    }

    const std::string line =
        std::format("{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{}",
                    io.LumpName(level.lumps.label), do_zero, data.lines, data.min_x, data.min_y, data.max_x, data.max_y,
                    data.origin_x, data.origin_y, data.offset_x, data.offset_y, data.num_columns, data.num_rows,
                    data.num_blocks, data.num_blocks_empty, data.num_dupes, data.unpacked_list_length, data.deduped_list_length,
                    data.sorted_list_length, data.unpacked_largest_offset, data.deduped_largest_offset,
                    data.sorted_largest_offset, data.unpacked_size_doombsp, data.deduped_size_doombsp, data.sorted_size_doombsp,
                    data.unpacked_size_xbm1, data.deduped_size_xbm1, data.sorted_size_xbm1, data.compression_ratio);
    analysis_csv_blockmap.push_back(line);

    bmap.Free();
  };

  const byte step = config.fast ? 4 : 1;

  for (const auto do_zero : {true, false})
  {
    for (byte x = 0; x <= 127; x += step)
    {
      for (byte y = 0; y <= 127; y += step)
      {
        generate_analysis_data(do_zero, x, y);
      }
    }
  }

  PrintLine(Log::NORMAL, "[{}] Found ultimately best offset of ({}, {}) {} using with a step size of {} ({})",
            __func__,                                                    //
            best_x,                                                      //
            best_y,                                                      //
            doing_zero ? "[Yes Zero]" : "[No Zero]",                     //
            step,                                                        //
            config.fast ? "fast and good enough" : "slow and thorough"); //
}

//-----------------------------------------------------------------------------
