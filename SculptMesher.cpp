/**
@brief   Rewritten from SculptMesh.cs of OpenSim for OAR Converter.

@file    SculptMesher.cpp
@author  Fumi.Iseki  iseki@solar-system.tuis.ac.jp
@version 2.1
@date    2027/01/01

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
 * We got advice from Janus Dugong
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

#include "SculptMesher.h"


using namespace jbxl;



///////////////////////////////////////////////////////////////////////////////////////////////
//
// ScupltMesh Class
//

void  SculptMesh::init(int typ)
{
    clear();

    flipUV = false;
    flipU  = false;
    flipV  = false;
    //
    set_type(typ);
}


void  SculptMesh::clear(void)
{
    clear_data();
    clear_image();
}


void  SculptMesh::clear_data(void)
{
    coords.clear();
    normals.clear();
    uvs.clear();

    sculptTriIndex.clear();
    sculptTriArray.clear();
}


void  SculptMesh::clear_image(void)
{
    int rnum = (int)sculptImage.size();
    for (int i=0; i<rnum; i++) {
        sculptImage[i].clear();
    }
    sculptImage.clear();
}


void  SculptMesh::set_type(int stype)
{
    int chkinv, chkmir;
    invert = false;
    mirror = false;

    type   = stype & 0x07;      // 0000 0111    
    chkinv = stype & 0x40;      // 0100 0000 (64)
    chkmir = stype & 0x80;      // 1000 0000 (128)

    if (chkinv!=0) invert = true;
    if (chkmir!=0) mirror = true;
    if (mirror) invert = !invert;
}


//
// スカルプト画像の色の並び．offsetA: アルファチャンネルが先頭にある場合のオフセット，reverse: true なら BGR
// サポートしていない色の形式の場合は false
//
static bool  sculpt_color_layout(MSGraph<uByte>& grd, int* offsetA, bool* reverse)
{
    int psize = grd.xs*grd.ys;
    *offsetA = 0;
    *reverse = false;

    if (grd.color==GRAPH_COLOR_RGB || grd.color==GRAPH_COLOR_RGBA) {
        // nop
    }
    else if (grd.color==GRAPH_COLOR_XRGB || grd.color==GRAPH_COLOR_ARGB) {
        if (grd.zs==4) *offsetA = psize;
    }
    else if (grd.color==GRAPH_COLOR_BGR  || grd.color==GRAPH_COLOR_BGRA) {
        *reverse = true;
    }
    else if (grd.color==GRAPH_COLOR_XBGR || grd.color==GRAPH_COLOR_ABGR) {
        if (grd.zs==4) *offsetA = psize;
        *reverse = true;
    }
    else {
        return false;         // none supported color mode
    }
    return true;
}


MSGraph<double> SculptMesh::MakeSculptImage(MSGraph<uByte> grd)
{
    MSGraph<double> sculpt;
    sculpt.state = SCULPT_IMAGE_ERROR;
    if (grd.isNull() || grd.zs<3) return sculpt;

    int psize = grd.xs*grd.ys;

    double pixScale = 1.0/255.0;   // SL Viewer: [0..255] -> [-0.5..0.5]
    int    offsetA = 0;            // アルファチャンネルが存在する場合のオフセット
    bool   reverse = false;        // true: BGR
    if (!sculpt_color_layout(grd, &offsetA, &reverse)) return sculpt;

    sculpt.getm(grd.xs, grd.ys, 3);
    if (sculpt.isNull()) {
        PRINT_MESG("SculptMesh::MakeSculptImage(): ERROR: no more memory! (%d, %d)\n", grd.xs, grd.ys);
        sculpt.state = SCULPT_IMAGE_ERROR;
        return sculpt;
    }

    for (int j=0; j<grd.ys; j++) {
        int offsetYS = j * grd.xs;
        int offsetYY = offsetYS + offsetA;
        //
        for (int i=0; i<grd.xs; i++) {
            int offsetS = i + offsetYS;
            int offsetX = i + offsetYY;
            double rval = (double)grd.gp[offsetX];              // R
            double gval = (double)grd.gp[offsetX + psize];      // G
            double bval = (double)grd.gp[offsetX + psize * 2];  // B
            //
            if (reverse) {
                double swap = rval;
                rval = bval;
                bval = swap;
            }

            sculpt.gp[offsetS          ] = rval * pixScale - 0.5;
            sculpt.gp[offsetS + psize  ] = gval * pixScale - 0.5;
            sculpt.gp[offsetS + psize*2] = bval * pixScale - 0.5;
        }
    }
    sculpt.state = SCULPT_IMAGE_NORMAL;

    return sculpt;
}


//
// SL Viewer (indra/llmath/llvolume.cpp: LLVolume::sculptGenerateMapVertices()) と同じ方法で頂点をサンプリングする．
//   ・メッシュの解像度は sculpt_calc_mesh_resolution() と同じ（最高 LOD: 32x32 = 1024頂点）．
//   ・Viewer の画像データは下の行から格納されている（Y方向が反転）ので，画像の行は H-1-y で参照する．
//   ・sculptImage[j][i] の j は画像の上から下（SL の path 方向の逆順），i は画像の左から右．
//   ・Viewer の reverse_horizontal (invert XOR mirror) は，列の並びは変えずに三角形の向き（invert）で処理する．
//     UV も Viewer と同じく画像の列の位置に対応するので，結果は Viewer と同じになる．
//   ・使用するのは高々 33x33 の画素なので，画像全体を変換（MakeSculptImage()）せずに，必要な画素だけを読む．
//
bool  SculptMesh::Image2Coords(MSGraph<uByte> grd)
{
    if (grd.isNull() || grd.zs<3) return false;

    int  offsetA = 0;           // アルファチャンネルが存在する場合のオフセット
    bool reverse = false;       // true: BGR
    if (!sculpt_color_layout(grd, &offsetA, &reverse)) return false;

    double pixScale = 1.0/255.0;   // SL Viewer: [0..255] -> [-0.5..0.5]
    int  width  = grd.xs;
    int  height = grd.ys;
    int  psize  = width*height;

    int  sizeS, sizeT;
    GetSculptResolution(width, height, &sizeS, &sizeT);
    if (sizeS<2 || sizeT<2) {
        PRINT_MESG("SculptMesh::Image2Coords(): WARNING: sculpt image is too small (%d, %d)\n", width, height);
        return false;
    }

    clear_image();

    for (int j=0; j<sizeS; j++) {
        int s = sizeS - 1 - j;              // SL の path 方向のインデックス
        SCULPT_VECTOR_ARRAY row;
        //
        for (int t=0; t<sizeT; t++) {
            unsigned int x = (unsigned int)((float)t/(float)(sizeT-1)*(float)width);
            unsigned int y = (unsigned int)((float)s/(float)(sizeS-1)*(float)height);

            if (y==0) {                                         // top row stitching
                if (type==SCULPT_TYPE_SPHERE) x = width/2;      // pinch
            }
            if (y==(unsigned int)height) {                      // bottom row stitching
                if (type==SCULPT_TYPE_TORUS) y = 0;             // wrap
                else                         y = height - 1;
                if (type==SCULPT_TYPE_SPHERE) x = width/2;      // pinch
            }
            if (x==(unsigned int)width) {                       // side stitching
                if (type==SCULPT_TYPE_SPHERE || type==SCULPT_TYPE_TORUS || type==SCULPT_TYPE_CYLINDER) x = 0;    // wrap
                else x = width - 1;
            }

            int offset  = (int)x + (height - 1 - (int)y)*width + offsetA;   // Viewer の画像は Y方向が反転している
            double rval = (double)grd.gp[offset];               // R
            double gval = (double)grd.gp[offset + psize];       // G
            double bval = (double)grd.gp[offset + psize*2];     // B
            if (reverse) {
                double swap = rval;
                rval = bval;
                bval = swap;
            }
            rval = rval * pixScale - 0.5;
            gval = gval * pixScale - 0.5;
            bval = bval * pixScale - 0.5;
            //
            if (mirror) row.push_back(Vector<double>(-rval, gval, bval));
            else        row.push_back(Vector<double>( rval, gval, bval));
        }
        sculptImage.push_back(row);
    }

    DEBUG_MODE PRINT_MESG("SculptMesh::Image2Coords(): image size = (%d, %d), mesh size = (%d, %d)\n", width, height, sizeT, sizeS);
    return true;
}


void  SculptMesh::GenerateMeshData(void)
{
    clear_data();

    if (sculptImage.size()==0) {
        PRINT_MESG("SculptMesh::GenerateMeshData(): WARNING: image data size is 0!\n");
        return;
    }

    // 継ぎ目と極の処理は Image2Coords() のサンプリングで済んでいる
    int xs = (int)sculptImage[0].size();
    int ys = (int)sculptImage.size();
    if (xs<2 || ys<2) {
        PRINT_MESG("SculptMesh::GenerateMeshData(): WARNING: mesh size is too small! (%d, %d)\n", xs, ys);
        return;
    }

    DEBUG_MODE PRINT_MESG("SculptMesh::GenerateMeshData(): Sculpt Type = %d, Size = (%d, %d)\n", type, xs, ys);

    //
    double du = 1.0/(xs-1);
    double dv = 1.0/(ys-1);
    int   p1, p2, p3, p4;

    for (int j=0; j<ys; j++) {
        for (int i=xs-1; i>=0; i--) {
            coords.push_back(sculptImage[j][i]);
            normals.push_back(Vector<double>(0.0, 0.0, 0.0));
            uvs.push_back(UVMap<double>(du*i, 1.0-dv*j));
        }
    }

    for (int j=1; j<ys; j++) {
        int jj = j*xs;
        for (int i=xs-1; i>0; i--) {
            p4 = i + jj;
            p3 = p4 - 1;
            p2 = p4 - xs;
            p1 = p3 - xs;

            ContourTriIndex t1, t2;
            if (!invert) {
                t1.mlt_set(p1, p4, p3);
                t2.mlt_set(p1, p2, p4);
            }
            else {
                t1.mlt_set(p1, p3, p4);
                t2.mlt_set(p1, p4, p2);
            }
            //
            sculptTriIndex.push_back(t1);
            sculptTriIndex.push_back(t2);
        }
    }

    if (flipUV) {
        execFlipUV();
    }
    else {
        if (flipU) execFlipU();
        if (flipV) execFlipV();
    }

    ComputeTriNormals(xs, ys);
    SetupTriArray();
}


// 継ぎ目の頂点 a，b の法線を，補った頂点 (filled) についてだけやり直す (SculptMesh::ComputeTriNormals())．
// 片側だけを補った場合は，補っていない側 (元の有効な法線) の値を写す．元の法線が零ベクトル (補えなかった) の場合は何もしない．
// 両側を補った場合は平均にする．平均が零ベクトル (打ち消し合う) の場合は補った値のままにする．
static void  _redo_seam_normal(std::vector<Vector<double> >& normals, const std::vector<unsigned char>& filled, int a, int b)
{
    if (!filled[a] && !filled[b]) return;
    if (filled[a] && filled[b]) {
        Vector<double> normal = normals[a] + normals[b];
        normal.normalize();
        if (normal.x==0.0 && normal.y==0.0 && normal.z==0.0) return;
        normals[a] = normal;
        normals[b] = normal;
        return;
    }
    int src = filled[a] ? b : a;
    int dst = filled[a] ? a : b;
    if (normals[src].x==0.0 && normals[src].y==0.0 && normals[src].z==0.0) return;
    normals[dst] = normals[src];
}


//
// 法線の継ぎ目の処理は SL Viewer (LLVolumeFace::createSide()) の sculpt 用の処理と同じ．
//
void  SculptMesh::ComputeTriNormals(int xs, int ys)
{
    int tnum = (int)sculptTriIndex.size();

    for (int i=0; i<tnum; i++) {
        ContourTriIndex indx = sculptTriIndex[i];
        Vector<double> normal = indx.SurfaceNormal(&coords);
        normals[indx.n1] = normals[indx.n1] + normal;
        normals[indx.n2] = normals[indx.n2] + normal;
        normals[indx.n3] = normals[indx.n3] + normal;
    }

    // 極（最初と最後の行）の法線を平均する
    if (type==SCULPT_TYPE_SPHERE) {
        int rows[2] = {0, ys-1};
        for (int k=0; k<2; k++) {
            int jj = rows[k]*xs;
            Vector<double> average(0.0, 0.0, 0.0);
            for (int i=0; i<xs; i++) average = average + normals[jj+i];
            for (int i=0; i<xs; i++) normals[jj+i] = average;
        }
    }

    // X方向の継ぎ目（各行の最初と最後）
    if (type==SCULPT_TYPE_SPHERE || type==SCULPT_TYPE_TORUS || type==SCULPT_TYPE_CYLINDER) {
        for (int j=0; j<ys; j++) {
            int jj = j*xs;
            Vector<double> normal = normals[jj] + normals[xs-1+jj];
            normals[jj] = normal;
            normals[xs-1+jj] = normal;
        }
    }

    // Y方向の継ぎ目（最初と最後の行）
    if (type==SCULPT_TYPE_TORUS) {
        int last = (ys-1)*xs;
        for (int i=0; i<xs; i++) {
            Vector<double> normal = normals[i] + normals[last+i];
            normals[i] = normal;
            normals[last+i] = normal;
        }
    }

    int nnum = (int)normals.size();
    for (int i=0; i<nnum; i++) normals[i] = normals[i].normalize();

    // 面積 0 の面にしか使われない頂点 (縮退した行や列，極等) の法線は零ベクトルになるので，格子で隣接する頂点の法線から補う．
    // スカルプトは全体が 1つの滑らかな曲面なので，格子の隣接 (8近傍) を同じスムージング領域として扱う．零でない法線は変更しない
    if (nnum>0 && (long long)nnum==(long long)xs*(long long)ys) {
        std::vector<unsigned char> filled;
        try {
            filled.assign((size_t)nnum, 0);
        }
        catch (...) {
            PRINT_MESG("SculptMesh::ComputeTriNormals(): ERROR: no more memory. zero normals are not restored.\n");
            return;
        }
        for (int i=0; i<nnum; i++) {
            if (normals[i].x==0.0 && normals[i].y==0.0 && normals[i].z==0.0) filled[i] = 1;
        }
        int invalid = 0;
        int remain = FillZeroGridNormals(normals, xs, ys, 0, &invalid);
        if (remain<0) {         // 作業領域の確保の失敗 (法線は変更されていない)
            PRINT_MESG("SculptMesh::ComputeTriNormals(): ERROR: failed to restore zero normals (no more memory).\n");
            return;
        }
        if (remain>0) {
            DEBUG_MODE PRINT_MESG("SculptMesh::ComputeTriNormals(): %d normals could not be restored.\n", remain);
        }
        if (invalid>0) {
            PRINT_MESG("SculptMesh::ComputeTriNormals(): WARNING: %d normals are not finite.\n", invalid);
        }
        for (int i=0; i<nnum; i++) {    // 補えなかった頂点は対象外
            if (filled[i] && normals[i].x==0.0 && normals[i].y==0.0 && normals[i].z==0.0) filled[i] = 0;
        }
        // 補った頂点についてだけ，上と同じ継ぎ目と極の処理をやり直す (継ぎ目の両側の法線を一致させる)．
        // 継ぎ目の片側だけを補った場合は，補っていない側 (元の有効な法線) の値を写す (元の法線は変更しない)．
        // 両側を補った場合，及び極は平均にする．平均が零ベクトルになる (打ち消し合う) 場合は補った値のままにする (再び零にしない)．
        if (type==SCULPT_TYPE_SPHERE) {
            int rows[2] = {0, ys-1};
            for (int k=0; k<2; k++) {
                int jj = rows[k]*xs;
                bool fill = false, valid = false;
                for (int i=0; i<xs; i++) {
                    if (filled[jj+i]) fill = true;
                    else if (normals[jj+i].x!=0.0 || normals[jj+i].y!=0.0 || normals[jj+i].z!=0.0) valid = true;
                }
                if (!fill || valid) continue;   // 極の行に元の有効な法線がある場合は，元の処理で既に平均にしている
                Vector<double> average(0.0, 0.0, 0.0);
                for (int i=0; i<xs; i++) average = average + normals[jj+i];
                average.normalize();
                if (average.x==0.0 && average.y==0.0 && average.z==0.0) continue;
                for (int i=0; i<xs; i++) {
                    if (filled[jj+i]) normals[jj+i] = average;
                }
            }
        }
        if (type==SCULPT_TYPE_SPHERE || type==SCULPT_TYPE_TORUS || type==SCULPT_TYPE_CYLINDER) {
            for (int j=0; j<ys; j++) {
                int jj = j*xs;
                _redo_seam_normal(normals, filled, jj, xs-1+jj);
            }
        }
        if (type==SCULPT_TYPE_TORUS) {
            int last = (ys-1)*xs;
            for (int i=0; i<xs; i++) {
                _redo_seam_normal(normals, filled, i, last+i);
            }
        }
    }

    return;
}


void  SculptMesh::SetupTriArray(void)
{
    int tnum = (int)sculptTriIndex.size();

    for (int i=0; i<tnum; i++) {
        ContourTriIndex indx = sculptTriIndex[i];
        ContourTriData  tridat;
        tridat.contourNum = 0;
        tridat.v1  = coords [indx.v1];
        tridat.v2  = coords [indx.v2];
        tridat.v3  = coords [indx.v3];
        tridat.n1  = normals[indx.n1];
        tridat.n2  = normals[indx.n2];
        tridat.n3  = normals[indx.n3];
        tridat.uv1 = uvs    [indx.uv1];
        tridat.uv2 = uvs    [indx.uv2];
        tridat.uv3 = uvs    [indx.uv3];
        sculptTriArray.push_back(tridat);
    }
    return;
}


void  SculptMesh::execShift(double x, double y, double z)
{
    Vector<double> vert;

    int cnum = (int)coords.size();
    for (int i=0; i<cnum; i++) {
        vert = coords[i];
        vert.x += x;
        vert.y += y;
        vert.z += z;
        coords[i] = vert;
    }

    int tnum = (int)sculptTriArray.size();
    for (int i=0; i<tnum; i++) {
        ContourTriData tri = sculptTriArray[i];
        tri.execShift(x, y, z);
        sculptTriArray[i] = tri;
    }
}


void  SculptMesh::execRotate(Quaternion<double> q)
{
    int cnum = (int)coords.size();
    for (int i=0; i<cnum; i++) coords[i] = VectorRotation(coords[i], q);

    int nnum = (int)normals.size();
    for (int i=0; i<nnum; i++) normals[i] = VectorRotation(normals[i], q);

    int tnum = (int)sculptTriArray.size();
    for (int i=0; i<tnum; i++) {
        ContourTriData tri = sculptTriArray[i];
        tri.v1 = VectorRotation(tri.v1, q);
        tri.v2 = VectorRotation(tri.v2, q);
        tri.v3 = VectorRotation(tri.v3, q);
        tri.n1 = VectorRotation(tri.n1, q);
        tri.n2 = VectorRotation(tri.n2, q);
        tri.n3 = VectorRotation(tri.n3, q);
        sculptTriArray[i] = tri;
    }
}


void  SculptMesh::execScale(double x, double y, double z)
{
    Vector<double> m(x, y, z);

    int cnum = (int)coords.size();
    for (int i=0; i<cnum; i++) {
        coords[i].x *= m.x;
        coords[i].y *= m.y;
        coords[i].z *= m.z;
    }

    int tnum = (int)sculptTriArray.size();
    for (int i=0; i<tnum; i++) {
        ContourTriData tri = sculptTriArray[i];
        tri.v1.x *= m.x;
        tri.v1.y *= m.y;
        tri.v1.z *= m.z;
        tri.v2.x *= m.x;
        tri.v2.y *= m.y;
        tri.v2.z *= m.z;
        tri.v3.x *= m.x;
        tri.v3.y *= m.y;
        tri.v3.z *= m.z;
        sculptTriArray[i] = tri;
    }
}



///////////////////////////////////////////////////////////////////////////////////////////////
//

//
// SL Viewer の LLProfile::genNGon() / LLPath::genNGon() が begin=0, end=1 で生成する点の数（浮動小数点の誤差も同じにする）
//
static int  sculpt_profile_points(int sides)
{
    float step = 1.0f/(float)sides;
    float t = step;
    int   n = 1;
    while (t<1.0f) {
        n++;
        t += step;
    }
    float frac = (1.0f - (t - step))*(float)sides;
    if (frac>0.0001f) n++;
    return n;
}


static int  sculpt_path_points(int sides)
{
    float step = 1.0f/(float)sides;
    float t = step;
    t = ((int)(t*(float)sides))/(float)sides;
    int   n = 1;
    while (t<1.0f) {
        n++;
        t += step;
    }
    return n + 1;
}


/**
void  SculptMesh::GetSculptResolution(int width, int height, int* sizeS, int* sizeT)

Sculpted Prim のメッシュの頂点数を決める．SL Viewer の sculpt_calc_mesh_resolution() (最高 LOD) と同じ．

@param  width   画像の幅
@param  height  画像の高さ
@param[out] sizeS  path 方向（画像の縦方向）の頂点数
@param[out] sizeT  profile 方向（画像の横方向）の頂点数

画像が小さすぎて path 方向の分割数が 0 になる場合（width*height/4 が 1〜3，2x2 や 3x3 の画像など）は，sizeS, sizeT に 0 を返す．
SL Viewer でも分割数が 0 になり，正常なメッシュにならない．
*/
void  SculptMesh::GetSculptResolution(int width, int height, int* sizeS, int* sizeT)
{
    const int max_vertices_lod = 32*32;        // SCULPT_REZ_4 (detail 4.0)
    int max_vertices_map = width*height/4;

    int vertices = max_vertices_lod;
    if (max_vertices_map>0 && max_vertices_map<vertices) vertices = max_vertices_map;

    float ratio = 1.0f;
    if (width>0 && height>0) ratio = (float)width/(float)height;

    int s = (int)(float)sqrt((float)vertices/ratio);
    if (s<4) s = 4;
    int t = vertices/s;
    if (t<4) t = 4;
    s = vertices/t;

    // vertices が 4 未満の場合は s が 0 になる（0 で割ることになる）．
    if (s<1) {
        *sizeS = *sizeT = 0;
        return;
    }
    *sizeS = sculpt_path_points(s);
    *sizeT = sculpt_profile_points(t);
    return;
}


