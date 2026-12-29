/**
@brief   リンデンツリー（PCode Tree/NewTree）のメッシュ生成．Second Life Viewer のコードを移植したもの．

@file    LindenTree.cpp
@author  Fumi.Iseki
@date    2026/12/27

@sa Viewer_Source: indra/newview/llvotree.cpp, indra/newview/llvotree.h
@sa Viewer_Source: indra/newview/noise.cpp,    indra/newview/noise.h
@sa Viewer_Source: indra/newview/app_settings/trees.xml
*/

/*
 * This file contains code copied and ported from the Second Life Viewer Source Code
 * (https://github.com/secondlife/viewer, commit e88338301a9f8ef8f2b32cd49eebe757309c5531).
 *
 *   - LindenTreeSpeciesTable[] is copied from indra/newview/app_settings/trees.xml.
 *     The integer attributes (depth, trunk_depth) are converted in the same way as
 *     LLStringUtil::convertToS32() (the integer part of "3.0" is 3).
 *   - The Perlin noise (LindenTreeNoise3(), LindenTreeTurbulence3(), noise_init()) is copied from
 *     indra/newview/noise.h, noise.cpp (noise3(), turbulence3(), fast_setup(), init()).
 *     As in the viewer, the noise is seeded with srand(42) and rand() of the C library, so the shape
 *     of the trees depends on the rand() of the platform (as it does in the viewer).
 *     As in the viewer, srand(time(NULL)) is called at the end of the initialization. This reseeds
 *     rand() of the C library and does not restore its previous state. The lazy initialization
 *     is not thread-safe. In OAR Converter, these functions are static (internal) functions.
 *   - The reference geometry (leaves and branch cylinders) is ported from LLVOTree::updateGeometry(),
 *     and the generation of the tree mesh is ported from LLVOTree::updateMesh(),
 *     LLVOTree::genBranchPipeline(), LLVOTree::appendMesh() and LLVOTree::calcNumVerts()
 *     in indra/newview/llvotree.cpp.
 *
 * Changes for OAR Converter:
 *   - The LLMatrix4 / LLQuaternion (row vector) calculations are rewritten with 3x3 matrices
 *     and translation vectors (column vector). The order of the transformations is not changed.
 *   - The wind (mTrunkBend) is always zero, as in the current viewer.
 *   - The object scale, rotation and position are not applied here. They are applied by
 *     the affine transformation of the MeshObjectData (see TreeTool::GenerateLindenTree()).
 *   - Only one level of detail is generated. Branch cylinders whose size is zero are not output.
 *   - The output is a list of triangles (three vertices per triangle) for MeshObjectData::addData().
 *
 * This file is distributed under the GNU Lesser General Public License, version 2.1 only.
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

#include "LindenTree.h"

#include <cmath>
#include <cstdlib>
#include <ctime>
#include <new>


using namespace jbxl;


///////////////////////////////////////////////////////////////////////////////////////////////
// Species (indra/newview/app_settings/trees.xml)
//

const LindenTreeSpecies  jbxl::LindenTreeSpeciesTable[LINDEN_TREE_SPECIES_NUM] =
{
//    name               texture_id                              droop  twist branches depth scale_step trunk_depth branch_length trunk_length leaf_scale billboard_scale billboard_ratio trunk_aspect branch_aspect leaf_rotate noise_mag noise_scale taper repeat_z
    { "Pine 1",          "0187babf-6c0d-5891-ebed-4ecab1426683",  60.0f,  5.0f, 5.0f, 1, 0.7f,  6,  8.0f,  11.5f, 22.0f, 39.5f,  1.1f,   0.1f,   0.05f,  20.0f, 0.5f,  2.5f, 0.8f,  3.0f},
    { "Oak",             "8a515889-eac9-fb55-8eba-d2dc09eb32c8",  35.0f,  3.0f, 4.0f, 3, 0.7f,  0,  3.0f,   3.8f,  7.0f, 10.25f, 1.0f,   0.15f,  0.07f,   0.0f, 1.2f,  4.0f, 0.3f,  4.0f},
    { "Tropical Bush 1", "5bc11cd6-2f40-071e-a8da-0903394204f9",  10.0f,  0.0f, 6.0f, 1, 0.5f,  1,  0.5f,   0.15f, 7.5f,  5.0f,  1.25f,  1.0f,   0.08f,   0.0f, 1.0f,  1.0f, 0.2f,  1.0f},
    { "Palm 1",          "ca4e8c27-473c-eb1c-2f5d-50ee3f07d85c",   0.0f,  0.0f, 3.0f, 1, 0.5f,  0,  0.7f,   9.0f, 10.0f, 13.25f, 1.0f,   0.035f, 0.03f,   0.0f, 0.2f,  6.0f, 0.7f, 10.0f},
    { "Dogwood",         "64367bd1-697e-b3e6-0b65-3f862a577366",  30.0f,  0.0f, 3.0f, 2, 0.7f,  1,  2.75f,  4.0f,  5.5f, 10.0f,  1.0f,   0.06f,  0.05f,   0.0f, 1.5f,  2.0f, 0.8f,  3.0f},
    { "Tropical Bush 2", "cdd9a9fc-6d0b-f90d-8416-c72b6019bca8",  10.0f,  0.0f, 3.0f, 1, 0.5f,  1,  0.5f,   0.15f, 6.0f,  4.5f,  0.9f,   1.0f,   0.08f,   0.0f, 1.0f,  1.0f, 0.2f,  1.0f},
    { "Palm 2",          "2d784476-d0db-9979-0cff-9408745a7cf3",   0.0f,  0.0f, 3.0f, 1, 0.5f,  0,  0.7f,  10.0f,  7.5f, 13.5f,  1.0f,   0.035f, 0.03f,   0.0f, 0.2f,  6.0f, 0.6f, 12.0f},
    { "Cypress 1",       "fb2ae204-3fd1-df33-594f-c9f882830e66",  30.0f,  0.0f, 3.0f, 4, 0.5f,  0, 10.0f,  10.0f, 70.0f, 22.5f,  1.0f,   0.05f,  0.03f,   0.0f, 1.2f,  1.0f, 0.5f,  6.0f},
    { "Cypress 2",       "30047cec-269d-408e-0c30-b2603b887268",  30.0f,  0.0f, 3.0f, 4, 0.6f,  3,  7.5f,  10.0f, 35.0f, 25.0f,  0.8f,   0.05f,  0.04f,   0.0f, 1.2f,  1.0f, 0.5f,  5.0f},   // trunk_depth="3.0"
    { "Pine 2",          "d691a01c-13b7-578d-57c0-5caef0b4e7e1",  50.0f,  7.5f, 4.0f, 2, 0.7f,  6,  6.0f,  10.0f, 15.5f, 33.0f,  1.35f,  0.1f,   0.08f,   5.0f, 0.5f,  2.5f, 0.7f,  3.0f},   // trunk_depth="6.0"
    { "Plumeria",        "6de37e4e-7029-61f5-54b8-f5e63f983f58",   8.0f,  7.0f, 3.0f, 2, 0.6f,  0,  3.0f,   0.1f, 20.0f, 10.0f,  1.35f,  0.10f,  0.075f,  0.0f, 0.0f,  0.0f, 0.85f, 2.0f},
    { "Winter Pine 1",   "10d2a01a-0818-84b9-4b96-c2eb63256519",  90.0f,  2.5f, 6.0f, 1, 0.66f, 8,  0.0f,   4.0f,  6.75f,12.5f,  0.6f,   0.1f,   0.05f,   0.0f, 0.0f,  2.5f, 0.85f, 2.0f},
    { "Winter Aspen",    "7c0cf89b-44b1-1ce2-dd74-07102a98ac2a",  85.0f,  3.0f, 5.0f, 1, 0.6f,  8,  3.0f,   4.5f,  8.0f, 12.0f,  0.675f, 0.06f,  0.05f,   0.0f, 0.75f, 2.5f, 0.8f,  2.0f},
    { "Winter Pine 2",   "67931331-0c02-4876-1255-28770896c6a2", 140.0f,  5.0f, 6.0f, 1, 0.6f,  7,  0.0f,   3.0f,  5.0f,  7.5f,  0.5f,   0.1f,   0.05f,   0.0f, 0.75f, 2.5f, 0.5f,  2.0f},
    { "Eucalyptus",      "a6162133-724b-54df-a12f-51cd070ad6f3",  20.0f,  5.0f, 3.6f, 4, 0.6f,  0, 12.0f,   8.0f, 33.0f, 24.0f,  1.3f,   0.15f,  0.08f,   0.0f, 0.0f,  0.0f, 0.675f,3.0f},
    { "Fern",            "8872f2b8-31db-42d8-580a-b3e4a91262de",  12.0f,  0.0f, 7.0f, 1, 0.5f,  0,  0.01f,  0.0f,  4.0f,  3.5f,  0.85f,  1.0f,   0.08f,   0.0f, 1.0f,  1.0f, 0.2f,  1.0f},   // trunk_depth="0.1"
    { "Eelgrass",        "96b4de31-f4fa-337d-ec78-451e3609769e",   0.0f,  0.0f, 5.0f, 1, 0.5f,  1,  0.5f,   0.15f, 5.0f,  3.0f,  1.0f,   1.0f,   0.08f,   0.0f, 1.0f,  1.0f, 0.2f,  1.0f},
    { "Sea Sword",       "5894e2e7-ab8d-edfa-e61c-18cf16854ba3",   0.0f,  0.0f, 6.0f, 1, 0.7f,  1,  0.0f,   0.0f,  2.0f,  2.0f,  1.0f,   1.0f,   1.0f,    0.0f, 0.5f,  0.0f, 0.0f,  1.0f},
    { "Kelp 1",          "2caf1179-7861-6ff3-4b7d-46e17780bdfa", -15.0f,  0.0f, 1.0f, 1, 1.0f,  3,  2.5f,   0.75f, 1.85f, 4.9f,  1.0f,   0.04f,  0.05f,   0.0f, 1.0f,  2.0f, 0.8f,  2.0f},
    { "Beach Grass 1",   "18fb888b-e8f1-dce7-7da7-321d651ea6b0",   0.0f,  0.0f, 4.0f, 1, 0.7f,  1,  0.0f,   0.0f,  4.0f,  2.5f,  1.2f,   1.0f,   1.0f,    0.0f, 0.5f,  0.0f, 0.0f,  1.0f},
    { "Kelp 2",          "2a4880b6-b7a3-690a-2049-bfbe38eafb9f", -15.0f,  0.0f, 1.0f, 1, 1.0f,  3,  2.5f,   1.35f, 2.0f,  4.9f,  1.0f,   0.025f, 0.05f,   0.0f, 1.0f,  2.0f, 0.8f,  2.0f},
};


/**
State（樹種）から LindenTreeSpeciesTable のインデックスを得る．
ビューアーと同じく，未定義の樹種は最初の樹種（0）として扱う．
*/
int  jbxl::LindenTreeSpeciesIndex(int state)
{
    if (state<0 || state>=LINDEN_TREE_SPECIES_NUM) return 0;
    return state;
}



