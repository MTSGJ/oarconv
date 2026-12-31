#ifndef  __JBXL_OS_TERRAIN_TOOL_H_
#define  __JBXL_OS_TERRAIN_TOOL_H_

/**
@brief OpenSimの Terrain用ツール

@file    TerrainTool.h
@author  Fumi.Iseki 
@date    2026/12/22
*/

#include "tools++.h"
#include "xtools.h"
#include "txml.h"

#include "ContourBaseData.h"
#include "Gdata.h"
#include "BrepLib.h"

#include "LogDocTool.h"
#include "MeshMaker.h"
#include "GeneralTool.h"

#include "OARGlobal.h"

#include "noise.h"


namespace  jbxl {


#define  TRNT_TEXTURE_SIZE          4096
#define  TRNT_REGION_UNIT           256         ///< 地形のサブリージョンの大きさ (m)．リージョンの大きさはこの倍数であること
#define  TRNT_DEFAULT_TEX_SCALE     12.0f       ///< テクスチャの繰り返しの周期 (m)．SL Viewer の RenderTerrainScale の既定値
#define  TRNT_INVALID_WATER_HEIGHT  0.0f        ///< WaterHeight が不正な場合の値 (m)．要素が無い場合（従来の欠損値）と同じ

#define  TRNT_DEFAULT_START_HEIGHT  10.0f       ///< ElevationLowXX（テクスチャの開始高度 L）が無い・不正な場合の値 (m)
#define  TRNT_DEFAULT_HEIGHT_RANGE  60.0f       ///< ElevationHighXX（テクスチャの高度範囲 R）が無い・不正・0以下の場合の値 (m)

#define  TRNT_NOISE_SEED            42          ///< 高度に加えるノイズの seed
#define  TRNT_NOISE_XY_SCALE        4.9215      ///< ノイズの座標のスケール (m)（SL Viewer の generateHeights() の xyScale）

// 四隅の添字（OpenSim の RegionHandshake の 00=SW，10=SE，01=NW，11=NE に対応する地理的な四隅）
#define  TRNT_CORNER_SW             0
#define  TRNT_CORNER_SE             1
#define  TRNT_CORNER_NW             2
#define  TRNT_CORNER_NE             3



///////////////////////////////////////////////////////////////////////////////////////
// Terrain Tool Class
//

class TerrainTool
{
public:
    Buffer terrainName;     // Terrain name

    int    xsize;           // Region X size
    int    ysize;           // Region Y size
    int    x_region_num;    // X Region Number
    int    y_region_num;    // Y Region Number
    //int    region_num;      // Region Number
    float  scale;           // Texture Scale

    int    engine;
    int    dataFormat;      //
    int    textureFormat;
    bool   noOffset;

    MSGraph<float> r32;      // r32 data

    Buffer texture[4];
    Buffer defaultTexture[4];

    // 高度によるテクスチャの合成（SL Viewer と同じ）．添字は TRNT_CORNER_SW/SE/NW/NE
    float  startHeight[4];   // 四隅のテクスチャの開始高度 L (m)．OAR の ElevationLowXX
    float  heightRange[4];   // 四隅のテクスチャの高度範囲 R (m)．OAR の ElevationHighXX（High - Low ではない）

    float  waterHeight;      // Water Height

    PerlinNoise2D noise;     // 高度に加えるノイズ（seed は TRNT_NOISE_SEED）
    bool   noiseEnabled;     // ノイズを加えるか？（試験用．通常は true）
    double noiseOriginX;     // ノイズの座標の起点 (m)．グリッド上のリージョンの絶対位置．OAR からは分からないので既定は 0
    double noiseOriginY;
    bool   directTexture;    // 全体の画像を作らずにサブリージョンごとに画素を計算するか？（試験用．通常は false）

public:
    TerrainTool(char* name, int xs = 256, int ys = 256) { init(name, xs, ys);}
    virtual ~TerrainTool(void) {}

    void   init(char* name, int xs = 256, int ys = 256);
    void   free(void);

    void   set_size (int xs, int ys) { xsize = xs; ysize = ys;}
    void   set_scale(float sc);

