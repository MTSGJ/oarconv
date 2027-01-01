
#include "MeshMaker.h"

#include <new>
#include <climits>
#include <cmath>

using namespace jbxl;


///////////////////////////////////////////////////////////////////////////////////////////////////
//

/**
MeshObjectData*  jbxl::MeshObjectDataFromPrimShape(PrimBaseShape baseShape, tList* resourceList, bool useBrep, SkinJointData** skin_joint, MeshVertexDeformer* deformer)

PrimBaseShapeデータから メッシュデータを生成する．@n
PrimBaseShapeデータは jbxl::CreatePrimBaseShapesFromXML() または PrimBaseShape::GenerateParam() で生成する．

@param baseShape     PrimBaseShape データ
@param resourceList  key部にリソース名，val部に assetリソースのパスを格納したリスト．Sculpted Image, llmeshデータの検索用．
@param useBrep       BREPを使用して頂点を配置する．速度は若干遅くなるが，頂点数（データ量）は減る．
@param deformer      スキン（リグ）付きメッシュの頂点を変形する場合に指定する（非メッシュアバターの装着物）．通常は NULL．
                     変形した場合，メッシュデータのアフィン変換は deformer が指定したものになる（プリムの位置，回転，スケールは使わない）．
                     deformer が DEFORM_FAILED を返した場合は NULL を返す（未変形のメッシュを出力しない）．
@return  MeshObjectData  メッシュデータ
@retval  skin_joint  Jointデータへのポインタ．

@sa OpenSim/Region/Physics/Meshing/Meshmerizer.cs
*/
MeshObjectData*  jbxl::MeshObjectDataFromPrimShape(PrimBaseShape baseShape, tList* resourceList, bool useBrep, SkinJointData** skin_joint, MeshVertexDeformer* deformer)
{
    PrimMeshParam param;
    param.GetParamFromBaseShape(baseShape);

    TriPolygonData*   tridata   = NULL;
    ContourBaseData*  facetdata = NULL;
    int tri_num   = 0;
    int facet_num = 0;
    bool avatar   = false;      // メッシュアバター（またはその構成メッシュ）
    AffineTrans<double>* deformed_affine = NULL;    // deformer で頂点を変形した場合の出力時のアフィン変換

    DEBUG_MODE PRINT_MESG("JBXL::MeshObjectDataFromPrimShape: start.\n");
    DEBUG_MODE PRINT_MESG("JBXL::MeshObjectDataFromPrimShape: Mesh Type is 0x%02x\n", param.sculptType);

    // Mesh
    if ((param.sculptType&0x07)==SCULPT_TYPE_MESH) {
        DEBUG_MODE PRINT_MESG("JBXL::MeshObjectDataFromPrimShape: Try to Generate LLM Mesh\n");
        char* path = get_resource_path((char*)param.sculptTexture.buf, resourceList);
        if (path==NULL) {
            PRINT_MESG("JBXL::MeshObjectDataFromPrimShape: No such file: %s\n", (char*)param.sculptTexture.buf);
            param.free();
            return NULL;
        }
        DEBUG_MODE PRINT_MESG("JBXL::MeshObjectDataFromPrimShape: tridata from TriPolygonDataFromLLMeshFile()\n");
        // メッシュアバターの判定のため，Joint データを要求されていない（Process Joints OFF）場合も
        // スキン情報を読み込む．判定は Process Joints の ON/OFF に依らない．
        // deformer がスキン情報を指定する場合（検査済みのスキン情報）は，メッシュファイルのスキン情報を読まない．
        SkinJointData* joint = NULL;
        bool own_skin = (deformer!=NULL && deformer->getSkin(&joint));     // joint の所有権は deformer
        tridata = TriPolygonDataFromLLMeshFile(path, &facet_num, &tri_num, own_skin ? NULL : &joint);
        avatar  = isMeshAvatarSkin(joint);
        if (deformer!=NULL && tridata!=NULL) {
            AffineTrans<double> affine;
            int dfrm = deformer->deform(tridata, tri_num, joint, affine);
            if (dfrm==MeshVertexDeformer::DEFORM_DONE) {
                deformed_affine = newAffineTrans(affine);      // 複製（行列も複製する）
            }
            affine.free();
            if (dfrm==MeshVertexDeformer::DEFORM_FAILED || (dfrm==MeshVertexDeformer::DEFORM_DONE && deformed_affine==NULL)) {
                // 変形の対象だが変形できなかったメッシュは，未変形のメッシュとして出力せずに破棄する
                PRINT_MESG("JBXL::MeshObjectDataFromPrimShape: WARNING: failed to deform the rigged mesh %s (skip)\n", (char*)param.sculptTexture.buf);
                freeTriPolygonData(tridata, tri_num);
                if (deformed_affine!=NULL) freeAffineTrans(deformed_affine);
                if (joint!=NULL && !own_skin) {
                    joint->free();
                    delete joint;
                }
                if (skin_joint!=NULL) *skin_joint = NULL;
                param.free();
                return NULL;
            }
        }
        if (own_skin) {
            if (skin_joint!=NULL) *skin_joint = NULL;       // deformer のスキン情報は渡さない
        }
        else if (skin_joint!=NULL) {
            *skin_joint = joint;
        }
        else if (joint!=NULL) {
            joint->free();
            delete joint;
        }
    }

    // Sculpted Prim
    else if (param.sculptEntry) {
        DEBUG_MODE PRINT_MESG("JBXL::MeshObjectDataFromPrimShape: Try to Generate Sculpt Mesh\n");
        char* path = get_resource_path((char*)param.sculptTexture.buf, resourceList);
        if (path==NULL) {
            PRINT_MESG("JBXL::MeshObjectDataFromPrimShape: No such file: %s\n", (char*)param.sculptTexture.buf);
            param.free();
            return NULL;
        }
        DEBUG_MODE PRINT_MESG("JBXL::MeshObjectDataFromPrimShape: tridata from TriPolygonDataFromSculptJP2K()\n");
        //facetdata = ContourBaseDataFromSculptJP2K(path, param.sculptType);
        tridata = TriPolygonDataFromSculptJP2K(path, param.sculptType, &tri_num);
        if (tridata==NULL) {
            PRINT_MESG("JBXL::MeshObjectDataFromPrimShape: No Sculpt Mesh Data [%s]\n", path);
            param.free();
            return NULL;
        }
        useBrep = false;    // required!
        facet_num = 1;
    }

    // Normal Prim
    else {
        DEBUG_MODE PRINT_MESG("JBXL::MeshObjectDataFromPrimShape: Try to GeneratePrimMesh()\n");
        PrimMesh primMesh = GeneratePrimMesh(param);
        DEBUG_MODE PRINT_MESG("JBXL::MeshObjectDataFromPrimShape: tridata from TriPolygonDataFromPrimMesh()\n");
        tridata = TriPolygonDataFromPrimMesh(primMesh, &facet_num, &tri_num);
        primMesh.free();
    }

    if (tridata==NULL && facetdata==NULL) {
        PRINT_MESG("JBXL::MeshObjectDataFromPrimShape: No Data is generated!\n");
        param.free();
        return NULL;
    }

    DEBUG_MODE PRINT_MESG("JBXL::MeshObjectDataFromPrimShape: Try to new MeshObjectData()\n");
    MeshObjectData* data = new MeshObjectData((char*)param.objectName.buf);
    if (deformed_affine!=NULL) {
        data->setAffineTrans(*deformed_affine);
        freeAffineTrans(deformed_affine);
    }
    else {
        data->setAffineTrans(param.affineTrans);
    }

    // ポリゴンデータの追加とTextureデータの設定
    if (tridata!=NULL) {            // for TriPolygonData
        DEBUG_MODE PRINT_MESG("JBXL::MeshObjectDataFromPrimShape: for TriPolygonData\n");
        for (int i=0; i<facet_num; i++) {
            int facet = i;
            if (facet>=PRIM_MATERIAL_NUM) facet = PRIM_MATERIAL_NUM - 1;
            if (param.materialParam[facet].enable) {
                MaterialParam mparam;
                mparam.dup(param.materialParam[facet]);
                //
                mparam.texture.setAlphaChannel(hasValidAlphaChannel(mparam.getTextureName(), resourceList));
                //if (mparam.texture.hasAlphaChannel()) mparam.setTransparent(MTRL_DEFAULT_ALPHA);
                mparam.setKind('O');
                mparam.setAvatar(avatar);
                char* paramstr = mparam.getBase64Params();
                if (paramstr!=NULL) {
                    mparam.setParamString(paramstr);
                    ::free(paramstr);
                }
                //
                DEBUG_MODE PRINT_MESG("JBXL::MeshObjectDataFromPrimShape: addData(%d/%d)\n", i+1, facet_num);
                data->addData(tridata, tri_num, i, &mparam, useBrep);
                mparam.free();
            }
            else {
                data->addData(tridata, tri_num, i, NULL, useBrep);
            }
        }
        DEBUG_MODE PRINT_MESG("JBXL::MeshObjectDataFromPrimShape: freeTriPolygonData()\n");
        freeTriPolygonData(tridata, tri_num);
    }
    //
    else if (facetdata!=NULL) {     // for ContourBaseData
        DEBUG_MODE PRINT_MESG("JBXL::MeshObjectDataFromPrimShape: for ContourBaseData\n");
        if (param.materialParam->enable) {
            MaterialParam mparam;
            mparam.dup(param.materialParam[0]);
            //
            mparam.texture.setAlphaChannel(hasValidAlphaChannel(mparam.getTextureName(), resourceList));
            //if (mparam.texture.isSetAlpha()) mparam.setTransparent(MTRL_DEFAULT_ALPHA);
            mparam.setKind('O');
            mparam.setAvatar(avatar);
            char* paramstr = mparam.getBase64Params();
            if (paramstr!=NULL) {
                mparam.setParamString(paramstr);
                ::free(paramstr);
            }
            //
            DEBUG_MODE PRINT_MESG("JBXL::MeshObjectDataFromPrimShape: addData()\n");
            data->addData(facetdata, &mparam);
            mparam.free();
        }
        else {
            data->addData(facetdata, NULL);
        }
        DEBUG_MODE PRINT_MESG("JBXL::MeshObjectDataFromPrimShape: freeContourBaseData()\n");
        freeContourBaseData(facetdata);
    }

    DEBUG_MODE PRINT_MESG("JBXL::MeshObjectDataFromPrimShape: param.free()\n");
    param.free();

    DEBUG_MODE PRINT_MESG("JBXL::MeshObjectDataFromPrimShape: end.\n");

    return data;
}