///////////////////////////////////////////////////////////////////////////////////////////////
// Perlin noise (indra/newview/noise.h, noise.cpp)
//

#define  NOISE_B    0x100
#define  NOISE_BM   0xff
#define  NOISE_NF32 (4096.f)

//
// noise_init() は最初の LindenTreeNoise3() の呼出しで一度だけ実行する（遅延初期化）．
//   - ビューアーと同じく，C ライブラリの srand(42) と rand() で表を作り，最後に srand(time(NULL)) を呼ぶ．
//     srand(time(NULL)) は元の乱数の状態に戻すものではなく，再シードである．このため，ここを通ると
//     C ライブラリの rand() の状態が変わる（初期化前の rand() の続きの系列にはならない）．
//   - rand() の系列は処理系によって異なるので，幹と枝の凹凸は Windows と Linux 等で異なり得る（ビューアーと同じ）．
//   - 遅延初期化（noise_initialized と静的な表）は排他制御をしていないので，複数のスレッドから同時に
//     初めて呼び出すことはできない．oarconv はメッシュ生成を単一スレッドで行う．
//
static int   noise_p [NOISE_B + NOISE_B + 2];
static float noise_g3[NOISE_B + NOISE_B + 2][3];
static float noise_g2[NOISE_B + NOISE_B + 2][2];
static float noise_g1[NOISE_B + NOISE_B + 2];
static bool  noise_initialized = false;


