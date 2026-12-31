#ifndef  __JBXL_OAR_TOOL_H_
#define  __JBXL_OAR_TOOL_H_

/**
@brief OpenSimの OAR用ツール

@file    OARTool.h
@author  Fumi.Iseki 
@date    2026/12/29
*/

#include "tools++.h"
#include "xtools.h"
#include "txml.h"
#include "Gdata.h"

#include "Jpeg2KTool.h"
#include "TgaTool.h"
#include "BrepLib.h"

#include "MeshMaker.h"
#include "GeneralTool.h"
#include "TreeTool.h"
#include "AvatarTool.h"
#include "TerrainTool.h"
#include "LogDocTool.h"

#include "OARGlobal.h"


namespace  jbxl {


#ifdef WIN32
  #define  OART_JP2_DECOMP_COM      "opj_decompress.exe -i \"%s\" -o \"%s\" -allow-partial"
#else
  // Linux 等: コマンドは絶対パスで指定せず，system()（/bin/sh）が実行環境の PATH に従って検索する（E-05）．
  // OpenJPEG 2.x は opj_decompress，1.x は j2k_to_image（OPENJPEG_VER で選択する．別のコマンドに自動的に切り替えない）．
  #if OPENJPEG_VER >= JP2K_VER_20
    #define  OART_JP2_DECOMP_COM    "opj_decompress -i \"%s\" -o \"%s\"  -allow-partial >/dev/null 2>&1"
  #else
    #define  OART_JP2_DECOMP_COM    "j2k_to_image -i \"%s\" -o \"%s\" >/dev/null 2>&1"
  #endif
#endif
#define  OART_JP2_REPAIR_EXTN       ".repair_temp.jp2"

#define  OART_FLAGS_PHANTOM         "Phantom"

//#define  OART_JOINT_TEMPLATE_FILE   "f53b84ae-322f-455d-9447-457e8a4e22ec"
#define  OART_JOINT_TEMPLATE_FILE   "f5df7c06-6636-44c1-8406-68da93408cde"


// Texture Convert ERROR for ConvertTexture()
#define  OART_TEXCNVT_NORMAL        1
#define  OART_TEXCNVT_UNKNOWN       0
#define  OART_TEXCNVT_NULL_ERR      -1      // データがNULL
#define  OART_TEXCNVT_COPY_ERR      -100    // コピーモードで失敗
#define  OART_TEXCNVT_INVD_ERR      -101    // 無効なファイル
#define  OART_TEXCNVT_CNVT_ERR      -102    // 変換エラー
#define  OART_TEXCNVT_DSTRY_ERR     -103    // ファイルが壊れている
#define  OART_TEXCNVT_LOST_ERR      -200    // Texture が無い
#define  OART_TEXCNVT_ZERO_ERR      -201    // Texture のサイズが 0
#define  OART_TEXCNVT_WRITE_ERR     -300    // 書き込みエラー

#define  OART_TEXCNVT_ALT_TEXTURE   "89556747-24cb-43ed-920b-47caed15465f"      // 木目画像


// ExtractTar() で今回の tar から書き込んだ OAR データの数（GetDataInfo() で使用する）
typedef struct {
    bool  archive;              // archive.xml
    int   settings;             // settings/*.xml
    int   terrains;             // terrains/*.r32
    int   objects;              // objects/ 以下の *.xml
} OARTarInfo;

///////////////////////////////////////////////////////////////////////////////////////
// OARTool
//

class OARTool
{
public:
    Buffer regionName;          //

    bool   isMegaRegion;        //
    int    majorVersion;        // OAR format major version
    int    minorVersion;        // OAR format minor version
    int    xsize, ysize;        //
    float  waterHeight;         //

private:
    Buffer pathOAR;             // OAR directory
    Buffer pathOUT;             // Output directory for output
    Buffer pathSLD;             // Solid (with Collider) directory
    Buffer pathPTM;             // Phantom directory
    Buffer pathTRR;             // Terrain directory
    //Buffer pathTEX;             // Texture directory
    Buffer pathAST;             // Adding assets directory

    Vector<double> terrainShift;// Terrain座標

    tList* settingsFiles;       // Files list in settings
    tList* terrainsFiles;       // Files list in terrains
    tList* landdataFiles;       // Files list in landata    
    tList* assetsFiles;         // Files list in assets     
    tList* objectsFiles;        // Files list in objects

    Buffer tarPrefix;           // 最後に ExtractTar() で展開したディレクトリ（'/' 区切り）．展開していなければ空
    OARTarInfo tarInfo;         // 最後に ExtractTar() で今回の tar から書き込んだ OAR データの数

    TerrainTool* terrain;       // pointer to TerrainTool
    TreeTool treeTool;
    AvatarTool avatarTool;

