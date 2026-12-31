/**
@brief  OpenSimの OAR用ツール

@file   OARTool.cpp
@author Fumi.Iseki 
@date   2026/12/30
*/

#include "OARTool.h"
#include "tar_tool.h"
#include "image_check.h"

#include <new>
#include <memory>
#include <climits>
#include <vector>
#include <set>
#include <string>
#include <stdint.h>
#include <zlib.h>

#ifdef WIN32
    #include "WinDisPatcher.h"      // JunkBox_Win_Lib
#endif

#ifndef WIN32
    #include <fcntl.h>
#endif


using namespace jbxl;


///////////////////////////////////////////////////////////////////////////////////////
// OARTool Class
//

void  OARTool::init(void)
{
    pathOAR = init_Buffer();    // OAR directory
    pathOUT = init_Buffer();    // Output directory
    pathSLD = init_Buffer();    // Solid directory
    pathPTM = init_Buffer();    // Fhantom directory
    pathTRR = init_Buffer();    // Terrain directory
    //pathTEX = init_Buffer();    // Texture directory
    pathAST = init_Buffer();    // Adding assets directory

    regionName = init_Buffer();

    isMegaRegion    = false;    //
    majorVersion    = 0;        // OAR format major version
    minorVersion    = 0;        // OAR format minor version
    xsize           = 256;      //
    ysize           = 256;      //
    waterHeight     = 20.0;     //
    terrainShift.set(0.0, 0.0, 0.0);

    objectsNum      = 0;
    outputErrorNum  = 0;

    settingsFiles   = NULL;     // Files list in settings
    terrainsFiles   = NULL;     // Files list in terrains
    landdataFiles   = NULL;     // Files list in landata 
    assetsFiles     = NULL;     // Files list in assets  
    objectsFiles    = NULL;     // Files list in objects

    tarPrefix       = init_Buffer();                // 最後に ExtractTar() で展開したディレクトリ
    memset(&tarInfo, 0, sizeof(OARTarInfo));        // 今回の tar から書き込んだ OAR データの数

    forUE           = false;    // for UE
    forUnity4       = false;    // for Unity v4.x
    forUnity5       = false;    // for Unity v5.x
    forUnity        = true;     // for Unity

    engine          = JBXL_3D_ENGINE_UNITY;
    dataFormat      = JBXL_3D_FORMAT_DAE;
    textureFormat   = JBXL_TEXTURE_PNG;
    noOffset        = false;
    procJoints      = false;
    lindenTree      = false;
    systemAvatar    = true;     // 外見ノートカードからアバターを出力する（既定）
    terrainNum      = 0;        // 構築した TerrainTool の数
    terrainExpectedNum = 0;     // GetDataInfo() で得た地形の予定数
    terrain         = NULL;     // pointer to TerrainSetteings

    treeTool.init();

    // for BREP
    SetVertexTolerance(1.0e-8f);
    SetAbsVertexTolerance(1.0e-6f);
}


//
void  OARTool::free(void)
{
    treeTool.free();
    clear_terrain();
    clear_path();
    clear_list();
    //
    free_Buffer(&regionName);
    free_Buffer(&tarPrefix);
    memset(&tarInfo, 0, sizeof(OARTarInfo));
}


// 構築した全ての TerrainTool（terrainNum 個）を解放する．予定数（terrainExpectedNum）は変えない．
void  OARTool::clear_terrain(void)
{
    if (terrain!=NULL) {
        for (int i=0; i<terrainNum; i++) {
            terrain[i].free();
            terrain[i].~TerrainTool();      // placement new で構築したので，デストラクタを明示的に呼ぶ
        }
        ::free(terrain);
        terrain = NULL;
    }
    terrainNum = 0;
}


char*  OARTool::get_outpath(void)
{
    return (char*)pathOUT.buf;
}


void   OARTool::set_outpath(char* path)
{
    if (path==NULL) return;

    copy_s2Buffer(path, &pathOUT);

#ifdef WIN32
    if (pathOUT.buf[pathOUT.vldsz-1]!='\\') cat_s2Buffer("\\", &pathOUT);
#else
    if (pathOUT.buf[pathOUT.vldsz-1]!='/')  cat_s2Buffer("/",  &pathOUT);
#endif
}


//
void  OARTool::clear_path(void)
{
    free_Buffer(&pathOAR);
    free_Buffer(&pathOUT);
    free_Buffer(&pathSLD);
    free_Buffer(&pathPTM);
    free_Buffer(&pathTRR);
    //free_Buffer(&pathTEX);
    free_Buffer(&pathAST);
    avatarTool.free();      // アセットディレクトリが変わるので，アバターのデータは次に必要になった時に読み直す
}


//
// OAR のファイルの一覧を解放する．予定数（terrainExpectedNum）は一覧に対応するので 0 にする．
void  OARTool::clear_list(void)
{
    terrainExpectedNum = 0;
    del_tList(&settingsFiles);
    del_tList(&terrainsFiles);
    del_tList(&landdataFiles);
    del_tList(&assetsFiles);
    del_tList(&objectsFiles);
}


// 前回の OAR から GetDataInfo() で得たリージョン情報を init() の値に戻す（同じ OARTool で別の OAR を読む場合）．
// 変換の設定（出力形式，周期，エンジン，地形のシフト等），パス，直前の TAR 展開の記録（tarPrefix，tarInfo）は変えない．
void  OARTool::clear_region_info(void)
{
    free_Buffer(&regionName);
    isMegaRegion = false;
    majorVersion = 0;
    minorVersion = 0;
    xsize        = 256;
    ysize        = 256;
    waterHeight  = 20.0;
    objectsNum   = 0;
}


void  OARTool::setUnity4(bool unity4)
{
    forUnity4 = unity4;
    if (unity4) forUnity = true;
    return;
}


void  OARTool::setUnity5(bool unity5)
{
    forUnity5 = unity5;
    if (unity5) forUnity = true;
    return;
}


void  OARTool::setUnity(bool unity)
{
    forUnity = unity;
    if (!unity) {
        forUnity4 = false;
        forUnity5 = false;
    }
    return;
}


void  OARTool::setUE(bool ue)
{
    forUE = ue;
    return;
}


void  OARTool::SetEngine(int e)
{
    setUnity(false);
    setUE(false);
    //
    engine = e;
    if      (e == JBXL_3D_ENGINE_UNITY)  setUnity(true);
    else if (e == JBXL_3D_ENGINE_UE)     setUE(true);
    return;
}


/**
データ入出力用のパス情報を設定する．

設定されるパス情報は以下の通り．
pathOAR : データ入力用（OAR）のパス
pathSLD : オブジェクト（コライダー）データ出力用のパス
pathPTM : ファントムデータ出力用のパス
pathTRR : 地形データ出力用のパス
pathAST : 追加のアセットデータ用のパス

@param oardir  読み込むOARファイルのトップディレクトリ
@param outdir  データ書き出し用ディレクトリ
@param astdir  アセットデータの追加ディレクトリ（OARに含まれていないアッセットデータ用）
*/
void  OARTool::SetPathInfo(const char* oardir, const char* outdir, const char* astdir)
{
    clear_path();

    // OAR
    if (oardir==NULL) {
        pathOAR = make_Buffer_bystr(OART_DEFAULT_INP_DIR);
    }
    else {
        pathOAR = make_Buffer_bystr(oardir);
    #ifdef WIN32
        if (pathOAR.buf[strlen((char*)pathOAR.buf)-1]!='\\') cat_s2Buffer("\\", &pathOAR);
    #else
        if (pathOAR.buf[strlen((char*)pathOAR.buf)-1]!='/') cat_s2Buffer("/", &pathOAR);
    #endif
    }

    // OUTPUT
    if (outdir!=NULL) {
        pathOUT = make_Buffer_bystr(outdir);
    }
    else {
        // DAE
        if (dataFormat==JBXL_3D_FORMAT_DAE) {
            pathOUT = make_Buffer_bystr(OART_DEFAULT_DAE_DIR);
        }
        // OBJ
        else if (dataFormat==JBXL_3D_FORMAT_OBJ) {
            pathOUT = make_Buffer_bystr(OART_DEFAULT_OBJ_DIR);
        }
        // GLTF
        else if (dataFormat==JBXL_3D_FORMAT_GLTF) {
            pathOUT = make_Buffer_bystr(OART_DEFAULT_GLTF_DIR);
        }
        // GLB
        else if (dataFormat==JBXL_3D_FORMAT_GLB) {
            pathOUT = make_Buffer_bystr(OART_DEFAULT_GLB_DIR);
        }
        // FBX
        else if (dataFormat==JBXL_3D_FORMAT_FBX) {
            pathOUT = make_Buffer_bystr(OART_DEFAULT_FBX_DIR);
        }
        // STL
        else { 
            pathOUT = make_Buffer_bystr(OART_DEFAULT_STL_DIR);
            noOffset = false;
        }
        //
        if (noOffset) {
            if (pathOUT.buf[pathOUT.vldsz-1]=='/' || pathOUT.buf[pathOUT.vldsz-1]=='\\') {
                pathOUT.buf[pathOUT.vldsz-1]='\0';
                pathOUT.vldsz--;
            }
            cat_s2Buffer(OART_DEFAULT_NOFST_DIR, &pathOUT);
        }
    }

#ifdef WIN32
    if (pathOUT.buf[pathOUT.vldsz-1]!='\\')  cat_s2Buffer("\\",  &pathOUT);
#else
    if (pathOUT.buf[pathOUT.vldsz-1]!='/')  cat_s2Buffer("/",  &pathOUT);
#endif
    // Set Path
    //pathTEX = make_Buffer_bystr((char*)pathOUT.buf);
    pathPTM = make_Buffer_bystr((char*)pathOUT.buf);
    pathSLD = make_Buffer_bystr((char*)pathOUT.buf);
    pathTRR = make_Buffer_bystr((char*)pathOUT.buf);
    cat_s2Buffer(OART_DEFAULT_PTM_DIR, &pathPTM);
    cat_s2Buffer(OART_DEFAULT_SLD_DIR, &pathSLD);
    cat_s2Buffer(OART_DEFAULT_TRR_DIR, &pathTRR);

/*
    cat_s2Buffer(OART_DEFAULT_TEX_DIR, &pathTEX);
    if (dataFormat!=JBXL_3D_FORMAT_OBJ || engine!=JBXL_3D_ENGINE_UE) {
        pathPTM = make_Buffer_bystr((char*)pathOUT.buf);
        cat_s2Buffer(OART_DEFAULT_PTM_DIR, &pathPTM);
    }
*/

    // ASSET
    if (astdir==NULL) {
        pathAST = make_Buffer_bystr(OART_DEFAULT_AST_DIR);
    }
    else {
        pathAST = make_Buffer_bystr(astdir);
    }
}


/**
データ入出力用のパス情報を修正する．

修正するものだけ指定する．
*/
void  OARTool::ChangePathInfo(const char* oardir, const char* outdir, const char* astdir)
{
    // OAR
    if (oardir != NULL) {
        free_Buffer(&pathOAR);
        pathOAR = make_Buffer_bystr(oardir);
#ifdef WIN32
        if (pathOAR.buf[strlen((char*)pathOAR.buf) - 1] != '\\') cat_s2Buffer("\\", &pathOAR);
#else
        if (pathOAR.buf[strlen((char*)pathOAR.buf) - 1] != '/') cat_s2Buffer("/", &pathOAR);
#endif
    }
    // OUTPUT
    if (outdir != NULL) {
        free_Buffer(&pathOUT);
        free_Buffer(&pathSLD);
        free_Buffer(&pathPTM);
        free_Buffer(&pathTRR);
        //free_Buffer(&pathTEX);

        pathOUT = make_Buffer_bystr(outdir);
#ifdef WIN32
        if (pathOUT.buf[strlen((char*)pathOUT.buf) - 1] != '\\') cat_s2Buffer("\\", &pathOUT);
#else
        if (pathOUT.buf[strlen((char*)pathOUT.buf) - 1] != '/') cat_s2Buffer("/", &pathOUT);
#endif
        //pathTEX = make_Buffer_bystr((char*)pathOUT.buf);
        pathSLD = make_Buffer_bystr((char*)pathOUT.buf);
        pathPTM = make_Buffer_bystr((char*)pathOUT.buf);
        pathTRR = make_Buffer_bystr((char*)pathOUT.buf);
        //cat_s2Buffer(OART_DEFAULT_TEX_DIR, &pathTEX);
        cat_s2Buffer(OART_DEFAULT_SLD_DIR, &pathSLD);
        cat_s2Buffer(OART_DEFAULT_PTM_DIR, &pathPTM);
        cat_s2Buffer(OART_DEFAULT_TRR_DIR, &pathTRR);
    }
    // ASSET
    if (astdir != NULL) {
        free_Buffer(&pathAST);
        pathAST = make_Buffer_bystr(astdir);
        avatarTool.free();
    }
}


//
// path が既存のディレクトリなら true（シンボリックリンク先のディレクトリを含む）．
//
static bool  output_dir_exist(const char* path)
{
    return file_status(path, TRUE)==JBXL_FILE_STATUS_DIR;     // JunkBox_Lib
}


//
// ディレクトリのパスを比較用に整える（'\' を '/' にし，末尾を 1つの '/' にする）．失敗した場合は buf==NULL．
//
static Buffer  tar_dir_key(const char* path)
{
    Buffer key = init_Buffer();
    if (path==NULL || path[0]=='\0') return key;

    key = make_Buffer_bystr(path);
    if (key.buf==NULL) return key;
    for (int i=0; i<key.vldsz; i++) if (key.buf[i]=='\\') key.buf[i] = '/';
    while (key.vldsz>1 && key.buf[key.vldsz-1]=='/') key.buf[--key.vldsz] = '\0';
    if (cat_s2Buffer("/", &key)<0) free_Buffer(&key);
    return key;
}


//
// パスやエントリ名の比較．Windows では大文字小文字を区別しない．
//
static bool  tar_name_equal(const char* s1, const char* s2, size_t n)
{
#ifdef WIN32
    return _strnicmp(s1, s2, n)==0;
#else
    return strncmp(s1, s2, n)==0;
#endif
}


//
// リージョンサイズ（10進数）を読む．前後の空白は許す．
// 数値でない，数値の後に余分な文字がある，0以下，int の範囲外の場合は false を返す．
//
static bool  parse_region_size(const char* str, int* size)
{
    if (str==NULL || size==NULL) return false;

    while (*str==' ' || *str=='\t' || *str=='\r' || *str=='\n') str++;
    if (*str<'0' || *str>'9') return false;

    errno = 0;
    char* end = NULL;
    long long val = strtoll(str, &end, 10);
    if (errno==ERANGE || end==str) return false;
    while (*end==' ' || *end=='\t' || *end=='\r' || *end=='\n') end++;
    if (*end!='\0') return false;
    if (val<=0 || val>INT_MAX) return false;

    *size = (int)val;
    return true;
}