static void  noise_normalize2(float v[2])
{
    float s = 1.f/(float)sqrt(v[0]*v[0] + v[1]*v[1]);
    v[0] = v[0]*s;
    v[1] = v[1]*s;
}


static void  noise_normalize3(float v[3])
{
    float s = 1.f/(float)sqrt(v[0]*v[0] + v[1]*v[1] + v[2]*v[2]);
    v[0] = v[0]*s;
    v[1] = v[1]*s;
    v[2] = v[2]*s;
}


static void  noise_init(void)
{
    // we want repeatable noise (e.g. for stable terrain texturing), so seed with known value
    srand(42);
    int i, j, k;

    for (i=0; i<NOISE_B; i++) {
        noise_p[i] = i;
        noise_g1[i] = (float)((rand() % (NOISE_B + NOISE_B)) - NOISE_B) / NOISE_B;
        for (j=0; j<2; j++) {
            noise_g2[i][j] = (float)((rand() % (NOISE_B + NOISE_B)) - NOISE_B) / NOISE_B;
        }
        noise_normalize2(noise_g2[i]);
        for (j=0; j<3; j++) {
            noise_g3[i][j] = (float)((rand() % (NOISE_B + NOISE_B)) - NOISE_B) / NOISE_B;
        }
        noise_normalize3(noise_g3[i]);
    }

    while (--i) {
        k = noise_p[i];
        noise_p[i] = noise_p[j = rand() % NOISE_B];
        noise_p[j] = k;
    }

    for (i=0; i<NOISE_B+2; i++) {
        noise_p[NOISE_B + i] = noise_p[i];
        noise_g1[NOISE_B + i] = noise_g1[i];
        for (j=0; j<2; j++) noise_g2[NOISE_B + i][j] = noise_g2[i][j];
        for (j=0; j<3; j++) noise_g3[NOISE_B + i][j] = noise_g3[i][j];
    }
    // reintroduce entropy
    srand((unsigned int)time(NULL));      // Flawfinder: ignore

    noise_initialized = true;
}


static inline void  noise_fast_setup(float vec, unsigned char& b0, unsigned char& b1, float& r0, float& r1)
{
    int t_s32;
    r1 = vec + NOISE_NF32;
    t_s32 = (int)r1;                    // lltrunc()
    b0 = (unsigned char)t_s32;
    b1 = (unsigned char)(b0 + 1);
    r0 = r1 - t_s32;
    r1 = r0 - 1.f;
}