/**
PrimMeshParamパラメータから PrimMeshデータを生成する．@n

@param param  PrimMeshParamパラメータ
@return  PrimMeshデータ
@sa GenerateCoordsAndFacesFromPrimShapeData() in OpenSim/Region/Physics/Meshing/Meshmerizer.cs
*/
PrimMesh  jbxl::GeneratePrimMesh(PrimMeshParam param)
{
    int   type  = 0;
    int   sides = 4;
    int   hollowSides = 4;

    if (param.profCurve==PRIM_PROF_CIRCLE) {
        sides = 24;
        if (param.pathCurve==PRIM_PATH_CIRCLE) {
            if (param.sculptEntry) type = PRIM_TYPE_SCULPT;
            else                   type = PRIM_TYPE_TORUS;
        }
        else if (param.pathCurve==PRIM_PATH_LINE) {
            type = PRIM_TYPE_CYLINDER;
        }
    }
    //
    else if (param.profCurve==PRIM_PROF_SQUARE) {
        sides = 4;
        if (param.pathCurve==PRIM_PATH_CIRCLE) {
            type = PRIM_TYPE_TUBE;
        }
        else if (param.pathCurve==PRIM_PATH_LINE) {
            type = PRIM_TYPE_BOX;
        }
    }
    //
    else if (param.profCurve==PRIM_PROF_EQUALTRIANGLE) {
        sides = 3;
        type  = PRIM_TYPE_RING;
    }
    //
    else if (param.profCurve==PRIM_PROF_HALFCIRCLE) {
        sides = 24;
        type  = PRIM_TYPE_SPHERE;
        param.profBegin = 0.5f*param.profBegin + 0.4999f;
        param.profEnd   = 0.5f*param.profEnd   + 0.4999f;
        if (param.profBegin<0.0f) param.profBegin = 0.0f;
        if (param.profEnd  >1.0f) param.profEnd   = 1.0f;
    }

    // Hollow
    hollowSides = sides;
    if      (param.hollowType==PRIM_HOLE_CIRCLE)   hollowSides = 24;
    else if (param.hollowType==PRIM_HOLE_SQUARE)   hollowSides = 4;
    else if (param.hollowType==PRIM_HOLE_TRIANGLE) hollowSides = 3;

    PrimMesh primMesh(sides, hollowSides, param);
    primMesh.shapeType = type;

    if (param.pathCurve==PRIM_PATH_LINE || param.pathCurve==PRIM_PATH_FLEXIBLE) {
        primMesh.meshParam.pathTwistBegin = primMesh.meshParam.pathTwistBegin/2.0f;
        primMesh.meshParam.pathTwistEnd   = primMesh.meshParam.pathTwistEnd/2.0f;
        primMesh.Extrude(PRIM_PATH_LINE);
    }
    else {
        primMesh.Extrude(PRIM_PATH_CIRCLE);
    }

    return primMesh;
}


/**
PrimMeshデータから三角ポリゴンデータの TriPolygonDataを生成する．@n

@param primMesh   PrimMeshデータ
@param[out] fnum  生成したFACETの数
@param[out] pnum  生成した三角ポリゴンデータの数．リターンする TriPolygonData の数．

@return  三角ポリゴンデータの配列へのポインタ
*/
TriPolygonData*  jbxl::TriPolygonDataFromPrimMesh(PrimMesh primMesh, int* fnum, int* pnum)
{
    if (fnum!=NULL) *fnum = 0;
    if (pnum!=NULL) *pnum = 0;

    int len = (int)primMesh.primTriArray.size();
    TriPolygonData* tridata = newArray<TriPolygonData>(len);    // freeTriPolygonData(tridata, len) で解放する（delete[]）
    if (tridata==NULL) return NULL;

    for (int i=0; i<len; i++) {
        tridata[i].init();
        tridata[i].has_normal = true;
        tridata[i].has_texcrd = true;
        tridata[i].polygonNum = primMesh.primTriArray[i].contourNum;
        tridata[i].vertex[0]  = primMesh.primTriArray[i].v1;
        tridata[i].vertex[1]  = primMesh.primTriArray[i].v2;
        tridata[i].vertex[2]  = primMesh.primTriArray[i].v3;
        tridata[i].normal[0]  = primMesh.primTriArray[i].n1;
        tridata[i].normal[1]  = primMesh.primTriArray[i].n2;
        tridata[i].normal[2]  = primMesh.primTriArray[i].n3;
        tridata[i].texcrd[0]  = primMesh.primTriArray[i].uv1;
        tridata[i].texcrd[1]  = primMesh.primTriArray[i].uv2;
        tridata[i].texcrd[2]  = primMesh.primTriArray[i].uv3;
    }

    if (fnum!=NULL) *fnum = primMesh.numPrimFacets;
    if (pnum!=NULL) *pnum = len;

    return tridata;
}


////////////////////////////////////////////////////////////////////////////////////////////////
// @sa http://wiki.secondlife.com/wiki/Sculpted_Prims:_Technical_Explanation
//

/**
ContourBaseData*  jbxl::ContourBaseDataFromSculptJP2K(const char* jpegfile, int type)

Sculpted Primのファイル(JPEG2K) からデータを読み込み，インデックス化された三角ポリゴンデータ ContourBaseDataを生成する．@n

@param jpegfile  Sculpted Primのデータの入った JPEG 2000ファイル名．
@param type      Sculpted Primのタイプ

@return  生成したポリゴンデータへのポインタ．
*/
ContourBaseData*  jbxl::ContourBaseDataFromSculptJP2K(const char* jpegfile, int type)
{
    if (jpegfile==NULL) return NULL;

    DEBUG_MODE PRINT_MESG("JBXL::ContourBaseDataFromSculptJP2K: reading sculpt image file %s\n", jpegfile);
    MSGraph<uByte> grd;

    char* extn = get_file_extension(jpegfile);

    // PNG
    if (extn!=NULL && !strcasecmp(extn, "png")) {
        PNGCheckLimit lim;
        setOARPNGLimit(&lim);
        PNGImage png = readPNGFileLimit(jpegfile, &lim);    // OAR の画像なので資源の制限付きで読む
        if (png.state>=0) {
            DEBUG_MODE PRINT_MESG("JBXL::ContourBaseDataFromSculptJP2K: PNG size = (%d, %d, %d)\n", png.xs, png.ys, png.col);
            grd = PNGImage2MSGraph<uByte>(png);
        }
        else {
            PRINT_MESG("JBXL::ContourBaseDataFromSculptJP2K: ERROR: Invalid PNG image file! [%s], (%d)\n", jpegfile, png.state);
        }
        png.free();
    }
    // TGA
    else if (extn!=NULL && !strcasecmp(extn, "tga")) {
        TGAImage tga = readTGAFile(jpegfile);
        if (tga.state>=0) {
            DEBUG_MODE PRINT_MESG("JBXL::ContourBaseDataFromSculptJP2K: TGA size = (%d, %d, %d)\n", tga.xs, tga.ys, tga.col);
            grd = TGAImage2MSGraph<uByte>(tga);
        }
        else {
            PRINT_MESG("JBXL::ContourBaseDataFromSculptJP2K: ERROR: Invalid TGA image file! [%s], (%d)\n", jpegfile, tga.state);
        }
        tga.free();
    }
    // Other JPEG2K
    else {
        JPEG2KImage jpg = readJPEG2KFile(jpegfile);
        if (!jpg.isNull() && jpg.col>0) {
            DEBUG_MODE PRINT_MESG("JBXL::ContourBaseDataFromSculptJP2K: size = (%d, %d, %d), mode = %d\n", jpg.xs, jpg.ys, jpg.col, jpg.cmode);
            grd = JPEG2KImage2MSGraph<uByte>(jpg);
        }
        else {
            PRINT_MESG("JBXL::ContourBaseDataFromSculptJP2K: ERROR: Invalid JPEG2K image file! [%s], (%d)\n", jpegfile, jpg.state);
        }
        jpg.free();
    }
    if (grd.isNull()) return NULL;

    //
    ContourBaseData* facetdata = ContourBaseDataFromSculptImage(grd, type);
    grd.free();

    return facetdata;
}


/**
Sculpted Primの画像データからインデックス化された三角ポリゴンデータ ContourBaseDataを生成する．@n

@param grd   Sculpted Primのデータの入った画像データ．
@param type  Sculpted Primのタイプ
@return  生成したポリゴンデータへのポインタ．
*/
ContourBaseData*  jbxl::ContourBaseDataFromSculptImage(MSGraph<uByte> grd, int type)
{
    if (grd.isNull()) return NULL;

    // Gray Scale
    if (grd.zs==1){
        if (grd.color==GRAPH_COLOR_GRAY) {
            grd.xs = grd.xs/2;
            grd.ys = grd.ys/2;
            grd.zs = 4;
            grd.color = GRAPH_COLOR_RGBA;
        }
        else return NULL;
    }
    //
    SculptMesh sculptMesh(type);

    ContourBaseData* facetdata = NULL;

    try {
        bool ret = sculptMesh.Image2Coords(grd);
        if (!ret) return NULL;
        sculptMesh.GenerateMeshData();

        //
        int inum = (int)sculptMesh.sculptTriIndex.size()*3;
        int cnum = (int)sculptMesh.coords.size();

        facetdata = new ContourBaseData(inum, cnum);
        if (!facetdata->getm()) {
            freeContourBaseData(facetdata);
            sculptMesh.free();
            return NULL;
        }

        for (int i=0; i<inum/3; i++) {
            facetdata->index[i*3+0] = sculptMesh.sculptTriIndex[i].v1;
            facetdata->index[i*3+1] = sculptMesh.sculptTriIndex[i].v2;
            facetdata->index[i*3+2] = sculptMesh.sculptTriIndex[i].v3;
        }
        for (int i=0; i<cnum; i++) {
            facetdata->vertex[i] = sculptMesh.coords[i];
            facetdata->normal[i] = sculptMesh.normals[i];
            facetdata->texcrd[i] = sculptMesh.uvs[i];
        }
    }
    catch (const std::bad_alloc&) {
        PRINT_MESG("JBXL::ContourBaseDataFromSculptImage: ERROR: out of memory!!\n");
        if (facetdata!=NULL) {
            freeContourBaseData(facetdata);
            facetdata = NULL;
        }
    }

    sculptMesh.free();
    return facetdata;
}