/**
入力用データ（OAR）の一部を読み込んで，情報を得る．
OARデータでない場合は false を返す．

得られる情報は以下の通り．
regionName   : リージョンの名前
majorVersion : データファイルのメジャーバージョン．
minorVersion : データファイルのマイナーバージョン．
xsize, ysize : リージョンの xyサイズ．通常 xsize, ysize は等しい．
isMegaRegion : メガリージョンかどうか？
objectsNum   : オブジェクト数（Terrainを除く）
terrainExpectedNum : Terrain (terrains ファイル) の数（予定数．構築した数 terrainNum は ReadTerrainData() で決まる）
settingsFiles: Files list in settings
terrainsFiles: Files list in terrains
landdataFiles: Files list in landata    
assetsFiles  : Files list in assets     
objectsFiles : Files list in objects

@return  pathOARの指すパスがOARのデータならば true, そうでないなら falseを返す．

TODO: OAR Format 1.0（複数リージョン）への対応
現在は OAR Format 0.x（単一リージョン）のみ対応．
1.0 への対応には archive.xml のリージョン情報，
regions/ 以下のディレクトリ構造及びリージョン間の相対座標の処理が必要となる．
*/
bool  OARTool::GetDataInfo()
{
    // 以前の OAR の状態は使わない．構築した地形，一覧（と予定数），リージョン情報を解放・初期化してから読む．
    // 大きさやメガリージョンの記述が無い OAR では init() と同じ既定値になる（前回の OAR の値は残らない）
    clear_terrain();
    clear_list();
    clear_region_info();
    PRINT_MESG("OARTool::GetDataInfo: read OAR files from %s\n", pathOAR.buf);

    // 直前に ExtractTar() で展開したディレクトリなら，必要なデータが今回の tar から得られたことを確認する．
    // 展開先は上書きするため，以前に展開したファイルが残っている場合がある．
    bool fromTar = false;
    if (tarPrefix.buf!=NULL && pathOAR.buf!=NULL) {
        Buffer key = tar_dir_key((char*)pathOAR.buf);
        if (key.buf!=NULL && key.vldsz==tarPrefix.vldsz && tar_name_equal((char*)key.buf, (char*)tarPrefix.buf, (size_t)key.vldsz)) fromTar = true;
        free_Buffer(&key);
    }
    if (fromTar && (!tarInfo.archive || tarInfo.settings==0 || tarInfo.terrains==0)) {
        PRINT_MESG("OARTool::GetDataInfo: ERROR: required OAR data is not extracted from the OAR file. (archive.xml: %d, settings: %d, terrains: %d)\n",
                                                                         tarInfo.archive ? 1 : 0, tarInfo.settings, tarInfo.terrains);
        return false;
    }
    //
    // archive.xml
    Buffer arc_path = dup_Buffer(pathOAR);
    cat_s2Buffer("archive.xml", &arc_path);
    tXML* arc_xml = xml_parse_file((char*)arc_path.buf);
    free_Buffer(&arc_path);

    if (arc_xml!=NULL) {
        char* ismega = get_xml_str_content_bystr(arc_xml, "<archive><region_info><is_megaregion>");
        if (ismega!=NULL) if (!strcmp(ismega, "TRUE")) isMegaRegion = true;
        majorVersion = get_xml_int_attr_bystr(arc_xml, "<archive>", "major_version");
        minorVersion = get_xml_int_attr_bystr(arc_xml, "<archive>", "minor_version");
        char* xysize = get_xml_str_content_bystr(arc_xml, "<archive><region_info><size_in_meters>");
        if (xysize!=NULL) {
            char* xstrsz = awk(xysize, ',', 1);
            char* ystrsz = awk(xysize, ',', 2);
            int xs = 0, ys = 0;
            if (parse_region_size(xstrsz, &xs) && parse_region_size(ystrsz, &ys) && (long long)xs*ys<=INT_MAX/(long long)sizeof(float)) {
                xsize = xs;
                ysize = ys;
                // 明示された大きさが地形の生成に対応しない場合（256m の倍数でない）．オブジェクトは変換する．地形は生成時にエラーになる
                if (xs%TRNT_REGION_UNIT!=0 || ys%TRNT_REGION_UNIT!=0) {
                    PRINT_MESG("OARTool::GetDataInfo: WARNING: region size (%d, %d) is not a multiple of %d m. terrain can not be generated.\n", xs, ys, TRNT_REGION_UNIT);
                }
            }
            else {
                PRINT_MESG("OARTool::GetDataInfo: WARNING: invalid region size [%s]. use (%d, %d)\n", xysize, xsize, ysize);
            }
            if (xstrsz!=NULL) ::free(xstrsz);
            if (ystrsz!=NULL) ::free(ystrsz);
        }
        del_all_xml(&arc_xml);
    }
    else {
        PRINT_MESG("OARTool::GetDataInfo: ERROR: not found archive file! [archive.xml at %s]\n", pathOAR.buf);
        return false;
    }

    // Settings Files
    Buffer set_path = dup_Buffer(pathOAR);
    #ifdef WIN32
        cat_s2Buffer("settings\\", &set_path);
    #else
        cat_s2Buffer("settings/", &set_path);
    #endif
    settingsFiles = get_dir_files((char*)set_path.buf);
    free_Buffer(&set_path);
    //
    int snum = 0;
    tList* lp = settingsFiles;
    while (lp!=NULL) {
        if (ex_strncaservscmp((char*)lp->ldat.val.buf, ".xml" , 4)) {
            Buffer name = make_Buffer_bystr(get_file_name((char*)lp->ldat.val.buf));
            del_file_extension_Buffer(&name);
            lp->ldat.key = name;
            if (snum==0) {
                free_Buffer(&regionName);       // 念のため（開始時に clear_region_info() で解放している）
                regionName = dup_Buffer(name);
            }
            lp = lp->next;
            snum++;
        }
        else {
            if (lp==settingsFiles) settingsFiles = lp->next;
            lp = del_tList_node(&lp);
        }
    }
    if (snum==0) {
        DEBUG_MODE PRINT_MESG("OARTool::SetupPathInfo: WARNING: not found settings file! [%ssettings/]\n", pathOAR.buf);
        return false;
    }

    // Terrain R32 Files
    Buffer trn_path = dup_Buffer(pathOAR);
    #ifdef WIN32
        cat_s2Buffer("terrains\\", &trn_path);
    #else
        cat_s2Buffer("terrains/", &trn_path);
    #endif
    terrainsFiles = get_dir_files((char*)trn_path.buf);
    free_Buffer(&trn_path);
    //
    int tnum = 0;
    lp = terrainsFiles;
    while (lp!=NULL) {
        if (ex_strncaservscmp((char*)lp->ldat.val.buf, ".r32" , 4)) {
            Buffer name = make_Buffer_bystr(get_file_name((char*)lp->ldat.val.buf));
            del_file_extension_Buffer(&name);
            lp->ldat.key = name;
            lp = lp->next;
            tnum++;
        }
        else {
            if (lp==terrainsFiles) terrainsFiles = lp->next;
            lp = del_tList_node(&lp);
        }
    }
    if (tnum==0) {
        DEBUG_MODE PRINT_MESG("OARTool::SetupPathInfo: WARNING: not found terrains file! [%sterrains/]\n", pathOAR.buf);
        return false;
    }

    terrainExpectedNum = tnum;  // number of terrains（予定数．構築した数 terrainNum は ReadTerrainData() で決まる）

    // settings と terrains は，名前順の一覧の先頭から順に組にして使う（ReadTerrainData()）．
    // 組になる名前が一致しない場合（以前の展開データが混在している場合など）は警告する．
    if (snum!=tnum) {
        PRINT_MESG("OARTool::GetDataInfo: WARNING: numbers of settings (%d) and terrains (%d) are different.\n", snum, tnum);
    }
    tList* lps = settingsFiles;
    tList* lpt = terrainsFiles;
    while (lps!=NULL && lpt!=NULL) {
        if (lps->ldat.key.buf==NULL || lpt->ldat.key.buf==NULL ||
            !tar_name_equal((char*)lps->ldat.key.buf, (char*)lpt->ldat.key.buf, strlen((char*)lps->ldat.key.buf)+1)) {
            PRINT_MESG("OARTool::GetDataInfo: WARNING: settings [%s] is paired with terrain [%s].\n",
                        lps->ldat.key.buf!=NULL ? (char*)lps->ldat.key.buf : "", lpt->ldat.key.buf!=NULL ? (char*)lpt->ldat.key.buf : "");
        }
        lps = lps->next;
        lpt = lpt->next;
    }

    // Landdata Files
    Buffer lnd_path = dup_Buffer(pathOAR);
    #ifdef WIN32
        cat_s2Buffer("landdata\\", &lnd_path);
    #else
        cat_s2Buffer("landdata/",  &lnd_path);
    #endif
    landdataFiles = get_dir_files((char*)lnd_path.buf);
    free_Buffer(&lnd_path);
    /*
    if (landdataFiles!=NULL) {
        tXML* land_xml = xml_parse_file((char*)landdataFiles->ldat.val.buf);
        if (land_xml!=NULL) {
            char* name = get_xml_str_content_bystr(land_xml, "<LandData><Name>"); // パーセル名
            regionName = make_Buffer_bystr(name);
            del_all_xml(&land_xml);
        }
    }*/

    // Objects Files
    Buffer obj_path = dup_Buffer(pathOAR);
    #ifdef WIN32
        cat_s2Buffer("objects\\", &obj_path);
    #else
        cat_s2Buffer("objects/",  &obj_path);
    #endif
    // 一覧の取得の途中でエラーになった場合は，一部のオブジェクトだけを変換しないように中止する．
    // objects ディレクトリが無い（開けない）場合は，従来どおりオブジェクト無しとする．
    int oret = get_dir_files_rcsv_checked((char*)obj_path.buf, &objectsFiles);
    if (oret!=JBXL_NORMAL && oret!=JBXL_DIR_OPEN_ERROR) {
        PRINT_MESG("OARTool::GetDataInfo: ERROR: failed to read objects directory [%s] (%d)\n", (char*)obj_path.buf, oret);
        free_Buffer(&obj_path);
        return false;
    }
    free_Buffer(&obj_path);

    objectsNum = 0;
    lp = objectsFiles;
    while (lp!=NULL) {
        if (ex_strncaservscmp((char*)lp->ldat.val.buf, ".xml" , 4)) {
            objectsNum++;
            lp = lp->next;
        }
        else {
            if (lp==objectsFiles) objectsFiles = lp->next;
            lp = del_tList_node(&lp);
        }
    }

    // Assets Files
    tList*  extn = add_tList_node_str(NULL, "txt", NULL);   // 除外拡張子
    //
#ifdef WIN32
    // Windowsの場合は : で区切れない．'|' で区切る．
    Buffer* dirs = awk_Buffer_dim(pathAST, '|');
#else
    Buffer* dirs = awk_Buffer_dim(pathAST, ':');
#endif
    if (dirs != NULL) {
        int num = dirs->state;          // 要素の state に配列長が入っている．個々の要素は del_Buffer_dim() で解放する
        for (int i = 0; i < num; i++) {
            if (dirs[i].buf==NULL || dirs[i].buf[0]=='\0') continue;      // 空の項目
#ifdef WIN32
            if (dirs[i].buf[strlen((char*)dirs[i].buf) - 1] != '\\') cat_s2Buffer("\\", &dirs[i]);
#else
            if (dirs[i].buf[strlen((char*)dirs[i].buf) - 1] != '/') cat_s2Buffer("/", &dirs[i]);
#endif
            assetsFiles = add_resource_list((char*)dirs[i].buf, 36, assetsFiles, extn, 2);  // 後優先（上書きモード）
        }
        del_Buffer_dim(&dirs);
    }

    //
    Buffer ast_path = dup_Buffer(pathOAR);
    #ifdef WIN32
        cat_s2Buffer("assets\\", &ast_path);
    #else
        cat_s2Buffer("assets/",  &ast_path);
    #endif
    assetsFiles = add_resource_list((char*)ast_path.buf, 36, assetsFiles, extn, 1);    // 前優先．36 is length of GUID
    free_Buffer(&ast_path);
    del_tList(&extn);

    // 展開先のデータファイルの数が今回の tar より多い（以前の展開データが混ざっている）．
    // tarInfo は今回書き込んだ最終パスの数（同じ名前のエントリの上書きは 1 と数える．ExtractTar()）．
    // ファイル数の比較なので，数が同じなら混在していても検出しない（古いファイルの削除は行わない）．
    if (fromTar && (snum>tarInfo.settings || tnum>tarInfo.terrains || objectsNum>tarInfo.objects)) {
        PRINT_MESG("OARTool::GetDataInfo: WARNING: %s has more data files than the OAR file. old extracted data may be mixed.\n", (char*)pathOAR.buf);
        PRINT_MESG("OARTool::GetDataInfo: WARNING: settings: %d (OAR %d), terrains: %d (OAR %d), objects: %d (OAR %d)\n",
                                        snum, tarInfo.settings, tnum, tarInfo.terrains, objectsNum, tarInfo.objects);
    }

    //
    DEBUG_MODE {
        PRINT_MESG("GetDataInfo: RegionName = %s\n", (char*)regionName.buf);
        PRINT_MESG("GetDataInfo: OAR File Version = %d.%d\n", majorVersion, minorVersion);
        if (isMegaRegion) PRINT_MESG("GetDataInfo: Region is MegaRegion\n");
        PRINT_MESG("GetDataInfo: Region Size = (%d, %d)\n", xsize, ysize);
        print_tList(stderr, settingsFiles);
        print_tList(stderr, terrainsFiles);
        print_tList(stderr, landdataFiles);
        //print_tList(stderr, assetsFiles);
        //print_tList(stderr, objectsFiles);
/*
        PRINT_MESG("*** ASSETS LIST ***\n");
        tList* lst = assetsFiles;
        if (lst!=NULL && lst->ldat.id==TLIST_ANCHOR_NODE) lst = lst->next;
        while (lst!=NULL) {
            PRINT_MESG("KEY:%s  VAL:%s\n", (char*)lst->ldat.key.buf, (char*)lst->ldat.val.buf);
            lst = lst->next;
        }
*/
    }

    return true;
}


