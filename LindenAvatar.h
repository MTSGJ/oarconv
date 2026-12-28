#ifndef  __JBXL_OS_LINDEN_AVATAR_H_
#define  __JBXL_OS_LINDEN_AVATAR_H_

/**
@brief   非メッシュアバター（システムアバター）の形状生成．Second Life Viewer のコードを移植したもの．

@file    LindenAvatar.h
@author  Fumi.Iseki
@date    2026 12/27
*/

/*
 * This file contains code ported from the Second Life Viewer Source Code
 * (https://github.com/secondlife/viewer, commit e88338301a9f8ef8f2b32cd49eebe757309c5531).
 *
 *   - The mesh, morph and baked texture constants are taken from
 *     indra/llappearance/llavatarappearancedefines.h, llavatarappearancedefines.cpp.
 *   - LAVATAR_MINIMUM_ALPHA is LLDrawPoolAvatar::sMinimumAlpha (indra/newview/lldrawpoolavatar.cpp).
 *   - The structure of the data follows indra/llappearance/llpolymesh.h, llpolymorph.h,
 *     lldriverparam.h, llpolyskeletaldistortion.h and indra/llcharacter/llvisualparam.h.
 * See LindenAvatar.cpp for the details. This file is distributed under the LGPL version 2.1 only.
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
 */

#include <string>
#include <vector>
#include <map>


// メッシュの種類（llavatarappearancedefines.h EMeshIndex と同じ順番）
#define  LAVATAR_MESH_HAIR              0
#define  LAVATAR_MESH_HEAD              1
#define  LAVATAR_MESH_EYELASH           2
#define  LAVATAR_MESH_UPPER_BODY        3
#define  LAVATAR_MESH_LOWER_BODY        4
#define  LAVATAR_MESH_EYEBALL_LEFT      5
#define  LAVATAR_MESH_EYEBALL_RIGHT     6
#define  LAVATAR_MESH_SKIRT             7
#define  LAVATAR_MESH_NUM               8

#define  LAVATAR_MINIMUM_ALPHA          0.2     ///< LLDrawPoolAvatar::sMinimumAlpha (lldrawpoolavatar.cpp)

// ベイクテクスチャの番号（llavatarappearancedefines.h ETextureIndex）
#define  LAVATAR_TEX_HEAD_BAKED         8
#define  LAVATAR_TEX_UPPER_BAKED        9
#define  LAVATAR_TEX_LOWER_BAKED        10
#define  LAVATAR_TEX_EYES_BAKED         11
#define  LAVATAR_TEX_SKIRT_BAKED        19
#define  LAVATAR_TEX_HAIR_BAKED         20

// 着用物の種類（llwearabletype.h EType）
#define  LAVATAR_WT_SKIRT               12

// 視覚パラメータの性別（llvisualparam.h ESex）
#define  LAVATAR_SEX_FEMALE             0x01
#define  LAVATAR_SEX_MALE               0x02
#define  LAVATAR_SEX_BOTH               0x03

// 視覚パラメータの種類
#define  LAVATAR_PARAM_OTHER            0       ///< テクスチャ（色，アルファ等）．形状には影響しない
#define  LAVATAR_PARAM_MORPH            1       ///< param_morph   (LLPolyMorphTarget)
#define  LAVATAR_PARAM_SKELETON         2       ///< param_skeleton（LLPolySkeletalDistortion）
#define  LAVATAR_PARAM_DRIVER           3       ///< param_driver  (LLDriverParam)

#define  LAVATAR_PARAM_ID_MALE          80      ///< "male"
#define  LAVATAR_PARAM_ID_HOVER         11001   ///< "Hover"

#define  LAVATAR_LAD_FILE               "avatar_lad.xml"
#define  LAVATAR_SKELETON_FILE          "avatar_skeleton.xml"


