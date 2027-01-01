/**
@brief   非メッシュアバター（システムアバター）の形状生成．Second Life Viewer のコードを移植したもの．

@file    LindenAvatar.cpp
@author  Fumi.Iseki
@date    2027/01/01

@sa Viewer_Source: indra/llappearance/llpolymesh.cpp, llpolymorph.cpp, lldriverparam.cpp, llpolyskeletaldistortion.cpp
@sa Viewer_Source: indra/llappearance/llavatarjointmesh.cpp, llavatarappearance.cpp, llavatarappearancedefines.cpp
@sa Viewer_Source: indra/llcharacter/llvisualparam.cpp, lljoint.cpp, indra/llmath/xform.cpp, llquaternion.cpp
@sa Viewer_Source: indra/newview/llvoavatar.cpp, llviewerjointmesh.cpp, llskinningutil.cpp
@sa Viewer_Source: indra/newview/app_settings/shaders/class1/avatar/avatarSkinV.glsl
@sa Viewer_Source: indra/newview/character/avatar_lad.xml, avatar_skeleton.xml, *.llm
*/

/*
 * This file contains code copied and ported from the Second Life Viewer Source Code
 * (https://github.com/secondlife/viewer, commit e88338301a9f8ef8f2b32cd49eebe757309c5531).
 *
 *   - LAvatarPolyMesh::load() is ported from LLPolyMeshSharedData::loadMesh() (llpolymesh.cpp)
 *     and LLPolyMorphData::loadBinary() (llpolymorph.cpp). The binary format of the .llm files
 *     and the order of the data are the same as in the viewer.
 *   - LindenAvatarBase::load() reads avatar_lad.xml and avatar_skeleton.xml in the same way as
 *     LLAvatarAppearance::loadAvatar(), LLAvatarSkeletonInfo::parseXml(), LLAvatarBoneInfo::parseXml(),
 *     LLVisualParamInfo::parseXml(), LLPolyMorphTargetInfo::parseXml(), LLDriverParamInfo::parseXml(),
 *     LLPolySkeletalDistortionInfo::parseXml() and LLAvatarXmlInfo::parseXmlAttachmentPoints().
 *     The default values of the attributes are the same as in the viewer.
 *   - LindenAvatar::setAppearance() is ported from LLVOAvatar::parseAppearanceMessage() (the order
 *     of the visual parameters) and U8_to_F32() (indra/llmath/llquantize.h).
 *   - LindenAvatar::setWeight() and drivenWeight() are ported from LLVisualParam::setWeight(),
 *     LLDriverParam::setWeight() and LLDriverParam::getDrivenWeight() (lldriverparam.cpp).
 *   - The skeletal distortions are ported from LLPolySkeletalDistortion::setInfo() and apply()
 *     (llpolyskeletaldistortion.cpp), the volume morphs from LLPolyMorphTarget::apply() (llpolymorph.cpp),
 *     the joint transformations from LLXformMatrix::update() and updateMatrix() (xform.cpp),
 *     and the joint position overrides from LLVOAvatar::addAttachmentOverridesForObject(),
 *     LLJoint::aboveJointPosThreshold() and LLVector3OverrideMap::findActiveOverride() (lljoint.cpp).
 *   - The morph targets are ported from LLPolyMorphTarget::apply() (llpolymorph.cpp).
 *   - The skinning of the base meshes is ported from LLAvatarJointMesh::setupJoint(), totalSkinOffset(),
 *     getBaseSkeletonAncestor(), LLSkinJoint::setupSkinJoint() (llavatarjointmesh.cpp),
 *     LLViewerJointMesh::uploadJointMatrices() (llviewerjointmesh.cpp) and getSkinnedTransform()
 *     (avatarSkinV.glsl). The eyeballs are transformed as in LLViewerJointMesh::drawShape().
 *   - The body size is ported from LLAvatarAppearance::computeBodySize() (llavatarappearance.cpp), and the height
 *     of the pelvis above the ground (getPelvisHeight()) from LLVOAvatar::updateCharacter() (llvoavatar.cpp:
 *     the root position is lowered by 0.5*mBodySize - mPelvisToFoot and raised by the hover offset).
 *   - The skinning of the rigged meshes (getSkinningMatrix()) is ported from
 *     LLSkinningUtil::initSkinningMatrixPalette() (llskinningutil.cpp).
 *   - The attachment points are ported from LLVOAvatar::buildCharacter() (setOriginalPosition(),
 *     LLQuaternion::setQuat(roll, pitch, yaw)) and mayaQ() (llquaternion.cpp).
 *   - The constants (mesh types, baked textures) are copied from llavatarappearancedefines.cpp.
 *
 * Changes for OAR Converter:
 *   - LLQuaternion (whose multiplication a*b is the Hamilton product b*a) and LLMatrix4 (row vector)
 *     calculations are rewritten with Hamilton quaternions and column vectors. The order of the
 *     transformations is not changed.
 *   - Only the level of detail 0 of the meshes is used. The binormals and the clothing weights are not kept.
 *   - The morphs with morph masks (morph_masks of avatar_lad.xml) are not applied. In the viewer the masks are
 *     the auxiliary (fifth) component of the baked textures (LLVOAvatar::onBakedTextureMasksLoaded()),
 *     so some displacements of the clothing (e.g. pants flair) are not reproduced.
 *     The physics morphs (cloned morphs) and the animations are not applied (the default pose).
 *   - The joint position override of mPelvis, the pelvis fixup (pelvis_offset) and lock_scale_if_joint_position
 *     are not applied.
 *   - The visual parameters are applied once (not differentially).
 *   - The input data are checked more strictly than in the viewer, and invalid data are rejected instead of
 *     being clamped: the values of the .llm files must be finite and not too large, the vertex weights must be
 *     0 <= w < 15 and their joint index (and the next joint index used for blending) must be less than the
 *     number of the joint render data, a truncated morph name is an error, the joints of the meshes and the
 *     joints used by computeBodySize() must exist in the skeleton, the skeleton must not have duplicated names,
 *     the XML files must be parsed without errors and their numbers must be finite and not too large, and the
 *     computed skeleton and meshes must be finite and not too large.
 *
 * This file is distributed under the GNU Lesser General Public License, version 2.1 only.
 * See also Licenses/SecondLifeViewer.License/.
 *
 * $LicenseInfo:firstyear=2001&license=viewerlgpl$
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
 *
 * avatarSkinV.glsl: $LicenseInfo:firstyear=2007&license=viewerlgpl$ Copyright (C) 2007, Linden Research, Inc.
 * llskinningutil.cpp: $LicenseInfo:firstyear=2015&license=viewerlgpl$ Copyright (C) 2015, Linden Research, Inc.
 * lldrawpoolavatar.cpp: $LicenseInfo:firstyear=2002&license=viewerlgpl$ Copyright (C) 2010, Linden Research, Inc.
 * (the same license as above)
 */

#include "LindenAvatar.h"
#include "txml.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>


using namespace jbxl;


///////////////////////////////////////////////////////////////////////////////////////////////
// Constants (indra/llappearance/llavatarappearancedefines.cpp, avatar_lad.xml)
//

const char*  jbxl::LindenAvatarMeshTypeName[LAVATAR_MESH_NUM] = {
    "hairMesh", "headMesh", "eyelashMesh", "upperBodyMesh", "lowerBodyMesh", "eyeBallLeftMesh", "eyeBallRightMesh", "skirtMesh"
};

const char*  jbxl::LindenAvatarMeshFileName[LAVATAR_MESH_NUM] = {
    "avatar_hair.llm", "avatar_head.llm", "avatar_eyelashes.llm", "avatar_upper_body.llm", "avatar_lower_body.llm",
    "avatar_eye.llm", "avatar_eye.llm", "avatar_skirt.llm"
};