static inline float  noise_s_curve(float t) { return t * t * (3.f - 2.f * t);}
static inline float  noise_lerp(float t, float a, float b) { return a + t * (b - a);}
static inline float  noise_fast_at3(float rx, float ry, float rz, float* q) { return rx * (*q) + ry * (*(q + 1)) + rz * (*(q + 2));}


static float  LindenTreeNoise3(float* vec)
{
    unsigned char bx0, bx1, by0, by1, bz0, bz1;
    int   b00, b10, b01, b11;
    float rx0, rx1, ry0, ry1, rz0, rz1, *q, sy, sz, a, b, c, d, t, u, v;
    int   i, j;

    if (!noise_initialized) noise_init();

    noise_fast_setup(*vec,       bx0, bx1, rx0, rx1);
    noise_fast_setup(*(vec + 1), by0, by1, ry0, ry1);
    noise_fast_setup(*(vec + 2), bz0, bz1, rz0, rz1);

    i = noise_p[bx0];
    j = noise_p[bx1];

    b00 = noise_p[i + by0];
    b10 = noise_p[j + by0];
    b01 = noise_p[i + by1];
    b11 = noise_p[j + by1];

    t  = noise_s_curve(rx0);
    sy = noise_s_curve(ry0);
    sz = noise_s_curve(rz0);

    q = noise_g3[b00 + bz0];
    u = noise_fast_at3(rx0, ry0, rz0, q);
    q = noise_g3[b10 + bz0];
    v = noise_fast_at3(rx1, ry0, rz0, q);
    a = noise_lerp(t, u, v);

    q = noise_g3[b01 + bz0];
    u = noise_fast_at3(rx0, ry1, rz0, q);
    q = noise_g3[b11 + bz0];
    v = noise_fast_at3(rx1, ry1, rz0, q);
    b = noise_lerp(t, u, v);

    c = noise_lerp(sy, a, b);

    q = noise_g3[b00 + bz1];
    u = noise_fast_at3(rx0, ry0, rz1, q);
    q = noise_g3[b10 + bz1];
    v = noise_fast_at3(rx1, ry0, rz1, q);
    a = noise_lerp(t, u, v);

    q = noise_g3[b01 + bz1];
    u = noise_fast_at3(rx0, ry1, rz1, q);
    q = noise_g3[b11 + bz1];
    v = noise_fast_at3(rx1, ry1, rz1, q);
    b = noise_lerp(t, u, v);

    d = noise_lerp(sy, a, b);

    return noise_lerp(sz, c, d);
}


static float  LindenTreeTurbulence3(float* v, float freq)
{
    float t, vec[3];

    for (t=0.f; freq>=1.f; freq*=0.5f) {
        vec[0] = freq * v[0];
        vec[1] = freq * v[1];
        vec[2] = freq * v[2];
        t += LindenTreeNoise3(vec)/freq;
    }
    return t;
}



///////////////////////////////////////////////////////////////////////////////////////////////
// LindenTreeMesh
//

void  LindenTreeMesh::free(void)
{
    if (vertex!=NULL) delete[] vertex;
    if (normal!=NULL) delete[] normal;
    if (texcrd!=NULL) delete[] texcrd;
    vertex = normal = NULL;
    texcrd = NULL;
    num = size = 0;
}


bool  LindenTreeMesh::reserve(int n)
{
    free();
    if (n<=0) return true;

    vertex = new (std::nothrow) Vector<double>[n];
    normal = new (std::nothrow) Vector<double>[n];
    texcrd = new (std::nothrow) UVMap<double>[n];
    if (vertex==NULL || normal==NULL || texcrd==NULL) {
        free();
        return false;
    }
    size = n;
    return true;
}



///////////////////////////////////////////////////////////////////////////////////////////////
// Tree mesh (indra/newview/llvotree.cpp)
//

static const float  LEAF_LEFT   = 0.52f;
static const float  LEAF_RIGHT  = 0.98f;
static const float  LEAF_TOP    = 1.0f;
static const float  LEAF_BOTTOM = 0.52f;
static const float  LEAF_WIDTH  = 1.f;

static const int    LEAF_INDICES  = 24;
static const int    LEAF_VERTICES = 16;

static const int    sLODSlices[LINDEN_TREE_LOD_NUM] = {10, 5, 4, 3};

static const float  TREE_DEG_TO_RAD = 0.017453292519943295769236907684886f;


// 参照形状（LLVOTree::mReferenceBuffer に相当）
struct  TreeRefVertex
{
    float  v[3];
    float  n[3];
    float  t[2];
};


struct  TreeRefGeometry
{
    TreeRefVertex  leaf_vtx[LEAF_VERTICES];
    int            leaf_idx[LEAF_INDICES];

    int            slices;
    TreeRefVertex  cyl_vtx[LINDEN_TREE_MAX_SLICES*LINDEN_TREE_MAX_SLICES];
    int            cyl_idx[(LINDEN_TREE_MAX_SLICES-1)*(LINDEN_TREE_MAX_SLICES-1)*6];
    int            cyl_vnum;
    int            cyl_inum;
};


