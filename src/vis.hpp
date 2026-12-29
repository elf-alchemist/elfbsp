//------------------------------------------------------------------------------
//
//  ELFBSP
//
//------------------------------------------------------------------------------
//
//  Copyright 2026 FellOffFuji
//  Copyright 2026 Michael Brown
//  Copyright 2025-2026 Guilherme Miranda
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

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

// VIS: generic 2D visibility checker over abstract surfaces, block-lines, and vis-portals

// Matrix layout: packed REJECT ((N * N + 7) / 8, 1 = blind) or row-aligned GL_PVS (((N + 7) / 8) * N, 1 = visible)

enum class VisMatrixLayout : uint8_t
{
  PackedBlind,
  RowAlignedVisible,
};

// Input geometry descriptors: surface count, block-lines, vis-portals, and run options

struct VisBlockLine
{
  double x1 = 0.0;
  double y1 = 0.0;
  double x2 = 0.0;
  double y2 = 0.0;
  size_t front = NO_INDEX;
  size_t back = NO_INDEX;
};

struct VisPortal
{
  double x1 = 0.0;
  double y1 = 0.0;
  double x2 = 0.0;
  double y2 = 0.0;
  size_t front = NO_INDEX;
  size_t back = NO_INDEX;
  // [fuji] prevents island merging across special-effect lines such as FX_NoReject
  bool blocks_group = false;
};

struct VisOptions
{
  VisMatrixLayout layout = VisMatrixLayout::PackedBlind;
  bool fast = false;
  bool verbose = false;
  bool debug = false;
  std::string_view label = "Vis";
};

struct VisInput
{
  size_t surface_count = 0;
  std::vector<VisBlockLine> block_lines;
  std::vector<VisPortal> vis_portals;
  VisOptions options;
};

// Main entry point returning the visibility bit-matrix

[[nodiscard]] std::vector<uint8_t> BuildVisibility(const VisInput &input);