// MeshEntry の BAKED_* （BAKED_HAIR, BAKED_HEAD, BAKED_HEAD, BAKED_UPPER, BAKED_LOWER, BAKED_EYES, BAKED_EYES, BAKED_SKIRT）
const int  jbxl::LindenAvatarMeshBakedTexture[LAVATAR_MESH_NUM] = {
    LAVATAR_TEX_HAIR_BAKED, LAVATAR_TEX_HEAD_BAKED, LAVATAR_TEX_HEAD_BAKED, LAVATAR_TEX_UPPER_BAKED, LAVATAR_TEX_LOWER_BAKED,
    LAVATAR_TEX_EYES_BAKED, LAVATAR_TEX_EYES_BAKED, LAVATAR_TEX_SKIRT_BAKED
};


#define  LLM_HEADER_BINARY          "Linden Binary Mesh 1.0"
#define  LLM_HEADER_SIZE            24
#define  LLM_NAME_SIZE              64
#define  LAVATAR_NORMAL_SOFTEN      0.65        // NORMAL_SOFTEN_FACTOR (llpolymorph.cpp)
#define  LAVATAR_JOINT_POS_THRESHOLD 0.0001     // LL_JOINT_TRESHOLD_POS_OFFSET (lljoint.h)
#define  LAVATAR_MAX_PALETTE        15          // getSkinnedTransform(): min(i, 14) (avatarSkinV.glsl)
#define  LAVATAR_MAX_DRIVER_DEPTH   8
#define  LAVATAR_DEG2RAD            0.017453292519943295
#define  LAVATAR_MAX_LLM_VALUE      1.0e4       // .llm の座標，法線，UV，モーフの差分等の絶対値の上限（不正なデータの検出用）
#define  LAVATAR_MAX_XML_VALUE      1.0e6       // avatar_lad.xml, avatar_skeleton.xml の数値の絶対値の上限（同上）
#define  LAVATAR_MAX_COORD          1.0e4       // 生成したメッシュの座標の絶対値の上限（アバター座標系．同上）


///////////////////////////////////////////////////////////////////////////////////////////////
// Quaternion (Hamilton, w x y z) and vector utilities
//

static void  quat_identity(double q[4]) { q[0] = 1.0; q[1] = q[2] = q[3] = 0.0;}

// r = a * b (Hamilton). b を先に適用し，次に a を適用する回転．
static void  quat_mul(const double a[4], const double b[4], double r[4])
{
    double w = a[0]*b[0] - a[1]*b[1] - a[2]*b[2] - a[3]*b[3];
    double x = a[0]*b[1] + a[1]*b[0] + a[2]*b[3] - a[3]*b[2];
    double y = a[0]*b[2] - a[1]*b[3] + a[2]*b[0] + a[3]*b[1];
    double z = a[0]*b[3] + a[1]*b[2] - a[2]*b[1] + a[3]*b[0];
    r[0] = w; r[1] = x; r[2] = y; r[3] = z;
}

// r = q v q^-1（LLVector3 * LLQuaternion と同じ回転）
static void  quat_rotate(const double q[4], const double v[3], double r[3])
{
    double tx = 2.0*(q[2]*v[2] - q[3]*v[1]);
    double ty = 2.0*(q[3]*v[0] - q[1]*v[2]);
    double tz = 2.0*(q[1]*v[1] - q[2]*v[0]);
    double x = v[0] + q[0]*tx + (q[2]*tz - q[3]*ty);
    double y = v[1] + q[0]*ty + (q[3]*tx - q[1]*tz);
    double z = v[2] + q[0]*tz + (q[1]*ty - q[2]*tx);
    r[0] = x; r[1] = y; r[2] = z;
}

static void  quat_axis(double angle, int axis, double q[4])
{
    quat_identity(q);
    q[0] = cos(angle*0.5);
    q[axis+1] = sin(angle*0.5);
}

// mayaQ(x, y, z, LLQuaternion::XYZ) = xQ * yQ * zQ (LLQuaternion) = zQ yQ xQ (Hamilton)．角度は度．
static void  quat_mayaXYZ(const double deg[3], double q[4])
{
    double qx[4], qy[4], qz[4], t[4];
    quat_axis(deg[0]*LAVATAR_DEG2RAD, 0, qx);
    quat_axis(deg[1]*LAVATAR_DEG2RAD, 1, qy);
    quat_axis(deg[2]*LAVATAR_DEG2RAD, 2, qz);
    quat_mul(qz, qy, t);
    quat_mul(t, qx, q);
}

// LLQuaternion::setQuat(roll, pitch, yaw)．角度は度．
static void  quat_setQuat(const double deg[3], double q[4])
{
    double roll  = deg[0]*LAVATAR_DEG2RAD*0.5;
    double pitch = deg[1]*LAVATAR_DEG2RAD*0.5;
    double yaw   = deg[2]*LAVATAR_DEG2RAD*0.5;
    double sinX = sin(roll),  cosX = cos(roll);
    double sinY = sin(pitch), cosY = cos(pitch);
    double sinZ = sin(yaw),   cosZ = cos(yaw);
    q[0] = cosX*cosY*cosZ - sinX*sinY*sinZ;
    q[1] = sinX*cosY*cosZ + cosX*sinY*sinZ;
    q[2] = cosX*sinY*cosZ - sinX*cosY*sinZ;
    q[3] = cosX*cosY*sinZ + sinX*sinY*cosZ;
}

// 回転，スケール，平行移動の 3x4 行列（列ベクトル）．LLMatrix4::initAll(scale, rotation, position) と同じ．
static void  matrix_from_srt(const double s[3], const double q[4], const double t[3], double m[3][4])
{
    for (int c=0; c<3; c++) {
        double e[3] = {0.0, 0.0, 0.0};
        e[c] = s[c];
        double r[3];
        quat_rotate(q, e, r);
        m[0][c] = r[0]; m[1][c] = r[1]; m[2][c] = r[2];
    }
    m[0][3] = t[0]; m[1][3] = t[1]; m[2][3] = t[2];
}

static void  matrix_apply(const double m[3][4], const double v[3], double r[3])
{
    for (int i=0; i<3; i++) r[i] = m[i][0]*v[0] + m[i][1]*v[1] + m[i][2]*v[2] + m[i][3];
}

static void  matrix_apply3(const double m[3][4], const double v[3], double r[3])
{
    for (int i=0; i<3; i++) r[i] = m[i][0]*v[0] + m[i][1]*v[1] + m[i][2]*v[2];
}

static void  normalize3(double v[3])
{
    double len = sqrt(v[0]*v[0] + v[1]*v[1] + v[2]*v[2]);
    if (len>0.0 && std::isfinite(len)) { v[0] /= len; v[1] /= len; v[2] /= len;}
    else { v[0] = 0.0; v[1] = 0.0; v[2] = 1.0;}
}


///////////////////////////////////////////////////////////////////////////////////////////////
// .llm (llpolymesh.cpp, llpolymorph.cpp)
//

class  LLMReader
{
public:
    const unsigned char* buf;
    size_t  size;
    size_t  pos;
    bool    ok;

    LLMReader(const unsigned char* b, size_t s) { buf = b; size = s; pos = 0; ok = true;}