// 3x3 行列と平行移動（列ベクトル）: p' = a*p + t
struct  TreeMatrix
{
    double a[3][3];
    double t[3];
};


static TreeMatrix  tree_matrix_identity(void)
{
    TreeMatrix m;
    for (int i=0; i<3; i++) {
        for (int j=0; j<3; j++) m.a[i][j] = (i==j) ? 1.0 : 0.0;
        m.t[i] = 0.0;
    }
    return m;
}


// m1*m2 （m2 を先に適用する）
static TreeMatrix  tree_matrix_mul(const TreeMatrix& m1, const TreeMatrix& m2)
{
    TreeMatrix m;
    for (int i=0; i<3; i++) {
        for (int j=0; j<3; j++) {
            m.a[i][j] = m1.a[i][0]*m2.a[0][j] + m1.a[i][1]*m2.a[1][j] + m1.a[i][2]*m2.a[2][j];
        }
        m.t[i] = m1.a[i][0]*m2.t[0] + m1.a[i][1]*m2.t[1] + m1.a[i][2]*m2.t[2] + m1.t[i];
    }
    return m;
}


static TreeMatrix  tree_matrix_scale(double sx, double sy, double sz)
{
    TreeMatrix m = tree_matrix_identity();
    m.a[0][0] = sx;
    m.a[1][1] = sy;
    m.a[2][2] = sz;
    return m;
}


static TreeMatrix  tree_matrix_translate(double x, double y, double z)
{
    TreeMatrix m = tree_matrix_identity();
    m.t[0] = x;
    m.t[1] = y;
    m.t[2] = z;
    return m;
}


// 右手系の回転（LLQuaternion(angle, axis), LLMatrix4(angle, axis) と同じ向き）
static TreeMatrix  tree_matrix_rotate_z(double deg)
{
    TreeMatrix m = tree_matrix_identity();
    double c = cos(deg*PI/180.0);
    double s = sin(deg*PI/180.0);
    m.a[0][0] = c;  m.a[0][1] = -s;
    m.a[1][0] = s;  m.a[1][1] =  c;
    return m;
}


static TreeMatrix  tree_matrix_rotate_y(double deg)
{
    TreeMatrix m = tree_matrix_identity();
    double c = cos(deg*PI/180.0);
    double s = sin(deg*PI/180.0);
    m.a[0][0] =  c;  m.a[0][2] = s;
    m.a[2][0] = -s;  m.a[2][2] = c;
    return m;
}


// 法線用の行列（a の逆行列の転置．正規化するので，余因子行列を使う）
static void  tree_matrix_normal(const TreeMatrix& m, double n[3][3])
{
    const double (*a)[3] = m.a;
    n[0][0] = a[1][1]*a[2][2] - a[1][2]*a[2][1];
    n[0][1] = a[1][2]*a[2][0] - a[1][0]*a[2][2];
    n[0][2] = a[1][0]*a[2][1] - a[1][1]*a[2][0];
    n[1][0] = a[0][2]*a[2][1] - a[0][1]*a[2][2];
    n[1][1] = a[0][0]*a[2][2] - a[0][2]*a[2][0];
    n[1][2] = a[0][1]*a[2][0] - a[0][0]*a[2][1];
    n[2][0] = a[0][1]*a[1][2] - a[0][2]*a[1][1];
    n[2][1] = a[0][2]*a[1][0] - a[0][0]*a[1][2];
    n[2][2] = a[0][0]*a[1][1] - a[0][1]*a[1][0];

    double det = a[0][0]*n[0][0] + a[0][1]*n[0][1] + a[0][2]*n[0][2];
    if (det<0.0) {
        for (int i=0; i<3; i++) for (int j=0; j<3; j++) n[i][j] = -n[i][j];
    }
}


static void  set_ref_vertex(TreeRefVertex& r, float nx, float ny, float nz, float tu, float tv, float vx, float vy, float vz)
{
    r.n[0] = nx; r.n[1] = ny; r.n[2] = nz;
    r.t[0] = tu; r.t[1] = tv;
    r.v[0] = vx; r.v[1] = vy; r.v[2] = vz;
}


