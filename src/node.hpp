//------------------------------------------------------------------------------
//
//  ELFBSP
//
//------------------------------------------------------------------------------
//
//  Copyright 2026      Guilherme Miranda
//  Copyright 2002-2006 Marisa Heit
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

#include "local.hpp"
#include "wad.hpp"

struct BuilderBSP
{
  BuilderBSP(WadIO &io, Level &level);
  Level &level;

  BspFormat bsp_format = BspFormat::XNOD;
  Node *root_node = nullptr;
  Subsector *root_sub = nullptr;
  std::vector<std::unique_ptr<Node>> nodes;
  std::vector<std::unique_ptr<Subsector>> subsecs;
  std::vector<std::unique_ptr<Segment>> segs;
  std::vector<size_t> leafs;
  void ExtractLeafs();

  size_t num_old_segs = 0;
  size_t num_new_segs = 0;
  Segment &SplitSeg(Segment &old_seg, double x, double y);
  Segment &CreateOneSeg(Linedef &line, Vertex *start, Vertex *end, const Sidedef &side, bool what_side);
  Segment *CreateSegs();

  static constexpr auto VertexMap_GridSize = 256;
  size_t vertex_map_columns = 0;
  size_t vertex_map_rows = 0;
  size_t num_old_vert = 0;
  size_t num_new_vert = 0;
  std::vector<std::vector<size_t>> vertex_grid;
  std::vector<std::unique_ptr<Vertex>> vertices;
  void ClearNewVertices();
  void PrepareVertices();
  [[nodiscard]] size_t GetVertexBlock(double x, double y) const;
  [[nodiscard]] size_t SelectVertexExact(Vertex &vert);
  [[nodiscard]] size_t SelectVertexClose(Vertex &vert);
  [[nodiscard]] size_t InsertVertex(Vertex &vert);

  Vertex &NewVertex()
  {
    auto *V = this->vertices.emplace_back(std::make_unique<Vertex>()).get();
    V->index = this->vertices.size() - 1;
    return *V;
  }

  Node &NewNode()
  {
    return *this->nodes.emplace_back(std::make_unique<Node>());
  }

  Subsector &NewSubsec()
  {
    return *this->subsecs.emplace_back(std::make_unique<Subsector>());
  }

  Segment &NewSeg()
  {
    return *this->segs.emplace_back(std::make_unique<Segment>());
  }

  void FreeVertices()
  {
    this->vertices.clear();
  }

  void FreeNodes()
  {
    this->nodes.clear();
  }

  void FreeSubsecs()
  {
    this->subsecs.clear();
  }

  void FreeSegs()
  {
    this->segs.clear();
  }
};