    bool  bytes(void* dst, size_t n) {
        if (!ok || n>size || pos>size-n) { ok = false; return false;}
        if (dst!=NULL) memcpy(dst, buf + pos, n);
        pos += n;
        return true;
    }
    bool  skip(size_t n) { return bytes(NULL, n);}
    size_t  remain(void) { return ok ? size - pos : 0;}
    // 有限で，絶対値が LAVATAR_MAX_LLM_VALUE 以下の float
    bool  value(float& f) {
        f = f32();
        if (!ok) return false;
        if (!std::isfinite(f) || fabs(f)>LAVATAR_MAX_LLM_VALUE) { ok = false; return false;}
        return true;
    }
    unsigned int  u8(void)  { unsigned char c = 0; bytes(&c, 1); return c;}
    unsigned int  u16(void) { unsigned char c[2] = {0, 0}; bytes(c, 2); return (unsigned int)c[0] | ((unsigned int)c[1]<<8);}
    unsigned int  u32(void) {
        unsigned char c[4] = {0, 0, 0, 0};
        bytes(c, 4);
        return (unsigned int)c[0] | ((unsigned int)c[1]<<8) | ((unsigned int)c[2]<<16) | ((unsigned int)c[3]<<24);
    }
    int    s16(void) { unsigned int v = u16(); return (v & 0x8000) ? (int)v - 0x10000 : (int)v;}
    int    s32(void) { unsigned int v = u32(); return (int)v;}       // 2の補数
    float  f32(void) { unsigned int v = u32(); float f; memcpy(&f, &v, sizeof(float)); return f;}
    bool   floats(std::vector<float>& vec, size_t n) {
        for (size_t i=0; i<n; i++) {
            float f = f32();
            if (!ok) return false;
            if (!std::isfinite(f) || fabs(f)>LAVATAR_MAX_LLM_VALUE) { ok = false; return false;}
            vec.push_back(f);
        }
        return true;
    }
    std::string  name(void) {
        char nm[LLM_NAME_SIZE + 1];
        memset(nm, 0, sizeof(nm));
        bytes(nm, LLM_NAME_SIZE);
        return std::string(nm);
    }
};


void  LAvatarPolyMesh::clear(void)
{
    hasWeights = false;
    for (int i=0; i<3; i++) { position[i] = 0.0f; rotation[i] = 0.0f; scale[i] = 1.0f;}
    numVertices = 0;
    coords.clear();
    normals.clear();
    texcoords.clear();
    weights.clear();
    faces.clear();
    jointNames.clear();
    morphs.clear();
}


/**
.llm ファイルを読み込む（LLPolyMeshSharedData::loadMesh(), LLPolyMorphData::loadBinary()）．LOD 0 のメッシュのみ．
*/
bool  LAvatarPolyMesh::load(const char* path)
{
    clear();
    if (path==NULL) return false;

    FILE* fp = fopen(path, "rb");
    if (fp==NULL) return false;
    std::vector<unsigned char> data;
    unsigned char rd[4096];
    size_t n;
    while ((n = fread(rd, 1, sizeof(rd), fp))>0) {
        data.insert(data.end(), rd, rd + n);
        if (data.size()>(size_t)64*1024*1024) { fclose(fp); return false;}   // 異常に大きいファイル
    }
    fclose(fp);

    if (data.size()<LLM_HEADER_SIZE) return false;
    if (strncmp((const char*)&data[0], LLM_HEADER_BINARY, strlen(LLM_HEADER_BINARY))) return false;

    LLMReader rf(&data[0], data.size());
    rf.skip(LLM_HEADER_SIZE);

    hasWeights = (rf.u8()!=0);
    bool hasDetailTexCoords = (rf.u8()!=0);
    for (int i=0; i<3; i++) if (!rf.value(position[i])) return false;
    for (int i=0; i<3; i++) if (!rf.value(rotation[i])) return false;
    rf.u8();                                    // rotationOrder（ビューアーでも 0 (XYZ) に固定される）
    for (int i=0; i<3; i++) if (!rf.value(scale[i])) return false;
    if (!rf.ok) return false;

    // Vertices (LOD 0)
    numVertices = (int)rf.u16();
    if (!rf.ok || numVertices<=0) return false;
    if (!rf.floats(coords, 3*(size_t)numVertices))  return false;
    if (!rf.floats(normals, 3*(size_t)numVertices)) return false;
    if (!rf.skip(3*sizeof(float)*(size_t)numVertices)) return false;           // binormals
    if (!rf.floats(texcoords, 2*(size_t)numVertices)) return false;
    if (hasDetailTexCoords) {
        if (!rf.skip(2*sizeof(float)*(size_t)numVertices)) return false;       // detail texcoords
    }
    if (hasWeights) {
        // 重みの整数部は関節（joint render data）の番号，小数部は次の関節との混合比．
        // ビューアー（avatarSkinV.glsl）の行列パレットは LAVATAR_MAX_PALETTE 個なので，0 以上 LAVATAR_MAX_PALETTE 未満とする．
        // 実際の関節数との照合は LindenAvatar::computeMesh() で行う．
        if (!rf.floats(weights, (size_t)numVertices)) return false;
        for (int i=0; i<numVertices; i++) {
            if (!(weights[i]>=0.0f && weights[i]<(float)LAVATAR_MAX_PALETTE)) return false;
        }
    }

    // Faces
    int numFaces = (int)rf.u16();
    if (!rf.ok || numFaces<=0) return false;
    for (int i=0; i<numFaces; i++) {
        int face[3];
        for (int j=0; j<3; j++) face[j] = rf.s16();
        if (!rf.ok) return false;
        if (face[0]<0 || face[1]<0 || face[2]<0 || face[0]>=numVertices || face[1]>=numVertices || face[2]>=numVertices) return false;
        faces.push_back(face[0]);
        faces.push_back(face[1]);
        faces.push_back(face[2]);
    }

    // Skin joints
    if (hasWeights) {
        int numSkinJoints = (int)rf.u16();
        if (!rf.ok || numSkinJoints<=0) return false;
        for (int i=0; i<numSkinJoints; i++) {
            std::string jn = rf.name();
            if (!rf.ok || jn.empty()) return false;
            jointNames.push_back(jn);
        }
    }

    // Morphs (LLPolyMorphData::loadBinary())
    while (rf.ok) {
        // ビューアーは名前を読めなければ終了する．ここでは，データがちょうど終わった場合だけを正常な終了とし，
        // 名前の途中で切れている場合はエラーとする．
        if (rf.remain()==0) break;
        if (rf.remain()<LLM_NAME_SIZE) return false;
        std::string morphName = rf.name();
        if (!rf.ok) return false;
        if (morphName=="End Morphs") break;
        if (morphName.empty()) return false;

        LAvatarMorph morph;
        morph.name = morphName;
        int numMorphVerts = rf.s32();
        if (!rf.ok || numMorphVerts<=0 || numMorphVerts>numVertices) return false;
        for (int v=0; v<numMorphVerts; v++) {
            unsigned int index = rf.u32();
            if (!rf.ok || index>=(unsigned int)numVertices) return false;
            morph.index.push_back((int)index);
            if (!rf.floats(morph.coord, 3))  return false;
            if (!rf.floats(morph.normal, 3)) return false;
            if (!rf.skip(3*sizeof(float)))   return false;       // binormal
            if (!rf.floats(morph.texcrd, 2)) return false;
        }
        morphs.push_back(morph);
    }
    // 以降の頂点の共有情報（mSharedVerts）は使用しない

    return rf.ok;
}


const LAvatarMorph*  LAvatarPolyMesh::findMorph(const std::string& nm) const
{
    for (size_t i=0; i<morphs.size(); i++) {
        if (morphs[i].name==nm) return &morphs[i];
    }
    return NULL;
}


///////////////////////////////////////////////////////////////////////////////////////////////
// avatar_lad.xml, avatar_skeleton.xml
//

static bool  is_name_node(tXML* node, const char* name)
{
    if (node==NULL || node->ldat.id!=XML_NAME_NODE || node->ldat.key.buf==NULL) return false;
    return !strcmp((const char*)node->ldat.key.buf, name);
}

// 属性値（tXML の属性値は引用符を含む）
static bool  xml_attr(tXML* node, const char* name, std::string& val)
{
    char* v = xml_get_node_attr(node, name);
    if (v==NULL) return false;
    std::string s(v);
    if (s.size()>=2 && (s[0]=='"' || s[0]=='\'') && s[s.size()-1]==s[0]) s = s.substr(1, s.size()-2);
    val = s;
    return true;
}

// 属性はあるが値が不正（数値でない，非有限，大き過ぎる）な場合に true にする．LindenAvatarBase::load() で検査する．
static bool  xml_value_error = false;

static bool  xml_attr_double(tXML* node, const char* name, double& val)
{
    std::string s;
    if (!xml_attr(node, name, s)) return false;
    char* end = NULL;
    double d = strtod_c(s.c_str(), &end);
    if (end==s.c_str() || !std::isfinite(d) || fabs(d)>LAVATAR_MAX_XML_VALUE) {
        xml_value_error = true;
        return false;
    }
    val = d;
    return true;
}