void  OARTool::MakeOutputFolder(void)
{
    mkdir((char*)pathOUT.buf, 0700);                                    // OUTPUT Folder

    // Texture, Material and Phantom Folder
    if (dataFormat==JBXL_3D_FORMAT_DAE  || dataFormat==JBXL_3D_FORMAT_OBJ || dataFormat==JBXL_3D_FORMAT_FBX || 
        dataFormat==JBXL_3D_FORMAT_GLTF || dataFormat==JBXL_3D_FORMAT_GLB) {
/*
        if (pathTEX.buf!=NULL) {
            mkdir((char*)pathTEX.buf, 0700);                            // Texture Folder
        }

        mkdir((char*)pathSLD.buf, 0700);                                // Solid Folder
        mkdir((char*)pathPTM.buf, 0700);                                // Phantom Folder
        mkdir((char*)pathTRR.buf, 0700);                                // Terrain Folder
        
        Buffer tex_path = dup_Buffer(pathSLD);
        cat_s2Buffer(OART_DEFAULT_TEX_DIR, &tex_path);
        mkdir((char*)tex_path.buf, 0700);                                // Solid/Texture Folder
        free_Buffer(&tex_path);
        tex_path = dup_Buffer(pathPTM);
        cat_s2Buffer(OART_DEFAULT_TEX_DIR, &tex_path);
        mkdir((char*)tex_path.buf, 0700);                                // Phantom/Texture Folder
        free_Buffer(&tex_path);
        tex_path = dup_Buffer(pathTRR);
        cat_s2Buffer(OART_DEFAULT_TEX_DIR, &tex_path);
        mkdir((char*)tex_path.buf, 0700);                                // Terrain/Texture Folder
        free_Buffer(&tex_path);
*/

        makeFolders((char*)pathSLD.buf, OART_DEFAULT_TEX_DIR);
        makeFolders((char*)pathPTM.buf, OART_DEFAULT_TEX_DIR);
        makeFolders((char*)pathTRR.buf, OART_DEFAULT_TEX_DIR);

        // OBJ
        if (dataFormat==JBXL_3D_FORMAT_OBJ) {
            makeFolders((char*)pathSLD.buf, OART_DEFAULT_MTL_DIR);
            makeFolders((char*)pathPTM.buf, OART_DEFAULT_MTL_DIR);
            makeFolders((char*)pathTRR.buf, OART_DEFAULT_MTL_DIR);
/*
            Buffer mtl = dup_Buffer(pathSLD);
            cat_s2Buffer(OART_DEFAULT_MTL_DIR, &mtl);
            mkdir((char*)mtl.buf, 0700);
            free_Buffer(&mtl);
            mtl = dup_Buffer(pathPTM);
            cat_s2Buffer(OART_DEFAULT_MTL_DIR, &mtl);
            mkdir((char*)mtl.buf, 0700);
            free_Buffer(&mtl);
*/
        }

        // GLTF
        if (dataFormat==JBXL_3D_FORMAT_GLTF) {
            makeFolders((char*)pathSLD.buf, OART_DEFAULT_BIN_DIR);
            makeFolders((char*)pathPTM.buf, OART_DEFAULT_BIN_DIR);
            makeFolders((char*)pathTRR.buf, OART_DEFAULT_BIN_DIR);
/*
            Buffer bin = dup_Buffer(pathSLD);
            cat_s2Buffer(OART_DEFAULT_BIN_DIR, &bin);
            mkdir((char*)bin.buf, 0700);                                // Solid/Binary Folder
            free_Buffer(&bin);
            bin = dup_Buffer(pathPTM);
            cat_s2Buffer(OART_DEFAULT_BIN_DIR, &bin);
            mkdir((char*)bin.buf, 0700);                                // Phantom/Binary Folder
            free_Buffer(&bin);
*/
        }

        /*
        //  Phantom Folder
        if (engine == JBXL_3D_ENGINE_UNITY) {
            if (pathPTM.buf!=NULL) {
                mkdir((char*)pathPTM.buf, 0700);                        // Phantom Folder
            }
            if (dataFormat==JBXL_3D_FORMAT_OBJ) {                       // Phantom/Material Folder
                Buffer mtl = dup_Buffer(pathPTM);
                cat_s2Buffer(OART_DEFAULT_MTL_DIR, &mtl);
                mkdir((char*)mtl.buf, 0700);
                free_Buffer(&mtl);
            }
            if (dataFormat==JBXL_3D_FORMAT_GLTF) {
                Buffer bin = dup_Buffer(pathPTM);                       // Phantom/Binary Folder
                cat_s2Buffer(OART_DEFAULT_BIN_DIR, &bin);
                mkdir((char*)bin.buf, 0700);
                free_Buffer(&bin);
            }
        }
        */
    }
    // STL: 地形の STL を Terrains フォルダに出力する（テクスチャは使わないので，テクスチャ用のフォルダは作らない）．
    // オブジェクトの STL は従来どおり出力先のフォルダ（pathOUT）に出力する．
    else if (dataFormat==JBXL_3D_FORMAT_STL_A || dataFormat==JBXL_3D_FORMAT_STL_B) {
        makeFolders((char*)pathTRR.buf, NULL);
    }

    return;
}


void  OARTool::RmTextureFolder(void)
{
    if (dataFormat==JBXL_3D_FORMAT_GLB) {
        rmFolders((char*)pathSLD.buf, OART_DEFAULT_TEX_DIR);
        rmFolders((char*)pathPTM.buf, OART_DEFAULT_TEX_DIR);
        rmFolders((char*)pathTRR.buf, OART_DEFAULT_TEX_DIR);
    }
}


Buffer  OARTool::ExtractOAR(Buffer oarfile, mode_t mode)
{
    Buffer inpdir = init_Buffer();
    if (oarfile.buf==NULL) return inpdir;
    //
    Buffer enc = read_Buffer_file((char*)oarfile.buf);
    if (enc.vldsz>0) {
        PRINT_MESG("OARTool::ExtractOAR: Extracting OAR file... (%s)\n", (char*)oarfile.buf);
        Buffer dec = gz_decode_data(enc);
        free_Buffer(&enc);
        if (dec.state<0) {
            // gz_decode_data() は解凍に失敗しても，解凍できたところまでのデータを返す
            PRINT_MESG("OARTool::ExtractOAR: ERROR: failed to decode gzip data. (%s)\n", (char*)oarfile.buf);
        }
        else if (dec.vldsz>0) {
            inpdir = dup_Buffer(oarfile);
            del_file_extension_Buffer(&inpdir);
            if (inpdir.buf!=NULL && inpdir.vldsz>0) {
                if (inpdir.buf[inpdir.vldsz-1]!='/') cat_s2Buffer("/", &inpdir);
                int ret = ExtractTar(dec, inpdir, mode);
                if (ret<0) {
                    PRINT_MESG("OARTool::ExtractOAR: ERROR: failed to extract OAR file (%d). (%s)\n", ret, (char*)oarfile.buf);
                    free_Buffer(&inpdir);
                    inpdir = init_Buffer();
                }
                else if (!tarInfo.archive || tarInfo.settings==0 || tarInfo.terrains==0) {
                    // 今回の OAR に必要なデータが無い（展開先に以前のデータが残っていても使わない）
                    PRINT_MESG("OARTool::ExtractOAR: ERROR: required OAR data is not found in %s (archive.xml: %d, settings: %d, terrains: %d)\n",
                                        (char*)oarfile.buf, tarInfo.archive ? 1 : 0, tarInfo.settings, tarInfo.terrains);
                    free_Buffer(&inpdir);
                    inpdir = init_Buffer();
                }
            }
            else {
                free_Buffer(&inpdir);
                inpdir = init_Buffer();
            }
        }
        free_Buffer(&dec);
    }
    else {
        free_Buffer(&enc);
    }
    return inpdir;
}


///////////////////////////////////////////////////////////////////////////////////////
// TAR
//
//   tar の検証と展開は JunkBox_Lib の tar_tool（tar_count_files(), tar_extract_data()）で行う．
//   ここでは，OAR 固有の処理（ファイル名の正規化，進捗表示とキャンセル，今回展開した OAR データの集計）だけを行う．
//   ファイル名に使えない文字を含むリージョン名に対応するため，エントリ名は canonical_filename_Buffer() で正規化する．
//

// tar_extract_data() のコールバックに渡す情報
typedef struct {
    OARTarInfo* info;
    CVCounter*  counter;
    std::set<std::string>* seen;    // 数えた OAR データの最終パス（同じパスへの再度の書き込みを数えない）
    bool        mem_error;          // seen の確保に失敗した（集計が不完全．ExtractTar() はエラーにする）
} OARTarContext;



// 展開したファイルの OAR データの種類
#define  OART_TAR_DATA_NONE       0
#define  OART_TAR_DATA_ARCHIVE    1     // archive.xml
#define  OART_TAR_DATA_SETTINGS   2     // settings/*.xml
#define  OART_TAR_DATA_TERRAINS   3     // terrains/*.r32
#define  OART_TAR_DATA_OBJECTS    4     // objects/ 以下の *.xml

//
// 展開したファイル（展開先からの相対パス）が，GetDataInfo() が読む OAR データならその種類を返す．
//
static int  tar_oar_data_kind(const char* rel)
{
    size_t len = strlen(rel);
    const char* slash = strchr(rel, '/');

    if (slash==NULL) {
        if (len==11 && tar_name_equal(rel, "archive.xml", 11)) return OART_TAR_DATA_ARCHIVE;
        return OART_TAR_DATA_NONE;
    }
    if (len<=4) return OART_TAR_DATA_NONE;
    const char* ext = rel + len - 4;
    bool one_level = (strchr(slash+1, '/')==NULL);

    if (one_level && slash-rel==8 && tar_name_equal(rel, "settings", 8) && !strncasecmp(ext, ".xml", 4)) return OART_TAR_DATA_SETTINGS;
    if (one_level && slash-rel==8 && tar_name_equal(rel, "terrains", 8) && !strncasecmp(ext, ".r32", 4)) return OART_TAR_DATA_TERRAINS;
    if (slash-rel==7 && tar_name_equal(rel, "objects", 7) && !strncasecmp(ext, ".xml", 4)) return OART_TAR_DATA_OBJECTS;
    return OART_TAR_DATA_NONE;
}


//
// OAR データの数を 1 増やす．
//
static void  tar_count_oar_entry(int kind, OARTarInfo* info)
{
    if      (kind==OART_TAR_DATA_ARCHIVE)  info->archive = true;
    else if (kind==OART_TAR_DATA_SETTINGS) { if (info->settings<INT_MAX) info->settings++; }
    else if (kind==OART_TAR_DATA_TERRAINS) { if (info->terrains<INT_MAX) info->terrains++; }
    else if (kind==OART_TAR_DATA_OBJECTS)  { if (info->objects <INT_MAX) info->objects++;  }
}


// tar_extract_data() の filter_name: OAR のエントリ名を従来どおり正規化する（'/' と '\' は区切りとして残す）
static int  tar_oar_filter_name(Buffer* fname, void* ctx)
{
    UNUSED(ctx);
    canonical_filename_Buffer(fname, FALSE);
    return 0;
}


// tar_extract_data() の on_entry: 今回書き込みが成功した OAR データのファイルを，最終パスごとに重複なく数える．
// on_entry は書き込みごとに呼ばれるため，元から同じ名前のエントリ（tar の追記など）が上書きされた場合は同じ rel で複数回呼ばれる．
// rel は tar_tool の衝突の検査と同じ最終パス（'/' 区切り）．Windows では大文字・小文字を区別しない（tar_tool と同じ）．
// OAR データ以外のパスは記録しない．確保に失敗した場合は mem_error を設定し，以後は数えない（例外をコールバックの外に出さない）．
static void  tar_oar_on_entry(const char* rel, int type, size_t size, void* ctx)
{
    UNUSED(size);
    OARTarContext* oc = (OARTarContext*)ctx;
    if (oc==NULL || oc->info==NULL || oc->seen==NULL || rel==NULL) return;
    if (type!=TAR_ENTRY_TYPE_FILE || oc->mem_error) return;

    int kind = tar_oar_data_kind(rel);
    if (kind==OART_TAR_DATA_NONE) return;

    bool added = false;
    try {
        std::string key(rel);
#ifdef WIN32
        for (size_t i=0; i<key.size(); i++) key[i] = (char)toupper((unsigned char)key[i]);
#endif
        added = oc->seen->insert(key).second;
    }
    catch (...) {
        oc->mem_error = true;
        return;
    }
    if (added) tar_count_oar_entry(kind, oc->info);
}


#ifdef OARTOOL_TEST_HOOKS
// 試験用（-DOARTOOL_TEST_HOOKS の場合だけ）：ExtractTar() の集計用コンテナの生成の直後に呼ぶ．
// std::bad_alloc を投げると，コンテナの構築中の確保失敗（MSVC STL の番兵ノードの確保など）を模擬できる．
void (*oartool_test_seen_init_hook)(void) = NULL;
#endif


// tar_extract_data() の on_step: 進捗表示とキャンセル（従来どおり，キャンセルを確認してから進める）
static int  tar_oar_on_step(void* ctx)
{
    OARTarContext* oc = (OARTarContext*)ctx;
    if (oc==NULL || oc->counter==NULL) return 0;
    if (oc->counter->cancel) return 1;
    oc->counter->StepIt();
    return 0;
}


/**
int  OARTool::CountTarFiles(Buffer dec)

tar データ全体の構造を検証し，エントリ（GNU の長い名前と pax 拡張ヘッダを除く）の数を返す．
ExtractTar() の進捗表示の総数として使用できる．tar_count_files()（JunkBox_Lib tar_tool）を呼ぶ．

@param  dec  解凍した tar データ．dec.state が負数（解凍エラー）の場合は JBXL_INCOMPLETE．
@return 0以上: エントリの数．負数: 壊れたデータ，または不正な引数．
*/
int  OARTool::CountTarFiles(Buffer dec)
{
    return tar_count_files(dec);
}


/**
int  OARTool::ExtractTar(Buffer dec, Buffer prefix, mode_t mode)

tar データを prefix の下に展開する．tar_extract_data()（JunkBox_Lib tar_tool）を呼ぶ．
先に全体を検証し，壊れたデータでは何も書き込まない．
ファイル名は従来どおり canonical_filename_Buffer(&fname, FALSE) で正規化する．

展開先の外を指す名前，既存のリンクを経由する名前，未対応の種別（リンク，デバイスなど）のエントリは，
警告を出して飛ばす（エラーにはしない）．ファイルやディレクトリの作成・書き込みに失敗したエントリがあれば，
残りのエントリを展開した後に JBXL_FILE_WRITE_ERROR を返す．
既存の通常ファイルは置き換える（同じディレクトリの一時ファイルに書いてから rename する）．

@param  dec     解凍した tar データ．
@param  prefix  展開先のディレクトリ（無ければ作成する）．
@param  mode    作成するディレクトリのモード．ファイルは mode & 0666 で作成する．
@retval JBXL_NORMAL            正常終了．
@retval JBXL_CANCEL            キャンセルされた．
@retval JBXL_FILE_WRITE_ERROR  作成・書き込みに失敗したエントリがある．
@retval JBXL_MALLOC_ERROR      メモリの確保に失敗した．展開前の初期化（展開先のパス，集計用のコンテナ）での失敗では何も展開しない．
                               展開中の失敗では展開を中止する（途中までのファイルは残る）．展開中の集計の記録の確保に失敗した場合は，
                               展開を終えてから返す．
@retval その他の負数           不正な引数，壊れたデータなど．

成功した場合は，展開先と今回の tar から書き込んだ OAR データの数を記録する（GetDataInfo() で使用する）．
OAR データの数は，書き込みの回数ではなく今回書き込んだ最終パスの数（同じ名前のエントリが複数あっても 1）．
JBXL_MALLOC_ERROR を含めて失敗した場合は，展開先と OAR データの数を記録しない（以前の記録も消える）．
*/
int   OARTool::ExtractTar(Buffer dec, Buffer prefix, mode_t mode)
{
    // 以前の展開の情報は使わない（失敗した場合は空のまま）
    free_Buffer(&tarPrefix);
    memset(&tarInfo, 0, sizeof(OARTarInfo));

    if (prefix.buf==NULL || prefix.vldsz<=0 || prefix.buf[0]=='\0') {
        PRINT_MESG("OARTool::ExtractTar: ERROR: extract directory is not specified\n");
        return JBXL_ARGS_ERROR;
    }
    Buffer pre_path = tar_dir_key((char*)prefix.buf);
    if (pre_path.buf==NULL) {
        PRINT_MESG("OARTool::ExtractTar: ERROR: memory allocation error\n");
        return JBXL_MALLOC_ERROR;
    }

    OARTarInfo info;
    memset(&info, 0, sizeof(OARTarInfo));

    // 今回書き込んだ OAR データの最終パス（OAR データだけを記録する）．
    // 空のコンテナの構築でも確保が起きる実装がある（MSVC STL の番兵ノードなど）ため，生成は try の中で行い，
    // 失敗した場合は何も展開せずに JBXL_MALLOC_ERROR を返す．コンテナは seen が所有し，どの経路でも自動的に解放する．
    std::unique_ptr<std::set<std::string> > seen;
    try {
        seen.reset(new std::set<std::string>());
#ifdef OARTOOL_TEST_HOOKS
        if (oartool_test_seen_init_hook!=NULL) oartool_test_seen_init_hook();
#endif
    }
    catch (const std::bad_alloc&) {
        seen.reset();
        PRINT_MESG("OARTool::ExtractTar: ERROR: memory allocation error\n");
        free_Buffer(&pre_path);
        return JBXL_MALLOC_ERROR;
    }

    OARTarContext ctx;
    ctx.info      = &info;
    ctx.counter   = GetUsableGlobalCounter();
    ctx.seen      = seen.get();         // 所有しない
    ctx.mem_error = false;

    TarExtractOption opt;
    tar_init_extract_option(&opt, mode);
    opt.overwrite   = TRUE;             // OAR の再展開では既存のファイルを置き換える
    opt.make_root   = TRUE;
    opt.filter_name = tar_oar_filter_name;
    opt.on_entry    = tar_oar_on_entry;
    opt.on_step     = tar_oar_on_step;
    opt.ctx         = &ctx;

    int ret = tar_extract_data(dec, (char*)pre_path.buf, &opt);
    if (ret<0) {
        free_Buffer(&pre_path);
        return ret;
    }
    if (ctx.mem_error) {
        // 集計が不完全なので，今回の展開の情報は記録しない
        PRINT_MESG("OARTool::ExtractTar: ERROR: memory allocation error while counting the extracted OAR data\n");
        free_Buffer(&pre_path);
        return JBXL_MALLOC_ERROR;
    }
    if (ctx.counter!=NULL) ctx.counter->PutFill();

    // 成功した場合だけ，今回の展開の情報を記録する（GetDataInfo() で使用する）
    tarPrefix = pre_path;
    tarInfo   = info;
    return JBXL_NORMAL;
}