/**
TriPolygonData*  jbxl::TriPolygonDataFromSculptJP2K(const char* jpegfile, int type, int* pnum)

Sculpted Primのファイル(JPEG2K/TGA/PNG) からデータを読み込み，三角ポリゴンデータ TriPloyDataを生成する．@n

@param jpegfile   Sculpted Primのデータの入った JPEG 2000ファイル名．
@param type       Sculpted Primのタイプ
@param[out] pnum  生成したポリゴンデータ（配列）の数．

@return  生成したポリゴンデータの配列へのポインタ．
*/
TriPolygonData*  jbxl::TriPolygonDataFromSculptJP2K(const char* jpegfile, int type, int* pnum)
{
    if (pnum!=NULL) *pnum = 0;
    if (jpegfile==NULL) return NULL;

    DEBUG_MODE PRINT_MESG("JBXL::TriPolygonDataFromSculptJP2K: reading sculpt image file %s\n", jpegfile);
    MSGraph<uByte> grd;

    char* extn = get_file_extension(jpegfile);

    // PNG
    if (extn!=NULL && !strcasecmp(extn, "png")) {
        PNGCheckLimit lim;
        setOARPNGLimit(&lim);
        PNGImage png = readPNGFileLimit(jpegfile, &lim);    // OAR の画像なので資源の制限付きで読む
        if (png.state>=0) {
            DEBUG_MODE PRINT_MESG("JBXL::ContourBaseDataFromSculptJP2K: PNG size = (%d, %d, %d)\n", png.xs, png.ys, png.col);
            grd = PNGImage2MSGraph<uByte>(png);
        }
        else {
            PRINT_MESG("JBXL::ContourBaseDataFromSculptJP2K: ERROR: Invalid PNG image file! [%s], (%d)\n", jpegfile, png.state);
        }
        png.free();
    }
    // TGA
    else if (extn!=NULL && !strcasecmp(extn, "tga")) {
        TGAImage tga = readTGAFile(jpegfile);
        if (tga.state>=0) {
            DEBUG_MODE PRINT_MESG("JBXL::ContourBaseDataFromSculptJP2K: TGA size = (%d, %d, %d)\n", tga.xs, tga.ys, tga.col);
            grd = TGAImage2MSGraph<uByte>(tga);
        }
        else {
            PRINT_MESG("JBXL::ContourBaseDataFromSculptJP2K: ERROR: Invalid TGA image file! [%s], (%d)\n", jpegfile, tga.state);
        }
        tga.free();
    }
    else {
        JPEG2KImage jpg = readJPEG2KFile(jpegfile);
        if (!jpg.isNull() && jpg.col>0) {
            DEBUG_MODE PRINT_MESG("JBXL::TriPolygonDataFromSculptJP2K: JPEG2K size = (%d, %d, %d), color_mode = %d\n", jpg.xs, jpg.ys, jpg.col, jpg.cmode);
            grd = JPEG2KImage2MSGraph<uByte>(jpg);
        }
        else {
            PRINT_MESG("JBXL::ContourBaseDataFromSculptJP2K: ERROR: Invalid JPEG2K image file! [%s], (%d)\n", jpegfile, jpg.state);
        }
        jpg.free();
    }
    if (grd.gp==NULL) return NULL;

    TriPolygonData* tridata = NULL;
    if (grd.xs>SCULPT_MAX_IMAGE_SIZE || grd.ys>SCULPT_MAX_IMAGE_SIZE) {
        // SL Viewer では大きすぎる画像はアセットが無いものとして扱われ，代わりの球が表示される．
        PRINT_MESG("JBXL::TriPolygonDataFromSculptJP2K: WARNING: sculpt image is too large (%d, %d). use placeholder. [%s]\n", grd.xs, grd.ys, jpegfile);
        tridata = GenerateGrayScaleSculpt(pnum);
    }
    else if (grd.zs>1) {
        // SL Viewer と同様に，マップから生成される形状の表面積が範囲外の場合（一様な画像で全頂点が 1点に集まる場合など）は，
        // 代わりの球を使う．判定は三角ポリゴンデータを生成する前に行う．表面積を計算できない場合は従来の処理に任せる．
        double area = GetSculptSurfaceArea(grd, type);
        if (area!=-1.0 && !(area>=SCULPT_MIN_AREA && area<=SCULPT_MAX_AREA)) {
            PRINT_MESG("JBXL::TriPolygonDataFromSculptJP2K: WARNING: surface area of sculpt mesh is out of range (%f). use placeholder. [%s]\n", area, jpegfile);
            tridata = GenerateGrayScaleSculpt(pnum);
        }
        else {
            tridata = TriPolygonDataFromSculptImage(grd, type, pnum);
        }
        if (tridata==NULL) {
            // 小さすぎる画像など，メッシュを生成できない場合（SL Viewer でも正常なメッシュにならない）
            PRINT_MESG("JBXL::TriPolygonDataFromSculptJP2K: WARNING: cannot generate sculpt mesh (%d, %d). use placeholder. [%s]\n", grd.xs, grd.ys, jpegfile);
            tridata = GenerateGrayScaleSculpt(pnum);
        }
    }
    else {
        tridata = GenerateGrayScaleSculpt(pnum);
    }
    grd.free();

    return tridata;
}


/**
Sculpted Primの画像データから三角ポリゴンデータ TriPloyDataを生成する．@n

@param grd        Sculpted Primのデータの入った画像データ．
@param type       Sculpted Primのタイプ
@param[out] pnum  生成したポリゴンデータ（配列）の数．

@return  生成したポリゴンデータの配列へのポインタ．
*/
TriPolygonData*  jbxl::TriPolygonDataFromSculptImage(MSGraph<uByte> grd, int type, int* pnum)
{
    if (pnum!=NULL) *pnum = 0;
    if (grd.isNull()) return NULL;

    // Gray Scale
    if (grd.zs==1){
        if (grd.color==GRAPH_COLOR_GRAY) {
            grd.xs = grd.xs/2;
            grd.ys = grd.ys/2;
            grd.zs = 4;
            grd.color = GRAPH_COLOR_RGBA;
        }
        else return NULL;
    }

    int tnum = 0;
    //
    SculptMesh sculptMesh(type);

    TriPolygonData* tridata = NULL;

    try {
        bool ret = sculptMesh.Image2Coords(grd);
        if (!ret) return NULL;
        sculptMesh.GenerateMeshData();

        tnum = (int)sculptMesh.sculptTriArray.size();
        tridata = newArray<TriPolygonData>(tnum);   // freeTriPolygonData(tridata, tnum) で解放する（delete[]）
        if (tridata==NULL) {
            sculptMesh.free();
            return NULL;
        }

        for (int i=0; i<tnum; i++) {
            tridata[i].init();
            tridata[i].has_normal = true;
            tridata[i].has_texcrd = true;
            tridata[i].polygonNum = sculptMesh.sculptTriArray[i].contourNum;
            tridata[i].vertex[0]  = sculptMesh.sculptTriArray[i].v1;
            tridata[i].vertex[1]  = sculptMesh.sculptTriArray[i].v2;
            tridata[i].vertex[2]  = sculptMesh.sculptTriArray[i].v3;
            tridata[i].normal[0]  = sculptMesh.sculptTriArray[i].n1;
            tridata[i].normal[1]  = sculptMesh.sculptTriArray[i].n2;
            tridata[i].normal[2]  = sculptMesh.sculptTriArray[i].n3;
            tridata[i].texcrd[0]  = sculptMesh.sculptTriArray[i].uv1;
            tridata[i].texcrd[1]  = sculptMesh.sculptTriArray[i].uv2;
            tridata[i].texcrd[2]  = sculptMesh.sculptTriArray[i].uv3;
        }
    }
    catch (const std::bad_alloc&) {
        PRINT_MESG("JBXL::TriPolygonDataFromSculptImage: ERROR: out of memory!!\n");
        if (tridata!=NULL) {
            freeTriPolygonData(tridata, tnum);
            tridata = NULL;
        }
        tnum = 0;
    }
    if (pnum!=NULL) *pnum = tnum;

    sculptMesh.free();
    return tridata;
}



////////////////////////////////////////////////////////////////////////////////////////////////
// for LLMesh
//
// @sa http://wiki.secondlife.com/wiki/Mesh/Mesh_Asset_Format
//


/**
bool  jbxl::isMeshAvatarSkin(SkinJointData* skin_joint)

メッシュアバター（またはその構成メッシュ）のスキンか．@n
経験的な判定である．OpenSim (Second Life) のスキンはアバターの骨格にだけ割り当てられるので，
スキン（joint_names）を持つメッシュをメッシュアバターとみなす．@n
ジョイント名では人型かどうかを区別できない（人型でないアニメッシュも同じ骨格の名前を使う）ため，
人型以外のもの（アニメッシュの NPC，馬，ドラゴン等のスキン付きメッシュ）もメッシュアバターと判定される．@n
この判定結果は MaterialParam の avatar（Base64 属性の byte 12）として DAE と GLB/glTF の両方に渡され，
DAE（Unity の SelectOARShader.cs）と GLB（GLTFDataTool.cpp）で同じ条件の判定に使われる．

@param skin_joint SkinJointDataFromLLMesh() で読み込んだデータ．NULL ならスキン無し．
*/
bool  jbxl::isMeshAvatarSkin(SkinJointData* skin_joint)
{
    if (skin_joint==NULL) return false;
    if (skin_joint->num_joints<=0) return false;
    return true;
}


/**
SkinJointData*  jbxl::SkinJointDataFromLLMesh(uByte* mesh, int sz)

llmesh データから joint情報を読み出す．@n

@param mesh llmeshのデータ．ファイルイメージ．
@param sz   meshのサイズ

@return  生成した SkinJointData へのポインタ．

*/
SkinJointData*  jbxl::SkinJointDataFromLLMesh(uByte* mesh, int sz)
{
    if (mesh==NULL) return NULL;

    tXML* skin = GetLLsdXMLFromLLMesh(mesh, sz, "skin");
    if (skin==NULL) return NULL;

    SkinJointData* skin_joint = SkinJointDataFromSkinXML(skin);
    del_all_xml(&skin);
    return skin_joint;
}


/**
tXML*  jbxl::GetLLsdSkinRootMap(tXML* skin)

XML形式に変換したスキン情報（llmeshの "skin" ブロック．llsd_bin_parse() の結果）のルートの map（<llsd><map> または <map>）を返す．

@param skin スキン情報の XML（アンカーノードでも良い）．
@return ルートの map のノード．無い場合は NULL．
@see llsd_xml_get_root() (JunkBox_Lib)
*/
tXML*  jbxl::GetLLsdSkinRootMap(tXML* skin)
{
    return llsd_xml_get_root(skin, "map");        // JunkBox_Lib llsd_tool
}


/**
tXML*  jbxl::GetLLsdMapValue(tXML* map, const char* key)

LLSD の map（XML）の直下の子だけを調べ，<key> の内容が key と完全に一致する最初の要素の次の要素（値）を返す．@n
下の階層の map は検索しない（汎用の XML 検索 get_xml_node_list_bystr() 等を用いない）．

@param map  LLSD の map のノード．
@param key  キー．
@return 値の要素のノード．無い場合は NULL．
@see llsd_xml_map_value() (JunkBox_Lib)
*/
tXML*  jbxl::GetLLsdMapValue(tXML* map, const char* key)
{
    return llsd_xml_map_value(map, key);          // JunkBox_Lib llsd_tool
}


// node の子で，名前が name の最初のネームノード（node の名前が pname でない場合は NULL）
static tXML*  _first_child_named(tXML* node, const char* pname, const char* name)
{
    if (node==NULL || node->ldat.id!=XML_NAME_NODE || node->ldat.key.buf==NULL || strcmp((const char*)node->ldat.key.buf, pname)) return NULL;
    for (tXML* nd=node->next; nd!=NULL; nd=nd->ysis) {
        if (nd->ldat.id==XML_NAME_NODE && nd->ldat.key.buf!=NULL && !strcmp((const char*)nd->ldat.key.buf, name)) return nd;
    }
    return NULL;
}


// LOD ブロックの XML（llsd_bin_parse() の結果．アンカー → <llsd> → <array>）のトップレベルの array．無い場合は NULL（E-01）
// ビューアーの LLVolume::unpackVolumeFacesInternal() と同じく，LOD ブロックはサブメッシュ（面）毎の map の array とする．
static tXML*  _get_llmesh_lod_array(tXML* xml)
{
    return llsd_xml_get_root(xml, "array");       // JunkBox_Lib llsd_tool
}