static bool  xml_attr_int(tXML* node, const char* name, int& val)
{
    double d;
    if (!xml_attr_double(node, name, d)) return false;
    if (d<-2147483647.0 || d>2147483647.0) { xml_value_error = true; return false;}
    val = (int)d;
    return true;
}

static bool  xml_attr_vec3(tXML* node, const char* name, double v[3])
{
    std::string s;
    if (!xml_attr(node, name, s)) return false;
    const char* p = s.c_str();
    double t[3];
    for (int i=0; i<3; i++) {
        char* end = NULL;
        t[i] = strtod_c(p, &end);
        if (end==p || !std::isfinite(t[i]) || fabs(t[i])>LAVATAR_MAX_XML_VALUE) {
            xml_value_error = true;
            return false;
        }
        p = end;
    }
    v[0] = t[0]; v[1] = t[1]; v[2] = t[2];
    return true;
}


// avatar_skeleton.xml の bone / collision_volume（LLAvatarBoneInfo::parseXml()）
static bool  parse_skeleton_node(tXML* node, int parent, LindenAvatarBase* base)
{
    for (tXML* nd=node; nd!=NULL; nd=nd->ysis) {
        bool isBone = is_name_node(nd, "bone");
        bool isVol  = is_name_node(nd, "collision_volume");
        if (!isBone && !isVol) continue;

        LAvatarJointDef jd;
        jd.parent = parent;
        jd.isBone = isBone;
        if (!xml_attr(nd, "name", jd.name)) return false;
        if (!xml_attr_vec3(nd, "pos", jd.pos))   return false;
        if (!xml_attr_vec3(nd, "rot", jd.rot))   return false;
        if (!xml_attr_vec3(nd, "scale", jd.scale)) return false;
        jd.pivot[0] = jd.pivot[1] = jd.pivot[2] = 0.0;
        if (isBone && !xml_attr_vec3(nd, "pivot", jd.pivot)) return false;
        std::string support;
        jd.base = true;                                     // support の既定値は base
        if (xml_attr(nd, "support", support) && support=="extended") jd.base = false;

        if (base->jointIndex.find(jd.name)!=base->jointIndex.end()) return false;  // 同じ名前の関節
        int idx = (int)base->joints.size();
        base->joints.push_back(jd);
        base->joints[parent].children.push_back(idx);
        base->jointIndex[jd.name] = idx;

        if (isBone && !parse_skeleton_node(nd->next, idx, base)) return false;
    }
    return true;
}


static void  read_param(tXML* nd, tXML* parent, LindenAvatarBase* base)
{
    LAvatarParamDef pd;
    pd.id    = -1;
    pd.group = 0;               // VISUAL_PARAM_GROUP_TWEAKABLE
    pd.minw  = 0.0;
    pd.maxw  = 1.0;
    pd.defw  = 0.0;
    pd.sex   = LAVATAR_SEX_BOTH;
    pd.type  = LAVATAR_PARAM_OTHER;
    pd.mesh  = -1;
    pd.masked = false;

    if (!xml_attr_int(nd, "id", pd.id) || pd.id<0) return;
    xml_attr_int(nd, "group", pd.group);
    xml_attr_double(nd, "value_min", pd.minw);
    xml_attr_double(nd, "value_max", pd.maxw);
    double def;
    if (xml_attr_double(nd, "value_default", def)) {
        pd.defw = (std::max)(pd.minw, (std::min)(pd.maxw, def));   // llclamp(default_weight, min, max)
    }
    std::string sex;
    if (xml_attr(nd, "sex", sex)) {
        if      (sex=="male")   pd.sex = LAVATAR_SEX_MALE;
        else if (sex=="female") pd.sex = LAVATAR_SEX_FEMALE;
    }
    xml_attr(nd, "name", pd.name);

    // 種類
    for (tXML* ch=nd->next; ch!=NULL; ch=ch->ysis) {
        if (is_name_node(ch, "param_morph")) {
            if (is_name_node(parent, "mesh")) {
                std::string type, lod;
                xml_attr(parent, "type", type);
                if (xml_attr(parent, "lod", lod) && atoi(lod.c_str())!=0) return;     // LOD 0 以外のモーフは使用しない
                for (int m=0; m<LAVATAR_MESH_NUM; m++) {
                    if (type==LindenAvatarMeshTypeName[m]) pd.mesh = m;
                }
                if (pd.mesh>=0) pd.type = LAVATAR_PARAM_MORPH;
            }
            for (tXML* vm=ch->next; vm!=NULL; vm=vm->ysis) {
                if (!is_name_node(vm, "volume_morph")) continue;
                LAvatarVolMorph vol;
                if (!xml_attr(vm, "name", vol.name)) continue;
                vol.scale[0] = vol.scale[1] = vol.scale[2] = 0.0;
                vol.pos[0] = vol.pos[1] = vol.pos[2] = 0.0;
                xml_attr_vec3(vm, "scale", vol.scale);
                xml_attr_vec3(vm, "pos", vol.pos);
                pd.volumes.push_back(vol);
            }
        }
        else if (is_name_node(ch, "param_skeleton")) {
            pd.type = LAVATAR_PARAM_SKELETON;
            for (tXML* bn=ch->next; bn!=NULL; bn=bn->ysis) {
                if (!is_name_node(bn, "bone")) continue;
                LAvatarSkelBone sb;
                if (!xml_attr(bn, "name", sb.name)) continue;
                if (!xml_attr_vec3(bn, "scale", sb.scale)) continue;
                sb.hasOffset = xml_attr_vec3(bn, "offset", sb.offset);
                if (!sb.hasOffset) sb.offset[0] = sb.offset[1] = sb.offset[2] = 0.0;
                pd.bones.push_back(sb);
            }
        }
        else if (is_name_node(ch, "param_driver")) {
            pd.type = LAVATAR_PARAM_DRIVER;
            for (tXML* dv=ch->next; dv!=NULL; dv=dv->ysis) {
                if (!is_name_node(dv, "driven")) continue;
                LAvatarDriven dr;
                if (!xml_attr_int(dv, "id", dr.id)) continue;
                // LLDriverParamInfo::parseXml() の既定値
                dr.min1 = pd.minw;
                dr.max1 = pd.maxw;
                dr.max2 = dr.max1;
                dr.min2 = dr.max1;
                xml_attr_double(dv, "min1", dr.min1);
                xml_attr_double(dv, "max1", dr.max1);
                xml_attr_double(dv, "max2", dr.max2);
                xml_attr_double(dv, "min2", dr.min2);
                pd.driven.push_back(dr);
            }
        }
    }

    base->paramIndex[pd.id].push_back((int)base->params.size());
    base->params.push_back(pd);
}


static void  read_attachment_point(tXML* nd, LindenAvatarBase* base)
{
    LAvatarAttachPoint ap;
    if (!xml_attr_int(nd, "id", ap.id)) return;
    xml_attr(nd, "name", ap.name);
    if (!xml_attr(nd, "joint", ap.joint)) return;
    std::string hud;
    ap.hud = (xml_attr(nd, "hud", hud) && hud=="true");
    ap.hasPos = xml_attr_vec3(nd, "position", ap.pos);
    ap.hasRot = xml_attr_vec3(nd, "rotation", ap.rot);
    if (!ap.hasPos) ap.pos[0] = ap.pos[1] = ap.pos[2] = 0.0;
    if (!ap.hasRot) ap.rot[0] = ap.rot[1] = ap.rot[2] = 0.0;
    base->attachPoints[ap.id] = ap;
}