    float  height(int x, int y) { return r32.gp[(r32.ys - 1 - y)*r32.xs + x];}     // y は北が 0（画像の行）
    float  height_sn(int x, int y) { return r32.gp[y*r32.xs + x];}                  // y は南が 0（OpenSim の座標）
    float  water_height(void)   { return waterHeight;}

public:
    void   SetEngine(int e) { engine = e;}
    void   SetDataFormat(int f) { dataFormat = f;}
    void   SetTextureFormat(int f) { textureFormat = f;}
    void   SetNoOffset(bool b) { noOffset = b;}

    char*  GetTextureExtension(void) { return get_graphic_extension(textureFormat);}

    void   ReadSettings(const char* path);
    int    ReadHeightData(const char* path);                                // 失敗した場合は標高データが空になる（以前のデータを残さない）
    bool   IsSupportedRegionSize(void);                                     // 256m 単位の正方形・矩形か
    bool   CheckTerrainData(const char* func);                              // 地形を生成できる状態か（できない場合はエラーを表示する）

    int    GenerateTexture(tList* assets, const char* outpath);
    int    GenerateTerrain(const char* outpath, Vector<double> offset);    // 戻り値: 生成したサブリージョンのメッシュの数

    void   SetNoiseOrigin(double x, double y) { noiseOriginX = x; noiseOriginY = y;}   // 起点が分かる場合に設定する
    void   SetNoiseEnabled(bool b) { noiseEnabled = b;}
    void   SetDirectTexture(bool b) { directTexture = b;}

    // 高度による合成値（x, y は OpenSim のリージョン座標 (m)．東が X，北が Y）
    double GetStartHeight(double x, double y);              // 四隅の L を双線形補間した値
    double GetHeightRange(double x, double y);              // 四隅の R を双線形補間した値（0以下の隅は既定値に置換済みであること）
    double GetNoiseHeight(double x, double y);              // ノイズによる高度の補正 n (m)
    MSGraph<float>  GenerateCompositionMap(void);           // 高さのグリッド上の合成値 c のマップ（南が y=0）

    int    GetDioramaMode(void);
    MSGraph<uByte>  GenerateDioramaTexture (MSGraph<uByte>* vp, int mode);
    MSGraph<uByte>  GenerateWeightedTexture(MSGraph<uByte>* vp, MSGraph<float>* cmap);

    void   TexturePixelPosition(int gi, int gj, int x_lsize, int y_lsize, double* x, double* y);    // 画素の中心のリージョン座標
    void   WeightedTexturePixel(MSGraph<uByte>* vp, MSGraph<float>* cmap, int gi, int gj, int x_lsize, int y_lsize, uByte* rgb);  // 合成テクスチャの 1画素 (RGB)
};



///////////////////////////////////////////////////////////////////////////////////////

double TerrainBilinear(const float* corner, double u, double v);                       // 四隅の値の双線形補間（u は東向き，v は北向き．0～1）
double TerrainComposition(double h, double n, double start, double range);             // c = clamp(4*(h+n-L)/R, 0, 3)
double TerrainNoiseHeight(const PerlinNoise2D* pn, double x, double y);                // ノイズによる高度の補正 n（x, y は起点を含む座標 (m)）
double TerrainCompositionAt(MSGraph<float>* cmap, double x, double y);                 // 合成値のマップの双線形補間
void   TerrainLayerWeight(double c, int* i, int* j, double* f);                        // 合成値 c から隣接する 2層 i, j と重み f
double TerrainTextureSample(MSGraph<uByte>* vp, double s, double t, int col);          // テクスチャの繰り返しと双線形補間による値
int    TerrainWrapIndex(long long v, int n);                                           // 添字 v を 0～n-1 に繰り返す（範囲安全）
float  TerrainTextureScale(double val, bool* valid=NULL);                              // テクスチャの周期の入力値を float に（不正なら既定値）
float  TerrainTextureScaleFromString(const char* str, bool* valid=NULL);               // テクスチャの周期の文字列を float に（文字列全体を検査．不正なら既定値）
bool   IsFiniteContourBaseData(ContourBaseData* facet);                                // 頂点，法線，UV が全て有限か


}

#endif