/*
LLVOTree::updateGeometry() の参照形状の生成（葉 1組と，指定した LOD の枝の円柱）．
*/
static void  generate_reference_geometry(const LindenTreeSpecies& sp, int lod, TreeRefGeometry& ref)
{
    const float SRR3 = 0.577350269f; // sqrt(1/3)
    const float SRR2 = 0.707106781f; // sqrt(1/2)

    TreeRefVertex* lv = ref.leaf_vtx;
    int* li = ref.leaf_idx;

    // First leaf
    set_ref_vertex(lv[ 0], -SRR2, -SRR2, 0.f,  LEAF_LEFT,  LEAF_BOTTOM, -0.5f*LEAF_WIDTH, 0.f, 0.f);
    set_ref_vertex(lv[ 1],  SRR3, -SRR3, SRR3, LEAF_RIGHT, LEAF_TOP,     0.5f*LEAF_WIDTH, 0.f, 1.f);
    set_ref_vertex(lv[ 2], -SRR3, -SRR3, SRR3, LEAF_LEFT,  LEAF_TOP,    -0.5f*LEAF_WIDTH, 0.f, 1.f);
    set_ref_vertex(lv[ 3],  SRR2, -SRR2, 0.f,  LEAF_RIGHT, LEAF_BOTTOM,  0.5f*LEAF_WIDTH, 0.f, 0.f);
    li[ 0] = 0; li[ 1] = 1; li[ 2] = 2;
    li[ 3] = 0; li[ 4] = 3; li[ 5] = 1;

    // Same leaf, inverse winding/normals
    set_ref_vertex(lv[ 4], -SRR2,  SRR2, 0.f,  LEAF_LEFT,  LEAF_BOTTOM, -0.5f*LEAF_WIDTH, 0.f, 0.f);
    set_ref_vertex(lv[ 5],  SRR3,  SRR3, SRR3, LEAF_RIGHT, LEAF_TOP,     0.5f*LEAF_WIDTH, 0.f, 1.f);
    set_ref_vertex(lv[ 6], -SRR3,  SRR3, SRR3, LEAF_LEFT,  LEAF_TOP,    -0.5f*LEAF_WIDTH, 0.f, 1.f);
    set_ref_vertex(lv[ 7],  SRR2,  SRR2, 0.f,  LEAF_RIGHT, LEAF_BOTTOM,  0.5f*LEAF_WIDTH, 0.f, 0.f);
    li[ 6] = 4; li[ 7] = 6; li[ 8] = 5;
    li[ 9] = 4; li[10] = 5; li[11] = 7;

    // next leaf
    set_ref_vertex(lv[ 8],  SRR2, -SRR2, 0.f,  LEAF_LEFT,  LEAF_BOTTOM, 0.f, -0.5f*LEAF_WIDTH, 0.f);
    set_ref_vertex(lv[ 9],  SRR3,  SRR3, SRR3, LEAF_RIGHT, LEAF_TOP,    0.f,  0.5f*LEAF_WIDTH, 1.f);
    set_ref_vertex(lv[10],  SRR3, -SRR3, SRR3, LEAF_LEFT,  LEAF_TOP,    0.f, -0.5f*LEAF_WIDTH, 1.f);
    set_ref_vertex(lv[11],  SRR2,  SRR2, 0.f,  LEAF_RIGHT, LEAF_BOTTOM, 0.f,  0.5f*LEAF_WIDTH, 0.f);
    li[12] = 8; li[13] =  9; li[14] = 10;
    li[15] = 8; li[16] = 11; li[17] =  9;

    // other side of same leaf
    set_ref_vertex(lv[12], -SRR2, -SRR2, 0.f,  LEAF_LEFT,  LEAF_BOTTOM, 0.f, -0.5f*LEAF_WIDTH, 0.f);
    set_ref_vertex(lv[13], -SRR3,  SRR3, SRR3, LEAF_RIGHT, LEAF_TOP,    0.f,  0.5f*LEAF_WIDTH, 1.f);
    set_ref_vertex(lv[14], -SRR3, -SRR3, SRR3, LEAF_LEFT,  LEAF_TOP,    0.f, -0.5f*LEAF_WIDTH, 1.f);
    set_ref_vertex(lv[15], -SRR2,  SRR2, 0.f,  LEAF_RIGHT, LEAF_BOTTOM, 0.f,  0.5f*LEAF_WIDTH, 0.f);
    li[18] = 12; li[19] = 14; li[20] = 13;
    li[21] = 12; li[22] = 13; li[23] = 15;

    // Generate geometry for the cylinders
    int slices = sLODSlices[lod];
    float base_radius = 0.65f;
    float top_radius = base_radius * sp.taper;
    float angle = 0;
    float angle_inc = 360.f/(slices-1);
    float z = 0.f;
    float z_inc = 1.f;
    if (slices > 3) {
        z_inc = 1.f/(slices - 3);
    }
    float radius = base_radius;

    float x1, y1;
    float noise_scale = sp.noise_mag;
    float nvec[3];

    const float cap_nudge = 0.1f;       // Height to 'peak' the caps on top/bottom of branch

    const int fractal_depth = 5;
    float nvec_scale  = 1.f * sp.noise_scale;
    float nvec_scalez = 4.f * sp.noise_scale;

    float tex_z_repeat = sp.repeat_z;

    float start_radius;
    float nangle = 0;
    float height = 1.f;
    float r0;

    int vcnt = 0;
    for (int i=0; i<slices; i++) {
        if (i==0) {
            z = - cap_nudge;
            r0 = 0.0;
        }
        else if (i==(slices - 1)) {
            z = 1.f + cap_nudge;
            r0 = 0.0;
        }
        else {
            z = (i - 1) * z_inc;
            r0 = base_radius + (top_radius - base_radius)*z;
        }

        for (int j=0; j<slices; j++) {
            if (slices - 1 == j) {
                angle = 0.f;
            }
            else {
                angle = j*angle_inc;
            }
            nangle = angle;

            x1 = cos(angle * TREE_DEG_TO_RAD);
            y1 = sin(angle * TREE_DEG_TO_RAD);
            float tu, tv;
            // This isn't totally accurate.  Should compute based on slope as well.
            start_radius = r0 * (1.f + 1.2f*fabs(z - 0.66f*height)/height);
            nvec[0] = cos(nangle * TREE_DEG_TO_RAD)*start_radius*nvec_scale;
            nvec[1] = sin(nangle * TREE_DEG_TO_RAD)*start_radius*nvec_scale;
            nvec[2] = z*nvec_scalez;
            // First and last slice at 0 radius (to bring in top/bottom of structure)
            radius = start_radius + LindenTreeTurbulence3(nvec, (float)fractal_depth)*noise_scale;

            if (slices - 1 == j) {
                // Not 0.5 for slight slop factor to avoid edges on leaves
                tu = 0.490f;
                tv = (1.f - z/2.f)*tex_z_repeat;
            }
            else {
                tu = (angle/360.f)*0.5f;
                tv = (1.f - z/2.f)*tex_z_repeat;
            }
            set_ref_vertex(ref.cyl_vtx[vcnt], x1, y1, 0.f, tu, tv, x1*radius, y1*radius, z);
            vcnt++;
        }
    }

    int icnt = 0;
    for (int i=0; i<(slices - 1); i++) {
        for (int j=0; j<(slices - 1); j++) {
            int x1_offset = j + 1;
            if ((j+1)==slices) {
                x1_offset = 0;
            }
            // Generate the matching quads
            ref.cyl_idx[icnt++] = j + (i*slices);
            ref.cyl_idx[icnt++] = x1_offset + ((i+1)*slices);
            ref.cyl_idx[icnt++] = j + ((i+1)*slices);

            ref.cyl_idx[icnt++] = j + (i*slices);
            ref.cyl_idx[icnt++] = x1_offset + (i*slices);
            ref.cyl_idx[icnt++] = x1_offset + ((i+1)*slices);
        }
    }

    ref.slices   = slices;
    ref.cyl_vnum = vcnt;
    ref.cyl_inum = icnt;
}