static void  walk_lad(tXML* node, tXML* parent, LindenAvatarBase* base, std::vector<std::string>& masks)
{
    for (tXML* nd=node; nd!=NULL; nd=nd->ysis) {
        if (nd->ldat.id!=XML_NAME_NODE) continue;
        if (is_name_node(nd, "param")) {
            read_param(nd, parent, base);
        }
        else if (is_name_node(nd, "attachment_point")) {
            read_attachment_point(nd, base);
        }
        else if (is_name_node(nd, "mask") && is_name_node(parent, "morph_masks")) {
            std::string mn;
            if (xml_attr(nd, "morph_name", mn)) masks.push_back(mn);
        }
        else {
            walk_lad(nd->next, nd, base, masks);
        }
    }
}


// XMLファイルを読み込んで解釈する．tXML はタグ名の直後の改行を受け付けないため（avatar_lad.xml は "<param\n id=..."），
// 改行とタブを空白にしてから解釈する．
static tXML*  parse_xml_file(const char* path)
{
    FILE* fp = fopen(path, "rb");
    if (fp==NULL) return NULL;
    std::string text;
    char rd[4096];
    size_t n;
    while ((n = fread(rd, 1, sizeof(rd), fp))>0) {
        text.append(rd, n);
        if (text.size()>(size_t)64*1024*1024) { fclose(fp); return NULL;}   // 異常に大きいファイル
    }
    fclose(fp);
    for (size_t i=0; i<text.size(); i++) {
        if (text[i]=='\r' || text[i]=='\n' || text[i]=='\t') text[i] = ' ';
        else if (text[i]=='\0') return NULL;
    }
    std::vector<char> buf(text.begin(), text.end());
    buf.push_back('\0');
    return xml_parse(&buf[0]);
}


static std::string  join_path(const char* dir, const char* file)
{
    std::string path(dir);
    if (!path.empty() && path[path.size()-1]!='/' && path[path.size()-1]!='\\') {
#ifdef WIN32
        path += "\\";
#else
        path += "/";
#endif
    }
    path += file;
    return path;
}


/**
アバターの共通データ（avatar_lad.xml, avatar_skeleton.xml, .llm）を読み込む．

@param dir  データファイルのディレクトリ
*/
bool  LindenAvatarBase::load(const char* dir)
{
    loaded = false;
    xml_value_error = false;
    joints.clear();
    jointIndex.clear();
    params.clear();
    paramIndex.clear();
    transmitted.clear();
    attachPoints.clear();
    if (dir==NULL) return false;

    // mRoot（LLAvatarAppearance の mRoot．骨格の外にあるルート）
    LAvatarJointDef root;
    root.name   = "mRoot";
    root.parent = -1;
    root.isBone = true;
    root.base   = true;
    for (int i=0; i<3; i++) { root.pos[i] = 0.0; root.rot[i] = 0.0; root.scale[i] = 1.0; root.pivot[i] = 0.0;}
    joints.push_back(root);
    jointIndex[root.name] = 0;

    // Skeleton
    std::string path = join_path(dir, LAVATAR_SKELETON_FILE);
    if (!file_exist(path.c_str())) return false;    // データの無いディレクトリ（エラーメッセージは出さない）
    tXML* xml = parse_xml_file(path.c_str());
    if (xml==NULL || xml->state!=JBXL_XML_PARSED) {
        PRINT_MESG("LindenAvatarBase::load: ERROR: XML parse error in %s\n", path.c_str());
        if (xml!=NULL) del_all_xml(&xml);
        return false;
    }
    tXML* sk = NULL;
    for (tXML* nd=xml->next; nd!=NULL; nd=nd->ysis) {
        if (is_name_node(nd, "linden_skeleton")) { sk = nd; break;}
    }
    bool ret = (sk!=NULL && parse_skeleton_node(sk->next, 0, this));
    del_all_xml(&xml);
    if (!ret || xml_value_error) {
        PRINT_MESG("LindenAvatarBase::load: ERROR: invalid skeleton data in %s\n", path.c_str());
        return false;
    }
    // computeBodySize() 等で使う関節
    static const char* required[] = { "mPelvis", "mTorso", "mChest", "mNeck", "mHead", "mSkull", "mHipLeft", "mKneeLeft",
                                      "mAnkleLeft", "mFootLeft", "mEyeLeft", "mEyeRight", NULL };
    for (int i=0; required[i]!=NULL; i++) {
        if (findJoint(required[i])<=0) {
            PRINT_MESG("LindenAvatarBase::load: ERROR: joint %s is not found in %s\n", required[i], path.c_str());
            return false;
        }
    }

    // Avatar LAD
    path = join_path(dir, LAVATAR_LAD_FILE);
    xml = parse_xml_file(path.c_str());
    if (xml==NULL || xml->state!=JBXL_XML_PARSED) {
        PRINT_MESG("LindenAvatarBase::load: ERROR: XML parse error in %s\n", path.c_str());
        if (xml!=NULL) del_all_xml(&xml);
        return false;
    }
    std::vector<std::string> masks;
    walk_lad(xml->next, xml, this, masks);
    del_all_xml(&xml);
    if (params.empty() || findParam(LAVATAR_PARAM_ID_MALE)==NULL || xml_value_error) {
        PRINT_MESG("LindenAvatarBase::load: ERROR: invalid visual parameters in %s\n", path.c_str());
        return false;
    }

    for (size_t i=0; i<masks.size(); i++) {
        for (size_t p=0; p<params.size(); p++) {
            if (params[p].type==LAVATAR_PARAM_MORPH && params[p].name==masks[i]) params[p].masked = true;
        }
    }

    // 送信されるパラメータ（LLVOAvatar::parseAppearanceMessage()．id の昇順で group 0 と 3）
    for (std::map<int, std::vector<int> >::const_iterator it=paramIndex.begin(); it!=paramIndex.end(); ++it) {
        int g = params[it->second[0]].group;
        if (g==0 || g==3) transmitted.push_back(it->first);
    }

    // Meshes
    for (int m=0; m<LAVATAR_MESH_NUM; m++) {
        path = join_path(dir, LindenAvatarMeshFileName[m]);
        if (!mesh[m].load(path.c_str())) {
            PRINT_MESG("LindenAvatarBase::load: ERROR: invalid or truncated mesh file %s\n", path.c_str());
            return false;
        }
        for (size_t j=0; j<mesh[m].jointNames.size(); j++) {
            if (findJoint(mesh[m].jointNames[j].c_str())<0) {
                PRINT_MESG("LindenAvatarBase::load: ERROR: joint %s of %s is not in the skeleton\n", mesh[m].jointNames[j].c_str(), path.c_str());
                return false;
            }
        }
    }

    loaded = true;
    return true;
}


int  LindenAvatarBase::findJoint(const char* name) const
{
    if (name==NULL) return -1;
    std::map<std::string, int>::const_iterator it = jointIndex.find(name);
    if (it==jointIndex.end()) return -1;
    return it->second;
}


const LAvatarParamDef*  LindenAvatarBase::findParam(int id) const
{
    std::map<int, std::vector<int> >::const_iterator it = paramIndex.find(id);
    if (it==paramIndex.end() || it->second.empty()) return NULL;
    return &params[it->second[0]];
}


/**
装着点 id が avatar_lad.xml に定義され，HUD ではなく，骨格の関節に付くものか．
LindenAvatar::getAttachmentPoint() が true を返す装着点と同じ（build() の前に判定できる）．
*/
bool  LindenAvatarBase::isValidAttachmentPoint(int id) const
{
    std::map<int, LAvatarAttachPoint>::const_iterator it = attachPoints.find(id);
    if (it==attachPoints.end() || it->second.hud) return false;
    return (findJoint(it->second.joint.c_str())>=0);
}


///////////////////////////////////////////////////////////////////////////////////////////////
// LindenAvatar
//

LindenAvatar::LindenAvatar(const LindenAvatarBase* b)
{
    base = b;
    pelvisToFoot = 0.0;
    bodyHeight = 0.0;
    built = false;
    if (base==NULL) return;

    // 全てのパラメータを既定値にし，ドライバーは既定値で駆動する（setInfo() の setWeight(getDefaultWeight())）
    weight.resize(base->params.size());
    for (size_t i=0; i<base->params.size(); i++) weight[i] = base->params[i].defw;
    for (std::map<int, std::vector<int> >::const_iterator it=base->paramIndex.begin(); it!=base->paramIndex.end(); ++it) {
        const LAvatarParamDef& pd = base->params[it->second[0]];
        if (pd.type==LAVATAR_PARAM_DRIVER) setWeight(pd.id, pd.defw, 0);
    }
}