// LOD ブロックのトップレベルの array の要素（F-01）．
// ビューアー（LLVolume::unpackVolumeFacesInternal()）と同じく，トップレベルの array の全ての要素を面とし，
// 要素の順番を面の番号（TriPolygonData の polygonNum，材質の番号）にする（第31回．以前は NoGeometry の分を詰めていた）．
static bool  _is_llmesh_face_element(tXML* sub)
{
    return (sub!=NULL && sub->ldat.id==XML_NAME_NODE);
}


// 面の要素が形状のデータを持ち得る map かどうか（F-01）．
// map でない要素と，NoGeometry を持つ map（値は問わない．ビューアーと同じ）は形状を持たない（面の番号は使う）．
static bool  _is_llmesh_geometry_map(tXML* sub)
{
    if (sub==NULL || sub->ldat.id!=XML_NAME_NODE || sub->ldat.key.buf==NULL || strcmp((const char*)sub->ldat.key.buf, "map")) return false;
    if (jbxl::GetLLsdMapValue(sub, "NoGeometry")!=NULL) return false;
    return true;
}


// LOD ブロックのトップレベルの array の要素のうち，NoGeometry を持つ map の数（正当な形状の無い面．警告の対象にしない）
static int  _count_llmesh_nogeometry(tXML* xml)
{
    int num = 0;
    tXML* array = _get_llmesh_lod_array(xml);
    if (array==NULL) return 0;
    for (tXML* sub=array->next; sub!=NULL; sub=sub->ysis) {
        if (!_is_llmesh_face_element(sub) || _is_llmesh_geometry_map(sub)) continue;
        if (sub->ldat.key.buf!=NULL && !strcmp((const char*)sub->ldat.key.buf, "map")) num++;     // NoGeometry を持つ map
    }
    return num;
}


/*
LOD ブロックのトップレベルの array の各面の map の直下（subkey を指定した場合は，その下の map の直下）だけを調べ，
key（と subkey）の値が vtype の要素であるものを，面の順にリストにして返す（E-01）．
リストの要素は面（トップレベルの array の要素）毎に 1つ（F-01）．値の要素が無い（又は型が違う）面，
NoGeometry の面，map でない要素の altp は NULL にする．
これにより，各キーのリストの n番目の要素は，全て同じ面（同じ map）のデータになる．
以前は値の無いサブメッシュを飛ばしていたため，値の無い位置がキーによって違うと，別のサブメッシュのデータが同じ面に対応付けられていた．
- child==NULL: リストの altp は値の要素の最初の子（get_xml_content_list_bystr(xml, "<map><key>key</key><binary>") の結果と同じ）．
- child!=NULL: リストの altp は値の要素の子で，名前が child の最初のノード
              （get_xml_node_list_bystr(xml, "<map><key>key</key><map><key>subkey</key><array><real>") の結果と同じ）．
以前はツリー全体を汎用の XML 検索で探していたため，サブメッシュの map の下の階層にある同名のキーも使用し，検索が終了しない場合もあった．
リストは del_tList() で解放する（altp は xml のノードを指す）．どの面にも値が無い場合（面が無い場合を含む）は NULL．
*/
static tList*  _get_llmesh_submesh_list(tXML* xml, const char* key, const char* subkey, const char* vtype, const char* child)
{
    tXML* array = _get_llmesh_lod_array(xml);
    if (array==NULL || key==NULL || vtype==NULL) return NULL;

    tList* lp = NULL;
    tList* lt = NULL;
    int found = 0;
    for (tXML* sub=array->next; sub!=NULL; sub=sub->ysis) {
        if (!_is_llmesh_face_element(sub)) continue;
        tXML* node = NULL;
        if (_is_llmesh_geometry_map(sub)) {
            tXML* val = jbxl::GetLLsdMapValue(sub, key);
            if (subkey!=NULL) val = jbxl::GetLLsdMapValue(val, subkey);     // val が map でない場合は NULL
            if (val!=NULL && val->ldat.id==XML_NAME_NODE && val->ldat.key.buf!=NULL && !strcmp((const char*)val->ldat.key.buf, vtype)) {
                if (child==NULL) node = val->next;
                else             node = _first_child_named(val, vtype, child);
            }
        }
        // 値が無い面も要素を作る（altp は NULL）
        tList* lm = new_tList_node();
        if (lm==NULL) {
            if (lp!=NULL) del_tList(&lp);
            return NULL;
        }
        lm->altp = node;
        if (node!=NULL) found++;
        if (lp==NULL) lp = lm;
        else          insert_tList(lt, lm);
        lt = lm;
    }
    if (found==0 && lp!=NULL) del_tList(&lp);   // どの面にも値が無い（以前と同じく NULL を返す）
    return lp;
}


// LLSD の <real>，<integer> の内容の数値を読む．数値でない，有限でない，又はロケールに依存しない変換ができない場合は
// error を true にして 0.0 を返す（0.0 や NaN を正常な値として使わない．呼出し側でエラーにする）．
static double  _llsd_number(const char* str, bool& error)
{
    double val = 0.0;
    if (!str_to_double_finite(str, &val)) {
        error = true;
        return 0.0;
    }
    return val;
}


/**
SkinJointData*  jbxl::SkinJointDataFromSkinXML(tXML* skin)

XML形式に変換したスキン情報（llmeshの "skin" ブロック）から joint情報を読み出す．@n
SkinJointDataFromLLMesh() の処理のうち，XML からの読み出しの部分．skin は解放しない．@n
ルートの map の直下の joint_names，pelvis_offset，bind_shape_matrix，inverse_bind_matrix，alt_inverse_bind_matrix だけを読む
（ビューアーの LLMeshSkinInfo::fromLLSD() と同じ）．下の階層の map にある同名のキーは使用しない．@n
以前は汎用の XML 検索（get_xml_node_list_bystr()）でツリー全体から探していたが，下の階層に同名のキーがあると
検索が終了しない場合があった（JunkBox_Lib の _find_match_xml_endlist_rcsv()）．各値の読み方は以前と同じ．

@param skin スキン情報の XML．

@return  生成した SkinJointData へのポインタ．joint_names が無い場合，及び行列の要素に数値でない値（有限でない，ロケールに依存しない
         変換ができない場合を含む）がある場合は NULL．@n
         行列を確保できなかった場合，その行列はエラー状態 (AffineTrans::is_error()) になる（出力側で無効なスキンデータとして扱う）．
*/
SkinJointData*  jbxl::SkinJointDataFromSkinXML(tXML* skin)
{
    tXML* map = GetLLsdSkinRootMap(skin);
    if (map==NULL) return NULL;

    SkinJointData* skin_joint = NULL;
    int joint_num = 0;

    // joint number and names（以前の "<map><key>joint_names</key><array><string>" の最初の <string> から）
    tXML* jointnm = _first_child_named(GetLLsdMapValue(map, "joint_names"), "array", "string");
    if (jointnm!=NULL) {
        // Joint数を数える
        tXML* pp = jointnm;
        while (pp!=NULL) {
            if (pp->next!=NULL) joint_num++;
            pp = pp->ysis;
        }

        skin_joint = new SkinJointData(joint_num);
        if (skin_joint==NULL) {
            return NULL;
        }

        joint_num = 0;
        pp = jointnm;
        while (pp!=NULL) {
            if (pp->next!=NULL) {
                char* ptr = (char*)malloc(pp->next->ldat.key.vldsz + 1);
                if (ptr!=NULL) {
                    memcpy(ptr, pp->next->ldat.key.buf, pp->next->ldat.key.vldsz + 1);
                    skin_joint->joint_names.set_value(joint_num, ptr);
                }
                joint_num++;
            }
            pp = pp->ysis;
        }
    }
    if (skin_joint==NULL) {
        return NULL;
    }

    // pelvis_offset（<real> の内容）
    tXML* poffset = GetLLsdMapValue(map, "pelvis_offset");
    if (poffset!=NULL && poffset->ldat.key.buf!=NULL && !strcmp((const char*)poffset->ldat.key.buf, "real")) {
        tXML* cn = poffset->next;
        while (cn!=NULL && cn->ldat.id!=XML_CONTENT_NODE) cn = cn->ysis;
        if (cn!=NULL && cn->ldat.key.buf!=NULL) {
            double poff = 0.0;      // 数値でない（ロケールに依存しない変換ができない場合を含む）値は使わない（従来どおり警告して無視）
            if (str_to_double_finite((char*)cn->ldat.key.buf, &poff)) skin_joint->pelvis_offset = poff;
            else PRINT_MESG("WARNING: SkinJointDataFromSkinXML: pelvis_offset is not a finite number. ignored.\n");
        }
    }   

    // 行列の要素に数値でない値（ロケールに依存しない変換ができない場合を含む）がある場合は，スキンデータ全体を無効にする (value_error)
    bool value_error = false;

    // bind_shape_matrix  4x4 matrix
    // array の先頭の要素から順に 16個を読む（real と integer の両方．ビューアーの LLMeshSkinInfo::fromLLSD() と同じく
    // 要素の位置で行列の位置を決める）．以前は最初の <real> から読んでいたため，先頭に integer があると要素の位置がずれていた（E-02）．
    // 内容の無い要素（正当な行列には無い）は以前と同じく数えない．17個目以降は使用しない．
    tXML* bsarray = GetLLsdMapValue(map, "bind_shape_matrix");
    tXML* bshape  = NULL;
    if (bsarray!=NULL && bsarray->ldat.id==XML_NAME_NODE && bsarray->ldat.key.buf!=NULL && !strcmp((const char*)bsarray->ldat.key.buf, "array")) {
        bshape = bsarray->next;
        while (bshape!=NULL && bshape->ldat.id!=XML_NAME_NODE) bshape = bshape->ysis;
    }
    if (bshape!=NULL) {
        int idx = 0;
        tXML* pp = bshape;
        while (pp!=NULL && idx<16) {
            if (pp->next!=NULL) {
                int i = idx%4 + 1;
                int j = idx/4 + 1;
                skin_joint->bind_shape.element(i, j, _llsd_number((char*)pp->next->ldat.key.buf, value_error));
                idx++;
            }
            pp = pp->ysis;
        }
        skin_joint->bind_shape.computeComponents();
    }

    // inverse_bind_matrix（以前と同じく最初の <array> から）
    int joint_idx = 0;
    tXML* invbind = _first_child_named(GetLLsdMapValue(map, "inverse_bind_matrix"), "array", "array");
    if (invbind!=NULL && skin_joint->inverse_bind!=NULL) {
        tXML* joint = invbind;
        while (joint!=NULL && joint_idx<skin_joint->num_joints) {   // joint_names より多い行列は無視する
            if (joint->next!=NULL) {
                int idx = 0;
                tList* pp = joint->next;
                while (pp!=NULL) {          // 4x4 matrix
                    if (pp->next!=NULL) {
                        int i = idx%4 + 1;
                        int j = idx/4 + 1;
                        skin_joint->inverse_bind[joint_idx].element(i, j, _llsd_number((char*)pp->next->ldat.key.buf, value_error));
                        idx++;
                    }
                    pp = pp->ysis;
                }
            }
            skin_joint->inverse_bind[joint_idx].computeComponents();
            joint_idx++;
            joint = joint->ysis;
        }
    }

    // alt_inverse_bind_matrix（以前と同じく最初の <array> から）
    joint_idx = 0;
    invbind = _first_child_named(GetLLsdMapValue(map, "alt_inverse_bind_matrix"), "array", "array");
    if (invbind!=NULL && skin_joint->alt_inverse_bind!=NULL) {
        tXML* joint = invbind;
        while (joint!=NULL && joint_idx<skin_joint->num_joints) {   // joint_names より多い行列は無視する
            if (joint->next!=NULL) {
                int idx = 0;
                tList* pp = joint->next;
                while (pp!=NULL) {          // 4x4 matrix
                    if (pp->next!=NULL) {
                        int i = idx%4 + 1;
                        int j = idx/4 + 1;
                        double element = _llsd_number((char*)pp->next->ldat.key.buf, value_error);
                        //****************************************
                        if (element>256.0) element = 0.0;
                        //****************************************
                        skin_joint->alt_inverse_bind[joint_idx].element(i, j, element);
                        idx++;
                    }
                    pp = pp->ysis;
                }
            }
            skin_joint->alt_inverse_bind[joint_idx].computeComponents();
            joint_idx++;
            joint = joint->ysis;
        }
    }

    // Scale, Rotation を無視
    for (int jnt=0; jnt<joint_idx; jnt++) {
        for (int i=1; i<=4; i++) {
            for (int j=1; j<=4; j++) {
                if (i==j)      skin_joint->alt_inverse_bind[jnt].element(i, j, 1.0);
                else if (j!=4) skin_joint->alt_inverse_bind[jnt].element(i, j, 0.0);
            }
        }
        skin_joint->alt_inverse_bind[jnt].computeComponents();
    }
    // 行列の要素を設定できない場合 (行列を確保できない) は，その行列がエラー状態 (is_error()) になる．
    // エラー状態の行列は，DAE，glTF/GLB，FBX の出力とアバターの変形で有効なスキンデータとして扱わない．
    bool matrix_ok = !skin_joint->bind_shape.is_error();
    for (int jnt=0; jnt<skin_joint->num_joints; jnt++) {
        if (skin_joint->inverse_bind!=NULL     && skin_joint->inverse_bind[jnt].is_error())     matrix_ok = false;
        if (skin_joint->alt_inverse_bind!=NULL && skin_joint->alt_inverse_bind[jnt].is_error()) matrix_ok = false;
    }
    if (!matrix_ok) {
        PRINT_MESG("JBXL::SkinJointDataFromSkinXML: ERROR: no more memory for the skin matrices. the skin data is invalid.\n");
    }
    if (value_error) {
        // 0.0 で代用した行列で変形しないように，スキンデータを返さない（メッシュはスキン無しで出力される）
        PRINT_MESG("JBXL::SkinJointDataFromSkinXML: ERROR: invalid number in the skin matrices. the skin data is not used.\n");
        skin_joint->free();
        delete skin_joint;
        return NULL;
    }

/*
    PRINT_MESG("joint number = %d\n", skin_joint->joint_names.get_size());
    PRINT_MESG("previus offset = %lf\n", skin_joint->pelvis_offset);
    for (int j=0; j<joint_num; j++) {
        PRINT_MESG("%s\n", skin_joint->joint_names.get_value(j));
    }
    print_Matrix(stdout, skin_joint->bind_shape);
    printf("=============================\n");
    for (int j=0; j<joint_num; j++) {
        print_Matrix(stdout, skin_joint->alt_inverse_bind[j]);
        printf("=============================\n");
    }
*/
    return skin_joint; 
}


