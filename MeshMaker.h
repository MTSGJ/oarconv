#ifndef  __JBXL_OS_MESH_MAKER_H_
#define  __JBXL_OS_MESH_MAKER_H_

/**
@brief OpenSim用メッシュデータの生成 
@file  MeshMaker.h

@author  Fumi.Iseki 
@date    2026/12/17

@sa OpenSim/Region/Physics/Meshing/Meshmerizer.cs
*/

#include <vector>
#include <algorithm>

#include "Vector.h"
#include "Rotation.h"
#include "AffineTrans.h"
#include "ColladaTool.h"
#include "OBJDataTool.h"
#include "FBXDataTool.h"
#include "GLTFDataTool.h"

#include "PrimMesher.h"
#include "SculptMesher.h"
#include "TerrainMesher.h"
#include "GeneralTool.h"
#include "LogDocTool.h"

#include "Jpeg2KTool.h"
#include "TgaTool.h"
#include "PngTool.h"

#include "gz_tool.h"
#include "llsd_tool.h"


namespace  jbxl {


///////////////////////////////////////////////////////////////////////////////////////////////
//

/**
メッシュの頂点を変形するインターフェイス．非メッシュアバターのリグ付きメッシュの装着物を，
アバターの骨格に合わせて変形するために使用する（AvatarTool.cpp）．
*/
class  MeshVertexDeformer
{
public:
    enum {
        DEFORM_FAILED = -1,     ///< 変形の対象だが変形できなかった．tridata は変更されていない．メッシュは出力しない
        DEFORM_NONE   =  0,     ///< 変形の対象ではない（通常のメッシュとして出力する）
        DEFORM_DONE   =  1      ///< 変形した．affine に出力時のアフィン変換が設定されている
    };
    virtual ~MeshVertexDeformer(void) {}
    /**
    tridata の頂点と法線を変形する．DEFORM_DONE 以外の場合は tridata と affine を変更しない（全ての頂点の変形に成功した場合だけ書き換える）．
    skin は NULL の場合がある．
    */
    virtual int  deform(TriPolygonData* tridata, int tri_num, SkinJointData* skin, AffineTrans<double>& affine) = 0;
    /**
    deformer が変形に使用するスキン情報を指定する場合は true を返し，*skin にそのスキン情報（スキン情報が無いメッシュの場合は NULL）を入れる．
    true の場合，MeshObjectDataFromPrimShape() はメッシュファイルのスキン情報を読まない（解凍もしない）．*skin の所有権は deformer に残る．
    false の場合（既定）は，従来通りメッシュファイルのスキン情報を読んで deform() に渡す．
    */
    virtual bool  getSkin(SkinJointData** skin) { (void)skin; return false;}
};


MeshObjectData*  MeshObjectDataFromPrimShape(PrimBaseShape shape, tList* resourceList, bool useBrep, SkinJointData** skin_joint, MeshVertexDeformer* deformer=NULL);

PrimMesh         GeneratePrimMesh(PrimMeshParam param);
TriPolygonData*  TriPolygonDataFromPrimMesh(PrimMesh primMesh, int* fnum, int* pnum);


///////////////////////////////////////////////////////////////////////////////////////////////
// for Scuplpted Prim
// @sa http://wiki.secondlife.com/wiki/Sculpted_Prims:_Technical_Explanation

ContourBaseData* ContourBaseDataFromSculptImage(MSGraph<uByte> grd,  int type);
ContourBaseData* ContourBaseDataFromSculptJP2K(const char* jpegfile, int type);

TriPolygonData*  TriPolygonDataFromSculptImage(MSGraph<uByte> grd,  int type, int* pnum);
TriPolygonData*  TriPolygonDataFromSculptJP2K(const char* jpegfile, int type, int* pnum);

TriPolygonData*  GenerateGrayScaleSculpt(int* pnum);
double           GetSculptSurfaceArea(MSGraph<uByte> grd, int type);    ///< 計算できない場合は -1.0


///////////////////////////////////////////////////////////////////////////////////////////////
// for LLMesh
// @sa http://wiki.secondlife.com/wiki/Mesh/Mesh_Asset_Format

SkinJointData*   SkinJointDataFromLLMesh(uByte* mesh, int sz);
SkinJointData*   SkinJointDataFromSkinXML(tXML* skin);
tXML*            GetLLsdSkinRootMap(tXML* skin);                       ///< スキン情報の XML のルートの map
tXML*            GetLLsdMapValue(tXML* map, const char* key);          ///< LLSD の map の直下だけを調べる
bool             isMeshAvatarSkin(SkinJointData* skin_joint);
TriPolygonData*  TriPolygonDataFromLLMesh(uByte* mesh, int sz, int* fnum, int* pnum);
TriPolygonData*  TriPolygonDataFromLLMeshFile(const char* filename,  int* fnum, int* pnum, SkinJointData** skin_joint);

tXML*            GetLLsdXMLFromLLMesh(uByte* mesh, int sz, const char* key);

Vector<float>*   GetLLMeshPositionDomainMaxMin(tXML* xml, int facet, bool max=true);
UVMap<float>*    GetLLMeshTexCoordDomainMaxMin(tXML* xml, int facet, bool max=true);

#define  GetLLMeshPositionDomainMax(x, v)  GetLLMeshPositionDomainMaxMin((x), (v), true)
#define  GetLLMeshPositionDomainMin(x, v)  GetLLMeshPositionDomainMaxMin((x), (v), false)
#define  GetLLMeshTexCoordDomainMax(x, v)  GetLLMeshTexCoordDomainMaxMin((x), (v), true)
#define  GetLLMeshTexCoordDomainMin(x, v)  GetLLMeshTexCoordDomainMaxMin((x), (v), false)

float  LLMeshUint16toFloat(uByte* ptr, float max, float min);


///////////////////////////////////////////////////////////////////////////////////////////////
// for Terrain Mesh

ContourBaseData* ContourBaseDataFromTerrainImage(MSGraph<float> grd, Vector<float> shift, bool left, bool right, bool top, bool bottom, bool autosea);
ContourBaseData* ContourBaseDataFromTerrainR32(char* r32file, int xsize, int ysize, Vector<float> shift, bool autosea);            // 未使用

TriPolygonData*  TriPolygonDataFromTerrainImage(MSGraph<float> grd, int* pnum, Vector<float> shift, bool left, bool right, bool top, bool bottom, bool autosea);// 未使用
TriPolygonData*  TriPolygonDataFromTerrainR32(char* r32file, int* pnum, int xsize, int ysize, Vector<float> shift, bool autosea);   // 未使用



}       // namespace

#endif