    // 非メッシュアバター（--noavatar で無効）の生成要求．generateSolidData() で集め，generateAvatarData() で処理する．
    struct AvatarRequest {
        std::string      notecard;      // 外見ノートカードのパス
        std::string      asset;         // ノートカードのアセットの UUID（出力ファイル名に使う）
        AvatarPlacement  place;         // ノートカードを持つプリムの位置等
    };
    std::vector<AvatarRequest> avatarRequests;

public:
    int    terrainNum;          // 構築した TerrainTool の数（terrain の要素の数．ReadTerrainData() で決まる）
    int    terrainExpectedNum;  // GetDataInfo() で得た地形（terrains ファイル）の予定数．ReadTerrainData() はこの数を構築する
    int    objectsNum;
    int    outputErrorNum;      // 出力に失敗した論理出力の数（全ての形式．OBJ+MTL 等も 1 と数える．ClearOutputErrorNum() で 0 にする）

public:
    bool   forUnity4;           // Unity4.x 用
    bool   forUnity5;           // Unity5.x 用
    bool   forUnity;            // Unityサポート
    bool   forUE;               // Unreal Engine

public:
    OARTool(void) { init();}
    virtual ~OARTool(void) {}

    void   init(void);
    void   free(void);

    void   clear_terrain(void);
    void   clear_region_info(void); // 前回の OAR のリージョン情報（大きさ，メガリージョン，版，名前等）を init() の値に戻す
    void   clear_path(void);
    void   clear_list(void);

    char*  get_outpath(void);
    void   set_outpath(char* path);

    void   setUnity4(bool); 
    void   setUnity5(bool);
    void   setUnity(bool);
    void   setUE(bool);

private:
    int    engine;
    int    dataFormat;
    int    textureFormat;
    bool   noOffset;        // UE用 縮退
    bool   procJoints;
    bool   lindenTree;      // リンデンツリー（ビューアーと同じ形状の木）を生成する
    bool   systemAvatar;    // 外見ノートカードから非メッシュアバターを出力する（既定は true．CLI の --noavatar，GUI の「アバターを出力しない」で false）

public:
    void   SetPathInfo(const char* oardir, const char* outdir, const char* astdir);
    void   ChangePathInfo(const char* oardir, const char* outdir, const char* astdir);
    bool   GetDataInfo(void);
    void   MakeOutputFolder(void);
    void   RmTextureFolder(void);

    void   SetEngine(int e);
    void   SetDataFormat(int f) { dataFormat = f; }
    void   SetTextureFormat(int f) { textureFormat = f; }
    void   SetNoOffset(bool b){ noOffset = b; }
    void   SetProcJoints(bool b){ procJoints = b; }
    void   SetLindenTree(bool b){ lindenTree = b; }
    void   SetSystemAvatar(bool b){ systemAvatar = b; }
    void   SetOutPath(char* path) { set_outpath(path);}

    int    GetEngine(void) { return engine;}
    int    GetDataFormat(void) { return dataFormat;}
    int    GetTextureFormat(void) { return textureFormat;}
    char*  GetTextureExtension(void) { return get_graphic_extension(textureFormat);}  // not free
    bool   GetNoOffset(void) { return noOffset;}
    bool   GetProcJoints(void) { return procJoints;}
    bool   GetLindenTree(void) { return lindenTree;}
    bool   GetSystemAvatar(void) { return systemAvatar;}
    tList* GetObjectsList(void) { return objectsFiles;}
    char*  GetOutPath(void) { return get_outpath(); }   // not free
    int    GetOutputErrorNum(void) { return outputErrorNum;}
    void   ClearOutputErrorNum(void) { outputErrorNum = 0;}

    Buffer ExtractOAR(Buffer oarfile, mode_t mode);
    int    ExtractTar(Buffer dec, Buffer prefix, mode_t mode);
    static int CountTarFiles(Buffer dec);    // tar データを検証し，エントリ数を返す（負数はエラー）

    // DAE/OBJ/STL/glTF
    int    GenerateObjectFromDataIndex(int startnum=1, int stopnum=-1, bool useBrep=false, char* command=NULL);
    int    GenerateObjectFromDataList(int* objlist, int objnum, bool useBrep=false, char* command=NULL);
    void   GenerateObjectFromDataFile(char* fname, bool useBrep=false, char* command=NULL);

    // オブジェクト データ
    void*  generateSolidData(int format, const char* fname, int num=1, bool useBrep=false, char* command=NULL);
    bool   outputSolidData(int format, const char* fname, void* solid);
    void   freeSolidData(int format, void* solid);
    int    generateAvatarData(int format, const char* fname, bool useBrep=false, char* command=NULL);

    bool   isRequiredTexture(int format) { return (format!=JBXL_3D_FORMAT_STL_A && format!=JBXL_3D_FORMAT_STL_B);} 
    int    ConvertTexture(const char* texture, const char* addname, const char* exename, const char* path=NULL, const char* command=NULL, bool bake=false);
    PrimBaseShape  getAbstractObject(const char* fname);

    // Terrain
    void   SetTerrainShift(Vector<float> vt) { terrainShift = vt;}
    void   SetTerrainShift(float x, float y, float z) { terrainShift.set(x, y, z);}

    int    ReadTerrainData(void);       // 戻り値: JBXL_NORMAL，負数はエラー（確保失敗，構築数の不足）
    int    GenerateTerrainDataFile(void);

    void   SetTerrainTextureScale(float sc) { if(terrain!=NULL) for(int i=0; i<terrainNum; i++) terrain[i].set_scale((float)sc);}
        // SetTerrainTextureScale() は ReadTerrainData() と GenerateTerrainDataFile() の間で呼ぶこと．

    // Tree
    TreeTool* GetTreeTool(void) { return &treeTool;}

//  CVCounter* counter;
};


}

#endif