/**
外見ノートカード（osAgentSaveAppearance）の visualparams（1パラメータ 1バイト）を設定する．
LLVOAvatar::parseAppearanceMessage() と同じく，送信されるパラメータ（group 0, 3）の id の昇順に対応させる．
数が合わない場合は，ビューアーと同じく処理できる分だけ処理する．
*/
void  LindenAvatar::setAppearance(const unsigned char* vp, int num)
{
    if (base==NULL || vp==NULL || num<=1) return;     // ビューアーも num_blocks > 1 の場合のみ処理する

    for (int i=0; i<num && i<(int)base->transmitted.size(); i++) {
        const LAvatarParamDef* pd = base->findParam(base->transmitted[i]);
        if (pd==NULL) continue;
        // U8_to_F32()
        double delta = pd->maxw - pd->minw;
        double w = (double)vp[i]/255.0*delta + pd->minw;
        if (fabs(w) < fabs(delta)/255.0) w = 0.0;     // make sure that zero's come through as zero
        setWeight(pd->id, w, 0);
    }
    built = false;
}


// LLVisualParam::setWeight()（共有パラメータ（同じ id）は全て同じ重み），LLDriverParam::setWeight()
void  LindenAvatar::setWeight(int id, double w, int depth)
{
    if (depth>LAVATAR_MAX_DRIVER_DEPTH || !std::isfinite(w)) return;
    std::map<int, std::vector<int> >::const_iterator it = base->paramIndex.find(id);
    if (it==base->paramIndex.end()) return;

    for (size_t k=0; k<it->second.size(); k++) {
        int idx = it->second[k];
        const LAvatarParamDef& pd = base->params[idx];
        weight[idx] = (std::max)(pd.minw, (std::min)(pd.maxw, w));
    }

    const LAvatarParamDef& pd = base->params[it->second[0]];
    if (pd.type!=LAVATAR_PARAM_DRIVER) return;
    double cur = weight[it->second[0]];
    for (size_t d=0; d<pd.driven.size(); d++) {
        const LAvatarParamDef* dvn = base->findParam(pd.driven[d].id);
        if (dvn==NULL) continue;
        setWeight(dvn->id, drivenWeight(pd, pd.driven[d], *dvn, cur), depth + 1);
    }
}


// LLDriverParam::getDrivenWeight()
double  LindenAvatar::drivenWeight(const LAvatarParamDef& drv, const LAvatarDriven& info, const LAvatarParamDef& dvn, double input) const
{
    double min_weight = drv.minw;
    double max_weight = drv.maxw;
    double driven_min = dvn.minw;
    double driven_max = dvn.maxw;
    double driven_weight = 0.0;

    if (input <= info.min1) {
        if (info.min1==info.max1 && info.min1<=min_weight) driven_weight = driven_max;
        else driven_weight = driven_min;
    }
    else if (input <= info.max1) {
        double t = (input - info.min1)/(info.max1 - info.min1);
        driven_weight = driven_min + t*(driven_max - driven_min);
    }
    else if (input <= info.max2) {
        driven_weight = driven_max;
    }
    else if (input <= info.min2) {
        double t = (input - info.max2)/(info.min2 - info.max2);
        driven_weight = driven_max + t*(driven_min - driven_max);
    }
    else {
        if (info.max2>=max_weight) driven_weight = driven_max;
        else driven_weight = driven_min;
    }
    return driven_weight;
}


double  LindenAvatar::getParamWeight(int id) const
{
    if (base==NULL) return 0.0;
    std::map<int, std::vector<int> >::const_iterator it = base->paramIndex.find(id);
    if (it==base->paramIndex.end()) return 0.0;
    return weight[it->second[0]];
}


int  LindenAvatar::getSex(void) const
{
    return (getParamWeight(LAVATAR_PARAM_ID_MALE) > 0.5) ? LAVATAR_SEX_MALE : LAVATAR_SEX_FEMALE;
}


// 性別が合わないパラメータは既定値（apply() の effective_weight）
double  LindenAvatar::effectiveWeight(int idx, int sex) const
{
    const LAvatarParamDef& pd = base->params[idx];
    if (pd.sex & sex) return weight[idx];
    return pd.defw;
}


/**
リグ付きメッシュの関節位置の上書き（LLVOAvatar::addAttachmentOverridesForObject()）．
既定の位置との差が LL_JOINT_TRESHOLD_POS_OFFSET 以下なら上書きしない．同じ関節に複数ある場合は，
キー（メッシュの UUID）が最大のものを使う（LLVector3OverrideMap::findActiveOverride()）．
mPelvis の上書きは行わない．上書きを登録した場合に true を返す．
*/
bool  LindenAvatar::addJointPositionOverride(const char* joint, const double pos[3], const std::string& key)
{
    if (base==NULL || joint==NULL || pos==NULL) return false;
    int j = base->findJoint(joint);
    if (j<=0 || !base->joints[j].isBone) return false;
    if (!std::isfinite(pos[0]) || !std::isfinite(pos[1]) || !std::isfinite(pos[2])) return false;
    if (fabs(pos[0])>LAVATAR_MAX_XML_VALUE || fabs(pos[1])>LAVATAR_MAX_XML_VALUE || fabs(pos[2])>LAVATAR_MAX_XML_VALUE) return false;
    if (!strcmp(joint, "mPelvis")) return false;

    const LAvatarJointDef& jd = base->joints[j];
    double dx = pos[0] - jd.pos[0], dy = pos[1] - jd.pos[1], dz = pos[2] - jd.pos[2];
    if (dx*dx + dy*dy + dz*dz <= LAVATAR_JOINT_POS_THRESHOLD*LAVATAR_JOINT_POS_THRESHOLD) return false;

    std::map<int, std::pair<std::string, std::vector<double> > >::iterator it = posOverride.find(j);
    if (it!=posOverride.end() && it->second.first > key) return false;
    std::vector<double> p(pos, pos + 3);
    posOverride[j] = std::make_pair(key, p);
    built = false;
    return true;
}