namespace  jbxl {


extern const char*  LindenAvatarMeshTypeName[LAVATAR_MESH_NUM];     ///< avatar_lad.xml の mesh type
extern const char*  LindenAvatarMeshFileName[LAVATAR_MESH_NUM];     ///< LOD 0 のメッシュファイル
extern const int    LindenAvatarMeshBakedTexture[LAVATAR_MESH_NUM]; ///< メッシュが使うベイクテクスチャの番号


/// モーフ（llpolymorph.h LLPolyMorphData）
struct  LAvatarMorph
{
    std::string         name;
    std::vector<int>    index;          ///< 頂点番号
    std::vector<float>  coord;          ///< 座標の差分（3 x index.size()）
    std::vector<float>  normal;         ///< 法線の差分（3 x index.size()）
    std::vector<float>  texcrd;         ///< UV の差分 （2 x index.size()）
};


/// .llm（Linden Binary Mesh）のメッシュ（llpolymesh.h LLPolyMeshSharedData）．LOD 0 のみ．
class  LAvatarPolyMesh
{
public:
    bool                hasWeights;
    float               position[3];
    float               rotation[3];    ///< 度（mayaQ の XYZ 順）
    float               scale[3];
    int                 numVertices;
    std::vector<float>  coords;         ///< 3 x numVertices
    std::vector<float>  normals;        ///< 3 x numVertices
    std::vector<float>  texcoords;      ///< 2 x numVertices
    std::vector<float>  weights;        ///< numVertices（整数部が関節番号，小数部が次の関節との混合比）
    std::vector<int>    faces;          ///< 3 x 面の数
    std::vector<std::string>   jointNames;
    std::vector<LAvatarMorph>  morphs;

public:
    LAvatarPolyMesh(void) { clear();}
    void  clear(void);
    bool  load(const char* path);
    const LAvatarMorph* findMorph(const std::string& name) const;
};


/// 骨格の関節と衝突ボリューム（avatar_skeleton.xml）
struct  LAvatarJointDef
{
    std::string     name;
    int             parent;             ///< 親の番号．ルート（mRoot）は -1
    bool            isBone;             ///< false: collision_volume
    bool            base;               ///< support="base"
    double          pos[3];
    double          rot[3];             ///< 度（mayaQ の XYZ 順）
    double          scale[3];
    double          pivot[3];           ///< スキンオフセット（bone のみ）
    std::vector<int> children;
};


struct  LAvatarDriven    { int id; double min1, max1, max2, min2;};
struct  LAvatarSkelBone  { std::string name; double scale[3]; bool hasOffset; double offset[3];};
struct  LAvatarVolMorph  { std::string name; double scale[3]; double pos[3];};


/// 視覚パラメータ（avatar_lad.xml の param）
struct  LAvatarParamDef
{
    int             id;
    int             group;
    std::string     name;
    double          minw, maxw, defw;
    int             sex;
    int             type;               ///< LAVATAR_PARAM_*
    int             mesh;               ///< モーフのメッシュ（LAVATAR_MESH_*）．それ以外は -1
    bool            masked;             ///< モーフマスクを持つ（morph_masks）
    std::vector<LAvatarVolMorph>  volumes;
    std::vector<LAvatarSkelBone>  bones;
    std::vector<LAvatarDriven>    driven;
};


/// 装着点（avatar_lad.xml の attachment_point）
struct  LAvatarAttachPoint
{
    int             id;
    std::string     name;
    std::string     joint;
    bool            hud;
    bool            hasPos, hasRot;
    double          pos[3];
    double          rot[3];             ///< 度
};


/**
アバターの共通データ（avatar_lad.xml, avatar_skeleton.xml, .llm）．一度読み込んで全てのアバターで共有する．
*/
class  LindenAvatarBase
{
public:
    std::vector<LAvatarJointDef>        joints;         ///< 0 番は mRoot
    std::map<std::string, int>          jointIndex;
    std::vector<LAvatarParamDef>        params;
    std::map<int, std::vector<int> >    paramIndex;     ///< id -> params の番号（同じ id が複数のメッシュにある）
    std::vector<int>                    transmitted;    ///< 送信される（group 0, 3）パラメータの id（昇順）
    std::map<int, LAvatarAttachPoint>   attachPoints;
    LAvatarPolyMesh                     mesh[LAVATAR_MESH_NUM];
    bool                                loaded;

public:
    LindenAvatarBase(void) { loaded = false;}
    bool  load(const char* dir);
    int   findJoint(const char* name) const;
    const LAvatarParamDef* findParam(int id) const;
    bool  isValidAttachmentPoint(int id) const;     ///< 骨格の関節に付く HUD でない装着点か（build() 前に判定できる）
};


/**
アバター１体．視覚パラメータを設定して build() すると，アバター座標系（ペルビス原点，+X 前方，+Z 上方）の
メッシュと関節の変換が得られる．
*/
class  LindenAvatar
{
public:
    struct  Mesh {
        std::vector<double>  vertex;    ///< 3 x 頂点数
        std::vector<double>  normal;    ///< 3 x 頂点数
        std::vector<double>  texcrd;    ///< 2 x 頂点数
        std::vector<int>     faces;     ///< 3 x 面の数
    };
    Mesh    mesh[LAVATAR_MESH_NUM];

public:
    LindenAvatar(const LindenAvatarBase* b);

    void    setAppearance(const unsigned char* vp, int num);
    bool    addJointPositionOverride(const char* joint, const double pos[3], const std::string& key);
    void    clearJointPositionOverrides(void) { posOverride.clear(); built = false;}
    bool    build(void);

    bool    getJointMatrix(const char* name, double m[4][4]) const;
    bool    getSkinningMatrix(const char* name, const double inv_bind[4][4], double m[4][4]) const;
    bool    getAttachmentPoint(int id, double pos[3], double quat[4]) const;
    double  getParamWeight(int id) const;
    double  getPelvisToFoot(void) const { return pelvisToFoot;}
    double  getBodyHeight(void)   const { return bodyHeight;}
    double  getHover(void) const { return getParamWeight(LAVATAR_PARAM_ID_HOVER);}
    double  getPelvisHeight(void) const { return pelvisToFoot + getHover();}    ///< 地面からペルビスまでの高さ
    int     getSex(void) const;

private:
    const LindenAvatarBase* base;
    std::vector<double>     weight;     ///< base->params と同じ順番
    std::map<int, std::pair<std::string, std::vector<double> > >  posOverride;  ///< 関節番号 -> (キー, 位置)

    std::vector<double>     jpos, jscale, jquat;    ///< 関節のローカルな位置，スケール，回転（3, 3, 4 x 関節数）
    std::vector<double>     wpos, wquat;            ///< 関節のワールド（アバター座標系）の位置，回転
    double  pelvisToFoot;
    double  bodyHeight;
    bool    built;

    void    setWeight(int id, double w, int depth);
    double  effectiveWeight(int idx, int sex) const;
    double  drivenWeight(const LAvatarParamDef& drv, const LAvatarDriven& d, const LAvatarParamDef& dvn, double input) const;
    bool    computeSkeleton(void);
    bool    computeMesh(int m, int sex);
};


}       // namespace

#endif