/**
int  OARTool::ReadTerrainData(void)

GetDataInfo() で得た地形（settings と terrains の組）の TerrainTool を構築して，設定と標高データを読み込む．
呼び出す度に，以前に構築した全ての TerrainTool を解放してから，一覧の全件（予定数 terrainExpectedNum）を構築し直す．
同じ OAR の再変換（出力形式や周期を変えた場合を含む），確保の失敗の後の再試行でも，一覧の全件を処理する．
構築した要素の数を terrainNum とする（clear_terrain()，GenerateTerrainDataFile() などは構築した要素だけを操作する）．
予定数は変えないので，構築した数が 0 になっても次の呼び出しで全件を再処理する．
予定数を構築できなかった場合はエラーを返す．標高データの読み込みの失敗は，
その地形の生成の失敗として GenerateTerrainDataFile() の戻り値に現れる．

@retval JBXL_NORMAL        成功（地形が無い場合を含む）．
@retval JBXL_MALLOC_ERROR  メモリの確保に失敗した（大きさのあふれを含む）．terrainNum は 0．
@retval JBXL_ERROR         予定数の地形を構築できなかった（settings が足りない等）．terrainNum は構築した数．
@retval JBXL_ARGS_ERROR    terrainExpectedNum が負数．terrainNum は 0．
*/
int  OARTool::ReadTerrainData(void)
{
    // 以前に構築した地形（再変換の場合）を全て解放する．以前の配列の解放には，以前に構築した数 terrainNum を使う
    clear_terrain();

    int expected = terrainExpectedNum;      // 予定数（GetDataInfo() で得た数．ここでは変えない）
    if (expected==0) return JBXL_NORMAL;
    if (expected<0) {
        PRINT_MESG("OARTool::ReadTerrainData: ERROR: invalid number of terrains (%d)\n", expected);
        return JBXL_ARGS_ERROR;
    }

    // TerrainTool は仮想関数を持つので，確保した領域に placement new で構築する（代入では vptr が設定されない）．
    // size_t が 32bit の場合も考えて，乗算のあふれを先に検査する．
    if ((size_t)expected>SIZE_MAX/sizeof(TerrainTool)) {
        PRINT_MESG("OARTool::ReadTerrainData: ERROR: too many terrains (%d)\n", expected);
        return JBXL_MALLOC_ERROR;
    }
    size_t bytes = (size_t)expected*sizeof(TerrainTool);
    TerrainTool* tools = (TerrainTool*)malloc(bytes);
    if (tools==NULL) {
        PRINT_MESG("OARTool::ReadTerrainData: ERROR: no more memory! (%d)\n", expected);
        return JBXL_MALLOC_ERROR;
    }
    memset((void*)tools, 0, bytes);
    terrain    = tools;
    terrainNum = 0;         // 構築した要素の数（構築の度に増やす．途中で失敗しても構築した要素だけを解放できる）

    tList* lps = settingsFiles;
    tList* lpt = terrainsFiles;

    if (lps!=NULL) {
        while (terrainNum<expected && lps!=NULL && lpt!=NULL) {
            TerrainTool* tt = new(&terrain[terrainNum]) TerrainTool((char*)lps->ldat.key.buf, xsize, ysize);
            terrainNum++;
            tt->SetEngine(engine);
            tt->SetDataFormat(dataFormat);
            tt->SetTextureFormat(textureFormat);
            tt->SetNoOffset(noOffset);
            tt->ReadSettings((char*)lps->ldat.val.buf);
            tt->ReadHeightData((char*)lpt->ldat.val.buf);
            lps = lps->next;
            lpt = lpt->next;
        }
    }
    else {
        while (terrainNum<expected && lpt!=NULL) {
            TerrainTool* tt = new(&terrain[terrainNum]) TerrainTool((char*)lpt->ldat.key.buf, xsize, ysize);
            terrainNum++;
            tt->SetEngine(engine);
            tt->SetDataFormat(dataFormat);
            tt->SetTextureFormat(textureFormat);
            tt->SetNoOffset(noOffset);
            tt->ReadHeightData((char*)lpt->ldat.val.buf);
            lpt = lpt->next;
        }
    }

    int count = terrainNum;
    if (count>0) {
        waterHeight = terrain[0].water_height();
    }
    else {
        ::free(terrain);
        terrain = NULL;
    }
    if (count<expected) {
        PRINT_MESG("OARTool::ReadTerrainData: ERROR: only %d of %d terrains are read (settings or terrains files are missing?)\n", count, expected);
        return JBXL_ERROR;
    }
    return JBXL_NORMAL;
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// for DAE/OBJ/glTF/STL

int  OARTool::GenerateTerrainDataFile(void)
{
    if (terrain==NULL || terrainNum<=0) return 0;
    PRINT_MESG("GenerateTerrainSolid: converting terrain datafile file (%d)\n", dataFormat);

    // 出力先の Terrains フォルダ（MakeOutputFolder() で作成）が無ければ，地形を出力できない．
    if (!output_dir_exist((char*)pathTRR.buf)) {
        PRINT_MESG("OARTool::GenerateTerrainDataFile: ERROR: terrain output folder is not found. [%s]\n", pathTRR.buf!=NULL ? (char*)pathTRR.buf : "");
        return 0;
    }

    Buffer tex_path = dup_Buffer(pathTRR);
    if (tex_path.buf==NULL || cat_s2Buffer(OART_DEFAULT_TEX_DIR, &tex_path)<0) {
        PRINT_MESG("OARTool::GenerateTerrainDataFile: ERROR: memory allocation error!\n");
        free_Buffer(&tex_path);
        return 0;
    }

    // 戻り値は，テクスチャと全てのサブリージョンのメッシュを生成できた地形の数．
    // テクスチャの生成に失敗した場合は，従来どおり以降の地形を処理しない．
    // STL はテクスチャを使わないので生成しない．
    bool stl = (dataFormat==JBXL_3D_FORMAT_STL_A || dataFormat==JBXL_3D_FORMAT_STL_B);
    int num = 0;
    int cnt = 0;
    while (num<terrainNum) {
        int ret = JBXL_NORMAL;
        if (!stl) ret = terrain[num].GenerateTexture(assetsFiles, (char*)tex_path.buf);
        if (ret>0) {
            // 対応しない大きさ（rnum が 0 になる 256m 未満など）を成功としない．GenerateTerrain() はその場合 0 を返す
            int rnum = terrain[num].x_region_num*terrain[num].y_region_num;
            int gnum = terrain[num].GenerateTerrain((char*)pathTRR.buf, terrainShift);
            if (rnum>0 && gnum==rnum && terrain[num].IsSupportedRegionSize()) cnt++;
            else PRINT_MESG("OARTool::GenerateTerrainDataFile: ERROR: terrain %d: only %d of %d sub region meshes were generated.\n", num, gnum, rnum);
            num++;
#ifdef WIN32
            jbxwl::DisPatcher(); 
#endif
        }
        else {
            PRINT_MESG("OARTool::GenerateTerrainDataFile: ERROR: terrain %d: failed to generate textures (%d). remaining terrains are skipped.\n", num, ret);
            break;
        }
    }
    free_Buffer(&tex_path);
    return cnt;
}


/**
int  OARTool::GenerateObjectFromDataIndex(int startnum, int stopnum, bool useBrep, char* command)

オブジェクトファイルリスト this->objectFiles から指定された Objectデータを生成する．

*/
int  OARTool::GenerateObjectFromDataIndex(int startnum, int stopnum, bool useBrep, char* command)
{
    DEBUG_MODE PRINT_MESG("OARTool::GenerateObjectFromDataIndex: start.\n");

    tList* lp = this->objectsFiles;
    CVCounter* counter = GetUsableGlobalCounter();

    if (stopnum<0) stopnum = objectsNum;
    int num = 0;
    int cnt = 0;
    int err = outputErrorNum;
    while (lp!=NULL) {
        num++;
        if (num>=startnum && num<=stopnum) {
            //
            char* file_path = (char*)lp->ldat.val.buf;
            void* solid = generateSolidData(dataFormat, file_path, num, useBrep, command);
            outputSolidData(dataFormat, get_file_name(file_path), solid);     // 失敗した場合は outputErrorNum を数える
            freeSolidData(dataFormat, solid);
            if (systemAvatar) generateAvatarData(dataFormat, file_path, useBrep, command);    // 非メッシュアバター（--noavatar で無効）
            //
            if (counter!=NULL) {
                if (counter->cancel) break;
                counter->StepIt();
            }
            //
            del_tList(&AlphaChannelList);
            cnt++;
        }
        lp = lp->next;
    }
    if (counter!=NULL && counter->cancel) cnt = -1;
    else if (outputErrorNum>err) {
        // 出力に失敗したファイルの数を除く（アバターのファイルも含むので，0 未満にはしない）
        PRINT_MESG("OARTool::GenerateObjectFromDataIndex: ERROR: failed to output %d file(s).\n", outputErrorNum - err);
        cnt -= outputErrorNum - err;
        if (cnt<0) cnt = 0;
    }

    return cnt;
}


/**
int  OARTool::GenerateObjectFromDataList(int* objlist, int objnum, bool useBrep, char* command)

オブジェクトファイルリスト this->objectFiles から，objlist（要素数 objnum）で指定されたオブジェクトを生成する．

$retval 生成したオブジェクト数
*/
int  OARTool::GenerateObjectFromDataList(int* objlist, int objnum, bool useBrep, char* command)
{
    DEBUG_MODE PRINT_MESG("OARTool::GenerateObjectFromDataList: start.\n");

    if (objnum<=0 || objlist==NULL) return 0;

    tList* lp = this->objectsFiles;
    CVCounter* counter = GetUsableGlobalCounter();

    int num = 0;
    int cnt = 0;
    int err = outputErrorNum;
    while (lp!=NULL) {
        if (num==objlist[cnt]) {
            //
            char* file_path = (char*)lp->ldat.val.buf;
            void* solid = generateSolidData(dataFormat, file_path, num + 1, useBrep, command);
            outputSolidData(dataFormat, file_path, solid);
            freeSolidData(dataFormat, solid);
            if (systemAvatar) generateAvatarData(dataFormat, file_path, useBrep, command);    // 非メッシュアバター（--noavatar で無効）
            //
            if (counter!=NULL) {
                if (counter->cancel) break;
                counter->StepIt();
            }
            //
            del_tList(&AlphaChannelList);
            cnt++;
            if (cnt==objnum) break;
        }
        num++;
        lp = lp->next;
    }
    if (counter!=NULL && counter->cancel) cnt = -1;
    else if (outputErrorNum>err) {
        // 出力に失敗したファイルの数を除く（cnt はループでは objlist の位置なので，最後に引く）
        PRINT_MESG("OARTool::GenerateObjectFromDataList: ERROR: failed to output %d file(s).\n", outputErrorNum - err);
        cnt -= outputErrorNum - err;
        if (cnt<0) cnt = 0;
    }

    return cnt;
}


/**
void  OARTool::GenerateObjectFromDataFile(char* file_path, bool useBrep, char* command)

指定されたファイルから Objectデータ１個を生成する．

*/
void  OARTool::GenerateObjectFromDataFile(char* file_path, bool useBrep, char* command)
{
    DEBUG_MODE PRINT_MESG("OARTool::GenerateObjectFromDataFile: start.\n");
    if (file_path==NULL) return;

    void* solid = generateSolidData(dataFormat, file_path, 1, useBrep, command);
    outputSolidData(dataFormat, get_file_name(file_path), solid);
    freeSolidData(dataFormat, solid);
    if (systemAvatar) generateAvatarData(dataFormat, file_path, useBrep, command);        // 非メッシュアバター（--noavatar で無効）
    del_tList(&AlphaChannelList);

    return;
}


/**
void*  OARTool::generateSolidData(int format, const char* fname, int num, bool useBrep, char* command)

Tree, Grass, Prim(Sculpt, Meshを含む) の XMLデータ(オブジェクト１個分) から指定された形式で SOLIDデータを生成する．

@param format     生成データフォーマット
@param fname      オブジェクト名（xmlファイル名）
@param num        表示用の処理番号．何個目のオブジェクトか指定する．1 から数える．
@param useBrep    頂点の配置にBREPを使用するか？ 使用すると処理時間はかかるが，データサイズが小さくなる．
@param command    JPEG2000（テクスチャ）の内部処理が失敗した場合の外部コマンド．
@retval 生成されたデータへのポインタ．それぞれのデータ型でキャストして使用する．
*/
void*  OARTool::generateSolidData(int format, const char* fname, int num, bool useBrep, char* command)
{
    if (fname==NULL) return NULL;

#ifdef WIN32
    PRINT_MESG("[%d/%d] GenerateSolid: converting %s\n", num, objectsNum, fname);
#else
    PRINT_MESG("[%d/%d] GenerateSolid: converting %s (%'ldkB)\n", num, objectsNum, fname, memory_check());
#endif
    
    // read XML
    int shno = 0;
    PrimBaseShape* shapes;
    //
    std::vector<AvatarNotecardItem> notecards;     // 非メッシュアバター（--noavatar で無効）の外見ノートカードの候補
    avatarRequests.clear();
    tXML* sxml = xml_parse_file(fname);
    if (sxml!=NULL) {
        shapes = CreatePrimBaseShapesFromXML(sxml, assetsFiles, &shno); // Shapeデータ．shnoはデータの数
        if (systemAvatar) notecards = FindNotecardItems(sxml);
        del_all_xml(&sxml);
        if (shapes==NULL || shno<=0) {
            PRINT_MESG("OARTool::GenerateSolid: WARNING: not found shape data in %s (skip)\n", fname);
            return NULL;
        }
    }
    else {
        PRINT_MESG("OARTool::GenerateSolid: WARNING: XML File %s Read Error.(skip)\n", fname);
        return NULL;
    }

    int  collider_flag = OFF;
    bool collider = true;

    //
    ColladaXML*    dae  = NULL;
    OBJData*       obj  = NULL;
    FBXData*       fbx  = NULL;
    GLTFData*      gltf = NULL;
    bool gltf_hierarchy = false;       // setJointsHierarchy() を呼んだか
    bool fbx_hierarchy  = false;
    BrepSolidList* stl  = NULL;

    // DAE
    if (format==JBXL_3D_FORMAT_DAE) {
        dae = new ColladaXML();
        dae->no_offset = noOffset;
        dae->forUnity5 = forUnity5;
        dae->forUnity  = forUnity;
        dae->setBlankTexture(PRIM_OS_BLANK_TEXTURE);
    }
    // OBJ
    else if (format==JBXL_3D_FORMAT_OBJ) {
        obj = new OBJData(); 
        obj->no_offset = noOffset;
        obj->setEngine(engine);
    }
    // GLTF
    else if (format==JBXL_3D_FORMAT_GLTF || format==JBXL_3D_FORMAT_GLB) {
        gltf = new GLTFData();
        gltf->no_offset = noOffset;
        gltf->setEngine(engine);
        gltf->glb_out = false;
        if (format==JBXL_3D_FORMAT_GLB) gltf->glb_out = true;
        gltf->tree_alpha_mask = lindenTree;     // リンデンツリーは MASK で出力する（従来の木と草は BLEND）
    }
    // FBX
    else if (format==JBXL_3D_FORMAT_FBX) {
        fbx = new FBXData();
        fbx->no_offset = noOffset;
        fbx->setEngine(engine);
    }
    // STL
    else if (format==JBXL_3D_FORMAT_STL_A || format==JBXL_3D_FORMAT_STL_B) {
        useBrep = false;
        command = NULL;
        stl = new BrepSolidList();
    }
    else {
        PRINT_MESG("OARTool::GenerateSolid: WARNING: unknown data format (%d)\n", format);
        for (int s=0; s<shno; s++) shapes[s].free();
        ::free(shapes);
        return NULL;
    }

    int  count = 0;
    for (int s=0; s<shno; s++) {    // SHELL
        // Collider は一番最初のオブジェクトの設定を引き継ぐ
        if (collider_flag==OFF) {
            collider_flag = ON;
            if (shapes[s].PCode==PRIM_PCODE_NEWTREE || shapes[s].PCode==PRIM_PCODE_TREE) {      // Tree
                collider = false;
            }
            else if (shapes[s].PCode==PRIM_PCODE_GRASS){                                        // Grass
                collider = false;
            }
            else if (shapes[s].ObjFlags.buf!=NULL && strstr((const char*)shapes[s].ObjFlags.buf, OART_FLAGS_PHANTOM)!=NULL) {   // Phantom Object
                collider = false;
            }
        }
        // Texture Path
        Buffer tex_path;
        if (collider) tex_path = dup_Buffer(pathSLD);
        else          tex_path = dup_Buffer(pathPTM);
        cat_s2Buffer(OART_DEFAULT_TEX_DIR, &tex_path);

        // Tree
        if (shapes[s].PCode==PRIM_PCODE_NEWTREE || shapes[s].PCode==PRIM_PCODE_TREE) {
            //
            //shapes[s].affineTrans.addShift(-xsize/2.0f + terrainShift.x, -ysize/2.0f + terrainShift.y, -waterHeight + terrainShift.z);
            shapes[s].affineTrans.addShift(terrainShift);
            shapes[s].affineTrans.computeMatrix();
            MeshObjectData* mesh = NULL;
            if (lindenTree) mesh = treeTool.GenerateLindenTree(shapes[s]);    // ビューアーと同じ形状の木（--ltree）
            else            mesh = treeTool.GenerateTree(shapes[s], 0);
            //
            if (mesh!=NULL) {
                if (isRequiredTexture(format)) {    // STLの場合は不必要
                    MeshFacetNode* facet = mesh->facet;
                    char* image_type = GetTextureExtension();
                    while (facet!=NULL) {
                        if (facet->material_param.enable) {
                            ConvertTexture(facet->material_param.getTextureName(), NULL, image_type, (char*)tex_path.buf, command);
                            facet->material_param.setFullName(image_type);
                        }
                        facet = facet->next;
                    }
                }

                // DAE
                if (format==JBXL_3D_FORMAT_DAE) {
                    dae->phantom_out = true;
                    dae->addShell(mesh, false);
                }
                // OBJ
                else if (format==JBXL_3D_FORMAT_OBJ) {
                    obj->phantom_out = true;
                    obj->addShell(mesh, false);
                }
                // GLTF
                else if (format==JBXL_3D_FORMAT_GLTF || format==JBXL_3D_FORMAT_GLB) {
                    gltf->phantom_out = true;
                    gltf->addShell(mesh, false);
                }
                // FBX
                else if (format==JBXL_3D_FORMAT_FBX) {
                    fbx->phantom_out = true;
                    fbx->addShell(mesh, false);
                }
                // STL
                else if (format==JBXL_3D_FORMAT_STL_A || format==JBXL_3D_FORMAT_STL_B) {
                    stl->addShell(mesh);
                }
                //
                freeMeshObjectData(mesh);
                count++;
            }
        }

        //
        // Grass
        else if (shapes[s].PCode==PRIM_PCODE_GRASS){ 
            //
            //shapes[s].affineTrans.addShift(-xsize/2.0f, -ysize/2.0f, -waterHeight);
            //shapes[s].affineTrans.addShift(terrainShift.x, terrainShift.y, terrainShift.z);
            shapes[s].affineTrans.computeMatrix();
            MeshObjectData* mesh = treeTool.GenerateGrass(shapes[s], terrain);  // 1個の Terrainのみサポート．範囲チェックあり
            if (mesh!=NULL && mesh->affineTrans!=NULL) {
                mesh->affineTrans->addShift(terrainShift);
                mesh->affineTrans->computeMatrix();
            }
            //
            if (mesh!=NULL) {
                if (isRequiredTexture(format)) {    // STLの場合は不必要
                    MeshFacetNode* facet = mesh->facet;
                    char* image_type = GetTextureExtension();
                    while (facet!=NULL) {
                        if (facet->material_param.enable) {
                            ConvertTexture(facet->material_param.getTextureName(), NULL, image_type, (char*)tex_path.buf, command);
                            facet->material_param.setFullName(image_type);
                        }
                        facet = facet->next;
                    }
                }

                // DAE
                if (format==JBXL_3D_FORMAT_DAE) {
                    dae->phantom_out = true;
                    dae->addShell(mesh, false);
                }
                // OBJ
                else if (format==JBXL_3D_FORMAT_OBJ) {
                    obj->phantom_out = true;
                    obj->addShell(mesh, false);
                }
                // GLTF
                else if (format==JBXL_3D_FORMAT_GLTF || format==JBXL_3D_FORMAT_GLB) {
                    gltf->phantom_out = true;
                    gltf->addShell(mesh, false);
                }
                // FBX
                else if (format==JBXL_3D_FORMAT_FBX) {
                    fbx->phantom_out = true;
                    fbx->addShell(mesh, false);
                }
                // STL
                else if (format==JBXL_3D_FORMAT_STL_A || format==JBXL_3D_FORMAT_STL_B) {
                    stl->addShell(mesh);
                }
                //
                freeMeshObjectData(mesh);
                count++;
            }
        }

        //
        // Prim (Sculpt, Meshを含む)
        else if (shapes[s].PCode==PRIM_PCODE_PRIM) { 
            //
            SkinJointData*   skin_joint = NULL;
            SkinJointData**  ptr_skin_joint = &skin_joint;
            if (!procJoints) ptr_skin_joint = NULL;

            //shapes[s].affineTrans.addShift(-xsize/2.0f + terrainShift.x, -ysize/2.0f + terrainShift.y, -waterHeight + terrainShift.z);
            shapes[s].affineTrans.addShift(terrainShift);
            shapes[s].affineTrans.computeMatrix();
            MeshObjectData* mesh = MeshObjectDataFromPrimShape(shapes[s], assetsFiles, useBrep, ptr_skin_joint);
            //
            if (mesh!=NULL) {
                if (isRequiredTexture(format)) {    // STLの場合は不必要
                    MeshFacetNode* facet = mesh->facet;
                    char* image_type = GetTextureExtension();
                    while (facet!=NULL) {
                        if (facet->material_param.enable) {
                            // MeshObjectDataFromPrimShape へ移動
                            //facet->material_param.setAlphaChannel(CheckAlphaChannel(facet->material_param.getTextureName()));
                            //if (facet->material_param.isSetAlpha()) facet->material_param.setTransparent(MTRL_DEFAULT_ALPHA);
                            //if (unity3D) {
                            //  char* paramstr = GetBase64ParamsString(facet->material_param, 'O');    // O: Object
                            //  if (paramsstr!=NULL) {
                            //      facet->material_param.setParamString(paramstr);
                            //      ::free(paramstr);
                            //  }
                            //}
                            int ret = ConvertTexture(facet->material_param.getTextureName(), NULL, image_type, (char*)tex_path.buf, command);
                            if (ret<=0 && ret!=OART_TEXCNVT_WRITE_ERR) {
                                // 代替テクスチャ
                                facet->material_param.setTextureName(OART_TEXCNVT_ALT_TEXTURE);
                                ret = ConvertTexture(facet->material_param.getTextureName(), NULL, image_type, (char*)tex_path.buf, command);
                                if (ret==OART_TEXCNVT_NORMAL) {
                                    PRINT_MESG("OARTool::generateSolidData: tetxure was changed to %s\n", facet->material_param.getTextureName());
                                }
                            }
                            ConvertTexture(facet->material_param.getBumpMapName(), NULL, image_type, (char*)tex_path.buf, command); // バンプマッピング
                            //
                            facet->material_param.setFullName(image_type);
                        }
                        facet = facet->next;
                    }
                }

                tXML* joints_template = NULL;
                // DAE
                if (format==JBXL_3D_FORMAT_DAE) {
                    if (collider) dae->phantom_out = false;
                    if (this->procJoints) {
                        char* path = get_resource_path(OART_JOINT_TEMPLATE_FILE, assetsFiles);
                        if (path!=NULL) joints_template = xml_parse_file(path);     // not free
                        else PRINT_MESG("OARTool::generateSolidData: WARNING: Joints template xml file is not found!\n");
                    }
                    dae->addShell(mesh, collider, skin_joint, joints_template);
                    joints_template = NULL;         // joints_template の所有権は dae に移る．出力用のデータに組み込まれるか，dae 内で解放される
                }
                // OBJ
                else if (format==JBXL_3D_FORMAT_OBJ) {
                    if (collider) obj->phantom_out = false;
                    obj->addShell(mesh, collider);
                }
                // GLTF or GLB
                else if (format==JBXL_3D_FORMAT_GLTF || format==JBXL_3D_FORMAT_GLB) {
                    if (collider) gltf->phantom_out = false;
                    if (this->procJoints) {
                        char* path = get_resource_path(OART_JOINT_TEMPLATE_FILE, assetsFiles);
                        if (path!=NULL) joints_template = xml_parse_file(path);     // not free
                        else PRINT_MESG("OARTool::generateSolidData: WARNING: Joints template xml file is not found!\n");
                    }
                    if (joints_template!=NULL && !gltf_hierarchy) {     // 正規のジョイントの階層 (間引く前のテンプレートの木)
                        tList* hl = getJointsHierarchyFromXMLTemplate(joints_template);
                        gltf->setJointsHierarchy(hl);
                        del_tList(&hl);
                        gltf_hierarchy = true;
                    }
                    tList* jl = selectJointsFromXMLTemplate(skin_joint, joints_template);
                    gltf->addShell(mesh, collider, skin_joint, jl);
                }
                // FBX
                else if (format==JBXL_3D_FORMAT_FBX) {
                    if (collider) fbx->phantom_out = false;
                    if (this->procJoints) {
                        char* path = get_resource_path(OART_JOINT_TEMPLATE_FILE, assetsFiles);
                        if (path!=NULL) joints_template = xml_parse_file(path);     // not free
                        else PRINT_MESG("OARTool::generateSolidData: WARNING: Joints template xml file is not found!\n");
                    }
                    if (joints_template!=NULL && !fbx_hierarchy) {      // 正規のジョイントの階層 (間引く前のテンプレートの木)
                        tList* hl = getJointsHierarchyFromXMLTemplate(joints_template);
                        fbx->setJointsHierarchy(hl);
                        del_tList(&hl);
                        fbx_hierarchy = true;
                    }
                    tTree* jl = selectJointsFromXMLTemplate(skin_joint, joints_template);
                    fbx->addShell(mesh, collider, skin_joint, jl);
                }
                // STL
                else if (format==JBXL_3D_FORMAT_STL_A || format==JBXL_3D_FORMAT_STL_B) {
                    stl->addShell(mesh);
                }
                //
                freeMeshObjectData(mesh);
                if (joints_template!=NULL) del_all_xml(&joints_template);
                count++;
            }
            if (skin_joint!=NULL) {
                skin_joint->free();
                delete skin_joint;      // new SkinJointData() in SkinJointDataFromLLMesh()
                skin_joint = NULL;
            }
        }
        free_Buffer(&tex_path);
    }

    //
    // 非メッシュアバター（既定で有効．--noavatar で無効）．外見ノートカードを持つプリムを記録する．アバターはこのオブジェクトとは
    // 別の Solid のオブジェクトとして generateAvatarData() で出力する（元のオブジェクトの出力先やコライダーに影響させないため）．
    for (size_t nc=0; nc<notecards.size(); nc++) {
        int container = -1;
        for (int s=0; s<shno; s++) {
            if (shapes[s].ObjectUUID.buf!=NULL && !strcasecmp((const char*)shapes[s].ObjectUUID.buf, notecards[nc].part.c_str())) {
                container = s;
                break;
            }
        }
        // ノートカードを持つプリム．上のループで地形のシフト（terrainShift）が加えられている
        if (container<0 || shapes[container].PCode!=PRIM_PCODE_PRIM) continue;

        AvatarRequest req;
        Buffer nc_path = dup_Buffer(pathOAR);
#ifdef WIN32
        cat_s2Buffer("assets\\", &nc_path);
#else
        cat_s2Buffer("assets/", &nc_path);
#endif
        cat_s2Buffer(notecards[nc].asset.c_str(), &nc_path);      // UUID であることは FindNotecardItems() で確認済み
        cat_s2Buffer("_notecard.txt", &nc_path);
        req.notecard = (const char*)nc_path.buf;
        free_Buffer(&nc_path);
        req.asset           = notecards[nc].asset;
        req.place.pos       = shapes[container].affineTrans.getShift();
        req.place.scale     = shapes[container].affineTrans.getScale();
        req.place.rot       = shapes[container].affineTrans.getRotation();
        req.place.rotFinite = shapes[container].RotationFinite;
        req.place.name      = (shapes[container].ObjectName.buf!=NULL) ? (const char*)shapes[container].ObjectName.buf : "";
        avatarRequests.push_back(req);
    }

    for (int s=0; s<shno; s++) shapes[s].free();
    ::free(shapes);

    // Object の終了処理
    if (count>0) {
        // DAE
        if (format==JBXL_3D_FORMAT_DAE) {
            if (count==1 && forUnity4) dae->addCenterObject();      // for Unity4.x
            dae->closeSolid();
            return (void*)dae;
        }
        //  OBJ
        else if (format==JBXL_3D_FORMAT_OBJ) {
            Vector<double> offset = obj->execAffineTrans();         // no_offset==true の場合，原点縮退
            if (obj->affineTrans==NULL) obj->affineTrans = new AffineTrans<double>();
            obj->affineTrans->setShift(offset);
            obj->affineTrans->computeMatrix();
            obj->closeSolid();
            return (void*)obj;
        }
        //  GLTF or GLB
        else if (format==JBXL_3D_FORMAT_GLTF || format==JBXL_3D_FORMAT_GLB) {
            gltf->closeSolid();
            return (void*)gltf;
        }
        //  FBX
        else if (format==JBXL_3D_FORMAT_FBX) {
            Vector<double> offset = fbx->execAffineTrans();         // no_offset==true の場合，原点縮退
            if (fbx->affineTrans==NULL) fbx->affineTrans = new AffineTrans<double>();
            fbx->affineTrans->setShift(offset);
            fbx->closeSolid();
            return (void*)fbx;
        }
        // STL
        else if (format==JBXL_3D_FORMAT_STL_A || format==JBXL_3D_FORMAT_STL_B) {
            stl->closeSolid();
            return (void*)stl;
        }
    }

    // 出力する形状が無い場合（全ての形状の生成に失敗した場合など）は，確保したデータを解放する
    if (dae!=NULL)  freeColladaXML(dae);
    if (obj!=NULL)  freeOBJData(obj);
    if (gltf!=NULL) freeGLTFData(gltf);
    if (fbx!=NULL)  freeFBXData(fbx);
    if (stl!=NULL)  freeBrepSolidList(stl);
    return NULL;
}


/**
bool  OARTool::outputSolidData(int format, const char* fname, void* solid)

それぞれの形式の SOLIDデータからファイルを出力する．
全ての形式 (DAE，OBJ，glTF，GLB，FBX，STL) で outputFile() の戻り値を調べ，出力に失敗した場合は outputErrorNum を 1増やして false を返す．
OBJ と MTL，glTF と BIN のように複数のファイルを出力する形式でも，1つの出力として 1 だけ数える．
出力するデータが無い (solid が NULL，又は形状が無いので outputFile() が出力しなかった) 場合は失敗ではない．
出力先は 大域変数 pathOUT, pathPTM で指定されたディレクトリ．

@param format   出力用データフォーマット
@param fname    出力ファイル名
@param solid    出力データ
@param affine   アフィン変換 (solid->affineTrans)

@retval true   出力した（または出力するデータが無い）
@retval false  出力に失敗した
*/
bool  OARTool::outputSolidData(int format, const char* fname, void* solid)
{
    DEBUG_MODE {
        PRINT_MESG("OARTool::outputSolidData: start.\n");
        if (solid==NULL) PRINT_MESG("OARTool::outputSolidData: solid data is NULL. return.\n");
    }
    if (solid==NULL || fname==NULL) return true;
    //
    bool ret = true;
    fname = get_file_name(fname);
    Buffer out_fname = make_Buffer_str(fname);
    Buffer out_path  = init_Buffer();

    //
    // fnameの拡張子は自動的に変換される
    // DAE
    if (format==JBXL_3D_FORMAT_DAE) {
        ColladaXML* dae = (ColladaXML*)solid;
        //
        if (noOffset && dae->affineTrans!=NULL) setDegenerateFname(&out_fname, engine, dae->affineTrans->getShift(), OART_LOCATION_MAGIC_STR);
        if (dae->phantom_out) out_path = dup_Buffer(pathPTM);
        else                  out_path = dup_Buffer(pathSLD);
        //
        ret = dae->outputFile((char*)out_fname.buf, (char*)out_path.buf, XML_SPACE_FORMAT);
    }

    // OBJ
    else if (format==JBXL_3D_FORMAT_OBJ) {
        OBJData* obj = (OBJData*)solid;

        if (noOffset && obj->affineTrans!=NULL) setDegenerateFname(&out_fname, engine, obj->affineTrans->getShift(), OART_LOCATION_MAGIC_STR);
        if (obj->phantom_out) out_path = dup_Buffer(pathPTM);
        else                  out_path = dup_Buffer(pathSLD);
        //
        /**/
        if (obj->engine==JBXL_3D_ENGINE_UE) {
            if (obj->phantom_out) ins_s2Buffer(OART_UE_PHANTOM_PREFIX,  &out_fname);
            else                  ins_s2Buffer(OART_UE_COLLIDER_PREFIX, &out_fname);
            //obj->outputFile((char*)out_fname.buf, (char*)pathOUT.buf, NULL, OART_DEFAULT_TEX_DIR, OART_DEFAULT_MTL_DIR);
        }
        else {
            //obj->outputFile((char*)out_fname.buf, (char*)pathOUT.buf, OART_DEFAULT_PTM_DIR, OART_DEFAULT_TEX_DIR, OART_DEFAULT_MTL_DIR);
        }
        /**/
        ret = obj->outputFile((char*)out_fname.buf, (char*)out_path.buf, OART_DEFAULT_TEX_DIR, OART_DEFAULT_MTL_DIR);
    }

    // GLTF or GLB
    else if (format==JBXL_3D_FORMAT_GLTF || format==JBXL_3D_FORMAT_GLB) {
        GLTFData* gltf = (GLTFData*)solid;
        //
        if (noOffset) setDegenerateFname(&out_fname, engine, gltf->center, OART_LOCATION_MAGIC_STR);
        if (gltf->phantom_out) out_path = dup_Buffer(pathPTM);
        else                   out_path = dup_Buffer(pathSLD);
        //
        /**/
        if (gltf->engine==JBXL_3D_ENGINE_UE) {
            if (gltf->phantom_out) ins_s2Buffer(OART_UE_PHANTOM_PREFIX,  &out_fname);
            else                   ins_s2Buffer(OART_UE_COLLIDER_PREFIX, &out_fname);
            //gltf->outputFile((char*)out_fname.buf, (char*)pathOUT.buf, NULL, OART_DEFAULT_TEX_DIR, OART_DEFAULT_BIN_DIR);
        }
        else {
            //gltf->outputFile((char*)out_fname.buf, (char*)pathOUT.buf, OART_DEFAULT_PTM_DIR, OART_DEFAULT_TEX_DIR, OART_DEFAULT_BIN_DIR);
        }
        /**/
        ret = gltf->outputFile((char*)out_fname.buf, (char*)out_path.buf, OART_DEFAULT_TEX_DIR, OART_DEFAULT_BIN_DIR);
    }

    // FBX
    else if (format==JBXL_3D_FORMAT_FBX) {
        FBXData* fbx = (FBXData*)solid;
        //
        if (noOffset && fbx->affineTrans!=NULL) setDegenerateFname(&out_fname, engine, fbx->affineTrans->getShift(), OART_LOCATION_MAGIC_STR);
        if (fbx->phantom_out) out_path = dup_Buffer(pathPTM);
        else                  out_path = dup_Buffer(pathSLD);
        //
        /**/
        if (fbx->engine==JBXL_3D_ENGINE_UE) {
            if (fbx->phantom_out) ins_s2Buffer(OART_UE_PHANTOM_PREFIX,  &out_fname);
            else                  ins_s2Buffer(OART_UE_COLLIDER_PREFIX, &out_fname);
            //fbx->outputFile((char*)out_fname.buf, (char*)pathOUT.buf, NULL, OART_DEFAULT_TEX_DIR, OART_DEFAULT_BIN_DIR);
        }
        else {
            //fbx->outputFile((char*)out_fname.buf, (char*)pathOUT.buf, OART_DEFAULT_PTM_DIR, OART_DEFAULT_TEX_DIR, OART_DEFAULT_BIN_DIR);
        }
        /**/
        ret = fbx->outputFile((char*)out_fname.buf, (char*)out_path.buf, OART_DEFAULT_TEX_DIR, OART_DEFAULT_BIN_DIR);   // 他の形式と同じく Phantoms/Solids に出力する
    }

    // STL
    else if (format==JBXL_3D_FORMAT_STL_A || format==JBXL_3D_FORMAT_STL_B) {
        BrepSolidList* stl = (BrepSolidList*)solid;
        bool ascii = true;
        if (format==JBXL_3D_FORMAT_STL_B) ascii = false;
        out_path = dup_Buffer(pathOUT);
        ret = stl->outputFile((char*)out_fname.buf, (char*)out_path.buf, ascii);
    }

    if (!ret) outputErrorNum++;
    free_Buffer(&out_path);
    free_Buffer(&out_fname);
    return ret;
}


void  OARTool::freeSolidData(int format, void* solid)
{
    if (solid==NULL) return;

    // DAE
    if (format==JBXL_3D_FORMAT_DAE) {
        ColladaXML* dae = (ColladaXML*)solid;
        freeColladaXML(dae);
    }
    // OBJ
    else if (format==JBXL_3D_FORMAT_OBJ) {
        OBJData* obj = (OBJData*)solid;
        freeOBJData(obj);
    }
    // GLTF
    else if (format==JBXL_3D_FORMAT_GLTF || format==JBXL_3D_FORMAT_GLB) {
        GLTFData* gltf = (GLTFData*)solid;
        freeGLTFData(gltf);
    }
    // FBX
    else if (format==JBXL_3D_FORMAT_FBX) {
        FBXData* fbx = (FBXData*)solid;
        freeFBXData(fbx);
    }
    // STL
    else if (format==JBXL_3D_FORMAT_STL_A || format==JBXL_3D_FORMAT_STL_B) {
        BrepSolidList* stl = (BrepSolidList*)solid;
        freeBrepSolidList(stl);
    }
    return;
}


/**
int  OARTool::generateAvatarData(int format, const char* fname, bool useBrep, char* command)

非メッシュアバター（既定で有効．--noavatar で無効）を出力する．generateSolidData() が記録した外見ノートカード（avatarRequests）ごとに，
アバター 1体（体と装着物）を元のオブジェクトとは別のファイルとして，Solid のオブジェクト（Solids．UE の場合は UCP_ 付き）として出力する．
元のプリムが Phantom でもアバターは Solid とする（既存の Solid のオブジェクトと同じくコライダー付き）．元のオブジェクトの出力（ファイル，出力先）は変更しない．

出力ファイル名は「元のオブジェクトのファイル名（拡張子無し）_avatar_<ノートカードのアセットの UUID>」．
同じオブジェクトの別のプリムに同じアセットのノートカードがある場合は，2つ目以降に _2, _3, ... を付ける．

@param format     生成データフォーマット
@param fname      元のオブジェクトのファイル名（xmlファイル名）
@param useBrep    頂点の配置にBREPを使用するか
@param command    JPEG2000（テクスチャ）の内部処理が失敗した場合の外部コマンド．
@return 出力したアバターの数
*/
int  OARTool::generateAvatarData(int format, const char* fname, bool useBrep, char* command)
{
    if (avatarRequests.empty() || fname==NULL) {
        avatarRequests.clear();
        return 0;
    }

    std::string base_name = get_file_name(fname);
    if (base_name.size()>4 && !strcasecmp(base_name.c_str() + base_name.size() - 4, ".xml")) base_name.erase(base_name.size() - 4);

    int  outnum = 0;
    std::map<std::string, int> asset_count;
    for (size_t r=0; r<avatarRequests.size(); r++) {
        const AvatarRequest& req = avatarRequests[r];
        int dup_num = ++asset_count[req.asset];

        AvatarAppearance appearance;
        std::string why;
        if (!appearance.readNotecard(req.notecard.c_str(), &why)) {
            // 通常のノートカードは無言でスキップする
            if (why=="not a Linden text version 2 notecard" || why=="the notecard is not an LLSD document" || why=="no visualparams" ||
                why=="notecard has embedded items" || why=="file not found or read error") {
                DEBUG_MODE PRINT_MESG("OARTool::generateAvatarData: notecard %s is not an appearance notecard (%s)\n", req.asset.c_str(), why.c_str());
            }
            else {
                PRINT_MESG("OARTool::generateAvatarData: WARNING: invalid appearance notecard %s: %s (skip)\n", req.asset.c_str(), why.c_str());
            }
            continue;
        }
        if (!avatarTool.loadBase((const char*)pathAST.buf)) break;

        std::vector<AvatarMeshData> meshes = avatarTool.GenerateAvatar(appearance, req.place, assetsFiles, useBrep);
        if (meshes.empty()) continue;

        //
        ColladaXML*    dae  = NULL;
        OBJData*       obj  = NULL;
        FBXData*       fbx  = NULL;
        GLTFData*      gltf = NULL;
        BrepSolidList* stl  = NULL;
        char* com = command;
        bool  brep = useBrep;
        if (format==JBXL_3D_FORMAT_DAE) {
            dae = new ColladaXML();
            dae->no_offset = noOffset;
            dae->forUnity5 = forUnity5;
            dae->forUnity  = forUnity;
            dae->setBlankTexture(PRIM_OS_BLANK_TEXTURE);
        }
        else if (format==JBXL_3D_FORMAT_OBJ) {
            obj = new OBJData();
            obj->no_offset = noOffset;
            obj->setEngine(engine);
        }
        else if (format==JBXL_3D_FORMAT_GLTF || format==JBXL_3D_FORMAT_GLB) {
            gltf = new GLTFData();
            gltf->no_offset = noOffset;
            gltf->setEngine(engine);
            gltf->glb_out = (format==JBXL_3D_FORMAT_GLB);
        }
        else if (format==JBXL_3D_FORMAT_FBX) {
            fbx = new FBXData();
            fbx->no_offset = noOffset;
            fbx->setEngine(engine);
        }
        else if (format==JBXL_3D_FORMAT_STL_A || format==JBXL_3D_FORMAT_STL_B) {
            brep = false;
            com  = NULL;
            stl  = new BrepSolidList();
        }
        (void)brep;
        if (dae==NULL && obj==NULL && gltf==NULL && fbx==NULL && stl==NULL) {
            for (size_t m=0; m<meshes.size(); m++) freeMeshObjectData(meshes[m].data);
            break;
        }

        // アバターは Solid のオブジェクトなので，テクスチャは Solids に置く
        Buffer tex_path = dup_Buffer(pathSLD);
        cat_s2Buffer(OART_DEFAULT_TEX_DIR, &tex_path);
        int count = 0;
        for (size_t m=0; m<meshes.size(); m++) {
            MeshObjectData* mesh = meshes[m].data;
            if (isRequiredTexture(format)) {    // STLの場合は不必要
                MeshFacetNode* facet = mesh->facet;
                char* image_type = GetTextureExtension();
                while (facet!=NULL) {
                    if (facet->material_param.enable) {
                        int ret = 0;
                        if (meshes[m].bake) {
                            // ベイクテクスチャは <UUID>_bake の名前で変換する（通常のテクスチャの変換結果と混ざらないようにする）
                            std::string tex = facet->material_param.getTextureName();
                            ret = ConvertTexture(tex.c_str(), OART_AVATAR_BAKE_SUFFIX, image_type, (char*)tex_path.buf, com, true);
                            if (ret==OART_TEXCNVT_NORMAL) {
                                tex = tex + "_" + OART_AVATAR_BAKE_SUFFIX;
                                facet->material_param.setTextureName(tex.c_str());
                            }
                            else {
                                ret = 0;        // 代替テクスチャにする．アルファの判定も代替テクスチャに合わせる
                                facet->material_param.texture.setAlphaChannel(hasValidAlphaChannel(OART_TEXCNVT_ALT_TEXTURE, assetsFiles));
                            }
                        }
                        else {
                            ret = ConvertTexture(facet->material_param.getTextureName(), NULL, image_type, (char*)tex_path.buf, com);
                            if (ret==OART_TEXCNVT_WRITE_ERR) ret = 1;     // 通常のオブジェクトと同じく，書き込みエラーは代替テクスチャにしない
                        }
                        if (ret<=0) {
                            facet->material_param.setTextureName(OART_TEXCNVT_ALT_TEXTURE);    // 代替テクスチャ
                            ConvertTexture(facet->material_param.getTextureName(), NULL, image_type, (char*)tex_path.buf, com);
                        }
                        ConvertTexture(facet->material_param.getBumpMapName(), NULL, image_type, (char*)tex_path.buf, com);
                        facet->material_param.setFullName(image_type);
                    }
                    facet = facet->next;
                }
            }
            if      (dae !=NULL) dae->addShell(mesh, true);         // collider（Solid）
            else if (obj !=NULL) obj->addShell(mesh, true);
            else if (gltf!=NULL) gltf->addShell(mesh, true);
            else if (fbx !=NULL) fbx->addShell(mesh, true);
            else if (stl !=NULL) stl->addShell(mesh);
            freeMeshObjectData(mesh);
            count++;
        }
        free_Buffer(&tex_path);

        // 終了処理（generateSolidData() と同じ）．Solid（phantom_out=false）として出力する
        void* solid = NULL;
        if (dae!=NULL) {
            dae->phantom_out = false;
            if (count==1 && forUnity4) dae->addCenterObject();      // for Unity4.x
            dae->closeSolid();
            solid = (void*)dae;
        }
        else if (obj!=NULL) {
            obj->phantom_out = false;
            Vector<double> offset = obj->execAffineTrans();         // no_offset==true の場合，原点縮退
            if (obj->affineTrans==NULL) obj->affineTrans = new AffineTrans<double>();
            obj->affineTrans->setShift(offset);
            obj->affineTrans->computeMatrix();
            obj->closeSolid();
            solid = (void*)obj;
        }
        else if (gltf!=NULL) {
            gltf->phantom_out = false;
            gltf->closeSolid();
            solid = (void*)gltf;
        }
        else if (fbx!=NULL) {
            fbx->phantom_out = false;
            Vector<double> offset = fbx->execAffineTrans();         // no_offset==true の場合，原点縮退
            if (fbx->affineTrans==NULL) fbx->affineTrans = new AffineTrans<double>();
            fbx->affineTrans->setShift(offset);
            fbx->closeSolid();
            solid = (void*)fbx;
        }
        else if (stl!=NULL) {
            stl->closeSolid();
            solid = (void*)stl;
        }
        if (count==0) {
            freeSolidData(format, solid);
            continue;
        }

        std::string out_name = base_name + "_avatar_" + req.asset;
        if (dup_num>1) {
            char numstr[16];
            snprintf(numstr, sizeof(numstr), "_%d", dup_num);
            out_name += numstr;
        }
        out_name += ".xml";                 // 拡張子は outputSolidData() で変換される
        PRINT_MESG("OARTool::generateAvatarData: output avatar %s\n", out_name.c_str());
        bool ok = outputSolidData(format, out_name.c_str(), solid);      // 失敗した場合は outputErrorNum を数える
        freeSolidData(format, solid);
        if (ok) outnum++;
    }

    avatarRequests.clear();
    return outnum;
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// 

/**
PrimBaseShape  OARTool::getAbstractObject(const char* fname)

ルートプリムの情報を得る．
*/
PrimBaseShape  OARTool::getAbstractObject(const char* fname)
{
    PrimBaseShape rparam;
    rparam.init();
    if (fname==NULL) return rparam;

    tXML* xml = xml_parse_file(fname);
    if (xml==NULL) return rparam;

    tList* lp = get_xml_node_list_bystr(xml, "<SceneObjectPart><Shape>");
    if (lp!=NULL) {
        int count = count_tList(lp);
        if (count!=0) rparam.GetBaseParamFromXML(lp->altp, NULL);
        del_tList(&lp);
    }
    del_xml(&xml);

    return rparam;
}


//
// 外部コマンドの引数（"%s" として引用符で囲まれる）として安全な文字列か？
// 引用符を閉じる文字や，引用符の中でもシェルが解釈する文字を含む場合は false
//
static bool  is_safe_command_arg(const char* str)
{
    if (str==NULL) return false;
#ifdef WIN32
    const char* unsafe = "\"\r\n";
#else
    const char* unsafe = "\"`$\\\r\n";
#endif
    return strpbrk(str, unsafe)==NULL;
}


//
// 画像キャッシュ（変換後のテクスチャ）の検査
//   ベイクテクスチャの変換結果（キャッシュ）として使えるファイルか．0バイトや途中までのファイル，壊れたファイルを正常としない．
//   PNG: 独自の構造の検査と libpng による読み込み（JunkBox_Lib の check_png_data()．gLib/image_check.c）．
//   TGA: ヘッダ（画像の種類とビット数の組み合わせ，大きさ）と画素データ（非圧縮の大きさ，RLE の全てのパケット）を確認する
//        （JunkBox_Lib の check_tga_data()）．
//
#define  OART_TEXFILE_MAX_SIZE  ((size_t)256*1024*1024)     ///< 検査する画像ファイルの最大サイズ
// 画像の幅・高さ，PNG の解凍後の大きさ，libpng の確保の上限は GeneralTool.h（OART_TEXFILE_MAX_DIM 等．setOARPNGLimit()）


// ファイル全体を読む（max バイトより大きい場合，通常のファイルでない場合は失敗）．JunkBox_Lib の read_file_limit()
static bool  read_texture_file(const char* path, std::vector<unsigned char>& data, size_t max)
{
    data.clear();
    size_t size = 0;
    unsigned char* buf = read_file_limit(path, max, &size, NULL);
    if (buf==NULL) return false;
    bool ok = true;
    try {
        data.assign(buf, buf + size);
    }
    catch (...) {
        data.clear();
        ok = false;
    }
    ::free(buf);
    return ok;
}


// PNG の検証の制限値（GeneralTool.cpp の setOARPNGLimit()．PNG の読み込みと同じ値）
static void  texture_png_limit(PNGCheckLimit* lim)
{
    setOARPNGLimit(lim);
}


/*
PNG を検査する．独自の構造の検査の後，libpng で最後まで読む（JunkBox_Lib の check_png_data()）．
*/
static bool  is_valid_png_data(const std::vector<unsigned char>& d)
{
    if (d.empty()) return false;
    PNGCheckLimit lim;
    texture_png_limit(&lim);
    return check_png_data(&d[0], d.size(), &lim)==TRUE;
}


/*
TGA の構造を検査する（JunkBox_Lib の check_tga_data()）．
*/
static bool  is_valid_tga_data(const std::vector<unsigned char>& d)
{
    if (d.empty()) return false;
    return check_tga_data(&d[0], d.size())==TRUE;
}


/*
変換後の画像ファイル（format の PNG/TGA）が正しいか．ファイル全体（OART_TEXFILE_MAX_SIZE 以下）を読んで構造を検査する．
*/
static bool  is_valid_texture_file(const char* path, int format)
{
    std::vector<unsigned char> data;
    if (!read_texture_file(path, data, OART_TEXFILE_MAX_SIZE)) return false;
    if (format==JBXL_TEXTURE_TGA) return is_valid_tga_data(data);
    return is_valid_png_data(data);
}


// 1バイト以上読める通常のファイルか（通常のテクスチャのキャッシュの検査．C-04, D-03）．JunkBox_Lib の is_nonempty_regular_file()
// 0バイトのファイル，読めないファイル，通常のファイルでないものは false（キャッシュとして使わない）．
static bool  is_nonempty_readable_file(const char* path)
{
    return is_nonempty_regular_file(path)==TRUE;
}


// パスの状態（D-03）．JunkBox_Lib の file_exist() は fopen() の成否なので，パスの存在の確認には file_status() を使う．
#define  OART_PATH_NONE     0       // 存在しない（ENOENT, ENOTDIR）
#define  OART_PATH_FILE     1       // 通常のファイル
#define  OART_PATH_OTHER    2       // ディレクトリ等の通常のファイルでないもの（リンク先の無いシンボリックリンクを含む）
#define  OART_PATH_ERROR   -1       // 調べられない（権限が無い等）

static int  texture_path_state(const char* path)
{
    if (path==NULL) return OART_PATH_ERROR;
    int st = file_status(path, TRUE);
    if (st==JBXL_FILE_STATUS_NONE) return OART_PATH_NONE;
    if (st==JBXL_FILE_STATUS_REG)  return OART_PATH_FILE;
    if (st==JBXL_FILE_STATUS_DIR || st==JBXL_FILE_STATUS_LINK || st==JBXL_FILE_STATUS_OTHER) return OART_PATH_OTHER;
    return OART_PATH_ERROR;
}


// ファイルを削除する（D-03）．JunkBox_Lib の remove_file_if_exist()．削除した場合と，存在しない（ENOENT）場合だけ true．
// 権限が無い，ディレクトリ，共有違反（Windows では EACCES）等の失敗は false（errno は unlink() の値）．
static bool  remove_texture_file(const char* path)
{
    return remove_file_if_exist(path)==TRUE;
}


/**
int  OARTool::ConvertTexture(const char* texture, const char* add_name, const char* ext_name, const char* dist, const char* comformat, bool bake)

@param texture    コンバート元データのUUID．
@param add_name   コンバート先ファイル名の追加文字列．
@param ext_name   コンバート先ファイル名の拡張子． "." 付き
@param dist       コンバート先のパス．
@param comformat  内部処理が失敗した場合の外部処理コマンド．NULL の場合はデフォルトを使用する．
@param bake       アバターのベイクテクスチャ．5成分の JPEG 2000（RGBA + モーフマスク）の先頭の 4成分を RGBA として変換する．
                  通常のテクスチャと同じファイルにならないように，add_name を指定すること．
*/
int  OARTool::ConvertTexture(const char* texture, const char* add_name, const char* ext_name, const char* dist, const char* comformat, bool bake)
{
    if (texture==NULL) return OART_TEXCNVT_UNKNOWN;

    Buffer outpath;
    if (dist==NULL) {
        outpath = make_Buffer_bystr((char*)pathSLD.buf);
    }
    else {
        outpath = make_Buffer_bystr(dist);
    }

    int ret = OART_TEXCNVT_UNKNOWN;
    bool converted = false;
    bool external  = false;             // 外部コマンドで変換した

    cat_s2Buffer(texture, &outpath);
    /**/
    if (add_name!=NULL) {
        cat_s2Buffer("_", &outpath);
        cat_s2Buffer(add_name, &outpath);
    }
    /**/
    if (ext_name!=NULL) {
        if (ext_name[0]!='.') cat_s2Buffer(".", &outpath);
        cat_s2Buffer(ext_name, &outpath);
    }
    // outpath はファイル操作にも使用するので，エスケープしない．
    // 外部コマンドでは "%s" として引用符で囲まれるので，空白や ; はそのままで良い（is_safe_command_arg() 参照）．

    // 画像キャッシュの検査．
    // ベイクテクスチャ: 存在するだけでは正常な変換結果としない（構造を検査し，不正なファイルは削除して変換し直す）．
    // 通常のテクスチャ: 0バイトのファイルと読めないファイルだけを不正とする（従来の正常なキャッシュの扱いは変えない）．
    // 通常のファイルでないもの（ディレクトリ，リンク先の無いシンボリックリンク等）も削除を試みる．
    // 削除できない場合と，パスを調べられない場合（stat() が ENOENT, ENOTDIR 以外で失敗）は，変換の失敗とする．
    bool use_cache = false;             // 検査に合格したキャッシュを使う（削除した後に stat() し直して判定しない）
    int pstate = texture_path_state((char*)outpath.buf);
    if (pstate==OART_PATH_FILE) {
        bool invalid = bake ? !is_valid_texture_file((char*)outpath.buf, textureFormat) : !is_nonempty_readable_file((char*)outpath.buf);
        use_cache = !invalid;
        if (invalid) {
            if (bake) PRINT_MESG("OARTool::ConvertTexture: WARNING: invalid baked texture file %s is removed.\n", (char*)outpath.buf);
            else      PRINT_MESG("OARTool::ConvertTexture: WARNING: empty or unreadable texture file %s is removed.\n", (char*)outpath.buf);
            if (!remove_texture_file((char*)outpath.buf)) {
                PRINT_MESG("OARTool::ConvertTexture: ERROR: failed to remove the invalid texture file %s (%s).\n", (char*)outpath.buf, strerror(errno));
                free_Buffer(&outpath);
                return OART_TEXCNVT_CNVT_ERR;
            }
        }
    }
    else if (pstate==OART_PATH_OTHER) {
        // 通常のファイルでない（ディレクトリ，リンク先の無いシンボリックリンク等）．削除できれば変換し直す
        PRINT_MESG("OARTool::ConvertTexture: WARNING: %s is not a regular file. it will be removed.\n", (char*)outpath.buf);
        if (!remove_texture_file((char*)outpath.buf)) {
            PRINT_MESG("OARTool::ConvertTexture: ERROR: failed to remove %s (%s).\n", (char*)outpath.buf, strerror(errno));
            free_Buffer(&outpath);
            return OART_TEXCNVT_CNVT_ERR;
        }
    }
    else if (pstate==OART_PATH_ERROR) {
        PRINT_MESG("OARTool::ConvertTexture: ERROR: cannot check the texture file %s (%s).\n", (char*)outpath.buf, strerror(errno));
        free_Buffer(&outpath);
        return OART_TEXCNVT_CNVT_ERR;
    }

    // 変換結果は同じディレクトリの一時ファイル（<名前>.tmp.<拡張子>）に出力し，検査してから outpath に名前を変える
    // （コピー・内部変換・外部コマンドの途中までの出力や不正な出力を outpath に残さない．ベイクテクスチャは D-03，通常のテクスチャは E-04）．
    // 一時ファイルは拡張子を残す（外部コマンドは出力ファイルの拡張子で形式を決める）．
    // 一時ファイルの作成・削除・名前の変更の失敗の結果．ベイクテクスチャは従来通り WRITE_ERR．
    // 通常のテクスチャは CNVT_ERR とする（呼び出し側は WRITE_ERR では代替テクスチャにしない．e4c6adb では通常のテクスチャの変換が
    // WRITE_ERR で終わることは無かったので（内部変換の書き込みエラーは外部コマンドで変換し直す），呼び出し側の扱いを変えないため．E-04）
    const int fserr = bake ? OART_TEXCNVT_WRITE_ERR : OART_TEXCNVT_CNVT_ERR;
    Buffer workpath = dup_Buffer(outpath);
    if (ext_name!=NULL) {
        int elen = (int)strlen(ext_name) + (ext_name[0]=='.' ? 0 : 1);
        if (workpath.buf!=NULL && workpath.vldsz>=elen) {
            Buffer ext = make_Buffer_bystr((char*)workpath.buf + workpath.vldsz - elen);
            workpath.buf[workpath.vldsz - elen] = '\0';
            workpath.vldsz -= elen;
            cat_s2Buffer(".tmp", &workpath);
            cat_Buffer(&ext, &workpath);
            free_Buffer(&ext);
        }
    }
    else cat_s2Buffer(".tmp", &workpath);
    if (workpath.buf==NULL) {
        free_Buffer(&outpath);
        return fserr;
    }
    char* wpath = (char*)workpath.buf;      // 変換の出力先（一時ファイル）

    // 下記 if文をコメントアウトすると上書き可（ただし凄く遅い）
    if (use_cache) {                    // 正常なキャッシュ（不正なものは上で削除した）
        ret = OART_TEXCNVT_NORMAL;
    }
    else {
        if (texture_path_state(wpath)!=OART_PATH_NONE && !remove_texture_file(wpath)) {     // 以前の一時ファイル（削除できなければ変換しない）
            PRINT_MESG("OARTool::ConvertTexture: ERROR: failed to remove the temporary file %s (%s).\n", wpath, strerror(errno));
            free_Buffer(&workpath);
            free_Buffer(&outpath);
            return fserr;
        }
        //
        char* path = get_resource_path((char*)texture, assetsFiles);
        char* extn = get_file_extension(path);
        int filesz = file_size(path);

        if (filesz>0 && extn!=NULL) {
            char* check_ext = (char*)ext_name;
            if (check_ext[0]=='.') check_ext = (char*)ext_name + 1;

            // 同じ形式のファイル -> コピー
            if (!strcasecmp(extn, check_ext)) {
                int flsz = file_size(path);
                int cpsz = copy_file(path, wpath);
                if (flsz==cpsz) {
                    DEBUG_MODE PRINT_MESG("OARTool::ConvertTexture: copy from %s to %s\n", path, (char*)outpath.buf);
                    ret = OART_TEXCNVT_NORMAL;
                }
                else {
                    DEBUG_MODE PRINT_MESG("OARTool::ConvertTexture: ERROR: copy from %s to %s failed!\n", path, (char*)outpath.buf);
                    ret = OART_TEXCNVT_COPY_ERR;
                }
            }
            // JPEG2000
            else if (extn[0]=='j' || extn[0]=='J') {
                JPEG2KImage jpg = readJPEG2KFile(path);
                // Repair 効果は無いかも
                if (jpg.state!=0) {
                    PRINT_MESG("OARTool::ConvertTexture: failure to read %s. attempt to repair the file.\n", path);
                    Buffer repair_file = make_Buffer_bystr(texture);
                    cat_s2Buffer(OART_JP2_REPAIR_EXTN, &repair_file);
                    //
                    int err = repairJPEG2KFile(path, (char*)repair_file.buf);
                    if (err==JBXL_NORMAL) {
                        jpg.free();
                        jpg = readJPEG2KFile((char*)repair_file.buf);
                        unlink((char*)repair_file.buf);
                        ret = OART_TEXCNVT_NORMAL;
                    }
                    else {
                        DEBUG_MODE PRINT_MESG("OARTool::ConvertTexture: ERROR: failure to repair the file.\n", err);
                        ret = OART_TEXCNVT_DSTRY_ERR;
                    }
                    free_Buffer(&repair_file);
                }
                //
                if (jpg.state==0) {
                    MSGraph<uByte> vp = JPEG2KImage2MSGraph<uByte>(jpg);
                    DEBUG_MODE PRINT_MESG("OARTool::ConvertTexture: texture = %s [size = (%4d,%4d,%2d), mode = %d]\n", texture, jpg.ws, jpg.hs, jpg.col, jpg.cmode);
                    //
                    // アバターのベイクテクスチャの 5成分（RGBA + モーフマスク）は PNG/TGA にできないので，先頭の4成分（RGBA）だけを使う．
                    // MSGraph の成分は面ごとに連続しているので，zs を減らすだけで良い．ベイクテクスチャ以外と 6成分以上は従来通り．
                    if (bake && vp.zs==5) {
                        vp.zs = 4;
                        vp.color = GRAPH_COLOR_RGBA;
                    }
                    bool bake_reject = false;
                    if (bake && vp.zs>5) {
                        // 6成分以上のベイクテクスチャは解釈できないので変換しない（外部コマンドも使わない）
                        PRINT_MESG("OARTool::ConvertTexture: WARNING: baked texture %s has %d components. it is not converted.\n", texture, vp.zs);
                        bake_reject = true;
                        converted = true;           // 外部コマンドで変換し直さない
                        ret = OART_TEXCNVT_INVD_ERR;
                    }
                    if (bake_reject) {
                        // 何もしない
                    }
                    else if (vp.zs>0) {
                        if (textureFormat==JBXL_TEXTURE_TGA) {
                            //TGAImage tga = MSGraph2TGAImage(vp, true);
                            TGAImage tga = MSGraph2TGAImage(vp, false);
                            int err = writeTGAFile(wpath, &tga);
                            if (!err) {
                                converted = true;
                                ret = OART_TEXCNVT_NORMAL;
                            }
                            else  {
                                DEBUG_MODE PRINT_MESG("OARTool::ConvertTexture: ERROR: writeTGAFile error (%d) [%s].\n", err, (char*)outpath.buf);
                                ret = OART_TEXCNVT_WRITE_ERR;
                            }
                            tga.free();
                        }
                        else {
                            PNGImage png = MSGraph2PNGImage(vp);
                            int err = writePNGFile(wpath, &png);
                            if (!err) {
                                converted = true;
                                ret = OART_TEXCNVT_NORMAL;
                            }
                            else {
                                PRINT_MESG("OARTool::ConvertTexture: ERROR: writePNGFile error (%d) [%s].\n", err, (char*)outpath.buf);
                                ret = OART_TEXCNVT_WRITE_ERR;
                            }
                            png.free();
                        }
                    }
                    else {
                        DEBUG_MODE PRINT_MESG("OARTool::ConvertTexture: ERROR: color num of %s is %d [%s].\n", texture, vp.zs, (char*)outpath.buf);
                        ret = OART_TEXCNVT_INVD_ERR;
                    }
                    vp.free();
                    jpg.free();
                }
                else {
                    if (jpg.state==JBXL_GRAPH_IVDDATA_ERROR) {
                        DEBUG_MODE PRINT_MESG("OARTool::ConvertTexture: ERROR: texture %s is invalid [%s].\n", texture, (char*)outpath.buf);
                        ret = OART_TEXCNVT_INVD_ERR;
                    }
                    else {
                        DEBUG_MODE PRINT_MESG("OARTool::ConvertTexture: ERROR: texture %s convert error (%d) [%s].\n", texture, jpg.state, (char*)outpath.buf);
                        ret = OART_TEXCNVT_CNVT_ERR;
                    }
                }
                //
                // Retry convert using external command
                if (!converted && (!is_safe_command_arg(path) || !is_safe_command_arg(wpath))) {
                    PRINT_MESG("OARTool::ConvertTexture: ERROR: file name includes unsafe character. external command is not executed. [%s]\n", path);
                    ret = OART_TEXCNVT_CNVT_ERR;
                }
                // 内部変換が途中まで書いた出力（一時ファイル）を消す．消せない場合は，外部コマンドの出力と区別できないので変換の失敗とする（E-04）
                else if (!converted && texture_path_state(wpath)!=OART_PATH_NONE && !remove_texture_file(wpath)) {
                    PRINT_MESG("OARTool::ConvertTexture: ERROR: failed to remove the incomplete file %s (%s). external command is not executed.\n", wpath, strerror(errno));
                    ret = fserr;
                }
                else if (!converted) {
                    PRINT_MESG("OARTool::ConvertTexture: RETRY: convert %s to %s\n", path, (char*)outpath.buf);
                    external = true;
                    //
                    char command[LMESG];
                    memset(command, 0, LMESG);
                    if (comformat!=NULL) {
                        snprintf(command, LMESG-1, comformat, path, wpath);
                    }
                    else {
                        snprintf(command, LMESG-1, OART_JP2_DECOMP_COM, path, wpath);
                    }
                    //
                    int err = 0;
                    #ifdef WIN32
                        DEBUG_MODE PRINT_MESG("OARTool::ConvertTexture: convert command: %s\n", command);
                        STARTUPINFOA sinfo;             // コマンドの実行
                        PROCESS_INFORMATION pinfo;
                        memset(&sinfo, 0, sizeof(STARTUPINFO));
                        sinfo.cb = sizeof(STARTUPINFO); 
                        sinfo.wShowWindow = SW_HIDE;
                        memset(&pinfo, 0, sizeof(PROCESS_INFORMATION));
                        BOOL created = CreateProcessA(NULL, (LPSTR)command, NULL, NULL, FALSE, CREATE_NO_WINDOW ,NULL, NULL, &sinfo, &pinfo);
                        if (created) {
                            CloseHandle(pinfo.hThread);
                            DWORD wret = WaitForSingleObject(pinfo.hProcess, INFINITE);
                            DWORD code = 1;
                            if (wret!=WAIT_OBJECT_0) {
                                err = 1;
                            }
                            else if (!GetExitCodeProcess(pinfo.hProcess, &code)) {     // 終了コードを確認する（E-04）
                                PRINT_MESG("OARTool::ConvertTexture: ERROR: GetExitCodeProcess error (%lu).\n", GetLastError());
                                err = 1;
                            }
                            else if (code!=0) {
                                err = (int)code;
                                if (err==0) err = 1;
                            }
                            CloseHandle(pinfo.hProcess);
                        }
                        else {
                            DEBUG_MODE PRINT_MESG("OARTool::ConvertTexture: ERROR: CreateProcess error (%lu).\n", GetLastError());
                            err = 1;
                        }
                    #else
                        DEBUG_MODE PRINT_MESG("OARTool::ConvertTexture: convert command: %s\n", command);
                        // system() の失敗（-1），シグナルによる終了，0 以外の終了コードを失敗とする（E-04）
                        int rslt = system(command);
                        if (rslt==-1) {
                            PRINT_MESG("OARTool::ConvertTexture: ERROR: cannot execute the external command (%s).\n", strerror(errno));
                            err = 1;
                        }
                        else if (WIFSIGNALED(rslt)) {
                            PRINT_MESG("OARTool::ConvertTexture: ERROR: the external command is terminated by signal %d.\n", WTERMSIG(rslt));
                            err = 1;
                        }
                        else if (!WIFEXITED(rslt)) {
                            err = 1;
                        }
                        else {
                            err = WEXITSTATUS(rslt);
                        }
                    #endif
                    // 外部コマンドが成功を返し，出力が通常のファイルとして存在する場合だけ，検査に進む（SUCCESS は検査と確定の後に表示する）
                    if (err!=0) {
                        PRINT_MESG("OARTool::ConvertTexture: ERROR: texture %s convert error (%d).\n", texture, err);
                        ret = OART_TEXCNVT_CNVT_ERR;
                    }
                    else {
                        if (texture_path_state(wpath)==OART_PATH_FILE) {
                            ret = OART_TEXCNVT_NORMAL;
                        }
                        else {
                            PRINT_MESG("OARTool::ConvertTexture: ERROR: texture %s convert error (no output file).\n", texture);
                            ret = OART_TEXCNVT_CNVT_ERR;
                        }
                    }
                }
            }
            // unknown file extension
            else {
                PRINT_MESG("OARTool::ConvertTexture: ERROR: unsupported file %s found!", path);
                ret = OART_TEXCNVT_INVD_ERR;
            }
            //
            // 一時ファイルを検査して確定する．変換に失敗した場合と，出力が正しくない場合は，一時ファイルを消して outpath には何も出力しない．
            // ベイクテクスチャ，外部コマンドの出力: 画像ファイルとして検査する（D-03, D-04）．
            // 通常のテクスチャのコピー・内部変換の出力: 従来通り 0バイト（又は読めない）でないことだけを確認する．
            {
                bool valid = false;
                if (ret==OART_TEXCNVT_NORMAL) {
                    if (bake || external) {
                        valid = is_valid_texture_file(wpath, textureFormat);
                        if (!valid) {
                            if (bake) PRINT_MESG("OARTool::ConvertTexture: ERROR: converted baked texture %s is invalid.\n", texture);
                            else      PRINT_MESG("OARTool::ConvertTexture: ERROR: texture %s converted by the external command is invalid.\n", texture);
                        }
                    }
                    else {
                        valid = is_nonempty_readable_file(wpath);
                        if (!valid) PRINT_MESG("OARTool::ConvertTexture: ERROR: converted texture %s is empty.\n", texture);
                    }
                    if (!valid) ret = OART_TEXCNVT_CNVT_ERR;
                }
                if (valid && rename(wpath, (char*)outpath.buf)!=0) {
                    PRINT_MESG("OARTool::ConvertTexture: ERROR: failed to rename %s to %s (%s).\n", wpath, (char*)outpath.buf, strerror(errno));
                    valid = false;
                    ret = fserr;
                }
                if (valid) {
                    if (external) PRINT_MESG("OARTool::ConvertTexture: SUCCESS: texture %s is converted.\n", texture);
                }
                else if (texture_path_state(wpath)!=OART_PATH_NONE && !remove_texture_file(wpath)) {
                    // 残った一時ファイルは outpath の名前ではないので，キャッシュとしては使われない（次回の変換の前に削除する．削除できなければ変換しない）
                    PRINT_MESG("OARTool::ConvertTexture: WARNING: failed to remove the temporary file %s (%s).\n", wpath, strerror(errno));
                }
            }
        }
        // Lost
        else {
            if (filesz==0) {
                PRINT_MESG("OARTool::ConvertTexture: ERROR: texture %s size is zero!\n", texture);
                ret = OART_TEXCNVT_ZERO_ERR;
            }
            else {
                PRINT_MESG("OARTool::ConvertTexture: ERROR: texture %s is lost!\n", texture);
                ret = OART_TEXCNVT_LOST_ERR;
            }
        }
    }
    free_Buffer(&workpath);
    free_Buffer(&outpath);

    return ret;
}