// 関節の位置，スケール，回転とワールド変換
bool  LindenAvatar::computeSkeleton(void)
{
    int jnum = (int)base->joints.size();
    int sex  = getSex();
    jpos.assign(3*jnum, 0.0);
    jscale.assign(3*jnum, 1.0);
    jquat.assign(4*jnum, 0.0);
    wpos.assign(3*jnum, 0.0);
    wquat.assign(4*jnum, 0.0);

    for (int j=0; j<jnum; j++) {
        const LAvatarJointDef& jd = base->joints[j];
        for (int i=0; i<3; i++) { jpos[3*j+i] = jd.pos[i]; jscale[3*j+i] = jd.scale[i];}
        quat_mayaXYZ(jd.rot, &jquat[4*j]);
    }
    // LLAvatarAppearance::buildCharacter(): mPelvisp->setPosition(0, 0, 0)
    int pelvis = base->findJoint("mPelvis");
    if (pelvis>=0) jpos[3*pelvis] = jpos[3*pelvis+1] = jpos[3*pelvis+2] = 0.0;

    // Skeletal distortions (LLPolySkeletalDistortion::setInfo(), apply())
    for (size_t p=0; p<base->params.size(); p++) {
        const LAvatarParamDef& pd = base->params[p];
        if (pd.type!=LAVATAR_PARAM_SKELETON) continue;
        double w = effectiveWeight((int)p, sex);
        std::map<int, std::vector<double> > scales, offsets;     // mJointScales, mJointOffsets
        for (size_t b=0; b<pd.bones.size(); b++) {
            int j = base->findJoint(pd.bones[b].name.c_str());
            if (j<0) continue;
            scales[j] = std::vector<double>(pd.bones[b].scale, pd.bones[b].scale + 3);
            const LAvatarJointDef& jd = base->joints[j];
            for (size_t c=0; c<jd.children.size(); c++) {
                int ch = jd.children[c];
                if (base->joints[ch].isBone) continue;          // inheritScale() は collision volume のみ true
                std::vector<double> cd(3);
                for (int i=0; i<3; i++) cd[i] = base->joints[ch].scale[i]*pd.bones[b].scale[i];
                scales[ch] = cd;
            }
            if (pd.bones[b].hasOffset) offsets[j] = std::vector<double>(pd.bones[b].offset, pd.bones[b].offset + 3);
        }
        for (std::map<int, std::vector<double> >::iterator it=scales.begin(); it!=scales.end(); ++it) {
            for (int i=0; i<3; i++) jscale[3*it->first+i] += w*it->second[i];
        }
        for (std::map<int, std::vector<double> >::iterator it=offsets.begin(); it!=offsets.end(); ++it) {
            for (int i=0; i<3; i++) jpos[3*it->first+i] += w*it->second[i];
        }
    }

    // Volume morphs (LLPolyMorphTarget::apply())
    for (size_t p=0; p<base->params.size(); p++) {
        const LAvatarParamDef& pd = base->params[p];
        if (pd.type!=LAVATAR_PARAM_MORPH || pd.masked || pd.volumes.empty()) continue;
        if (base->mesh[pd.mesh].findMorph(pd.name)==NULL) continue;     // setInfo() が失敗するパラメータ
        double w = effectiveWeight((int)p, sex);
        for (size_t v=0; v<pd.volumes.size(); v++) {
            int j = base->findJoint(pd.volumes[v].name.c_str());
            if (j<0 || base->joints[j].isBone) continue;
            for (int i=0; i<3; i++) {
                jscale[3*j+i] += w*pd.volumes[v].scale[i];
                jpos[3*j+i]   += w*pd.volumes[v].pos[i];
            }
        }
    }

    // Joint position overrides (LLJoint::setPosition(): 上書きがあれば，その位置を使う)
    for (std::map<int, std::pair<std::string, std::vector<double> > >::const_iterator it=posOverride.begin(); it!=posOverride.end(); ++it) {
        for (int i=0; i<3; i++) jpos[3*it->first+i] = it->second.second[i];
    }

    // World (LLXformMatrix::update())．関節は子のオフセットを自分のスケールで拡大する（setScaleChildOffset(true)）．
    // 関節の番号は親より子が大きい．
    for (int j=0; j<jnum; j++) {
        int par = base->joints[j].parent;
        if (par<0) {
            for (int i=0; i<3; i++) wpos[3*j+i] = jpos[3*j+i];
            for (int i=0; i<4; i++) wquat[4*j+i] = jquat[4*j+i];
            continue;
        }
        double lp[3], rp[3];
        for (int i=0; i<3; i++) lp[i] = jpos[3*j+i]*jscale[3*par+i];
        quat_rotate(&wquat[4*par], lp, rp);
        for (int i=0; i<3; i++) wpos[3*j+i] = rp[i] + wpos[3*par+i];
        quat_mul(&wquat[4*par], &jquat[4*j], &wquat[4*j]);
    }

    // LLAvatarAppearance::computeBodySize()
    int skull = base->findJoint("mSkull"), neck  = base->findJoint("mNeck"),     chest = base->findJoint("mChest");
    int head  = base->findJoint("mHead"),  torso = base->findJoint("mTorso"),    hip   = base->findJoint("mHipLeft");
    int knee  = base->findJoint("mKneeLeft"), ankle = base->findJoint("mAnkleLeft"), foot = base->findJoint("mFootLeft");
    if (!(skull>0 && neck>0 && chest>0 && head>0 && torso>0 && hip>0 && knee>0 && ankle>0 && foot>0 && pelvis>0)) return false;
    pelvisToFoot = jpos[3*hip+2]*jscale[3*pelvis+2] - jpos[3*knee+2]*jscale[3*hip+2]
                 - jpos[3*ankle+2]*jscale[3*knee+2] - jpos[3*foot+2]*jscale[3*ankle+2];
    bodyHeight = pelvisToFoot + sqrt(2.0)*(jpos[3*skull+2]*jscale[3*head+2]) + jpos[3*head+2]*jscale[3*neck+2]
               + jpos[3*neck+2]*jscale[3*chest+2] + jpos[3*chest+2]*jscale[3*torso+2] + jpos[3*torso+2]*jscale[3*pelvis+2];

    // 非有限値，異常に大きな値の検査
    if (!std::isfinite(pelvisToFoot) || !std::isfinite(bodyHeight) || fabs(pelvisToFoot)>LAVATAR_MAX_COORD || fabs(bodyHeight)>LAVATAR_MAX_COORD) return false;
    for (int j=0; j<jnum; j++) {
        for (int i=0; i<3; i++) {
            if (!std::isfinite(wpos[3*j+i])   || fabs(wpos[3*j+i])>LAVATAR_MAX_COORD)   return false;
            if (!std::isfinite(jscale[3*j+i]) || fabs(jscale[3*j+i])>LAVATAR_MAX_COORD) return false;
        }
        for (int i=0; i<4; i++) {
            if (!std::isfinite(wquat[4*j+i])) return false;
        }
    }
    return true;
}


// 関節の行列（LLXformMatrix::updateMatrix(): initAll(mScale, mWorldRotation, mWorldPosition)）
static void  joint_matrix(const std::vector<double>& wpos, const std::vector<double>& wquat, const std::vector<double>& jscale, int j, double m[3][4])
{
    matrix_from_srt(&jscale[3*j], &wquat[4*j], &wpos[3*j], m);
}


