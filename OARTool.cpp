/**
@brief  OpenSimの OAR用ツール

@file   OARTool.cpp
@author Fumi.Iseki 
@date   2014 10/5
*/

#include "OARTool.h"

#include <new>
#include <climits>
#include <vector>
#include <stdint.h>
#include <zlib.h>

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
    terrainNum      = 0;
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


void  OARTool::clear_terrain(void)
{
    if (terrain!=NULL) {
        for (int i=0; i<terrainNum; i++) terrain[i].free();
        ::free(terrain);
        terrain = NULL;
        terrainNum = 0;
    }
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
void  OARTool::clear_list(void)
{
    del_tList(&settingsFiles);
    del_tList(&terrainsFiles);
    del_tList(&landdataFiles);
    del_tList(&assetsFiles);
    del_tList(&objectsFiles);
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
    if (path==NULL || path[0]=='\0') return false;
#ifdef WIN32
    DWORD attr = GetFileAttributesA(path);
    return (attr!=INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY));
#else
    struct stat st;
    return (stat(path, &st)==0 && S_ISDIR(st.st_mode));
#endif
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
terrainNum   : Terrain (settings ファイル) の数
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
    clear_list();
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
            if (snum==0) regionName = dup_Buffer(name);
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

    terrainNum = tnum;      // number of terrains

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
    // ファイル数の比較なので，数が同じなら混在していても検出しない．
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
//   OARTool::CountTarFiles() と OARTool::ExtractTar() は，次の補助関数で同じ検証を行う．
//   ファイル名に使えない文字を含むリージョン名に対応するため，独自に展開する（tar32/64.dll は使用しない）．
//

#define  TAR_BLOCK_SIZE     512

#define  TAR_ENTRY_READ     1       // エントリを読んだ
#define  TAR_ENTRY_END      0       // 終端ブロックに達した

#define  TAR_TYPE_FILE      0       // 通常ファイル
#define  TAR_TYPE_DIR       1       // ディレクトリ
#define  TAR_TYPE_LONGNAME  2       // GNU Long Link（長いファイル名）
#define  TAR_TYPE_LONGLINK  3       // GNU Long Link（長いリンク先名）
#define  TAR_TYPE_PAX       4       // POSIX pax 拡張ヘッダ（未対応）
#define  TAR_TYPE_OTHER     5       // リンク，デバイスなど（未対応）


//
// tar の数値フィールド（8進数）を読む．
// 先頭の空白を許し，数字の後は NUL または空白だけを許す．
// 数字が無い，不正な文字を含む，GNU の base-256 表現（未対応）の場合は false を返す．
//
static bool  tar_parse_octal(const char* field, size_t length, unsigned long long* value)
{
    if (field==NULL || length==0 || value==NULL) return false;
    if (((unsigned char)field[0]) & 0x80) return false;         // base-256 表現は未対応

    size_t i = 0;
    while (i<length && field[i]==' ') i++;
    size_t start = i;
    unsigned long long result = 0;
    while (i<length && field[i]>='0' && field[i]<='7') {
        if (result>(ULLONG_MAX>>3)) return false;
        result = (result<<3) + (unsigned long long)(field[i]-'0');
        i++;
    }
    if (i==start) return false;
    while (i<length && (field[i]==' ' || field[i]=='\0')) i++;
    if (i!=length) return false;

    *value = result;
    return true;
}


static bool  tar_is_zero_block(const unsigned char* block, size_t length)
{
    for (size_t i=0; i<length; i++) {
        if (block[i]!='\0') return false;
    }
    return true;
}


//
// ヘッダのチェックサムを検査する．符号なし（POSIX）と符号付き（古い実装）の和のどちらかに一致すればよい．
//
static bool  tar_check_sum(const unsigned char* block)
{
    Tar_Header  header;
    memcpy(&header, block, sizeof(Tar_Header));

    unsigned long long chksum = 0;
    if (!tar_parse_octal(header.checksum, sizeof(header.checksum), &chksum)) return false;

    size_t offset = (size_t)(header.checksum - (char*)&header);
    unsigned long long usum = 0;
    long long ssum = 0;
    for (size_t i=0; i<TAR_BLOCK_SIZE; i++) {
        unsigned char cc = block[i];
        if (i>=offset && i<offset+sizeof(header.checksum)) cc = ' ';
        usum += cc;
        ssum += (signed char)cc;
    }
    if (chksum==usum) return true;
    if (ssum>=0 && chksum==(unsigned long long)ssum) return true;
    return false;
}


//
// pos の位置の tar エントリを 1つ読む．
// 戻り値: TAR_ENTRY_READ  エントリを読んだ．*pos は次のエントリの位置．*data はペイロードの位置，*len はその長さ．
//         TAR_ENTRY_END   終端ブロック（全て 0 のブロック）に達した．
//         負数            壊れたデータ．
//
static int  tar_next_entry(const unsigned char* buf, size_t total, size_t* pos, Tar_Header* header, size_t* data, size_t* len)
{
    if (buf==NULL || pos==NULL || header==NULL || data==NULL || len==NULL || *pos>total) return JBXL_ARGS_ERROR;

    size_t remain = total - *pos;
    if (remain<TAR_BLOCK_SIZE) {
        // PRINT_MESG は if 文に展開される場合があるため，波括弧で囲む
        if (remain==0) {
            PRINT_MESG("OARTool: ERROR: tar end-of-archive block is not found (truncated data?)\n");
        }
        else {
            PRINT_MESG("OARTool: ERROR: incomplete tar block at the end of data (%zu bytes)\n", remain);
        }
        return JBXL_INCOMPLETE;
    }

    const unsigned char* block = buf + *pos;
    if (tar_is_zero_block(block, TAR_BLOCK_SIZE)) {
        // 終端ブロック．以降は 0 のパディングのはず（GNU tar と同じく，以降のデータは無視する）
        if (!tar_is_zero_block(block + TAR_BLOCK_SIZE, remain - TAR_BLOCK_SIZE)) {
            PRINT_MESG("OARTool: WARNING: data after the tar end-of-archive block is ignored\n");
        }
        *pos = total;
        return TAR_ENTRY_END;
    }

    if (!tar_check_sum(block)) {
        PRINT_MESG("OARTool: ERROR: invalid tar header checksum at offset %zu\n", *pos);
        return JBXL_ERROR;
    }
    memcpy(header, block, sizeof(Tar_Header));

    unsigned long long size = 0;
    if (!tar_parse_octal(header->size, sizeof(header->size), &size)) {
        PRINT_MESG("OARTool: ERROR: invalid or unsupported size field in tar header at offset %zu\n", *pos);
        return JBXL_ERROR;
    }

    remain -= TAR_BLOCK_SIZE;
    if (size>(unsigned long long)remain) {
        PRINT_MESG("OARTool: ERROR: tar entry data exceeds the end of data (%llu > %zu)\n", size, remain);
        return JBXL_INCOMPLETE;
    }
    size_t dlen = (size_t)size;
    size_t padding = (TAR_BLOCK_SIZE - dlen%TAR_BLOCK_SIZE) % TAR_BLOCK_SIZE;
    if (padding>remain-dlen) {
        PRINT_MESG("OARTool: ERROR: tar entry padding exceeds the end of data\n");
        return JBXL_INCOMPLETE;
    }

    *data = *pos + TAR_BLOCK_SIZE;
    *len  = dlen;
    *pos  = *data + dlen + padding;
    return TAR_ENTRY_READ;
}


static int  tar_entry_type(const Tar_Header* header)
{
    switch (header->typeflag[0]) {
        case '\0':
        case '0':
        case '7': {     // 7 は contiguous file（通常ファイルとして扱う）
            // 古い形式では名前が '/' で終わるものはディレクトリ
            size_t nlen = strnlen(header->name, sizeof(header->name));
            if (nlen>0 && header->name[nlen-1]=='/') return TAR_TYPE_DIR;
            return TAR_TYPE_FILE;
        }
        case '5': return TAR_TYPE_DIR;
        case 'L': return TAR_TYPE_LONGNAME;
        case 'K': return TAR_TYPE_LONGLINK;
        case 'x':
        case 'g': return TAR_TYPE_PAX;
    }
    return TAR_TYPE_OTHER;
}


#ifdef WIN32
//
// Windows の予約デバイス名（CON, PRN, AUX, NUL, COM0-9, LPT0-9）か？ 拡張子と末尾の空白は無視して判定する．
//
static bool  tar_is_reserved_name(const char* name, size_t len)
{
    size_t n = 0;
    while (n<len && name[n]!='.') n++;
    while (n>0 && name[n-1]==' ') n--;

    char base[5];
    if (n<3 || n>4) return false;
    for (size_t i=0; i<n; i++) base[i] = (char)toupper((unsigned char)name[i]);
    base[n] = '\0';

    if (n==3) {
        if (!strcmp(base, "CON") || !strcmp(base, "PRN") || !strcmp(base, "AUX") || !strcmp(base, "NUL")) return true;
        return false;
    }
    if ((!strncmp(base, "COM", 3) || !strncmp(base, "LPT", 3)) && base[3]>='0' && base[3]<='9') return true;
    return false;
}
#endif


//
// canonical_filename_Buffer() 後のエントリ名を，展開先からの相対パスに整える．
// '/' で区切った要素のうち，空の要素と "." は除く（先頭の '/' も除かれる）．
// Windows では '\' も区切りとし，予約デバイス名の要素には先頭に '_' を付ける．
// 戻り値: 1  正常．
//         0  ".." など，ドットだけからなる 2文字以上の要素を含む（危険な名前）．
//         JBXL_MALLOC_ERROR  メモリの確保に失敗した．
//
static int  tar_normalize_name(Buffer* fname)
{
    if (fname==NULL || fname->buf==NULL || fname->vldsz<0) return JBXL_MALLOC_ERROR;

#ifdef WIN32
    for (int i=0; i<fname->vldsz; i++) {
        if (fname->buf[i]=='\\') fname->buf[i] = '/';
    }
#endif
    Buffer out = make_Buffer(fname->vldsz + 16);
    if (out.buf==NULL) return JBXL_MALLOC_ERROR;

    int result = 1;
    const char* pp = (const char*)fname->buf;
    while (*pp!='\0') {
        const char* qq = pp;
        while (*qq!='\0' && *qq!='/') qq++;
        size_t nn = (size_t)(qq - pp);
        if (nn>0 && !(nn==1 && pp[0]=='.')) {
            size_t dots = 0;
            while (dots<nn && pp[dots]=='.') dots++;
            if (dots==nn) {         // "..", "..." など
                result = 0;
                break;
            }
            if (out.vldsz>0 && cat_s2Buffer("/", &out)<0) result = JBXL_MALLOC_ERROR;
#ifdef WIN32
            if (result==1 && tar_is_reserved_name(pp, nn) && cat_s2Buffer("_", &out)<0) result = JBXL_MALLOC_ERROR;
#endif
            if (result==1 && cat_b2Buffer((void*)pp, &out, (int)nn)<0) result = JBXL_MALLOC_ERROR;
            if (result!=1) break;
        }
        if (*qq=='\0') break;
        pp = qq + 1;
    }

    if (result!=1) {
        free_Buffer(&out);
        return result;
    }
    free_Buffer(fname);
    *fname = out;
    return 1;
}


//
// 展開先 base（'/' で終わる）の下の相対パス rel を，先頭の要素から調べる．
// 戻り値: 0  問題無し（存在しない要素以降は調べない）
//         1  既存のシンボリックリンク，ジャンクションなどのリパースポイントを経由する
//         2  既存のファイルとディレクトリの種別が合わない
//         3  ファイルの情報を得られない（存在しない場合を除く）
//         JBXL_MALLOC_ERROR  メモリの確保に失敗した
//
static int  tar_check_existing_path(const char* base, const char* rel, bool directory)
{
    Buffer path = make_Buffer_bystr(base);
    if (path.buf==NULL) return JBXL_MALLOC_ERROR;

    int result = 0;
    const char* pp = rel;
    while (*pp!='\0' && result==0) {
        const char* qq = pp;
        while (*qq!='\0' && *qq!='/') qq++;
        if (cat_b2Buffer((void*)pp, &path, (int)(qq - pp))<0) {
            result = JBXL_MALLOC_ERROR;
            break;
        }
        bool last = (*qq=='\0');
        bool isdir = false;
#ifdef WIN32
        DWORD attr = GetFileAttributesA((char*)path.buf);
        if (attr==INVALID_FILE_ATTRIBUTES) {
            DWORD err = GetLastError();
            if (err!=ERROR_FILE_NOT_FOUND && err!=ERROR_PATH_NOT_FOUND) result = 3;
            break;
        }
        if (attr & FILE_ATTRIBUTE_REPARSE_POINT) {
            result = 1;
            break;
        }
        isdir = (attr & FILE_ATTRIBUTE_DIRECTORY) ? true : false;
#else
        struct stat stbuf;
        if (lstat((char*)path.buf, &stbuf)!=0) {
            if (errno!=ENOENT) result = 3;
            break;
        }
        if (S_ISLNK(stbuf.st_mode)) {
            result = 1;
            break;
        }
        isdir = S_ISDIR(stbuf.st_mode) ? true : false;
#endif
        if (!last && !isdir) result = 2;
        else if (last && isdir!=directory) result = 2;
        if (last) break;
        if (cat_s2Buffer("/", &path)<0) {
            result = JBXL_MALLOC_ERROR;
            break;
        }
        pp = qq + 1;
    }

    free_Buffer(&path);
    return result;
}


#ifdef WIN32
//
// Windows のパス解釈（GetFullPathName）の後でも，path が base の内部を指しているか？
//
static bool  tar_is_inside_path(const char* base, const char* path)
{
    DWORD blen = GetFullPathNameA(base, 0, NULL, NULL);
    DWORD plen = GetFullPathNameA(path, 0, NULL, NULL);
    if (blen==0 || plen==0) return false;

    char* fbase = (char*)malloc((size_t)blen + 2);
    char* fpath = (char*)malloc((size_t)plen + 1);
    bool inside = false;
    if (fbase!=NULL && fpath!=NULL) {
        DWORD bl = GetFullPathNameA(base, blen, fbase, NULL);
        DWORD pl = GetFullPathNameA(path, plen, fpath, NULL);
        if (bl>0 && bl<blen && pl>0 && pl<plen) {
            if (fbase[bl-1]!='\\') {
                fbase[bl++] = '\\';
                fbase[bl] = '\0';
            }
            if (pl>bl && !strncmp(fpath, fbase, bl)) inside = true;
        }
    }
    if (fbase!=NULL) ::free(fbase);
    if (fpath!=NULL) ::free(fpath);
    return inside;
}
#endif


//
// ファイルを作成して書き込む．POSIX では既存のシンボリックリンクを辿らない．
//
static bool  tar_write_file(const char* path, const unsigned char* buf, size_t len)
{
#ifdef WIN32
    FILE* fp = fopen(path, "wb");
    if (fp==NULL) return false;
#else
    int fd = open(path, O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW, 0666);
    if (fd<0) return false;
    FILE* fp = fdopen(fd, "wb");
    if (fp==NULL) {
        close(fd);
        return false;
    }
#endif
    bool ok = true;
    if (len>0 && fwrite(buf, 1, len, fp)!=len) ok = false;
    if (fclose(fp)!=0) ok = false;
    return ok;
}


//
// 展開したファイル（展開先からの相対パス）が，GetDataInfo() が読む OAR データなら数える．
//
static void  tar_count_oar_entry(const char* rel, OARTarInfo* info)
{
    size_t len = strlen(rel);
    const char* slash = strchr(rel, '/');

    if (slash==NULL) {
        if (len==11 && tar_name_equal(rel, "archive.xml", 11)) info->archive = true;
        return;
    }
    if (len<=4) return;
    const char* ext = rel + len - 4;
    bool one_level = (strchr(slash+1, '/')==NULL);

    if (one_level && slash-rel==8 && tar_name_equal(rel, "settings", 8) && !strncasecmp(ext, ".xml", 4)) {
        if (info->settings<INT_MAX) info->settings++;
    }
    else if (one_level && slash-rel==8 && tar_name_equal(rel, "terrains", 8) && !strncasecmp(ext, ".r32", 4)) {
        if (info->terrains<INT_MAX) info->terrains++;
    }
    else if (slash-rel==7 && tar_name_equal(rel, "objects", 7) && !strncasecmp(ext, ".xml", 4)) {
        if (info->objects<INT_MAX) info->objects++;
    }
}


/**
int  OARTool::CountTarFiles(Buffer dec)

tar データ全体の構造を検証し，エントリ（GNU Long Link と pax 拡張ヘッダを除く）の数を返す．
ExtractTar() の進捗表示の総数として使用できる．

@param  dec  解凍した tar データ．
@return 0以上: エントリの数．負数: 壊れたデータ，または不正な引数．
*/
int  OARTool::CountTarFiles(Buffer dec)
{
    if (dec.buf==NULL || dec.vldsz<=0) return JBXL_ARGS_ERROR;
    if (dec.state<0) {
        PRINT_MESG("OARTool::CountTarFiles: ERROR: tar data is incomplete (gzip decode error)\n");
        return JBXL_INCOMPLETE;
    }

    size_t total = (size_t)dec.vldsz;
    size_t pos = 0;
    int  num = 0;
    bool pending_name = false;

    while (true) {
        Tar_Header header;
        size_t data = 0, len = 0;
        int ret = tar_next_entry(dec.buf, total, &pos, &header, &data, &len);
        if (ret<0) return ret;
        if (ret==TAR_ENTRY_END) break;

        int type = tar_entry_type(&header);
        if (type==TAR_TYPE_LONGNAME || type==TAR_TYPE_LONGLINK) {
            if (strnlen((const char*)&dec.buf[data], len)==0) {
                PRINT_MESG("OARTool::CountTarFiles: ERROR: empty GNU Long Link header\n");
                return JBXL_ERROR;
            }
            if (type==TAR_TYPE_LONGNAME) pending_name = true;
            continue;
        }
        if (type==TAR_TYPE_PAX) continue;

        pending_name = false;
        if (num==INT_MAX) return JBXL_ERROR;
        num++;
    }

    if (pending_name) {
        PRINT_MESG("OARTool::CountTarFiles: ERROR: GNU Long Link header is not followed by an entry\n");
        return JBXL_INCOMPLETE;
    }
    return num;
}


/**
int  OARTool::ExtractTar(Buffer dec, Buffer prefix, mode_t mode)

tar データを prefix の下に展開する．先に CountTarFiles() で全体を検証し，壊れたデータでは何も書き込まない．
ファイル名は従来どおり canonical_filename_Buffer(&fname, FALSE) で正規化する．

展開先の外を指す名前，既存のリンクを経由する名前，未対応の種別（リンク，デバイスなど）のエントリは，
警告を出して飛ばす（エラーにはしない）．ファイルやディレクトリの作成・書き込みに失敗したエントリがあれば，
残りのエントリを展開した後に JBXL_FILE_WRITE_ERROR を返す．

@param  dec     解凍した tar データ．
@param  prefix  展開先のディレクトリ．
@param  mode    作成するディレクトリのモード．
@retval JBXL_NORMAL            正常終了．
@retval JBXL_CANCEL            キャンセルされた．
@retval JBXL_FILE_WRITE_ERROR  作成・書き込みに失敗したエントリがある．
@retval JBXL_MALLOC_ERROR       メモリの確保に失敗した．展開を中止した（途中までのファイルは残る）．
@retval その他の負数           不正な引数，壊れたデータなど．何も書き込んでいない．

成功した場合は，展開先と今回の tar から書き込んだ OAR データの数を記録する（GetDataInfo() で使用する）．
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
    int filenum = CountTarFiles(dec);
    if (filenum<0) return filenum;

    Buffer pre_path = tar_dir_key((char*)prefix.buf);
    if (pre_path.buf==NULL) {
        PRINT_MESG("OARTool::ExtractTar: ERROR: memory allocation error\n");
        return JBXL_MALLOC_ERROR;
    }

    int ret = mkdirp((char*)pre_path.buf, mode);
    if (ret<0) {
        PRINT_MESG("OARTool::ExtractTar: ERROR: failed to create directory %s (%d)\n", (char*)pre_path.buf, ret);
        free_Buffer(&pre_path);
        return JBXL_DIR_MAKE_ERROR;
    }
    //
    CVCounter* counter = GetUsableGlobalCounter();

    OARTarInfo info;
    memset(&info, 0, sizeof(OARTarInfo));
    Buffer long_name = init_Buffer();
    size_t total  = (size_t)dec.vldsz;
    size_t pos    = 0;
    int  skipped  = 0;
    int  failed   = 0;
    bool canceled = false;
    bool nomem    = false;

    while (true) {
        Tar_Header header;
        size_t data = 0, len = 0;
        if (tar_next_entry(dec.buf, total, &pos, &header, &data, &len)!=TAR_ENTRY_READ) break;   // 検証済み

        int type = tar_entry_type(&header);
        if (type==TAR_TYPE_LONGNAME) {
            // GNU Long Link: 名前は '\0' で終端していない場合がある（空の名前は CountTarFiles() で拒否済み）
            free_Buffer(&long_name);
            long_name = set_Buffer(&dec.buf[data], (int)strnlen((const char*)&dec.buf[data], len));
            if (long_name.buf==NULL) {
                nomem = true;
                break;
            }
            continue;
        }
        if (type==TAR_TYPE_LONGLINK) continue;          // リンク先の名前は使用しない
        if (type==TAR_TYPE_PAX) {
            PRINT_MESG("OARTool::ExtractTar: WARNING: type flag \"%c\" (POSIX pax extended header) is not supported. ignored\n", header.typeflag[0]);
            continue;
        }

        // エントリ名
        Buffer fname = init_Buffer();
        bool ok = true;
        if (long_name.buf!=NULL) {
            fname = long_name;
            long_name = init_Buffer();
        }
        else if (!memcmp(header.magic, "ustar\0", 6) && header.prefix[0]!='\0') {
            // POSIX ustar の prefix
            fname = set_Buffer(header.prefix, (int)strnlen(header.prefix, sizeof(header.prefix)));
            if (fname.buf==NULL || cat_s2Buffer("/", &fname)<0) ok = false;
            else if (cat_b2Buffer(header.name, &fname, (int)strnlen(header.name, sizeof(header.name)))<0) ok = false;
        }
        else {
            // name は 100Byte 全てを使用した場合 '\0' で終端しない
            fname = set_Buffer(header.name, (int)strnlen(header.name, sizeof(header.name)));
            if (fname.buf==NULL) ok = false;
        }
        int safe = 0;
        if (ok) {
            canonical_filename_Buffer(&fname, FALSE);
            safe = tar_normalize_name(&fname);
            if (safe<0) ok = false;
        }
        if (!ok) {
            free_Buffer(&fname);
            nomem = true;
            break;
        }

        if (type==TAR_TYPE_OTHER) {
            PRINT_MESG("OARTool::ExtractTar: WARNING: unsupported entry type \"%c\" is skipped. [%s]\n", header.typeflag[0], (char*)fname.buf);
            skipped++;
        }
        else if (safe==0) {
            PRINT_MESG("OARTool::ExtractTar: WARNING: unsafe file name is skipped. [%s]\n", (char*)fname.buf);
            skipped++;
        }
        else if (fname.vldsz<=0) {
            if (type!=TAR_TYPE_DIR) {           // "./" などのディレクトリは展開先自身
                PRINT_MESG("OARTool::ExtractTar: WARNING: empty file name is skipped.\n");
                skipped++;
            }
        }
        else {
            Buffer path = dup_Buffer(pre_path);
            if (path.buf==NULL || cat_Buffer(&fname, &path)<0) {
                free_Buffer(&path);
                free_Buffer(&fname);
                nomem = true;
                break;
            }
            int chk = tar_check_existing_path((char*)pre_path.buf, (char*)fname.buf, type==TAR_TYPE_DIR);
#ifdef WIN32
            if (chk==0 && !tar_is_inside_path((char*)pre_path.buf, (char*)path.buf)) chk = 1;
#endif
            if (chk<0) {
                free_Buffer(&path);
                free_Buffer(&fname);
                nomem = true;
                break;
            }
            else if (chk==1) {
                PRINT_MESG("OARTool::ExtractTar: WARNING: file name via link or outside of the directory is skipped. [%s]\n", (char*)path.buf);
                skipped++;
            }
            else if (chk==2) {
                PRINT_MESG("OARTool::ExtractTar: ERROR: existing file or directory conflicts with the entry. [%s]\n", (char*)path.buf);
                failed++;
            }
            else if (chk==3) {
                PRINT_MESG("OARTool::ExtractTar: ERROR: failed to get the file information. [%s]\n", (char*)path.buf);
                failed++;
            }
            else if (type==TAR_TYPE_DIR) {
                DEBUG_MODE PRINT_MESG("OARTool::ExtractTar: Creating %s\n", (char*)path.buf);
                if (cat_s2Buffer("/", &path)<0) {
                    free_Buffer(&path);
                    free_Buffer(&fname);
                    nomem = true;
                    break;
                }
                ret = mkdirp((char*)path.buf, mode);
                if (ret<0) {
                    PRINT_MESG("OARTool::ExtractTar: ERROR: failed to create directory %s (%d)\n", (char*)path.buf, ret);
                    failed++;
                }
            }
            else {
                DEBUG_MODE PRINT_MESG("OARTool::ExtractTar: Extracting %s\n", (char*)path.buf);
                // 親ディレクトリを作る（mkdirp() にはディレクトリ部分だけを渡す）
                int idx = path.vldsz - 1;
                while (idx>0 && path.buf[idx]!='/') idx--;
                Buffer dir = set_Buffer(path.buf, idx + 1);
                if (dir.buf==NULL) {
                    free_Buffer(&path);
                    free_Buffer(&fname);
                    nomem = true;
                    break;
                }
                ret = mkdirp((char*)dir.buf, mode);
                if (ret<0) {
                    PRINT_MESG("OARTool::ExtractTar: ERROR: failed to create directory %s (%d)\n", (char*)dir.buf, ret);
                    failed++;
                }
                else if (!tar_write_file((char*)path.buf, &dec.buf[data], len)) {
                    PRINT_MESG("OARTool::ExtractTar: ERROR: failed to write file %s\n", (char*)path.buf);
                    failed++;
                }
                else {
                    tar_count_oar_entry((char*)fname.buf, &info);
                }
                free_Buffer(&dir);
            }
            free_Buffer(&path);
        }
        free_Buffer(&fname);

        if (counter!=NULL) {
            if (counter->cancel) {
                canceled = true;
                break;
            }
            counter->StepIt();
        }
    }
    free_Buffer(&long_name);

    if (nomem) {
        PRINT_MESG("OARTool::ExtractTar: ERROR: memory allocation error. extracting is aborted\n");
        free_Buffer(&pre_path);
        return JBXL_MALLOC_ERROR;
    }
    if (skipped>0) PRINT_MESG("OARTool::ExtractTar: WARNING: %d entries are skipped\n", skipped);
    if (canceled) {
        free_Buffer(&pre_path);
        return JBXL_CANCEL;
    }
    if (counter!=NULL) counter->PutFill();
    if (failed>0) {
        PRINT_MESG("OARTool::ExtractTar: ERROR: failed to extract %d entries\n", failed);
        free_Buffer(&pre_path);
        return JBXL_FILE_WRITE_ERROR;
    }

    // 成功した場合だけ，今回の展開の情報を記録する（GetDataInfo() で使用する）
    tarPrefix = pre_path;
    tarInfo   = info;
    return JBXL_NORMAL;
}


void  OARTool::ReadTerrainData(void)
{
    if (terrainNum==0) return;
    // TerrainTool は仮想関数を持つので，確保した領域に placement new で構築する（代入では vptr が設定されない）．
    // 構築した要素の数を最後に terrainNum とし，clear_terrain(), GenerateTerrainDataFile() などは構築した要素だけを操作する．
    terrain = (TerrainTool*)malloc(terrainNum*sizeof(TerrainTool));
    if (terrain==NULL) {
        PRINT_MESG("OARTool::ReadTerrainData: ERROR: no more memory! (%d)\n", terrainNum);
        terrainNum = 0;
        return;
    }
    memset(terrain, 0, terrainNum*sizeof(TerrainTool));

    int count  = 0;
    tList* lps = settingsFiles;
    tList* lpt = terrainsFiles;

    if (lps!=NULL) {
        while (count<terrainNum && lps!=NULL && lpt!=NULL) {
            new(&terrain[count]) TerrainTool((char*)lps->ldat.key.buf, xsize, ysize);
            terrain[count].SetEngine(engine);
            terrain[count].SetDataFormat(dataFormat);
            terrain[count].SetTextureFormat(textureFormat);
            terrain[count].SetNoOffset(noOffset);
            terrain[count].ReadSettings((char*)lps->ldat.val.buf);
            terrain[count].ReadHeightData((char*)lpt->ldat.val.buf);
            lps = lps->next;
            lpt = lpt->next;
            count++;
        }
    }
    else {
        while (count<terrainNum && lpt!=NULL) {
            new(&terrain[count]) TerrainTool((char*)lpt->ldat.key.buf, xsize, ysize);
            terrain[count].SetEngine(engine);
            terrain[count].SetDataFormat(dataFormat);
            terrain[count].SetTextureFormat(textureFormat);
            terrain[count].SetNoOffset(noOffset);
            terrain[count].ReadHeightData((char*)lpt->ldat.val.buf);
            lpt = lpt->next;
            count++;
        }
    }

    terrainNum = count;     // 構築した要素の数
    if (count>0) {
        waterHeight = terrain[0].water_height();
    }
    else {
        ::free(terrain);
        terrain = NULL;
    }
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
            int rnum = terrain[num].x_region_num*terrain[num].y_region_num;
            int gnum = terrain[num].GenerateTerrain((char*)pathTRR.buf, terrainShift);
            if (gnum==rnum) cnt++;
            else PRINT_MESG("OARTool::GenerateTerrainDataFile: ERROR: terrain %d: only %d of %d sub region meshes were generated.\n", num, gnum, rnum);
            num++;
#ifdef WIN32
            DisPatcher(); 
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
    bool  gltf_hierarchy = false;       // setJointsHierarchy() を呼んだか
    bool  fbx_hierarchy  = false;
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
//   PNG: 独自の構造の検査（is_valid_png_structure()）と libpng による読み込み（check_png_by_libpng()）．
//   TGA: ヘッダ（画像の種類とビット数の組み合わせ，大きさ）と画素データ（非圧縮の大きさ，RLE の全てのパケット）を確認する．
//
#define  OART_TEXFILE_MAX_SIZE  ((size_t)256*1024*1024)     ///< 検査する画像ファイルの最大サイズ
#define  OART_TEXFILE_MAX_DIM   32768                       ///< 検査する画像の幅・高さの最大値
#define  OART_TEXFILE_MAX_RAW   ((uint64_t)1<<32)           ///< PNG の解凍後の画像データの最大サイズ


// ファイル全体を読む（max バイトより大きい場合は失敗）．ファイルサイズは読んだバイト数で決める（long/unsigned long の大きさに依存しない）
static bool  read_texture_file(const char* path, std::vector<unsigned char>& data, size_t max)
{
    data.clear();
    if (path==NULL) return false;
    FILE* fp = fopen(path, "rb");
    if (fp==NULL) return false;
    unsigned char buf[65536];
    bool ok = true;
    while (1) {
        size_t n = fread(buf, 1, sizeof(buf), fp);
        if (n>0) {
            if (n>max - data.size()) { ok = false; break;}     // data.size() <= max
            data.insert(data.end(), buf, buf + n);
        }
        if (n<sizeof(buf)) {
            if (ferror(fp)) ok = false;
            break;
        }
    }
    fclose(fp);
    if (!ok) data.clear();
    return ok;
}


static uint32_t  be32u(const unsigned char* p)
{
    return ((uint32_t)p[0]<<24) | ((uint32_t)p[1]<<16) | ((uint32_t)p[2]<<8) | (uint32_t)p[3];
}


#ifdef ENABLE_PNG

// libpng によるメモリ上の PNG の読み込み（is_valid_png_data() の第2段階）
//
// メモリの上限（E-03）
// - 検査に不要な補助チャンク（tEXt，zTXt，iTXt，iCCP，sPLT 等．IHDR，PLTE，tRNS，IDAT，IEND 以外の全て）と未知のチャンクは，
//   png_set_keep_unknown_chunks(PNG_HANDLE_CHUNK_NEVER, NULL, -1) で展開も保持もせずに読み飛ばす（CRC は libpng が確認する）．
//   以前は zTXt 等を libpng が展開して保持するため，補助チャンク1個の上限（8MiB）を守っていても，個数に比例してメモリを使用した．
// - libpng（と libpng が使う zlib）の確保する領域は，専用のメモリ確保関数で合計を OART_PNG_MAX_ALLOC 以下に制限する．
//   上限を超える確保は失敗させる（libpng のエラーとなり，不正な画像として扱う）．
//   必要量の見積り: libpng の構造体と zlib の解凍の状態（数十 KB）と，行の領域 2個（1行 最大 OART_TEXFILE_MAX_DIM x 8バイト + 1 = 256KiB 程度）．
//   補助チャンクを読み飛ばす場合は 1MiB 程度で足りる．読み飛ばせない libpng（PNG_HANDLE_AS_UNKNOWN_SUPPORTED が無い）でも，
//   補助チャンク1個の上限（OART_PNG_MAX_CHUNK）の展開の作業領域が確保できるように，余裕を持たせて 32MiB とする．
// - 行の一時領域（row）は libpng の確保関数を使わずに確保し，状態の構造体（ヒープ）に置く．
//
// setjmp/longjmp（E-03）
// - longjmp の後で参照する状態（行の一時領域，確保量等）は，setjmp() の前にヒープに確保した構造体に置く
//   （setjmp() の後で値を変更した非 volatile の自動変数は，longjmp の後で不定となるため）．
//   setjmp() の後で変更する自動変数は，longjmp の後では参照しない．
// - setjmp() から longjmp() までの間（コールバックを含む）では，自明でないデストラクタを持つ C++ のオブジェクトを使わない．
//
#define  OART_PNG_MAX_CHUNK   ((size_t)8*1024*1024)        ///< 補助チャンク1個の展開の上限（png_set_chunk_malloc_max()）
#define  OART_PNG_MAX_ALLOC   ((size_t)32*1024*1024)       ///< libpng が確保する領域の合計の上限

static size_t  oart_png_max_alloc = OART_PNG_MAX_ALLOC;     // 確保の上限（単体試験で確保の失敗を試すために変数にしている）

#ifndef PNG_USER_MEM_SUPPORTED
  #error "libpng with PNG_USER_MEM_SUPPORTED is required (the memory limit of the PNG check)"
#endif

struct  OARTPngCheck
{
    const unsigned char* data;
    size_t size;
    size_t pos;
    bool   warned;              // libpng の警告（警告も不正として扱う）
    unsigned char* row;         // 行の一時領域（longjmp の後で解放する）
    size_t mem_total;           // libpng が確保中の領域の合計
    size_t mem_peak;            // mem_total の最大値（試験用）
    bool   mem_over;            // 上限を超える確保を拒否した
};

// 確保した領域の先頭に置く大きさ（後に続く領域の境界を合わせる）
union  OARTPngMemHead
{
    size_t      size;
    long double align_ld;
    void*       align_ptr;
    long long   align_ll;
};

static png_voidp  oart_png_malloc(png_structp png, png_alloc_size_t size)
{
    OARTPngCheck* m = (OARTPngCheck*)png_get_mem_ptr(png);
    if (m==NULL || size==0) return NULL;
    if (m->mem_total > oart_png_max_alloc || (size_t)size > oart_png_max_alloc - m->mem_total) {
        m->mem_over = true;
        return NULL;
    }
    OARTPngMemHead* head = (OARTPngMemHead*)malloc(sizeof(OARTPngMemHead) + (size_t)size);
    if (head==NULL) return NULL;
    head->size = (size_t)size;
    m->mem_total += (size_t)size;
    if (m->mem_total > m->mem_peak) m->mem_peak = m->mem_total;
    return (png_voidp)(head + 1);
}

static void  oart_png_free(png_structp png, png_voidp ptr)
{
    if (ptr==NULL) return;
    OARTPngMemHead* head = (OARTPngMemHead*)ptr - 1;
    OARTPngCheck* m = (OARTPngCheck*)png_get_mem_ptr(png);
    if (m!=NULL && head->size <= m->mem_total) m->mem_total -= head->size;
    free(head);
}

static void  oart_png_read(png_structp png, png_bytep out, png_size_t len)
{
    OARTPngCheck* m = (OARTPngCheck*)png_get_io_ptr(png);
    if (m==NULL || len > m->size - m->pos) png_error(png, "read beyond the end of the data");
    memcpy(out, m->data + m->pos, len);
    m->pos += len;
}

static void  oart_png_error(png_structp png, png_const_charp msg)
{
    (void)msg;
    png_longjmp(png, 1);
}

static void  oart_png_warning(png_structp png, png_const_charp msg)
{
    (void)msg;
    OARTPngCheck* m = (OARTPngCheck*)png_get_error_ptr(png);
    if (m!=NULL) m->warned = true;
}


/*
libpng で PNG を最後まで読む（行単位．画像全体の領域は確保しない）．
- libpng の致命的エラー（未知の必須チャンク，CRC，画像データの過不足等）と警告（benign error を含む）は全て不正とする．
- 幅・高さの上限は OART_TEXFILE_MAX_DIM（png_set_user_limits()），補助チャンク1個の展開の上限は OART_PNG_MAX_CHUNK，
  libpng が確保する領域の合計の上限は OART_PNG_MAX_ALLOC（上記）．
- IHDR，PLTE，tRNS，IDAT，IEND 以外のチャンクは展開せずに読み飛ばす（上記．第1段階の is_valid_png_structure() で
  全てのチャンクの長さと CRC，未知の必須チャンクは確認済み）．
- 色の種類 3（パレット）は，全ての画素の色番号がパレットの個数未満であることを確認する．
- png_read_end() で IDAT の後のチャンクまで読む．
peak: NULL でなければ libpng が確保した領域の合計の最大値を返す（試験用）．
*/
static bool  check_png_by_libpng(const std::vector<unsigned char>& d, size_t* peak=NULL)
{
    if (peak!=NULL) *peak = 0;
    if (d.empty()) return false;

    // longjmp の後で参照する状態はヒープに置く（ポインタ m は setjmp() の後で変更しない）
    OARTPngCheck* const m = (OARTPngCheck*)calloc(1, sizeof(OARTPngCheck));
    if (m==NULL) return false;
    m->data = &d[0];
    m->size = d.size();

    png_structp png = png_create_read_struct_2(PNG_LIBPNG_VER_STRING, (png_voidp)m, oart_png_error, oart_png_warning,
                                               (png_voidp)m, oart_png_malloc, oart_png_free);
    if (png==NULL) {
        free(m);
        return false;
    }
    png_infop info = png_create_info_struct(png);
    png_infop einf = png_create_info_struct(png);
    if (info==NULL || einf==NULL) {
        png_destroy_read_struct(&png, info!=NULL ? &info : (png_infopp)NULL, einf!=NULL ? &einf : (png_infopp)NULL);
        free(m);
        return false;
    }
    // png, info, einf, m は setjmp() の後で変更しない
    if (setjmp(png_jmpbuf(png))) {
        png_destroy_read_struct(&png, &info, &einf);
        if (peak!=NULL) *peak = m->mem_peak;
        if (m->row!=NULL) free(m->row);
        free(m);
        return false;
    }
    png_set_read_fn(png, (png_voidp)m, oart_png_read);
    png_set_user_limits(png, OART_TEXFILE_MAX_DIM, OART_TEXFILE_MAX_DIM);
#ifdef PNG_SET_CHUNK_MALLOC_LIMIT_SUPPORTED
    png_set_chunk_malloc_max(png, (png_alloc_size_t)OART_PNG_MAX_CHUNK);
#endif
#ifdef PNG_HANDLE_AS_UNKNOWN_SUPPORTED
    // IHDR，PLTE，tRNS，IDAT，IEND 以外の既知のチャンクと未知のチャンクを読み飛ばす（未知の必須チャンクは libpng のエラー）
    png_set_keep_unknown_chunks(png, PNG_HANDLE_CHUNK_NEVER, NULL, -1);
#elif defined(PNG_SET_CHUNK_CACHE_LIMIT_SUPPORTED)
    png_set_chunk_cache_max(png, 128);      // 保持する補助チャンクの個数の上限（合計の大きさは OART_PNG_MAX_ALLOC で制限する）
#endif
    png_read_info(png, info);

    png_uint_32 w = 0, h = 0;
    int depth = 0, ctype = 0, itl = 0;
    png_get_IHDR(png, info, &w, &h, &depth, &ctype, &itl, NULL, NULL);
    int npal = 0;
    if (ctype==PNG_COLOR_TYPE_PALETTE) {
        png_colorp pal = NULL;
        if (!png_get_PLTE(png, info, &pal, &npal) || npal<=0) png_error(png, "no palette");
    }
    int passes = png_set_interlace_handling(png);
    png_read_update_info(png, info);
    png_size_t rowbytes = png_get_rowbytes(png, info);
    if (rowbytes==0 || w==0 || h==0) png_error(png, "invalid row size");
    m->row = (unsigned char*)calloc(rowbytes, 1);
    if (m->row==NULL) png_error(png, "memory allocation error");

    for (int p=0; p<passes; p++) {
        for (png_uint_32 y=0; y<h; y++) {
            png_read_row(png, (png_bytep)m->row, NULL);
            if (ctype==PNG_COLOR_TYPE_PALETTE) {
                // 色番号（depth ビット，上位ビットから詰められている）．インターレースの場合，まだ書かれていない画素は前の値（検査済み）か 0
                for (png_uint_32 x=0; x<w; x++) {
                    uint64_t bit = (uint64_t)x*(uint64_t)depth;
                    int idx = (m->row[bit/8] >> (8 - depth - (int)(bit%8))) & ((1<<depth) - 1);
                    if (idx>=npal) png_error(png, "palette index exceeds the number of the palette entries");
                }
            }
        }
    }
    png_read_end(png, einf);

    bool ok = !m->warned && !m->mem_over;
    png_destroy_read_struct(&png, &info, &einf);
    if (peak!=NULL) *peak = m->mem_peak;
    free(m->row);
    free(m);
    return ok;
}

#endif  // ENABLE_PNG


/*
PNG の構造を検査する（第1段階．独自の検査）．
- 署名，全てのチャンクの長さ・範囲・種類・CRC，最初のチャンクが IHDR（13バイト），最後のチャンクが IEND（0バイト）で，その後にデータが無い．
- 未知の必須チャンク（種類の1文字目が大文字で，IHDR，PLTE，IDAT，IEND 以外）は不正とする．未知の補助チャンクは許可する．
- IHDR の幅・高さ（1～OART_TEXFILE_MAX_DIM），ビット深度と色の種類の組み合わせ，圧縮・フィルタ・インターレースの方式．
- PLTE（色の種類 3 では必須で，個数は 2^ビット深度 以下．0, 4 では不可．IDAT より前），IDAT は連続し，1個以上．
- IDAT の zlib データを（一時領域だけで）解凍し，各行のフィルタの種類と，解凍後の大きさが画像の大きさと一致し，zlib データが完結していること．
  zlib データの終わりの後の IDAT は，長さ 0 の場合だけ許可する．
第2段階として，libpng で最後まで読み，色番号の範囲等を確認する（check_png_by_libpng()．ENABLE_PNG の場合）．
*/
static bool  is_valid_png_structure(const std::vector<unsigned char>& d)
{
    static const unsigned char sig[8] = {0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
    size_t n = d.size();
    if (n<8 || memcmp(&d[0], sig, 8)!=0) return false;

    // 行の大きさ（インターレースの場合はパス毎）
    std::vector<uint64_t> rows, rowlen;     // パス毎の行数と 1行のバイト数（フィルタの1バイトを含む）
    uint64_t expect = 0;
    int  ctype = -1;
    int  pdepth = 0;                        // ビット深度
    bool ihdr = false, plte = false, idat = false, idat_end = false, iend = false, zend = false;
    z_stream zs;
    memset(&zs, 0, sizeof(zs));
    bool zinit = false, ok = true;
    uint64_t got = 0;
    size_t pass = 0;
    uint64_t row = 0, off = 0;              // 現在のパス・行・行内の位置

    size_t pos = 8;
    while (ok && pos<n) {
        if (n - pos < 12) { ok = false; break;}
        uint32_t len = be32u(&d[pos]);
        if (len>0x7fffffffu || (size_t)len > n - pos - 12) { ok = false; break;}
        const unsigned char* type = &d[pos + 4];
        const unsigned char* data = &d[pos + 8];
        for (int k=0; k<4; k++) {
            if (!((type[k]>='A' && type[k]<='Z') || (type[k]>='a' && type[k]<='z'))) ok = false;
        }
        if (!ok) break;
        uLong crc = crc32(0L, Z_NULL, 0);
        crc = crc32(crc, type, (uInt)len + 4);
        if ((uint32_t)crc!=be32u(data + len)) { ok = false; break;}

        bool is_idat = (memcmp(type, "IDAT", 4)==0);
        if (idat && !is_idat) idat_end = true;
        if (!ihdr) {
            if (memcmp(type, "IHDR", 4)!=0 || len!=13) { ok = false; break;}
            uint32_t w = be32u(data), h = be32u(data + 4);
            int depth = data[8], cmp = data[10], flt = data[11], itl = data[12];
            ctype = data[9];
            pdepth = depth;
            int ch = 0;
            switch (ctype) {
              case 0: ch = 1; ok = (depth==1 || depth==2 || depth==4 || depth==8 || depth==16); break;
              case 2: ch = 3; ok = (depth==8 || depth==16); break;
              case 3: ch = 1; ok = (depth==1 || depth==2 || depth==4 || depth==8); break;
              case 4: ch = 2; ok = (depth==8 || depth==16); break;
              case 6: ch = 4; ok = (depth==8 || depth==16); break;
              default: ok = false; break;
            }
            if (!ok || w==0 || h==0 || w>OART_TEXFILE_MAX_DIM || h>OART_TEXFILE_MAX_DIM || cmp!=0 || flt!=0 || (itl!=0 && itl!=1)) { ok = false; break;}
            uint64_t bits = (uint64_t)ch*(uint64_t)depth;
            static const int sr[7] = {0, 0, 4, 0, 2, 0, 1}, sc[7] = {0, 4, 0, 2, 0, 1, 0};
            static const int ir[7] = {8, 8, 8, 4, 4, 2, 2}, ic[7] = {8, 8, 4, 4, 2, 2, 1};
            int np = (itl==0) ? 1 : 7;
            for (int p=0; p<np; p++) {
                uint64_t pw = w, ph = h;
                if (itl!=0) {
                    pw = (w>(uint32_t)sc[p]) ? ((uint64_t)w - sc[p] + ic[p] - 1)/ic[p] : 0;
                    ph = (h>(uint32_t)sr[p]) ? ((uint64_t)h - sr[p] + ir[p] - 1)/ir[p] : 0;
                }
                if (pw==0 || ph==0) continue;
                uint64_t rl = 1 + (pw*bits + 7)/8;
                rows.push_back(ph);
                rowlen.push_back(rl);
                expect += ph*rl;                // w, h <= OART_TEXFILE_MAX_DIM なので桁あふれしない
            }
            if (expect==0 || expect>OART_TEXFILE_MAX_RAW) { ok = false; break;}
            if (inflateInit(&zs)!=Z_OK) { ok = false; break;}
            zinit = true;
            ihdr = true;
        }
        else if (memcmp(type, "IHDR", 4)==0) { ok = false; break;}
        else if (!(type[0] & 0x20) && memcmp(type, "PLTE", 4)!=0 && !is_idat && memcmp(type, "IEND", 4)!=0) { ok = false; break;}    // 未知の必須チャンク
        else if (memcmp(type, "IEND", 4)==0) {
            if (len!=0) ok = false;
            iend = true;
            pos += 12;
            break;
        }
        else if (memcmp(type, "PLTE", 4)==0) {
            if (plte || idat || ctype==0 || ctype==4 || len==0 || len%3!=0 || len>768) { ok = false; break;}
            if (ctype==3 && len/3 > (1u<<pdepth)) { ok = false; break;}    // ビット深度に対して過大なパレット
            plte = true;
        }
        else if (is_idat) {
            if (idat_end || (ctype==3 && !plte)) { ok = false; break;}      // IDAT は連続すること
            if (zend) {                                                     // zlib データの終わりの後の IDAT は，長さ 0 の場合だけ許可する
                if (len!=0) { ok = false; break;}
                pos += 12;
                continue;
            }
            idat = true;
            zs.next_in  = (Bytef*)data;
            zs.avail_in = (uInt)len;
            while (ok && zs.avail_in>0) {
                unsigned char out[65536];
                zs.next_out  = out;
                zs.avail_out = sizeof(out);
                int zr = inflate(&zs, Z_NO_FLUSH);
                size_t produced = sizeof(out) - zs.avail_out;
                if (zr!=Z_OK && zr!=Z_STREAM_END) { ok = false; break;}
                if ((uint64_t)produced > expect - got) { ok = false; break;}    // 画像の大きさを超える
                // 各行の先頭のフィルタの種類（0～4）
                size_t q = 0;
                while (q<produced) {
                    if (off==0 && out[q]>4) { ok = false; break;}
                    uint64_t step = rowlen[pass] - off;
                    if (step>(uint64_t)(produced - q)) step = produced - q;
                    q += (size_t)step;
                    off += step;
                    if (off==rowlen[pass]) {
                        off = 0;
                        if (++row==rows[pass]) { row = 0; pass++;}
                        if (pass>=rows.size() && q<produced) { ok = false; break;}
                    }
                }
                got += produced;
                if (zr==Z_STREAM_END) {
                    zend = true;
                    if (zs.avail_in>0) ok = false;      // zlib データの後に余分なデータ
                    break;
                }
                if (produced==0 && zr==Z_OK && zs.avail_in>0 && zs.avail_out>0) { ok = false; break;}   // 進まない
            }
        }
        pos += 12 + (size_t)len;
    }
    if (zinit) inflateEnd(&zs);
    return (ok && ihdr && idat && iend && zend && got==expect && pos==n);
}


/*
PNG を検査する．独自の構造の検査（is_valid_png_structure()）の後，libpng で最後まで読む（check_png_by_libpng()）．
*/
static bool  is_valid_png_data(const std::vector<unsigned char>& d)
{
    if (!is_valid_png_structure(d)) return false;
#ifdef ENABLE_PNG
    if (!check_png_by_libpng(d)) return false;
#endif
    return true;
}


/*
TGA の構造を検査する．カラーマップ無しの種類 2, 3（非圧縮），10, 11（RLE 圧縮），幅・高さ > 0．
ビット数は，True Color（2, 10）が 16/24/32，Grayscale（3, 11）が 8/16（グレー＋アルファ．JunkBox_Lib の TGA 出力と同じ）．
非圧縮は画素データの大きさ，RLE は全てのパケットの範囲と画素数を確認する．サイズの計算は uint64_t で行う．
画素データの後のデータ（TGA 2.0 の拡張領域・フッタ等）は許可する．
*/
static bool  is_valid_tga_data(const std::vector<unsigned char>& d)
{
    size_t n = d.size();
    if (n<18) return false;
    unsigned int idlen = d[0];
    unsigned int cmap  = d[1];
    unsigned int kind  = d[2];
    uint64_t xs = (uint64_t)d[12] | ((uint64_t)d[13]<<8);
    uint64_t ys = (uint64_t)d[14] | ((uint64_t)d[15]<<8);
    unsigned int bpp = d[16];
    if (cmap!=0 || xs==0 || ys==0) return false;
    if (kind==2 || kind==10) {              // True Color
        if (bpp!=16 && bpp!=24 && bpp!=32) return false;
    }
    else if (kind==3 || kind==11) {         // Grayscale
        if (bpp!=8 && bpp!=16) return false;
    }
    else return false;
    size_t pos = 18 + (size_t)idlen;
    if (pos>n) return false;
    uint64_t pixels = xs*ys;                // <= 65535*65535
    uint64_t pbytes = bpp/8;
    uint64_t rest = (uint64_t)(n - pos);
    if (kind==2 || kind==3) return (pixels*pbytes <= rest);     // 非圧縮

    uint64_t cnt = 0;                       // RLE
    while (cnt<pixels) {
        if (pos>=n) return false;
        unsigned int c = d[pos++];
        uint64_t k = (uint64_t)(c & 0x7f) + 1;
        if (k>pixels - cnt) return false;   // 画素数を超えるパケット
        uint64_t need = (c & 0x80) ? pbytes : k*pbytes;
        if (need>(uint64_t)(n - pos)) return false;
        pos += (size_t)need;
        cnt += k;
    }
    return true;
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


// 1バイト以上読める通常のファイルか（通常のテクスチャのキャッシュの検査．C-04, D-03）．
// 0バイトのファイルと読めないファイルは false（キャッシュとして使わない）．
static bool  is_nonempty_readable_file(const char* path)
{
    if (path==NULL) return false;
    FILE* fp = fopen(path, "rb");
    if (fp==NULL) return false;
    int c = fgetc(fp);
    bool ok = (c!=EOF);
    fclose(fp);
    return ok;
}


// パスの状態（D-03）．JunkBox_Lib の file_exist() は fopen() の成否なので，パスの存在の確認には使わない．
#define  OART_PATH_NONE     0       // 存在しない（ENOENT, ENOTDIR）
#define  OART_PATH_FILE     1       // 通常のファイル
#define  OART_PATH_OTHER    2       // ディレクトリ等の通常のファイルでないもの（リンク先の無いシンボリックリンクを含む）
#define  OART_PATH_ERROR   -1       // 調べられない（権限が無い等）

static int  texture_path_state(const char* path)
{
    if (path==NULL) return OART_PATH_ERROR;
    struct stat st;
    errno = 0;
    if (stat(path, &st)==0) {
        return ((st.st_mode & S_IFMT)==S_IFREG) ? OART_PATH_FILE : OART_PATH_OTHER;
    }
    int err = errno;
    if (err==ENOENT || err==ENOTDIR) {
#ifndef WIN32
        struct stat ls;
        if (lstat(path, &ls)==0) return OART_PATH_OTHER;   // リンク先の無いシンボリックリンク
#endif
        return OART_PATH_NONE;
    }
    return OART_PATH_ERROR;
}


// ファイルを削除する（D-03）．unlink() が成功した場合と，失敗の理由が ENOENT（存在しない）の場合だけ true．
// 権限が無い，ディレクトリ，共有違反（Windows では EACCES）等の失敗は false．
static bool  remove_texture_file(const char* path)
{
    if (path==NULL) return false;
    errno = 0;
    if (unlink(path)==0) return true;
    int err = errno;        // unlink() の直後に保存する
    errno = err;            // 呼び出し側でメッセージに使えるように戻す
    return (err==ENOENT);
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