/*
LLVOTree::appendMesh(): 参照形状を変換して追加する（三角ポリゴン単位に展開する）．
*/
static void  append_mesh(LindenTreeMesh& mesh, const TreeMatrix& matrix, const TreeRefVertex* vtx, const int* idx, int inum)
{
    double nm[3][3];
    tree_matrix_normal(matrix, nm);

    for (int i=0; i<inum; i++) {
        if (mesh.num>=mesh.size) return;
        const TreeRefVertex& r = vtx[idx[i]];
        double p[3], n[3];
        for (int k=0; k<3; k++) {
            p[k] = matrix.a[k][0]*r.v[0] + matrix.a[k][1]*r.v[1] + matrix.a[k][2]*r.v[2] + matrix.t[k];
            n[k] = nm[k][0]*r.n[0] + nm[k][1]*r.n[1] + nm[k][2]*r.n[2];
        }
        double len = sqrt(n[0]*n[0] + n[1]*n[1] + n[2]*n[2]);
        if (len>0.0) { n[0] /= len; n[1] /= len; n[2] /= len;}

        mesh.vertex[mesh.num].set(p[0], p[1], p[2]);
        mesh.normal[mesh.num].set(n[0], n[1], n[2]);
        mesh.texcrd[mesh.num].set(r.t[0], r.t[1]);
        mesh.num++;
    }
}


struct  TreeGenParam
{
    const LindenTreeSpecies* sp;
    const TreeRefGeometry*   ref;
    float  droop;
    float  twist;
    float  branches;
};


static inline bool  is_trunk_segment(int trunk_depth, float scale)
{
    return (trunk_depth || (scale == 1.f));
}


/*
LLVOTree::calcNumVerts(): 生成されるポリゴンの頂点数（三角ポリゴンに展開した後の数）を数える．
stop_level は常に 0．
*/
static void  calc_num_verts(const TreeGenParam& gp, int& vert_count, int depth, int trunk_depth, float scale)
{
    if (depth > 0) {
        float length = is_trunk_segment(trunk_depth, scale) ? gp.sp->trunk_length : gp.sp->branch_length;
        float aspect = is_trunk_segment(trunk_depth, scale) ? gp.sp->trunk_aspect : gp.sp->branch_aspect;
        if (scale*length*aspect!=0.f && scale*length!=0.f) vert_count += gp.ref->cyl_inum;

        // Recurse to create more branches
        for (int i=0; i<(int)gp.branches; i++) {
            calc_num_verts(gp, vert_count, depth - 1, 0, scale*gp.sp->scale_step);
        }
        //  Recurse to continue trunk
        if (trunk_depth) {
            calc_num_verts(gp, vert_count, depth, trunk_depth - 1, scale*gp.sp->scale_step);
        }
    }
    else {
        vert_count += LEAF_INDICES;
    }
}


