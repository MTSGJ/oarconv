#ifndef  __JBXL_OS_LINDEN_TREE_H_
#define  __JBXL_OS_LINDEN_TREE_H_

/**
@brief   リンデンツリー（PCode Tree/NewTree）のメッシュ生成．Second Life Viewer のコードを移植したもの．

@file    LindenTree.h
@author  Fumi.Iseki
@date    2026 12/27

@sa Viewer_Source: indra/newview/llvotree.cpp, indra/newview/llvotree.h
@sa Viewer_Source: indra/newview/noise.cpp,    indra/newview/noise.h
@sa Viewer_Source: indra/newview/app_settings/trees.xml
*/

/*
 * This file contains code copied and ported from the Second Life Viewer Source Code
 * (https://github.com/secondlife/viewer, commit e88338301a9f8ef8f2b32cd49eebe757309c5531).
 *   - The species parameters (LindenTreeSpecies) are copied from indra/newview/app_settings/trees.xml.
 *   - The constants and the structure of the tree data are taken from indra/newview/llvotree.h, llvotree.cpp.
 * See LindenTree.cpp for the details. This file is distributed under the LGPL version 2.1 only.
 * See also Licenses/SecondLifeViewer.License/.
 *
 * $LicenseInfo:firstyear=2002&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2010, Linden Research, Inc.
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *
 * Linden Research, Inc., 945 Battery Street, San Francisco, CA  94111  USA
 * $/LicenseInfo$
 */

#include "Vector.h"
#include "ContourBaseData.h"


#define  LINDEN_TREE_SPECIES_NUM    21      ///< trees.xml の樹種の数（species_id 0〜20）
#define  LINDEN_TREE_LOD_NUM        4       ///< LLVOTree::sMAX_NUM_TREE_LOD_LEVELS
#define  LINDEN_TREE_MAX_SLICES     10      ///< LLVOTree::sLODSlices[0]


namespace  jbxl {


/**
樹種のパラメータ．LLVOTree::TreeSpeciesData と trees.xml に対応する．
depth, trunk_depth は，ビューアーと同じく trees.xml の値の整数部分（"3.0" なら 3）．
*/
struct  LindenTreeSpecies
{
    const char* name;
    const char* texture_id;
    float  droop;
    float  twist;
    float  branches;
    int    depth;
    float  scale_step;
    int    trunk_depth;
    float  branch_length;
    float  trunk_length;
    float  leaf_scale;
    float  billboard_scale;
    float  billboard_ratio;
    float  trunk_aspect;
    float  branch_aspect;
    float  leaf_rotate;
    float  noise_mag;
    float  noise_scale;
    float  taper;
    float  repeat_z;
};


extern const LindenTreeSpecies  LindenTreeSpeciesTable[LINDEN_TREE_SPECIES_NUM];


/**
リンデンツリーの三角ポリゴンデータ（頂点 3個で 1ポリゴン）．座標は木のローカル座標系．
ビューアーの LLVOTree::updateMesh() と同じく，Z軸周りに 90度回転済み．
オブジェクトのスケール（|scale|*0.05 の一様スケール），回転，位置は含まない．
*/
class  LindenTreeMesh
{
public:
    int  num;                       ///< 頂点の数（3の倍数）
    int  size;                      ///< 確保した配列の大きさ
    Vector<double>*  vertex;
    Vector<double>*  normal;
    UVMap<double>*   texcrd;

public:
    LindenTreeMesh(void) { num = size = 0; vertex = normal = NULL; texcrd = NULL;}
    virtual ~LindenTreeMesh(void) { free();}

    // 配列を所有するので，コピーを禁止する
    LindenTreeMesh(const LindenTreeMesh&) = delete;
    LindenTreeMesh& operator=(const LindenTreeMesh&) = delete;

    void  free(void);
    bool  reserve(int n);
};


int   LindenTreeSpeciesIndex(int state);
bool  GenerateLindenTreeMesh(int species, LindenTreeMesh& mesh, int lod=0);


}       // namespace


#endif