/**
double  SculptMesh::GetSurfaceArea(void)

Image2Coords() でサンプリングした頂点の格子 (sculptImage，スケール適用前の座標) の表面積を，
SL Viewer の LLVolume::sculptGetSurfaceArea() と同じ方法で計算する．
各四角形を (p1,p2,p3) と (p4,p2,p3) の 2つの三角形に分け，外積の長さの和の 1/2 を足し合わせる．
p1=(s,t), p2=(s+1,t), p3=(s,t+1), p4=(s+1,t+1)．s は SL の path 方向，t は profile 方向のインデックス．
GenerateMeshData() の三角形の分け方（対角線）とは異なるので，三角形の面積の和とは一般には一致しない．

@return 表面積．sculptImage が無い（Image2Coords() の前，または失敗）場合は -1.0
*/
double  SculptMesh::GetSurfaceArea(void)
{
    int sizeS = (int)sculptImage.size();
    if (sizeS<2) return -1.0;
    int sizeT = (int)sculptImage[0].size();
    if (sizeT<2) return -1.0;

    double area = 0.0;
    for (int s=0; s<sizeS-1; s++) {
        // sculptImage[j] の j は SL の path 方向の逆順（j = sizeS-1-s）
        const SCULPT_VECTOR_ARRAY& row0 = sculptImage[sizeS-1-s];
        const SCULPT_VECTOR_ARRAY& row1 = sculptImage[sizeS-2-s];
        if ((int)row0.size()<sizeT || (int)row1.size()<sizeT) return -1.0;
        //
        for (int t=0; t<sizeT-1; t++) {
            const Vector<double>& p1 = row0[t];
            const Vector<double>& p2 = row1[t];
            const Vector<double>& p3 = row0[t+1];
            const Vector<double>& p4 = row1[t+1];
            Vector<double> cross1 = (p1 - p2)^(p1 - p3);
            Vector<double> cross2 = (p4 - p2)^(p4 - p3);
            area += (cross1.norm() + cross2.norm())/2.0;
        }
    }
    return area;
}