/**
TriPolygonData*  jbxl::TriPolygonDataFromLLMesh(uByte* mesh, int sz, int* fnum, int* pnum)

llmeshデータから三角ポリゴンデータ TriPloyDataを生成する．@n

@param mesh       llmeshのデータ．ファイルイメージ．
@param sz         meshのサイズ
@param[out] fnum  生成したFACET（面）の数．
@param[out] pnum  生成したポリゴンデータ（配列）の数．

@return  生成したポリゴンデータの配列へのポインタ．
*/
TriPolygonData*  jbxl::TriPolygonDataFromLLMesh(uByte* mesh, int sz, int* fnum, int* pnum)
{
    if (mesh==NULL || fnum==NULL || pnum==NULL) return NULL;

    DEBUG_MODE PRINT_MESG("JBXL::TriPolygonDataFromLLMesh: start.\n");

    ////////////////////////////////////////////////////////////////////////////////////////////
    // LOD
    tXML* xml = GetLLsdXMLFromLLMesh(mesh, sz, "high_lod");
    if (xml==NULL) xml = GetLLsdXMLFromLLMesh(mesh, sz, "medium_lod");
    if (xml==NULL) xml = GetLLsdXMLFromLLMesh(mesh, sz, "low_lod");
    if (xml==NULL) return NULL;
    //DEBUG_MODE print_xml(stderr, xml, XML_INDENT_FORMAT);

    // インデックス，座標データ
    // 各サブメッシュの map の直下だけを参照する（E-01．以前は get_xml_content_list_bystr(xml, "<map><key>TriangleList</key><binary>") 等）
    tList* lpindex = _get_llmesh_submesh_list(xml, "TriangleList", NULL, "binary", NULL);
    tList* lppostn = _get_llmesh_submesh_list(xml, "Position", NULL, "binary", NULL);
    if (lpindex==NULL || lppostn==NULL) {
        if (lpindex!=NULL) del_tList(&lpindex);
        if (lppostn!=NULL) del_tList(&lppostn);
        del_all_xml(&xml);
        *fnum = 0;
        *pnum = 0;
        return NULL;
    }
    //
    int index_num = 0;     // インデックス数
    int facet_idx = 0;     // 面（FACET）の数（形状の無い面を含む）
    int facet_pos = 0;     // 同上．リストは面毎に 1要素なので facet_idx に一致する（F-01）
    int facet_bad = 0;     // TriangleList 又は Position が無い面の数

    DEBUG_MODE PRINT_MESG("JBXL::TriPolygonDataFromLLMesh: check mesh file.\n");
    // データ数のカウント（F-01: 各リストの n番目の要素は同じ面のデータ．TriangleList と Position の両方がある面だけを数える）
    // TriangleList (Vertex Indices)  16bit符号なし頂点インデックス. 3個（6Byte）毎に 1ポリゴン．
    // Position  16 ビットの符号なしの位置情報 (LLSD バイト配列，位置ごとに 6Byte)
    tList* lpidx = lpindex;
    tList* lppos = lppostn;
    while (lpidx!=NULL || lppos!=NULL) {
        if (lpidx!=NULL) facet_idx++;
        if (lppos!=NULL) facet_pos++;
        if (lpidx!=NULL && lppos!=NULL && lpidx->altp!=NULL && lppos->altp!=NULL) {
            Buffer dec = decode_base64_Buffer(lpidx->altp->ldat.key);
            index_num += dec.vldsz/2;  // 2Byte / index
            free_Buffer(&dec);
        }
        else facet_bad++;
        if (lpidx!=NULL) lpidx = lpidx->next;
        if (lppos!=NULL) lppos = lppos->next;
    }

    if (facet_idx != facet_pos) {      // 起きない（面の数え方は同じ）
        PRINT_MESG("WARNING: TriPolygonDataFromLLMesh: missmatch facet number! (%d != %d)\n", facet_idx, facet_pos);
    }
    int facet_nogeom = _count_llmesh_nogeometry(xml);     // NoGeometry の面（正当な形状の無い面）
    if (facet_bad>facet_nogeom) {
        PRINT_MESG("WARNING: TriPolygonDataFromLLMesh: %d facet(s) without TriangleList or Position (no polygon in the facet)\n", facet_bad - facet_nogeom);
    }
    int facet_num = Min(facet_idx, facet_pos);  // FACET総数（形状の無い面を含む．面の番号を揃えるため）
    int plygn_num = index_num/3;                // ポリゴン（CONTOUR）総数

    ////////////////////////////////////////////////////////////////////////////////////////////
    // ポリゴン（CONTOUR）データ格納用変数
    // コンストラクタで初期化される．freeTriPolygonData(tridata, num) で解放する（delete[]）
    // 三角形の無いメッシュ（NoGeometry の面だけ等）は確保しない（第31回．newArray(0) は NULL を返し，メモリ不足のエラーと表示していた）
    if (plygn_num<=0) {
        PRINT_MESG("JBXL::TriPolygonDataFromLLMesh: WARNING: no polygon in the mesh. (%d facets)\n", facet_num);
        del_tList(&lpindex);
        del_tList(&lppostn);
        del_all_xml(&xml);
        *fnum = 0;
        *pnum = 0;
        return NULL;
    }
    TriPolygonData* tridata = newArray<TriPolygonData>(plygn_num);
    if (tridata==NULL) {
        PRINT_MESG("JBXL::TriPolygonDataFromLLMesh: ERROR: no polygon data or out of memory! (%d)\n", plygn_num);
        del_tList(&lpindex);
        del_tList(&lppostn);
        del_all_xml(&xml);
        *fnum = 0;
        *pnum = 0;
        return NULL;
    }

    // Option: 法線ベクトル，UVマップ, Weights of Skin
    tList* lpnorml = _get_llmesh_submesh_list(xml, "Normal", NULL, "binary", NULL);
    tList* lptxtur = _get_llmesh_submesh_list(xml, "TexCoord0", NULL, "binary", NULL);
    tList* lpweght = _get_llmesh_submesh_list(xml, "Weights", NULL, "binary", NULL);

    // Max, Min
    Vector<float>* pos_max = GetLLMeshPositionDomainMax(xml, facet_num);
    Vector<float>* pos_min = GetLLMeshPositionDomainMin(xml, facet_num);
    UVMap<float>*  tex_max = GetLLMeshTexCoordDomainMax(xml, facet_num);
    UVMap<float>*  tex_min = GetLLMeshTexCoordDomainMin(xml, facet_num);
    if (pos_max==NULL || pos_min==NULL || tex_max==NULL || tex_min==NULL) {
        PRINT_MESG("JBXL::TriPolygonDataFromLLMesh: ERROR: no more memory!\n");
        freeNull(pos_max);
        freeNull(pos_min);
        freeNull(tex_max);
        freeNull(tex_min);
        freeTriPolygonData(tridata, plygn_num);
        del_tList(&lpindex);
        del_tList(&lppostn);
        if (lpnorml!=NULL) del_tList(&lpnorml);
        if (lptxtur!=NULL) del_tList(&lptxtur);
        if (lpweght!=NULL) del_tList(&lpweght);
        del_all_xml(&xml);
        *fnum = 0;
        *pnum = 0;
        return NULL;
    }

    //
    lpidx = lpindex;
    lppos = lppostn;
    tList*  lpnrm = lpnorml;
    tList*  lptxt = lptxtur;
    tList*  lpwgt = lpweght;

    Buffer  idx = init_Buffer();
    Buffer  pos = init_Buffer();
    Buffer  nrm = init_Buffer();
    Buffer  tex = init_Buffer();
    Buffer  wgt = init_Buffer();

    int tri_num = 0;
    unsigned short index[3];
    //
    for (int facet=0; facet<facet_num; facet++) {
        DEBUG_MODE PRINT_MESG("JBXL::TriPolygonDataFromLLMesh: start setup tridata (%d/%d).\n", facet+1, facet_num);
        //
        int joints_num = 0;
        if (lpidx==NULL || lppos==NULL) {
            PRINT_MESG("WARNING: TriPolygonDataFromLLMesh: invalid facet data! (%d)\n", facet);
            break;
        }
        // TriangleList 又は Position が無い面: この面のポリゴンは作らない．他の面のデータは使わない（F-01）
        if (lpidx->altp==NULL || lppos->altp==NULL) {
            lpidx = lpidx->next;
            lppos = lppos->next;
            if (lpnrm!=NULL) lpnrm = lpnrm->next;
            if (lptxt!=NULL) lptxt = lptxt->next;
            if (lpwgt!=NULL) lpwgt = lpwgt->next;
            continue;
        }
        idx = decode_base64_Buffer(lpidx->altp->ldat.key);
        pos = decode_base64_Buffer(lppos->altp->ldat.key);
        int polygon_num = idx.vldsz/6;
        int vertex_num  = pos.vldsz/6;

        if (lpnrm!=NULL && lpnrm->altp!=NULL) nrm = decode_base64_Buffer(lpnrm->altp->ldat.key);
        if (lptxt!=NULL && lptxt->altp!=NULL) tex = decode_base64_Buffer(lptxt->altp->ldat.key);
        uWord* weight = NULL;
        if (lpwgt!=NULL && lpwgt->altp!=NULL) {
            wgt = decode_base64_Buffer(lpwgt->altp->ldat.key);
            // weight[頂点番号*(*joints_num) + joint番号]
            weight = llsd_bin_get_skin_weight((uByte*)wgt.buf, wgt.vldsz, vertex_num, &joints_num);
        }
        //
        for (int tri=0; tri<polygon_num; tri++) {   // ポリゴンループ
            // INDEX
            bool valid_index = true;
            for (int vtx=0; vtx<3; vtx++) {
                index[vtx] = ushort_from_little_endian(idx.buf + 6*tri + 2*vtx);  // 頂点インデックス（頂点番号）
                if ((int)index[vtx]>=vertex_num) valid_index = false;
            }
            if (!valid_index) continue;             // 頂点データの範囲外を指すポリゴンは無視する
            //
            tridata[tri_num].polygonNum = facet;
            // POSITION
            for (int vtx=0; vtx<3; vtx++) {
                tridata[tri_num].vertex[vtx].x = LLMeshUint16toFloat(pos.buf + 6*index[vtx] + 0, pos_max[facet].x, pos_min[facet].x);
                tridata[tri_num].vertex[vtx].y = LLMeshUint16toFloat(pos.buf + 6*index[vtx] + 2, pos_max[facet].y, pos_min[facet].y);
                tridata[tri_num].vertex[vtx].z = LLMeshUint16toFloat(pos.buf + 6*index[vtx] + 4, pos_max[facet].z, pos_min[facet].z);
            }
            // NORMAL
            if (nrm.buf!=NULL && nrm.vldsz>=6*vertex_num) {
                tridata[tri_num].has_normal = true;
                for (int vtx=0; vtx<3; vtx++) {
                    tridata[tri_num].normal[vtx].x = (float)ushort_from_little_endian(nrm.buf + 6*index[vtx] + 0)/SWORDMAX - 1.0f;
                    tridata[tri_num].normal[vtx].y = (float)ushort_from_little_endian(nrm.buf + 6*index[vtx] + 2)/SWORDMAX - 1.0f;
                    tridata[tri_num].normal[vtx].z = (float)ushort_from_little_endian(nrm.buf + 6*index[vtx] + 4)/SWORDMAX - 1.0f;
                }
            }
            // UVMAP
            if (tex.buf!=NULL && tex.vldsz>=4*vertex_num) {
                tridata[tri_num].has_texcrd = true;
                for (int vtx=0; vtx<3; vtx++) {
                    tridata[tri_num].texcrd[vtx].u = LLMeshUint16toFloat(tex.buf + 4*index[vtx] + 0, tex_max[facet].u, tex_min[facet].u);
                    tridata[tri_num].texcrd[vtx].v = LLMeshUint16toFloat(tex.buf + 4*index[vtx] + 2, tex_max[facet].v, tex_min[facet].v);
                }
            }
            // WEIGHT
            if (wgt.buf!=NULL && weight!=NULL && joints_num>0) {
                tridata[tri_num].has_weight = true;
                for (int vtx=0; vtx<3; vtx++) {     // 3角形を形成する頂点
                    tridata[tri_num].weight[vtx].init(joints_num);
                    int ppos = index[vtx]*joints_num;   // index[vtx]: 頂点インデックス
                    for (int j=0; j<joints_num; j++) {  // j: joint番号
                        tridata[tri_num].weight[vtx].set_value(j, (int)weight[ppos + j]);
                    }
                }
            }
            //
            tri_num++;
        }
        freeNull(weight);

        free_Buffer(&idx);
        free_Buffer(&pos);
        free_Buffer(&nrm);
        free_Buffer(&tex);
        free_Buffer(&wgt);

        lpidx = lpidx->next;
        lppos = lppos->next;
        if (lpnrm!=NULL) lpnrm = lpnrm->next;
        if (lptxt!=NULL) lptxt = lptxt->next;
        if (lpwgt!=NULL) lpwgt = lpwgt->next;
    }

    if (plygn_num != tri_num) {
        PRINT_MESG("WARNING: JBXL::TriPolygonDataFromLLMesh:  plygn_num and trinum are missmath! (%d != %d)\n", plygn_num, tri_num);
        tri_num = Min(plygn_num, tri_num);
    }

    // Normal/TexCoord0/Weights が無い面のポリゴンに既定値を設定する（F-01，G-01）．
    // MeshObjectData::importTriData() は最初のポリゴン（tridata[0]）の has_normal 等で，全ての面のデータの有無を決めるため，
    // 既定値を設定しないと，最初の面に無い場合は全ての面のデータが使われず，途中の面に無い場合は不定な値（0）が使われる．
    //   Normal:    そのポリゴンの面の法線（頂点の順 v0,v1,v2 の右手系．(v1-v0)x(v2-v0) を正規化．縮退・非有限の場合は (0,0,1)）．
    //              法線の無い形状は出力されないため，全ての面に無い場合も設定する（G-01．第30回までは全ての面に無い場合は形状が出力されなかった）
    //   TexCoord0: (0, 0)．一部の面だけに無い場合に設定する（全ての面に無い場合は従来通り設定しない）
    //   Weights:   重み無し（大きさ 0．出力では重みの無い頂点として扱われる）．一部の面だけに無い場合に設定する（全ての面に無い場合は従来通り）
    // 既に値を持つポリゴンの値は変えない．
    {
        bool any_nrm = false, any_tex = false, any_wgt = false;
        for (int i=0; i<tri_num; i++) {
            any_nrm |= tridata[i].has_normal;
            any_tex |= tridata[i].has_texcrd;
            any_wgt |= tridata[i].has_weight;
        }
        int def_nrm = 0, def_tex = 0, def_wgt = 0;
        for (int i=0; i<tri_num; i++) {
            if (!tridata[i].has_normal) {
                Vector<double> e1 = tridata[i].vertex[1] - tridata[i].vertex[0];
                Vector<double> e2 = tridata[i].vertex[2] - tridata[i].vertex[0];
                double nx = e1.y*e2.z - e1.z*e2.y;
                double ny = e1.z*e2.x - e1.x*e2.z;
                double nz = e1.x*e2.y - e1.y*e2.x;
                double nl = sqrt(nx*nx + ny*ny + nz*nz);
                if (std::isfinite(nx) && std::isfinite(ny) && std::isfinite(nz) && std::isfinite(nl) && nl>=Zero_Eps) {
                    nx /= nl; ny /= nl; nz /= nl;
                }
                else {                  // 縮退した三角形，非有限の座標
                    nx = 0.0; ny = 0.0; nz = 1.0;
                }
                for (int vtx=0; vtx<3; vtx++) tridata[i].normal[vtx].set(nx, ny, nz);
                tridata[i].has_normal = true;
                def_nrm++;
            }
            if (any_tex && !tridata[i].has_texcrd) {
                for (int vtx=0; vtx<3; vtx++) tridata[i].texcrd[vtx].set(0.0, 0.0);
                tridata[i].has_texcrd = true;
                def_tex++;
            }
            if (any_wgt && !tridata[i].has_weight) {
                tridata[i].has_weight = true;       // weight[] は大きさ 0 のまま
                def_wgt++;
            }
        }
        if ((any_nrm && def_nrm>0) || def_tex>0 || def_wgt>0) {
            PRINT_MESG("WARNING: TriPolygonDataFromLLMesh: some facets lack Normal/TexCoord0/Weights. default values are used. (%d/%d/%d polygons)\n", def_nrm, def_tex, def_wgt);
        }
        else if (def_nrm>0) {   // 全ての面に Normal が無い（Normal は任意データなので警告にしない）
            DEBUG_MODE PRINT_MESG("JBXL::TriPolygonDataFromLLMesh: no Normal in the mesh. face normals are used. (%d polygons)\n", def_nrm);
        }
    }

    freeNull(pos_max);
    freeNull(pos_min);
    freeNull(tex_max);
    freeNull(tex_min);

    del_tList(&lpindex);
    del_tList(&lppostn);
    if (lpnorml!=NULL) del_tList(&lpnorml);
    if (lptxtur!=NULL) del_tList(&lptxtur);
    if (lpweght!=NULL) del_tList(&lpweght);
    del_all_xml(&xml);

    // 有効な三角形が無い（全ての三角形のインデックスが範囲外等）: 配列を解放して NULL を返す（第31回）．
    // freeTriPolygonData(tridata, 0) は解放しないため，以前は確保した配列が解放されなかった（e4c6adb からのメモリリーク）．
    if (tri_num<=0) {
        PRINT_MESG("JBXL::TriPolygonDataFromLLMesh: WARNING: no valid polygon in the mesh. (%d facets)\n", facet_num);
        freeTriPolygonData(tridata, plygn_num);
        *fnum = 0;
        *pnum = 0;
        return NULL;
    }

    *fnum = facet_num;
    *pnum = tri_num;

    DEBUG_MODE PRINT_MESG("JBXL::TriPolygonDataFromLLMesh: end.\n");
    return tridata;
}