// メッシュの変形（モーフとスキニング）．不正なデータ（関節の番号が範囲外の重み）の場合は false
bool  LindenAvatar::computeMesh(int mi, int sex)
{
    const LAvatarPolyMesh& pm = base->mesh[mi];
    Mesh& out = mesh[mi];
    int nv = pm.numVertices;

    std::vector<double> coords(pm.coords.begin(), pm.coords.end());
    std::vector<double> snorms(pm.normals.begin(), pm.normals.end());     // mScaledNormals（初期値は法線）
    std::vector<double> uvs(pm.texcoords.begin(), pm.texcoords.end());

    // Morph targets (LLPolyMorphTarget::apply())
    for (size_t p=0; p<base->params.size(); p++) {
        const LAvatarParamDef& pd = base->params[p];
        if (pd.type!=LAVATAR_PARAM_MORPH || pd.mesh!=mi || pd.masked) continue;
        const LAvatarMorph* mp = pm.findMorph(pd.name);
        if (mp==NULL) continue;
        double w = effectiveWeight((int)p, sex);
        if (w==0.0) continue;
        for (size_t k=0; k<mp->index.size(); k++) {
            int v = mp->index[k];
            for (int i=0; i<3; i++) {
                coords[3*v+i] += mp->coord[3*k+i]*w;
                snorms[3*v+i] += mp->normal[3*k+i]*w*LAVATAR_NORMAL_SOFTEN;
            }
            uvs[2*v]   += mp->texcrd[2*k]*w;
            uvs[2*v+1] += mp->texcrd[2*k+1]*w;
        }
    }

    out.vertex.assign(3*nv, 0.0);
    out.normal.assign(3*nv, 0.0);
    out.texcrd = uvs;
    out.faces  = pm.faces;

    if (pm.hasWeights) {
        // Joint render data (LLAvatarJointMesh::setupJoint())．深さ優先で骨格を辿る．
        std::vector<int> jrd;           // 関節番号
        std::vector<int> stack;
        stack.push_back(0);
        while (!stack.empty()) {
            int cur = stack.back();
            stack.pop_back();
            for (size_t s=0; s<pm.jointNames.size(); s++) {
                if (pm.jointNames[s]!=base->joints[cur].name) continue;
                // getBaseSkeletonAncestor()
                int anc = base->joints[cur].parent;
                if (anc<0) anc = 0;
                while (base->joints[anc].parent>=0 && !base->joints[anc].base) anc = base->joints[anc].parent;
                if (!jrd.empty() && jrd.back()==anc) {
                    jrd.push_back(cur);
                }
                else {
                    jrd.push_back(anc);
                    jrd.push_back(cur);
                }
            }
            const std::vector<int>& ch = base->joints[cur].children;
            for (size_t c=ch.size(); c>0; c--) stack.push_back(ch[c-1]);       // 先の子から処理する
        }
        if (jrd.empty()) return false;
        int njrd = (std::min)((int)jrd.size(), LAVATAR_MAX_PALETTE);

        // 行列 + ピボット（uploadJointMatrices(): pivot = -totalSkinOffset(joint)．行列に pivot * rot を加える）
        std::vector<double> mats(12*njrd);
        for (int k=0; k<njrd; k++) {
            int j = jrd[k];
            double m[3][4];
            joint_matrix(wpos, wquat, jscale, j, m);
            double pivot[3] = {0.0, 0.0, 0.0};
            for (int a=j; a>=0; a=base->joints[a].parent) {     // totalSkinOffset()
                if (base->joints[a].base) for (int i=0; i<3; i++) pivot[i] -= base->joints[a].pivot[i];
            }
            double pr[3];
            matrix_apply3(m, pivot, pr);
            for (int i=0; i<3; i++) m[i][3] += pr[i];
            memcpy(&mats[12*k], m, sizeof(double)*12);
        }

        // getSkinnedTransform() (avatarSkinV.glsl)
        // 重みは LAvatarPolyMesh::load() で 0 以上 LAVATAR_MAX_PALETTE 未満であることを確認している．
        // 整数部（関節の番号）が実際の関節数以上の場合は，別の関節に割り当てずにエラーとする．
        for (int v=0; v<nv; v++) {
            double wt = pm.weights[v];
            if (!(wt>=0.0 && wt<(double)LAVATAR_MAX_PALETTE)) return false;
            double fl = floor(wt);
            int i = (int)fl;
            if (i>=njrd) return false;
            double x = wt - fl;
            int next = i + 1;
            if (next>=njrd) {
                if (x>0.0) return false;     // 存在しない次の関節との混合
                next = i;
            }
            double m[3][4];
            const double* m0 = &mats[12*i];
            const double* m1 = &mats[12*next];
            for (int e=0; e<12; e++) (&m[0][0])[e] = m0[e]*(1.0 - x) + m1[e]*x;
            matrix_apply(m, &coords[3*v], &out.vertex[3*v]);
            matrix_apply3(m, &snorms[3*v], &out.normal[3*v]);
            normalize3(&out.normal[3*v]);
        }
    }
    else {
        // 眼球（LLViewerJointMesh::drawShape(): 関節の子のメッシュ関節の行列）
        int j = base->findJoint(mi==LAVATAR_MESH_EYEBALL_RIGHT ? "mEyeRight" : "mEyeLeft");
        if (mi!=LAVATAR_MESH_EYEBALL_LEFT && mi!=LAVATAR_MESH_EYEBALL_RIGHT) j = 0;
        if (j<0) j = 0;
        double hp[3] = {pm.position[0], pm.position[1], pm.position[2]};
        double hr[3] = {pm.rotation[0], pm.rotation[1], pm.rotation[2]};
        double hs[3] = {pm.scale[0], pm.scale[1], pm.scale[2]};
        double hq[4], q[4], p[3], r[3];
        quat_mayaXYZ(hr, hq);
        quat_rotate(&wquat[4*j], hp, r);                        // LOD 関節の位置とスケールは既定値（0, 1）
        for (int i=0; i<3; i++) p[i] = wpos[3*j+i] + r[i];
        quat_mul(&wquat[4*j], hq, q);
        double m[3][4];
        matrix_from_srt(hs, q, p, m);
        for (int v=0; v<nv; v++) {
            matrix_apply(m, &coords[3*v], &out.vertex[3*v]);
            matrix_apply3(m, &snorms[3*v], &out.normal[3*v]);
            normalize3(&out.normal[3*v]);
        }
    }
    return true;
}


static bool  valid_values(const std::vector<double>& v, double lim)
{
    for (size_t i=0; i<v.size(); i++) {
        if (!std::isfinite(v[i]) || fabs(v[i])>lim) return false;
    }
    return true;
}


/**
視覚パラメータを適用して，骨格とメッシュを計算する．
骨格やメッシュに非有限値や異常に大きな値が生じた場合，不正な重みがある場合は false を返す．
*/
bool  LindenAvatar::build(void)
{
    built = false;
    if (base==NULL || !base->loaded) return false;
    if (!computeSkeleton()) return false;
    int sex = getSex();
    for (int m=0; m<LAVATAR_MESH_NUM; m++) {
        if (!computeMesh(m, sex)) return false;
    }

    for (int m=0; m<LAVATAR_MESH_NUM; m++) {
        if (!valid_values(mesh[m].vertex, LAVATAR_MAX_COORD)) return false;
        if (!valid_values(mesh[m].normal, 1.0e3)) return false;
        if (!valid_values(mesh[m].texcrd, LAVATAR_MAX_COORD)) return false;
    }
    built = true;
    return true;
}


/**
関節のワールド（アバター座標系）の行列（列ベクトル，4x4）．関節自身のスケールを含む（LLJoint::getWorldMatrix()）．
リグ付きメッシュのスキニング（LLSkinningUtil::initSkinningMatrixPalette(): world * inverse_bind）に使用する．
*/
bool  LindenAvatar::getJointMatrix(const char* name, double m[4][4]) const
{
    if (!built || name==NULL) return false;
    int j = base->findJoint(name);
    if (j<0) return false;
    double mm[3][4];
    joint_matrix(wpos, wquat, jscale, j, mm);
    for (int r=0; r<3; r++) for (int c=0; c<4; c++) m[r][c] = mm[r][c];
    m[3][0] = m[3][1] = m[3][2] = 0.0;
    m[3][3] = 1.0;
    return true;
}


/**
リグ付きメッシュのスキニング行列（LLSkinningUtil::initSkinningMatrixPalette(): inverse_bind の後に関節の行列）．
列ベクトルの 4x4 行列で，m = world * inv_bind．頂点は m * bind_shape * v（の重み付き和）になる．
*/
bool  LindenAvatar::getSkinningMatrix(const char* name, const double inv_bind[4][4], double m[4][4]) const
{
    double w[4][4];
    if (inv_bind==NULL || !getJointMatrix(name, w)) return false;
    for (int r=0; r<4; r++) {
        for (int c=0; c<4; c++) {
            m[r][c] = w[r][0]*inv_bind[0][c] + w[r][1]*inv_bind[1][c] + w[r][2]*inv_bind[2][c] + w[r][3]*inv_bind[3][c];
        }
    }
    return true;
}


/**
装着点のワールド（アバター座標系）の位置と回転（Hamilton, w x y z）．HUD の装着点は false．
装着点は関節の子で，位置は関節のスケールで拡大される（LLXformMatrix::update()）．
*/
bool  LindenAvatar::getAttachmentPoint(int id, double pos[3], double quat[4]) const
{
    if (!built || pos==NULL || quat==NULL) return false;
    std::map<int, LAvatarAttachPoint>::const_iterator it = base->attachPoints.find(id);
    if (it==base->attachPoints.end() || it->second.hud) return false;
    const LAvatarAttachPoint& ap = it->second;
    int j = base->findJoint(ap.joint.c_str());
    if (j<0) return false;

    double lp[3], rp[3], aq[4];
    for (int i=0; i<3; i++) lp[i] = ap.pos[i]*jscale[3*j+i];
    quat_rotate(&wquat[4*j], lp, rp);
    for (int i=0; i<3; i++) pos[i] = wpos[3*j+i] + rp[i];
    if (ap.hasRot) quat_setQuat(ap.rot, aq);
    else           quat_identity(aq);
    quat_mul(&wquat[4*j], aq, quat);
    return true;
}