/*
LLVOTree::genBranchPipeline(): 枝を再帰的に生成し，先端に葉を付ける．stop_level は常に 0．
*/
static void  gen_branch_pipeline(const TreeGenParam& gp, LindenTreeMesh& mesh, const TreeMatrix& matrix, int depth, int trunk_depth, float scale)
{
    float length = is_trunk_segment(trunk_depth, scale) ? gp.sp->trunk_length : gp.sp->branch_length;
    float aspect = is_trunk_segment(trunk_depth, scale) ? gp.sp->trunk_aspect : gp.sp->branch_aspect;

    float constant_twist = 360.f/gp.branches;

    if (depth > 0) {
        {
            float width = scale * length * aspect;
            if (width!=0.f && scale*length!=0.f) {      // 大きさが 0 の枝は出力しない
                TreeMatrix scale_mat = tree_matrix_mul(matrix, tree_matrix_scale(width, width, scale*length));
                append_mesh(mesh, scale_mat, gp.ref->cyl_vtx, gp.ref->cyl_idx, gp.ref->cyl_inum);
            }
        }

        // Recurse to create more branches
        for (int i=0; i<(int)gp.branches; i++) {
            TreeMatrix trans_mat = tree_matrix_mul(matrix, tree_matrix_translate(0, 0, scale*length));
            //
            // LLQuaternion(20, Z) * LLQuaternion(droop, Y) * LLQuaternion(twist_i, Z): 左から順に適用される
            float twist_i = (constant_twist + ((i%2==0) ? gp.twist : -gp.twist))*i;
            TreeMatrix rot = tree_matrix_mul(tree_matrix_rotate_z(twist_i), tree_matrix_mul(tree_matrix_rotate_y(gp.droop), tree_matrix_rotate_z(20.0)));
            TreeMatrix rot_mat = tree_matrix_mul(trans_mat, rot);

            gen_branch_pipeline(gp, mesh, rot_mat, depth - 1, 0, scale*gp.sp->scale_step);
        }

        //  Recurse to continue trunk
        if (trunk_depth) {
            TreeMatrix trans_mat = tree_matrix_mul(matrix, tree_matrix_translate(0, 0, scale*length));
            TreeMatrix rot_mat = tree_matrix_mul(trans_mat, tree_matrix_rotate_z(70.5));   // rotate a bit around Z when ascending
            gen_branch_pipeline(gp, mesh, rot_mat, depth, trunk_depth - 1, scale*gp.sp->scale_step);
        }
    }
    else {
        //
        //  Append leaves as two 90 deg crossed quads with leaf textures
        //
        float ls = scale * gp.sp->leaf_scale;
        TreeMatrix scale_mat = tree_matrix_mul(matrix, tree_matrix_scale(ls, ls, ls));
        append_mesh(mesh, scale_mat, gp.ref->leaf_vtx, gp.ref->leaf_idx, LEAF_INDICES);
    }
}


/**
bool  jbxl::GenerateLindenTreeMesh(int species, LindenTreeMesh& mesh, int lod)

リンデンツリーのメッシュを生成する（LLVOTree::updateGeometry(), LLVOTree::updateMesh()）．

@param species  樹種（PrimBaseShape::State）．未定義の樹種は 0 として扱う．
@param mesh     生成された三角ポリゴンデータ．木のローカル座標系（Z軸周りに 90度回転済み）．
@param lod      枝の円柱の詳細度（0〜3．0 が最も細かい）．
@retval true    成功．
@retval false   メモリの確保に失敗．
*/
bool  jbxl::GenerateLindenTreeMesh(int species, LindenTreeMesh& mesh, int lod)
{
    mesh.free();
    if (lod<0 || lod>=LINDEN_TREE_LOD_NUM) lod = 0;

    const LindenTreeSpecies& sp = LindenTreeSpeciesTable[LindenTreeSpeciesIndex(species)];

    TreeRefGeometry* ref = new (std::nothrow) TreeRefGeometry;
    if (ref==NULL) return false;
    generate_reference_geometry(sp, lod, *ref);

    TreeGenParam gp;
    gp.sp  = &sp;
    gp.ref = ref;
    gp.droop = sp.droop + 25.f;     // mDroop + 25.f*(1.f - mTrunkBend.magVec()), mTrunkBend = 0
    gp.twist = sp.twist;
    gp.branches = sp.branches;

    int vert_count = 0;
    calc_num_verts(gp, vert_count, sp.depth, sp.trunk_depth, 1.0f);
    if (!mesh.reserve(vert_count)) {
        delete ref;
        return false;
    }

    // LLQuaternion(90.f*DEG_TO_RAD, LLVector4(0,0,1)) * getRotation(): オブジェクトの回転の前に Z軸周りに 90度回転する
    TreeMatrix matrix = tree_matrix_rotate_z(90.0);
    gen_branch_pipeline(gp, mesh, matrix, sp.depth, sp.trunk_depth, 1.0f);

    delete ref;
    return true;
}
