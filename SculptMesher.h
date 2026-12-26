#ifndef  __JBXL_SCULPT_MESHER_H_
#define  __JBXL_SCULPT_MESHER_H_

/**
@brief   This is rewrite code from SculptMesh.cs of OpenSim for JunkBox_Lib.

@file    SculptMesher.h
@author  Fumi.Iseki  fumi.hax@gmail.com
@version 2.0
@date    2026/12/17

@sa http://opensimulator.org/
@sa http://wiki.secondlife.com/wiki/Sculpted_Prims:_Technical_Explanation
@sa OpenSim/Region/Physics/Meshing/SculptMesh.cs
@sa Viewer_Source: indra\llmath\llvolume.cpp: sculptGenerateMapVertices()
@sa Viewer_Source: indra\newview\llviewertexture.cpp, indra\newview\llvovolume.cpp
*/


/*
 * see also http://opensimulator.org/
 * see also http://wiki.secondlife.com/wiki/Sculpted_Prims:_Technical_Explanation
 * see also OpenSim/Region/Physics/Meshing/SculptMesh.cs
 * see also Viewer_Source: indra\llmath\llvolume.cpp: sculptGenerateMapVertices()
 *
 * OpenSim CONTRIBUTORS.TXT is in Licenses/OpenSim.License directory.
 */

/*
 * Copyright (c) Contributors
 * See CONTRIBUTORS.TXT for a full list of copyright holders.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *     * Redistributions of source code must retain the above copyright
 *       notice, this list of conditions and the following disclaimer.
 *     * Redistributions in binary form must reproduce the above copyright
 *       notice, this list of conditions and the following disclaimer in the
 *       documentation and/or other materials provided with the distribution.
 *     * Neither the name of the OpenSimulator Project nor the
 *       names of its contributors may be used to endorse or promote products
 *       derived from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE DEVELOPERS ``AS IS'' AND ANY
 * EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
 * WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED. IN NO EVENT SHALL THE CONTRIBUTORS BE LIABLE FOR ANY
 * DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 * (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
 * LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
 * ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
 * SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

/*
 * The sampling of the sculpt map (SculptMesh::Image2Coords(), SculptMesh::GetSculptResolution())
 * and the stitching of the normals (SculptMesh::ComputeTriNormals()) are ported from
 * Second Life Viewer Source Code: indra/llmath/llvolume.cpp
 *   (sculpt_calc_mesh_resolution(), LLVolume::sculptGenerateMapVertices(),
 *    LLProfile::genNGon(), LLPath::genNGon(), LLVolumeFace::createSide())
 * and the handling of large sculpt maps (full resolution up to MAX_IMAGE_SIZE, placeholder above it)
 * follows indra/newview/llviewertexture.cpp, indra/newview/llvovolume.cpp, indra/llimage/llimage.h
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

#include <vector>
#include <algorithm>

#include "ContourBaseData.h"
#include "Gdata.h"

#include "LogDocTool.h"


#define  SCULPT_TYPE_NONE       0
#define  SCULPT_TYPE_SPHERE     1
#define  SCULPT_TYPE_TORUS      2
#define  SCULPT_TYPE_PLANE      3
#define  SCULPT_TYPE_CYLINDER   4
#define  SCULPT_TYPE_MESH       5
#define  SCULPT_TYPE_INVERT     64
#define  SCULPT_TYPE_MIRROR     128

// SL Viewer (llimage.h: MAX_IMAGE_SIZE) では，これより大きい画像はアセットが無いものとして扱われる．
// スカルプトマップはフル解像度（discard 0）で読み込まれ，4096以下なら縮小されない．
#define  SCULPT_MAX_IMAGE_SIZE  4096

// SL Viewer (llvolume.cpp: LLVolume::sculpt()) では，スカルプトマップから生成した（スケール適用前の）メッシュの表面積
// (LLVolume::sculptGetSurfaceArea()) がこの範囲外の場合は，代わりの球 (sculptGenerateSpherePlaceholder()) が表示される．
// 例えば一様な画像では全頂点が 1点に集まり，表面積は 0 になる．
#define  SCULPT_MIN_AREA        0.002
#define  SCULPT_MAX_AREA        384.0

#define  SCULPT_IMAGE_ERROR     -1
#define  SCULPT_IMAGE_NORMAL    0
#define  SCULPT_IMAGE_MIRROR    1



namespace  jbxl {


typedef std::vector<UVMap<double> >       SCULPT_UVMAP_ARRAY;
typedef std::vector<Vector<double> >      SCULPT_VECTOR_ARRAY;
typedef std::vector<SCULPT_VECTOR_ARRAY>  SCULPT_IMAGE_ARRAY;



//
// データの保持は２通り
// データ毎に保持： coords, normals, uvs
// 三角ポリゴンとして保持: sculptTriIndex, sculptTriArray
//
class SculptMesh
{
public:
    SCULPT_VECTOR_ARRAY coords;
    SCULPT_VECTOR_ARRAY normals;
    SCULPT_UVMAP_ARRAY  uvs;

    CONTOUR_TRIINDX_ARRAY sculptTriIndex;
    CONTOUR_TRIDATA_ARRAY sculptTriArray;

    SCULPT_IMAGE_ARRAY  sculptImage;

    int   type;

    bool  invert;       // SL viewer の reverse_horizontal (invert XOR mirror)
    bool  mirror;

    // UV Map
    bool  flipUV;
    bool  flipU;
    bool  flipV;

public:
    SculptMesh(int typ=SCULPT_TYPE_SPHERE) { init(typ);}
    virtual ~SculptMesh(void) {}

    void  init(int typ=SCULPT_TYPE_SPHERE);
    void  free(void) { clear();}
    void  clear(void);
    void  clear_data(void);
    void  clear_image(void);

    void  set_type (int typ);

public:
    MSGraph<double> MakeSculptImage(MSGraph<uByte> grd);

    bool  Image2Coords(MSGraph<uByte> grd);
    void  GenerateMeshData(void);

    void  ComputeTriNormals(int xs, int ys);
    void  SetupTriArray(void);

    SculptMesh  Copy(void) { return SculptMesh(*this);}

    void  execShift(double x, double y, double z);
    void  execScale(double x, double y, double z);
    void  execRotate(Quaternion<double> q);

    void  execFlipUV(void){int sz=(int)uvs.size();for(int i=0;i<sz;i++){uvs[i].u=1.0f-uvs[i].u;uvs[i].v=1.0f-uvs[i].v;}}
    void  execFlipU(void) {int sz=(int)uvs.size();for(int i=0;i<sz;i++){uvs[i].u=1.0f-uvs[i].u;}}
    void  execFlipV(void) {int sz=(int)uvs.size();for(int i=0;i<sz;i++){uvs[i].v=1.0f-uvs[i].v;}}

    void  GetSculptResolution(int width, int height, int* sizeS, int* sizeT);
    double GetSurfaceArea(void);    ///< Image2Coords() 後の頂点の格子の表面積（SL Viewer と同じ計算）．計算できない場合は -1.0
};


}


#endif