/**
TriPolygonData*  jbxl::TriPolygonDataFromLLMeshFile(const char* filename, int* fnum, int* pnum, SkinJointData** skin_joint)

llmeshのファイルからデータを読み込み，三角ポリゴンデータ TriPloyDataを生成する．@n

@param filename   llmeshファイル名．
@param[out] fnum  生成したFACET（面）の数．
@param[out] pnum  生成したポリゴンデータ（配列）の数．

@return  生成したポリゴンデータの配列へのポインタ．
@retval  skin_joint  Jointデータへのポインタ．
*/
TriPolygonData*  jbxl::TriPolygonDataFromLLMeshFile(const char* filename, int* fnum, int* pnum, SkinJointData** skin_joint)
{
    if (filename==NULL || fnum==NULL || pnum==NULL) return NULL;
    *fnum = *pnum = 0;

    size_t sz = file_size(filename);
    if (sz==0 || sz>(size_t)INT_MAX) return NULL;     // file_size() はエラーの場合 (unsigned long)-1, -2 を返す

    uByte* buf = (uByte*)malloc(sz);
    if (buf==NULL) return NULL;
    memset(buf, 0, sz);

    DEBUG_MODE PRINT_MESG("JBXL::TriPolygonDataFromLLMeshFile: reading mesh file %s\n", filename);
    FILE* fp = fopen(filename, "rb");
    if (fp==NULL) {
        freeNull(buf);
        return NULL;
    }
    size_t rdsz = fread(buf, sz, 1, fp);
    fclose(fp);
    if (rdsz!=1) {
        freeNull(buf);
        return NULL;
    }

    int facet_num, tri_num;
    TriPolygonData* tridata = TriPolygonDataFromLLMesh(buf, (int)sz, &facet_num, &tri_num);
    if (skin_joint!=NULL) {
        *skin_joint = SkinJointDataFromLLMesh(buf, (int)sz);
    }

    freeNull(buf);

    *fnum = facet_num;
    *pnum = tri_num;
    return tridata;
}


