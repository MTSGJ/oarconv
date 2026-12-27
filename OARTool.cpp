/**
@brief  OpenSimの OAR用ツール

@file   OARTool.cpp
@author Fumi.Iseki 
@date   2014 10/5
*/

#include "OARTool.h"

#include <new>
#include <climits>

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
    while (lp!=NULL) {
        num++;
        if (num>=startnum && num<=stopnum) {
            //
            char* file_path = (char*)lp->ldat.val.buf;
            void* solid = generateSolidData(dataFormat, file_path, num, useBrep, command);
            outputSolidData(dataFormat, get_file_name(file_path), solid);
            freeSolidData(dataFormat, solid);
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
    while (lp!=NULL) {
        if (num==objlist[cnt]) {
            //
            char* file_path = (char*)lp->ldat.val.buf;
            void* solid = generateSolidData(dataFormat, file_path, num + 1, useBrep, command);
            outputSolidData(dataFormat, file_path, solid);
            freeSolidData(dataFormat, solid);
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
    tXML* sxml = xml_parse_file(fname);
    if (sxml!=NULL) {
        shapes = CreatePrimBaseShapesFromXML(sxml, assetsFiles, &shno); // Shapeデータ．shnoはデータの数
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
void  OARTool::outputSolidData(int format, const char* fname, void* solid)

それぞれの形式の SOLIDデータからファイルを出力する．
出力先は 大域変数 pathOUT, pathPTM で指定されたディレクトリ．

@param format   出力用データフォーマット
@param fname    出力ファイル名
@param solid    出力データ
@param affine   アフィン変換 (solid->affineTrans)
*/
void  OARTool::outputSolidData(int format, const char* fname, void* solid)
{
    DEBUG_MODE {
        PRINT_MESG("OARTool::outputSolidData: start.\n");
        if (solid==NULL) PRINT_MESG("OARTool::outputSolidData: solid data is NULL. return.\n");
    }
    if (solid==NULL || fname==NULL) return;
    //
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
        dae->outputFile((char*)out_fname.buf, (char*)out_path.buf, XML_SPACE_FORMAT);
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
        obj->outputFile((char*)out_fname.buf, (char*)out_path.buf, OART_DEFAULT_TEX_DIR, OART_DEFAULT_MTL_DIR);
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
        gltf->outputFile((char*)out_fname.buf, (char*)out_path.buf, OART_DEFAULT_TEX_DIR, OART_DEFAULT_BIN_DIR);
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
        fbx->outputFile((char*)out_fname.buf, (char*)pathOUT.buf, OART_DEFAULT_TEX_DIR, OART_DEFAULT_BIN_DIR);
    }

    // STL
    else if (format==JBXL_3D_FORMAT_STL_A || format==JBXL_3D_FORMAT_STL_B) {
        BrepSolidList* stl = (BrepSolidList*)solid;
        bool ascii = true;
        if (format==JBXL_3D_FORMAT_STL_B) ascii = false;
        out_path = dup_Buffer(pathOUT);
        stl->outputFile((char*)out_fname.buf, (char*)out_path.buf, ascii);
    }

    free_Buffer(&out_path);
    free_Buffer(&out_fname);
    return;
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


/**
int  OARTool::ConvertTexture(const char* texture, const char* add_name, const char* ext_name, const char* dist, const char* comformat)

@param texture    コンバート元データのUUID．
@param add_name   コンバート先ファイル名の追加文字列．
@param ext_name   コンバート先ファイル名の拡張子． "." 付き
@param dist       コンバート先のパス．
@param comformat  内部処理が失敗した場合の外部処理コマンド．NULL の場合はデフォルトを使用する．
*/
int  OARTool::ConvertTexture(const char* texture, const char* add_name, const char* ext_name, const char* dist, const char* comformat)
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

    // 下記 if文をコメントアウトすると上書き可（ただし凄く遅い）
    if (file_exist((char*)outpath.buf)) {
        ret = OART_TEXCNVT_NORMAL;
    }
    else {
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
                int cpsz = copy_file(path, (char*)outpath.buf);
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
                    if (vp.zs>0) {
                        if (textureFormat==JBXL_TEXTURE_TGA) {
                            //TGAImage tga = MSGraph2TGAImage(vp, true);
                            TGAImage tga = MSGraph2TGAImage(vp, false);
                            int err = writeTGAFile((char*)outpath.buf, &tga);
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
                            int err = writePNGFile((char*)outpath.buf, &png);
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
                if (!converted && (!is_safe_command_arg(path) || !is_safe_command_arg((char*)outpath.buf))) {
                    PRINT_MESG("OARTool::ConvertTexture: ERROR: file name includes unsafe character. external command is not executed. [%s]\n", path);
                    ret = OART_TEXCNVT_CNVT_ERR;
                }
                else if (!converted) {
                    PRINT_MESG("OARTool::ConvertTexture: RETRY: convert %s to %s\n", path, (char*)outpath.buf);
                    //
                    char command[LMESG];
                    memset(command, 0, LMESG);
                    if (comformat!=NULL) {
                        snprintf(command, LMESG-1, comformat, path, (char*)outpath.buf);
                    }
                    else {
                        snprintf(command, LMESG-1, OART_JP2_DECOMP_COM, path, (char*)outpath.buf);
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
                            DWORD ret = WaitForSingleObject(pinfo.hProcess, INFINITE);
                            CloseHandle(pinfo.hProcess);
                            if (ret!=WAIT_OBJECT_0) err = 1;
                        }
                        else {
                            DEBUG_MODE PRINT_MESG("OARTool::ConvertTexture: ERROR: CreateProcess error (%lu).\n", GetLastError());
                            err = 1;
                        }
                    #else
                        DEBUG_MODE PRINT_MESG("OARTool::ConvertTexture: convert command: %s\n", command);
                        int rslt = system(command);
                        err = WEXITSTATUS(rslt);
                    #endif
                    if (err!=0) {
                        PRINT_MESG("OARTool::ConvertTexture: ERROR: texture %s convert error (%d).\n", texture, err);
                        ret = OART_TEXCNVT_CNVT_ERR;
                    }
                    else {
                        if (file_exist((char*)outpath.buf)) {
                            PRINT_MESG("OARTool::ConvertTexture: SUCCESS: texture %s is converted.\n", texture);
                            ret = OART_TEXCNVT_NORMAL;
                        }
                        else {
                            PRINT_MESG("OARTool::ConvertTexture: ERROR: texture %s convert error.\n", texture);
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
    free_Buffer(&outpath);

    return ret;
}