/**
tXML*  jbxl::GetLLsdXMLFromLLMesh(uByte* buf, int sz, const char* key)

llmeshファイルのヘッダ部分の keyを参照し，圧縮されたボディデータから該当データを取り出してXML形式に変換する．

@param buf  llmeshファイルのヘッダ部分のバイナリデータ
@param sz   buf のサイズ
@param key  取り出すデータのキー．Ex.) "hight_lod", "medium_lod", "low_lod", "lowest_lod", "physics_convex", "skin", etc...

@return  指定された keyのデータの XML形式．
*/
tXML*  jbxl::GetLLsdXMLFromLLMesh(uByte* buf, int sz, const char* key)
{
    //print_hex(stderr, buf, sz);
    tXML* xml = llsd_bin_get_block_data(buf, sz, key);
    return xml;
/*
    int hdsz  = llsd_bin_get_length(buf, sz);
    tXML* xml = llsd_bin_parse(buf, hdsz);

    int ofst = -1, size = -1;
    if (llsd_xml_contain_key(xml, key)){
        ofst = llsd_xml_get_content_int(xml, key, "offset");
        size = llsd_xml_get_content_int(xml, key, "size");
    }
    del_all_xml(&xml);
    if (ofst<0 || size<=0) return NULL;

    //
    Buffer enc = set_Buffer(buf+ofst+hdsz, size);
    Buffer dec = gz_decode_data(enc);

    hdsz = llsd_bin_get_length(dec.buf, dec.vldsz);
    xml  = llsd_bin_parse(dec.buf, hdsz);

    return xml;
*/
}


/**
@brief llmesh のXML形式データから PositionDomainの Max/Minパラメータを得る．

PositionDomainはオプションなので，存在しない場合はデフォルト値を返す．@n
llmeshデータ中の何れかのFACETに PositionDomainが存在した場合は，他の全てのFACETにも PositionDomainが存在しなければならない．@n
存在しない（又は壊れている）FACETは，そのFACETだけデフォルト値にする．各FACETの値は，そのFACETの map の値だけを使う（F-01）．

@param xml    llmeshデータの入った XML形式の llsdデータ
@param facet  FACETの数．つまり返すベクトルデータの配列の大きさ．
@param max    true: Maxデータを返す．false: Minデータを返す．

@return  Max/Minデータの入ったベクトルの配列．
*/
Vector<float>*  jbxl::GetLLMeshPositionDomainMaxMin(tXML* xml, int facet, bool max)
{
    if (xml==NULL) return NULL;

    // 呼び出し側は free() で解放する．Vector は仮想関数を持つので，確保した領域に placement new で構築する．
    size_t len = sizeof(Vector<float>)*facet;;
    Vector<float>* vect = (Vector<float>*)malloc(len);
    if (vect==NULL) return NULL;
    for (int i=0; i<facet; i++) {   // Default値
        new(&vect[i]) Vector<float>();
        if (max) vect[i].set( 5.0,  5.0,  5.0);
        else     vect[i].set(-5.0, -5.0, -5.0);
    }

    // 各サブメッシュの map の直下の PositionDomain の Max/Min の array の最初の <real>（E-01．以前は
    // get_xml_node_list_bystr(xml, "<map><key>PositionDomain</key><map><key>Max</key><array><real>") でツリー全体から探していた）

    int vnum = 0;
    tList* lptop = _get_llmesh_submesh_list(xml, "PositionDomain", max ? "Max" : "Min", "array", "real");
    tList* lp = lptop;
    while (lp!=NULL) {
        if (lp->altp!=NULL) vnum++;
        lp = lp->next;
    }

    // PositionDomainが存在しない．
    if (vnum == 0) {
        if (lptop!=NULL) del_tList(&lptop);
        return vect;
    }
    else if (vnum < facet - _count_llmesh_nogeometry(xml)) {
        // 一部の面に無い．無い面だけデフォルト値にする（F-01．以前は有る面の値を順に詰めて使ったため，無い面の後の面の値がずれていた）
        // NoGeometry の面（形状の無い正当な面）は数えない
        PRINT_MESG("WARNING: GetLLMeshPositionDomainMaxMin: facet number missmatch! (%d != %d)\n", vnum, facet);
    }

    // リストの要素は面毎に 1つ（_get_llmesh_submesh_list()）．count は面の番号
    int count = 0;
    lp = lptop;
    while (count<facet && lp!=NULL) {
        if (lp->altp!=NULL) {
            tList* lpreal = lp->altp;
            if (lpreal->next==NULL || lpreal->ysis==NULL || lpreal->ysis->next==NULL ||
                lpreal->ysis->ysis==NULL || lpreal->ysis->ysis->next==NULL) {      // 壊れたデータ: この面はデフォルト値のまま（F-01）
                PRINT_MESG("WARNING: GetLLMeshPositionDomainMaxMin: invalid PositionDomain data!\n");
            }
            else {
                // 数値でない値（ロケールに依存しない変換ができない場合を含む），float の範囲外の値は，壊れたデータと同じく
                // この面をデフォルト値のままにする（NaN や 0.0 を正常な値として使わない）
                float xyz[3];
                if (str_to_float_finite((char*)lpreal->next->ldat.key.buf, &xyz[0]) &&
                    str_to_float_finite((char*)lpreal->ysis->next->ldat.key.buf, &xyz[1]) &&
                    str_to_float_finite((char*)lpreal->ysis->ysis->next->ldat.key.buf, &xyz[2])) {
                    vect[count].x = xyz[0];
                    vect[count].y = xyz[1];
                    vect[count].z = xyz[2];
                }
                else {
                    PRINT_MESG("WARNING: GetLLMeshPositionDomainMaxMin: invalid number in PositionDomain data!\n");
                }
            }
        }
        count++;
        lp = lp->next;
    }

    del_tList(&lptop);

    return vect;
}


/**
@brief llmesh のXML形式データから TexCord0Domainの Max/Minパラメータを得る．

TexCoord0Domainは TexCoord0オプションが存在する場合は必須．@n
この辺の取り扱いは複雑なので，オプション扱いにして，TexCoord0Domainが存在しない場合はデフォルト値を返す．@n
各FACETの値は，そのFACETの map の値だけを使う．存在しない，又は壊れている（Max/Min のそれぞれ）FACETは，そのFACETだけデフォルト値にする．@n
他のFACETの値は変えない（F-01．第30回までは，TexCoord0を持つFACETの一部に TexCoord0Domainが無い場合，全てのFACETをデフォルト値にしていた）．

@param xml    llmeshデータの入った XML形式の llsdデータ
@param facet  FACETの数．つまり返すベクトルデータの配列の大きさ．
@param max    true: Maxデータを返す．false: Minデータを返す．

@return  Max/Minデータの入ったUVMapの配列．
*/
UVMap<float>*  jbxl::GetLLMeshTexCoordDomainMaxMin(tXML* xml, int facet, bool max)
{
    if (xml==NULL) return NULL;

    // 呼び出し側は free() で解放する．UVMap は仮想関数を持つので，確保した領域に placement new で構築する．
    size_t len = sizeof(UVMap<float>)*facet;;
    UVMap<float>* uvmp = (UVMap<float>*)malloc(len);
    if (uvmp==NULL) return NULL;
    for (int i=0; i<facet; i++) {   // Default値
        new(&uvmp[i]) UVMap<float>();
        if (max) uvmp[i].set(1.0, 1.0);
        else     uvmp[i].set(0.0, 0.0);
    }

    // 各サブメッシュの map の直下の TexCoord0Domain の Max/Min の array の最初の <real>（E-01．以前は
    // get_xml_node_list_bystr(xml, "<map><key>TexCoord0Domain</key><map><key>Max</key><array><real>") でツリー全体から探していた）

    int tnum = 0;
    tList* lptop = _get_llmesh_submesh_list(xml, "TexCoord0Domain", max ? "Max" : "Min", "array", "real");
    tList* lp = lptop;
    while (lp!=NULL) {
        if (lp->altp!=NULL) tnum++;
        lp = lp->next;
    }

    // TexCoord0Domainが存在しない．
    if (tnum==0) {
        if (lptop!=NULL) del_tList(&lptop);
        return uvmp;
    }

    // TexCoord0 を持つが TexCoord0Domain（Max/Min）の無い面: その面だけデフォルト値にする（F-01．他の面の値は変えない）
    int nodom = 0;
    tList* lptex = _get_llmesh_submesh_list(xml, "TexCoord0", NULL, "binary", NULL);
    tList* lt = lptex;
    lp = lptop;
    while (lt!=NULL && lp!=NULL) {
        if (lt->altp!=NULL && lp->altp==NULL) nodom++;
        lt = lt->next;
        lp = lp->next;
    }
    if (lptex!=NULL) del_tList(&lptex);
    if (nodom>0) {
        PRINT_MESG("WARNING: GetLLMeshTexCoordDomainMaxMin: %d facet(s) have no TexCoord0Domain %s. default values are used for them.\n", nodom, max ? "Max" : "Min");
    }

    // リストの要素は面毎に 1つ（_get_llmesh_submesh_list()）．count は面の番号
    int count = 0;
    lp = lptop;
    while (count<facet && lp!=NULL) {
        if (lp->altp!=NULL) {
            tList* lpreal = lp->altp;
            if (lpreal->next==NULL || lpreal->ysis==NULL || lpreal->ysis->next==NULL) {   // 壊れたデータ: この面はデフォルト値のまま（F-01）
                PRINT_MESG("WARNING: GetLLMeshTexCoordDomainMaxMin: invalid TexCoord0Domain data!\n");
            }
            else {
                // 数値でない値（ロケールに依存しない変換ができない場合を含む）は，壊れたデータと同じくこの面をデフォルト値のままにする
                double du = 0.0, dv = 0.0;
                if (str_to_double_finite((char*)lpreal->next->ldat.key.buf, &du) &&
                    str_to_double_finite((char*)lpreal->ysis->next->ldat.key.buf, &dv)) {
                    if      (du> 1.0e10) du =  1.0;
                    else if (du<-1.0e10) du = -1.0;
                    if      (dv> 1.0e10) dv =  1.0;
                    else if (dv<-1.0e10) dv = -1.0;
                    uvmp[count].u = (float)du;
                    uvmp[count].v = (float)dv;
                }
                else {
                    PRINT_MESG("WARNING: GetLLMeshTexCoordDomainMaxMin: invalid number in TexCoord0Domain data!\n");
                }
            }
        }
        count++;
        lp = lp->next;
    }

    del_tList(&lptop);

    return uvmp;
}


/**
LLMeshデータ中の unsigned short int型のデータを float型に変換する．@n
変換後の値の範囲は min - max の間となる．

@param ptr  変換対象の unsigned short int を指すポインタ．
@param max  float に変換した場合の最大値．
@param min  float に変換した場合の最小値．

@return  変換結果の doubkle型数値．
*/
float  jbxl::LLMeshUint16toFloat(uByte* ptr, float max, float min)
{
    float val = (float)ushort_from_little_endian(ptr);
    float delta = (max - min)/UWORDMAX;

    val = val*delta + min;
    if (fabs(val)<delta) val = 0.0f;

    return val;
}



////////////////////////////////////////////////////////////////////////////////////////////////
// for Terrain Mesh
//

/**
Terrain用の標高データの入った画像データからインデックス化された三角ポリゴンデータ ContourBaseDataを生成する．@n

@param grd      標高データの入った画像データ．
@param shift    平行移動量．
@param left     左の境界を処理するか？
@param right    右の境界を処理するか？
@param top      上方の境界を処理するか？
@param bottom   下方の境界を処理するか？
@param autosea  海底の深さを自動生成するか？

@return  生成したポリゴンデータへのポインタ．
*/
ContourBaseData*  jbxl::ContourBaseDataFromTerrainImage(MSGraph<float> grd, Vector<float> shift, bool left, bool right, bool top, bool bottom, bool autosea)
{
    if (grd.isNull()) return NULL;

    TerrainMesh terrainMesh;
    bool ret = terrainMesh.Image2Coords(grd);
    if (!ret) return NULL;
    terrainMesh.set_boundary(left, right, top, bottom);
    terrainMesh.GenerateMeshData(shift, autosea);

    //
    int inum = (int)terrainMesh.terrainTriIndex.size()*3;   // index の数
    int cnum = (int)terrainMesh.coords.size();              // データ（頂点）の数

    ContourBaseData* facetdata = new ContourBaseData(inum, cnum);
    if (!facetdata->getm()) {
        freeContourBaseData(facetdata);
        terrainMesh.free();
        return NULL;
    }

    for (int i=0; i<inum/3; i++) {
        facetdata->index[i*3 + 0] = terrainMesh.terrainTriIndex[i].v1;
        facetdata->index[i*3 + 1] = terrainMesh.terrainTriIndex[i].v2;
        facetdata->index[i*3 + 2] = terrainMesh.terrainTriIndex[i].v3;
    }

    for (int i=0; i<cnum; i++) {
        facetdata->vertex[i] = terrainMesh.coords[i];
        facetdata->normal[i] = terrainMesh.normals[i];
        facetdata->texcrd[i] = terrainMesh.uvs[i];
    }

    terrainMesh.free();
    return facetdata;
}


/**
Terrainの標高データのファイル(R32) からデータを読み込み，インデックス化された三角ポリゴンデータ ContourBaseDataを生成する．@n

@param r32file  Terrainの標高データの入った R32ファイル名．
@param xsize
@param ysize
@param shift    平行移動量．Unity3Dの仕様対策
@param autosea  海底の深さを自動生成するか？

@return  生成したポリゴンデータへのポインタ．
*/
ContourBaseData*  jbxl::ContourBaseDataFromTerrainR32(char* r32file, int xsize, int ysize, Vector<float> shift, bool autosea)
{
    if (r32file==NULL) return NULL;

    size_t sz = file_size(r32file);
    if ((int)sz!=xsize*ysize*4) {
        PRINT_MESG("JBXL::ContourBaseDataFromTerrainR32: ERROR: file size missmatch %d != %dx%dx4\n", (int)sz, xsize, ysize);
        return NULL;
    }

    DEBUG_MODE PRINT_MESG("JBXL::ContourBaseDataFromTerrainR32: reading terrain r32 file %s\n", r32file);
    FILE* fp = fopen(r32file, "rb");
    if (fp==NULL) return NULL;

    MSGraph<float> grd;
    grd.getm(xsize, ysize);
    if (grd.isNull()) {
        fclose(fp);
        return NULL;
    }

    fread(grd.gp, grd.xs*grd.ys*sizeof(float), 1, fp);
    fclose(fp);

    ContourBaseData* facetdata = ContourBaseDataFromTerrainImage(grd, shift, true, true, true, true, autosea);

    grd.free();

    return facetdata;
}


/**
Terrain用の標高データの入った画像データから三角ポリゴンデータ TriPloyDataを生成する．@n
現在の所，未使用．

@param grd        標高データの入った画像データ．
@param[out] pnum  生成したポリゴンデータ（配列）の数．
@param shift      平行移動量．Unity3Dの仕様対策
@param left       左側の境界を処理するか？
@param right      右側の境界を処理するか？
@param top        上方の境界を処理するか？
@param bottom     下方の境界を処理するか？
@param autosea    海底の深さを自動生成するか？

@return  生成したポリゴンデータの配列へのポインタ．
*/
TriPolygonData*  jbxl::TriPolygonDataFromTerrainImage(MSGraph<float> grd, int* pnum, Vector<float> shift, bool left, bool right, bool top, bool bottom, bool autosea)
{
    if (grd.isNull() || pnum==NULL) return NULL;

    *pnum = 0;

    TerrainMesh terrainMesh;
    bool ret = terrainMesh.Image2Coords(grd);
    if (!ret) return NULL;
    terrainMesh.set_boundary(left, right, top, bottom);
    terrainMesh.GenerateMeshData(shift, autosea);

    int tnum = (int)terrainMesh.terrainTriArray.size();
    TriPolygonData* tridata = newArray<TriPolygonData>(tnum);   // freeTriPolygonData(tridata, tnum) で解放する（delete[]）
    if (tridata==NULL) {
        terrainMesh.free();
        return NULL;
    }

    for (int i=0; i<tnum; i++) {
        tridata[i].init();
        tridata[i].has_normal = true;
        tridata[i].has_texcrd = true;
        tridata[i].polygonNum = terrainMesh.terrainTriArray[i].contourNum;
        tridata[i].vertex[0]  = terrainMesh.terrainTriArray[i].v1;
        tridata[i].vertex[1]  = terrainMesh.terrainTriArray[i].v2;
        tridata[i].vertex[2]  = terrainMesh.terrainTriArray[i].v3;
        tridata[i].normal[0]  = terrainMesh.terrainTriArray[i].n1;
        tridata[i].normal[1]  = terrainMesh.terrainTriArray[i].n2;
        tridata[i].normal[2]  = terrainMesh.terrainTriArray[i].n3;
        tridata[i].texcrd[0]  = terrainMesh.terrainTriArray[i].uv1;
        tridata[i].texcrd[1]  = terrainMesh.terrainTriArray[i].uv2;
        tridata[i].texcrd[2]  = terrainMesh.terrainTriArray[i].uv3;
    }
    *pnum = tnum;

    terrainMesh.free();
    return tridata;
}


/**
Terrainの標高データのファイル(R32) からデータを読み込み，三角ポリゴンデータ TriPloyDataを生成する．@n
現在の所，未使用．

@param r32file    Terrainの標高データの入った R32ファイル名．
@param[out] pnum  生成したポリゴンデータ（配列）の数．
@param xsize
@param ysize
@param shift      平行移動量．Unity3Dの仕様対策
@param autosea    海底の深さを自動生成するか？

@return  生成したポリゴンデータの配列へのポインタ．
*/
TriPolygonData*  jbxl::TriPolygonDataFromTerrainR32(char* r32file, int* pnum, int xsize, int ysize, Vector<float> shift, bool autosea)
{
    if (r32file==NULL || pnum==NULL) return NULL;
    *pnum = 0;

    size_t sz = file_size(r32file);
    if ((int)sz!=xsize*ysize*4) {
        PRINT_MESG("JBXL::TriPolygonDataFromTerrainR32: ERROR: file size missmatch %d != %dx%dx4\n", (int)sz, xsize, ysize);
        return NULL;
    }

    DEBUG_MODE PRINT_MESG("JBXL::TriPolygonDataFromTerrainR32: reading terrain r32 file %s\n", r32file);
    FILE* fp = fopen(r32file, "rb");
    if (fp==NULL) return NULL;

    MSGraph<float> grd;
    grd.getm(xsize, ysize);
    if (grd.isNull()) {
        fclose(fp);
        return NULL;
    }

    fread(grd.gp, grd.xs*grd.ys*sizeof(float), 1, fp);
    fclose(fp);

    TriPolygonData* tridata = TriPolygonDataFromTerrainImage(grd, pnum, shift, true, true, true, true, autosea);

    grd.free();

    return tridata;
}


///////////////////////////////////////////////////////////////////////////////////////////////
//

TriPolygonData*  jbxl::GenerateGrayScaleSculpt(int* pnum)
{
    PrimBaseShape bases;
    PrimMeshParam param;
    bases.GenerateBaseParam(PRIM_TYPE_SPHERE);
    param.GetParamFromBaseShape(bases);
    bases.free();

    PrimMesh primMesh = GeneratePrimMesh(param);
    param.free();

    Quaternion<double> rot;
    rot.setExtEulerXYZ(Vector<double>(PI_DIV2_3, PI_DIV2_3, 0.0));
    primMesh.execRotate(rot);
    primMesh.execScale(0.6, 0.6, 0.6);

    TriPolygonData* tridata = TriPolygonDataFromPrimMesh(primMesh, NULL, pnum);
    primMesh.free();

    return tridata;
}


/**
double  jbxl::GetSculptSurfaceArea(MSGraph<uByte> grd, int type)

Sculpted Prim の画像データから生成される形状（スケール適用前）の表面積を，SL Viewer (LLVolume::sculptGetSurfaceArea()) と
同じ方法で計算する．頂点のサンプリングは TriPolygonDataFromSculptImage() と同じ SculptMesh::Image2Coords() を使う．

@param grd   Sculpted Primのデータの入った画像データ（RGB または RGBA）．
@param type  Sculpted Primのタイプ
@return 表面積．画像が不正，小さすぎる，またはメモリ不足で計算できない場合は -1.0
*/
double  jbxl::GetSculptSurfaceArea(MSGraph<uByte> grd, int type)
{
    if (grd.isNull()) return -1.0;

    double area = -1.0;
    SculptMesh sculptMesh(type);
    try {
        if (sculptMesh.Image2Coords(grd)) area = sculptMesh.GetSurfaceArea();
    }
    catch (const std::bad_alloc&) {
        PRINT_MESG("JBXL::GetSculptSurfaceArea: ERROR: out of memory!!\n");
        area = -1.0;
    }
    sculptMesh.free();
    return area;
}

