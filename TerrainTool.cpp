/**
@brief  OpenSimの Terrain用ツール

@file   TerrainTool.cpp
@author Fumi.Iseki 
@date   2026/12/30
*/

#include "TerrainTool.h"

#include <climits>
#include <cfloat>
#include <cmath>

#ifdef WIN32
    #include "WinDisPatcher.h"      // JunkBox_Win_Lib
#endif


using namespace jbxl;


//
// MSGraph の確保（xs*ys*zs*sizeof(T)）と画素の添字の計算が int でオーバーフローしない画像サイズか？
// JunkBox_Lib の isValidMSGraphSize()（MSGraph::getm() と同じ検査）．画素数 xs*ys*zs が INT_MAX 以下．
//
static bool  is_valid_image_size(long long xs, long long ys, long long zs)
{
    return isValidMSGraphSize(xs, ys, zs, sizeof(uByte));
}


///////////////////////////////////////////////////////////////////////////////////////////////
//

void  TerrainTool::init(char* name, int xs, int ys)
{
    terrainName = make_Buffer_bystr(name);

    xsize = xs;
    ysize = ys;
    x_region_num = xs/256;
    y_region_num = ys/256;
    scale = (float)TRNT_DEFAULT_TEX_SCALE;

    engine        = JBXL_3D_ENGINE_UNITY;
    dataFormat    = JBXL_3D_FORMAT_DAE;
    textureFormat = JBXL_TEXTURE_PNG;
    noOffset      = false;

    r32.init();
    for (int i=0; i<4; i++) texture[i] = init_Buffer();

    defaultTexture[0] = make_Buffer_bystr("b8d3965a-ad78-bf43-699b-bff8eca6c975");      // Terrain Dirt
    defaultTexture[1] = make_Buffer_bystr("abb783e6-3e93-26c0-248a-247666855da3");      // Terrain Grass
    defaultTexture[2] = make_Buffer_bystr("179cdabd-398a-9b6b-1391-4dc333ba321f");      // Terrain Mountain
    defaultTexture[3] = make_Buffer_bystr("beb169c7-11ea-fff2-efe5-0f24dc881df2");      // Terrain Rock

    for (int i=0; i<4; i++) {
        startHeight[i] = TRNT_DEFAULT_START_HEIGHT;
        heightRange[i] = TRNT_DEFAULT_HEIGHT_RANGE;
    }

    waterHeight = 20.0f;

    perlin_noise2d_init(&noise, TRNT_NOISE_SEED);      // 確保は行わない（失敗しない）
    noiseEnabled  = true;
    noiseOriginX  = 0.0;
    noiseOriginY  = 0.0;
    directTexture = false;
}


//
// テクスチャの繰り返しの周期 (m)．0以下，有限でない場合は既定値にする．
//
void  TerrainTool::set_scale(float sc)
{
    if (!std::isfinite(sc) || sc<=0.0f) {
        PRINT_MESG("TerrainTool::set_scale: WARNING: invalid texture scale (%f). use default value %f\n", sc, TRNT_DEFAULT_TEX_SCALE);
        sc = (float)TRNT_DEFAULT_TEX_SCALE;
    }
    scale = sc;
}


//
void  TerrainTool::free(void)
{
    r32.free();

    free_Buffer(&terrainName);

    for (int i=0; i<4; i++) {
        free_Buffer(&texture[i]);
        free_Buffer(&defaultTexture[i]);
    }
}


//
// 高度の設定（ElevationLowXX, ElevationHighXX）を読む．
// 要素が無い場合は既定値 defval．数値でない，有限でない，float の範囲外（|val|>FLT_MAX）の場合は警告して既定値にする．
// float への変換の前に範囲を確認する（範囲外の double から float への変換は未定義動作）．
// 負の値，0 は有限ならそのまま返す（R が 0以下の場合の扱いは合成時に決める．ジオラマの判定で 0 を使うため）．
//
static float  read_elevation_setting(tXML* xml, const char* name, float defval)
{
    char tag[LNAME];
    snprintf(tag, LNAME, "<RegionSettings><GroundTextures><%s>", name);

    char* str = get_xml_char_content_bystr(xml, tag);
    if (str==NULL) {
        DEBUG_MODE PRINT_MESG("TerrainTool::ReadSettings: %s is not found. use default value %f\n", name, defval);
        return defval;
    }
    double val = 0.0;
    if (!str_to_double_finite(str, &val) || !std::isfinite(val) || val>(double)FLT_MAX || val<-(double)FLT_MAX) {
        PRINT_MESG("TerrainTool::ReadSettings: WARNING: invalid value of %s [%s]. use default value %f\n", name, str, defval);
        return defval;
    }
    return (float)val;
}


// 水面の高さ（WaterHeight）を読む．要素が無い場合は従来どおり 0.0（get_xml_float_content_bystr() と同じ）．
// 文字列全体が数値でない，有限でない，float の範囲外の値は，警告して欠損と同じ 0.0 にする（負の値は有効）．
static float  read_water_height(tXML* xml)
{
    const char* tag = "<RegionSettings><Terrain><WaterHeight>";
    char* str = get_xml_char_content_bystr(xml, tag);
    if (str==NULL) return 0.0f;

    double val = 0.0;
    if (!str_to_double_finite(str, &val) || !std::isfinite(val) || val>(double)FLT_MAX || val<-(double)FLT_MAX) {
        PRINT_MESG("TerrainTool::ReadSettings: WARNING: invalid value of WaterHeight [%s]. use %f\n", str, (double)TRNT_INVALID_WATER_HEIGHT);
        return TRNT_INVALID_WATER_HEIGHT;
    }
    return (float)val;
}


//
void  TerrainTool::ReadSettings(const char* path)
{
    if (path==NULL) return;

    tXML* xml = xml_parse_file(path);
    if (xml==NULL) {
        PRINT_MESG("TerrainTool::ReadSettings:   ERROR: file read error! [%s]\n", path);
        return;
    }

    char* text[4];
    text[0] = get_xml_char_content_bystr(xml, "<RegionSettings><GroundTextures><Texture1>");
    text[1] = get_xml_char_content_bystr(xml, "<RegionSettings><GroundTextures><Texture2>");
    text[2] = get_xml_char_content_bystr(xml, "<RegionSettings><GroundTextures><Texture3>");
    text[3] = get_xml_char_content_bystr(xml, "<RegionSettings><GroundTextures><Texture4>");
    for (int i=0; i<4; i++) {
        free_Buffer(&texture[i]);
        if (text[i]!=NULL) {
            texture[i] = make_Buffer_bystr(text[i]);
        }
        else {
            texture[i] = dup_Buffer(defaultTexture[i]);
        }           
    }

    // OpenSim は ElevationLowXX を TerrainStartHeight（開始高度 L），ElevationHighXX を TerrainHeightRange（高度範囲 R）として
    // そのまま Viewer に送る（RegionSettingsSerializer.cs, LLClientView.cs）．R は High - Low ではない．
    startHeight[TRNT_CORNER_SW] = read_elevation_setting(xml, "ElevationLowSW",  TRNT_DEFAULT_START_HEIGHT);
    startHeight[TRNT_CORNER_SE] = read_elevation_setting(xml, "ElevationLowSE",  TRNT_DEFAULT_START_HEIGHT);
    startHeight[TRNT_CORNER_NW] = read_elevation_setting(xml, "ElevationLowNW",  TRNT_DEFAULT_START_HEIGHT);
    startHeight[TRNT_CORNER_NE] = read_elevation_setting(xml, "ElevationLowNE",  TRNT_DEFAULT_START_HEIGHT);
    heightRange[TRNT_CORNER_SW] = read_elevation_setting(xml, "ElevationHighSW", TRNT_DEFAULT_HEIGHT_RANGE);
    heightRange[TRNT_CORNER_SE] = read_elevation_setting(xml, "ElevationHighSE", TRNT_DEFAULT_HEIGHT_RANGE);
    heightRange[TRNT_CORNER_NW] = read_elevation_setting(xml, "ElevationHighNW", TRNT_DEFAULT_HEIGHT_RANGE);
    heightRange[TRNT_CORNER_NE] = read_elevation_setting(xml, "ElevationHighNE", TRNT_DEFAULT_HEIGHT_RANGE);
    waterHeight = read_water_height(xml);

    del_all_xml(&xml);
    return;
}


/**
int  TerrainTool::ReadHeightData(const char* path)

標高データ（r32．xsize x ysize の float，南の行から）を読み込む．
読み込みを始める前に，以前の標高データを破棄する．失敗した場合は標高データが空のままになり，
GenerateTexture()，GenerateTerrain() は地形を生成しない（以前のデータで生成しない）．

@retval JBXL_NORMAL           成功．
@retval JBXL_ARGS_ERROR       path が NULL．
@retval JBXL_FILE_READ_ERROR  ファイルが無い，大きさが合わない，読み込みエラー，途中で終わった，読み込み中に大きくなった．
@retval JBXL_FILE_OPEN_ERROR  ファイルを開けない．
@retval JBXL_MALLOC_ERROR     メモリの確保に失敗した．
@retval JBXL_ERROR            有限でない標高（NaN, Inf）がある．
*/
int  TerrainTool::ReadHeightData(const char* path)
{
    // 以前の標高データは使わない（失敗した場合は空のまま）
    r32.free();

    if (path==NULL) {
        PRINT_MESG("ReadHeightData: ERROR: no terrain file is specified!\n");
        return JBXL_ARGS_ERROR;
    }

    // ファイル長は file_size() の型（unsigned long）のまま判定する．-1, -2 はエラー
    unsigned long sz = file_size(path);
    if (sz==0 || sz==(unsigned long)-1 || sz==(unsigned long)-2) {
        PRINT_MESG("ReadHeightData: ERROR: file read error! [%s]\n", path);
        return JBXL_FILE_READ_ERROR;
    }
    if (!is_valid_image_size(xsize, ysize, (long long)sizeof(float)) ||
        (unsigned long long)sz!=(unsigned long long)xsize*(unsigned long long)ysize*sizeof(float)) {
        PRINT_MESG("ReadHeightData: ERROR: file size missmatch %lu != %dx%dx4 [%s]\n", sz, xsize, ysize, path);
        return JBXL_FILE_READ_ERROR;
    }

    DEBUG_MODE PRINT_MESG("ReadHeightData: reading terrain r32 file %s\n", path);
    FILE* fp = fopen(path, "rb");
    if (fp==NULL) {
        PRINT_MESG("ReadHeightData: ERROR: file open error! [%s]\n", path);
        return JBXL_FILE_OPEN_ERROR;
    }
    r32.getm(xsize, ysize);
    if (r32.isNull()) {
        PRINT_MESG("ReadHeightData: ERROR: no more memory! (%d, %d) [%s]\n", xsize, ysize, path);
        fclose(fp);
        return JBXL_MALLOC_ERROR;
    }
    size_t rs = fread(r32.gp, (size_t)r32.xs*(size_t)r32.ys*sizeof(float), 1, fp);
    bool rerr  = (ferror(fp)!=0);
    bool extra = (rs==1 && fgetc(fp)!=EOF);     // 確認後にファイルが大きくなった場合
    if (!rerr) rerr = (ferror(fp)!=0);
    fclose(fp);
    if (rs!=1 || extra || rerr) {
        if (rerr)       PRINT_MESG("ReadHeightData: ERROR: file read error! [%s]\n", path);
        else if (extra) PRINT_MESG("ReadHeightData: ERROR: file size is changed while reading! [%s]\n", path);
        else            PRINT_MESG("ReadHeightData: ERROR: unexpected end of file! [%s]\n", path);
        r32.free();
        return JBXL_FILE_READ_ERROR;
    }

    // 有限でない標高（NaN, Inf）は不正なデータとする（地形もテクスチャも生成しない）
    long long num = (long long)r32.xs*(long long)r32.ys;
    for (long long i=0; i<num; i++) {
        if (!std::isfinite(r32.gp[i])) {
            PRINT_MESG("ReadHeightData: ERROR: invalid height data (not finite) at (%lld, %lld) [%s]\n", i%r32.xs, i/r32.xs, path);
            r32.free();
            return JBXL_ERROR;
        }
    }
    return JBXL_NORMAL;
}


//
// 地形の生成に対応するリージョンの大きさか（256m 単位の正方形・矩形．x_region_num, y_region_num と整合していること）．
// 256m の倍数でない大きさ（256m 未満を含む）は，サブリージョンの分割とテクスチャの画素の位置が対応しないので生成しない．
//
bool  TerrainTool::IsSupportedRegionSize(void)
{
    if (xsize<TRNT_REGION_UNIT || ysize<TRNT_REGION_UNIT) return false;
    if (xsize%TRNT_REGION_UNIT!=0 || ysize%TRNT_REGION_UNIT!=0) return false;
    if (x_region_num!=xsize/TRNT_REGION_UNIT || y_region_num!=ysize/TRNT_REGION_UNIT) return false;
    return true;
}


//
// 地形を生成できる状態か（対応する大きさで，大きさの合う標高データを読み込んでいる）．できない場合はエラーを表示する．
//
bool  TerrainTool::CheckTerrainData(const char* func)
{
    if (!IsSupportedRegionSize()) {
        PRINT_MESG("%s: ERROR: unsupported region size (%d, %d). the size must be a multiple of %d m. terrain is not generated.\n", func, xsize, ysize, TRNT_REGION_UNIT);
        return false;
    }
    if (r32.isNull() || r32.xs!=xsize || r32.ys!=ysize) {
        PRINT_MESG("%s: ERROR: no height data or size mismatch!\n", func);
        return false;
    }
    return true;
}


//
// 四隅の L を双線形補間した値（x, y はリージョン座標 (m)．u = x/xsize，v = y/ysize）
//
double  TerrainTool::GetStartHeight(double x, double y)
{
    return TerrainBilinear(startHeight, x/xsize, y/ysize);
}


//
// 四隅の R を双線形補間した値（x, y はリージョン座標 (m)）
//
double  TerrainTool::GetHeightRange(double x, double y)
{
    return TerrainBilinear(heightRange, x/xsize, y/ysize);
}


//
// ノイズによる高度の補正 n (m)．x, y はリージョン座標 (m)．起点 (noiseOriginX, noiseOriginY) を加える．
//
double  TerrainTool::GetNoiseHeight(double x, double y)
{
    if (!noiseEnabled) return 0.0;
    return TerrainNoiseHeight(&noise, noiseOriginX + x, noiseOriginY + y);
}


//
// 高さのグリッド (xsize x ysize，1m 間隔) の各点で合成値 c を計算したマップを作る．gp[y*xsize + x]，y は南が 0．
// SL Viewer の LLVLComposition::generateHeights() と同じく，L と R を補間してから，高度とノイズで c を 1回求める．
// R が 0以下の隅は警告して既定値 TRNT_DEFAULT_HEIGHT_RANGE にする（ジオラマの判定（L=R=0）の後に行う）．
// 失敗した場合は空のマップを返す．
//
MSGraph<float>  TerrainTool::GenerateCompositionMap(void)
{
    MSGraph<float> cmap;

    if (r32.isNull() || r32.xs!=xsize || r32.ys!=ysize || xsize<=0 || ysize<=0) {
        PRINT_MESG("TerrainTool::GenerateCompositionMap: ERROR: no height data or size mismatch!\n");
        return cmap;
    }
    if (!isValidMSGraphSize(xsize, ysize, 1, sizeof(float))) {
        PRINT_MESG("TerrainTool::GenerateCompositionMap: ERROR: invalid or too large map size (%d, %d)\n", xsize, ysize);
        return cmap;
    }

    const char* cname[4] = { "SW", "SE", "NW", "NE" };
    for (int i=0; i<4; i++) {
        if (!(heightRange[i]>0.0f)) {
            PRINT_MESG("TerrainTool::GenerateCompositionMap: WARNING: height range of %s is not positive (%f). use default value %f\n", cname[i], heightRange[i], TRNT_DEFAULT_HEIGHT_RANGE);
            heightRange[i] = TRNT_DEFAULT_HEIGHT_RANGE;
        }
    }

    cmap.getm(xsize, ysize);
    if (cmap.isNull()) {
        PRINT_MESG("TerrainTool::GenerateCompositionMap: ERROR: no more memory! (%d, %d)\n", xsize, ysize);
        return cmap;
    }

    for (int y=0; y<ysize; y++) {
#ifdef WIN32
        jbxwl::DisPatcher();
#endif
        for (int x=0; x<xsize; x++) {
            double l = GetStartHeight((double)x, (double)y);
            double r = GetHeightRange((double)x, (double)y);
            double n = GetNoiseHeight((double)x, (double)y);
            cmap.gp[(long long)y*xsize + x] = (float)TerrainComposition((double)height_sn(x, y), n, l, r);
        }
    }
    return cmap;
}


/**
@sa https://polaris.star-dust.jp/pukiwiki/?OpenSim/Diorama2
*/
int  TerrainTool::GetDioramaMode(void)
{
    int mode1 = 0;
    int mode2 = 0;

    if (startHeight[TRNT_CORNER_NW]==0.0 && heightRange[TRNT_CORNER_NW]==0.0) {
        mode1 = 1;
        mode2++;
    }
    if (startHeight[TRNT_CORNER_NE]==0.0 && heightRange[TRNT_CORNER_NE]==0.0) {
        mode1 = 2;
        mode2++;
    }
    if (startHeight[TRNT_CORNER_SW]==0.0 && heightRange[TRNT_CORNER_SW]==0.0) {
        mode1 = 3;
        mode2++;
    }
    if (startHeight[TRNT_CORNER_SE]==0.0 && heightRange[TRNT_CORNER_SE]==0.0) {
        mode1 = 4;
        mode2++;
    }

    if (mode2==4) {
        mode2++;
        return mode2;
    }
    return mode1;
}


//
// Diorama テクスチャの拡大率を決める．
// 従来の倍率 scale で，生成するテクスチャ全体 (x_lsize x y_lsize) を覆う整数サイズの画像になる場合は，従来の倍率を使う．
// そうでない場合は，全体を覆う最小の整数倍率を使う（scalingMSGraph2D() の出力サイズは小数部を切り上げるため，
// 整数サイズになる倍率を使う）．画像の左上の部分が使用される．
//
static double  diorama_scale(MSGraph<uByte> vp, double scale, long long x_lsize, long long y_lsize)
{
    double sx = vp.xs*scale;
    double sy = vp.ys*scale;
    bool keep = (scale>0.0 && sx==(double)(long long)sx && sy==(double)(long long)sy && sx>=(double)x_lsize && sy>=(double)y_lsize);
    if (!keep) {
        long long nx = (x_lsize + vp.xs - 1)/vp.xs;
        long long ny = (y_lsize + vp.ys - 1)/vp.ys;
        scale = (double)Max(nx, ny);
        PRINT_MESG("TerrainTool::scalingDioramaTexture: WARNING: texture size (%d, %d) does not fit. use scale %d\n", vp.xs, vp.ys, (int)scale);
    }
    return scale;
}


//
// Diorama テクスチャを拡大する．
//
static MSGraph<uByte>  scaling_diorama_texture(MSGraph<uByte> vp, double scale, long long x_lsize, long long y_lsize)
{
    MSGraph<uByte> msg;
    if (vp.isNull() || vp.xs<=0 || vp.ys<=0 || vp.zs<=0) return msg;

    scale = diorama_scale(vp, scale, x_lsize, y_lsize);
    double sx = vp.xs*scale;
    double sy = vp.ys*scale;
    if (!is_valid_image_size((long long)sx, (long long)sy, vp.zs)) {
        PRINT_MESG("TerrainTool::scalingDioramaTexture: ERROR: scaled texture size is too large (%.0f, %.0f, %d)\n", sx, sy, vp.zs);
        return msg;
    }

    msg = scalingMSGraph2D(vp, scale);
    return msg;
}


//
// 拡大した Diorama テクスチャの画素 (ii, jj, kk) を，拡大画像を作らずに計算する（大きなリージョン用）．
// scalingMSGraph2D() と同じ双線形補間（JunkBox_Lib の _scaledPixelMSGraph2D()．scalingMSGraph2D() も同じ関数を使う）．
// 引数は GenerateTexture() で画素のループの前に isValidScaledMSGraph2D() 等で検査済み（画素ごとには検査しない）．
//
static uByte  diorama_scaled_pixel(MSGraph<uByte>* vp, double scale, int ii, int jj, int kk)
{
    return _scaledPixelMSGraph2D(vp, scale, ii, jj, kk);
}


//
// Diorama モード 5 の 4枚のテクスチャを 2x2 に並べた画像を作る．失敗した場合は空の画像．
//
static MSGraph<uByte>  combine_diorama_texture(MSGraph<uByte>* vp)
{
    MSGraph<uByte> gd;

    if (vp[0].xs!=vp[1].xs || vp[0].xs!=vp[2].xs || vp[0].xs!=vp[3].xs) return gd;
    if (vp[0].ys!=vp[1].ys || vp[0].ys!=vp[2].ys || vp[0].ys!=vp[3].ys) return gd;
    if (vp[0].zs!=vp[1].zs || vp[0].zs!=vp[2].zs || vp[0].zs!=vp[3].zs) return gd;
    if (!is_valid_image_size(vp[0].xs*2LL, vp[0].ys*2LL, vp[0].zs)) return gd;

    int xo = vp[0].xs;
    int yo = vp[0].ys;
    int xs = xo*2;
    int ys = yo*2;
    int zs = vp[0].zs;
    int po = xo*yo;
    int ps = xs*ys;

    gd.getm(xs, ys, zs);
    if (gd.isNull()) {
        PRINT_MESG("TerrainTool::GenerateDioramaTexture: ERROR: no more memory! (%d, %d, %d)\n", xs, ys, zs);
        return gd;
    }
    gd.color = vp[0].color;

    for (int k=0; k<zs; k++) {
        int posk = k*ps;
        int posn = k*po;
        //
        for (int j=0; j<yo;  j++) {
            int posj = j*xs + posk;
            int posm = j*xo + posn;
            //
            for (int i=0; i<xo; i++) {
                gd.gp[i+posj] = vp[0].gp[i+posm];
            }
            for (int i=xo; i<xs; i++) {
                gd.gp[i+posj] = vp[1].gp[i-xo+posm];
            }
        }
        //
        for (int j=yo; j<ys; j++) {
            int posj = j*xs + posk;
            int posm = (j-yo)*xo + posn;
            //
            for (int i=0; i<xo; i++) {
                gd.gp[i+posj] = vp[2].gp[i+posm];
            }
            for (int i=xo; i<xs; i++) {
                gd.gp[i+posj] = vp[3].gp[i-xo+posm];
            }
        }
    }
    return gd;
}


MSGraph<uByte>  TerrainTool::GenerateDioramaTexture(MSGraph<uByte>* vp, int mode)
{
    MSGraph<uByte> msg;
    if (mode<=0) return msg;

    long long x_lsize = (long long)TRNT_TEXTURE_SIZE * x_region_num;
    long long y_lsize = (long long)TRNT_TEXTURE_SIZE * y_region_num;
    if (!is_valid_image_size(x_lsize, y_lsize, 3)) {
        PRINT_MESG("TerrainTool::GenerateDioramaTexture: ERROR: invalid or too large texture size. region num = (%d, %d)\n", x_region_num, y_region_num);
        return msg;
    }
    //
    if (mode>4) {
        MSGraph<uByte> gd = combine_diorama_texture(vp);
        if (gd.isNull()) return msg;
        msg = scaling_diorama_texture(gd, 4.0, x_lsize, y_lsize);     // 従来の倍率は 4.0
        gd.free();
    }
    else {
        double scale = (double)Max(x_lsize/(float)vp[mode-1].xs, y_lsize/(float)vp[mode-1].ys);    // 従来の倍率
        msg = scaling_diorama_texture(vp[mode-1], scale, x_lsize, y_lsize);
    }
    return msg;
}


MSGraph<uByte>  TerrainTool::GenerateWeightedTexture(MSGraph<uByte>* vp, MSGraph<float>* cmap)
{
    MSGraph<uByte> msg;

    if (!is_valid_image_size((long long)TRNT_TEXTURE_SIZE*x_region_num, (long long)TRNT_TEXTURE_SIZE*y_region_num, 3)) {
        PRINT_MESG("TerrainTool::GenerateWeightedTexture: ERROR: invalid or too large texture size. region num = (%d, %d)\n", x_region_num, y_region_num);
        return msg;
    }
    int x_lsize = TRNT_TEXTURE_SIZE * x_region_num;
    int y_lsize = TRNT_TEXTURE_SIZE * y_region_num;
    msg.getm(x_lsize, y_lsize, 3);
    if (msg.isNull()) {
        PRINT_MESG("TerrainTool::GenerateWeightedTexture: ERROR: no more memory! (%d, %d)\n", x_lsize, y_lsize);
        return msg;
    }

    PRINT_MESG("GenerateWeightedTexture: generating region texture.\n");
    int ps = msg.xs*msg.ys;
    uByte rgb[3];
    for (int j=0; j<y_lsize; j++) {
#ifdef WIN32
        jbxwl::DisPatcher();
#endif
        int jj = j*msg.xs;
        for (int i=0; i<x_lsize; i++) {
            WeightedTexturePixel(vp, cmap, i, j, x_lsize, y_lsize, rgb);
            msg.gp[jj + i]        = rgb[0];
            msg.gp[jj + i + ps]   = rgb[1];
            msg.gp[jj + i + ps*2] = rgb[2];
        }
    }
    return msg;
}


//
// 合成テクスチャ全体（x_lsize x y_lsize．上が北）の画素 (gi, gj) の中心に対応するリージョン座標 (x, y)（東が X，北が Y）．
// 地形メッシュの UV（TerrainMesher）に合わせる．サブリージョン (ri, rj) のメッシュは，UV (0～1) がサブリージョンの
// 0～256m（東端・北端のサブリージョンは 0～255m）に対応し，テクスチャの下端が V=0（南）になる．
// 一括生成とサブリージョンごとの生成で同じ位置になる（画素の位置だけで決まる）．
//
void  TerrainTool::TexturePixelPosition(int gi, int gj, int x_lsize, int y_lsize, double* x, double* y)
{
    int ri = gi/TRNT_TEXTURE_SIZE;
    int ii = gi%TRNT_TEXTURE_SIZE;
    int rj = y_region_num - 1 - gj/TRNT_TEXTURE_SIZE;            // 南から数えたサブリージョンの番号
    int jj = gj%TRNT_TEXTURE_SIZE;
    double ex = (ri>=x_region_num-1) ? 255.0 : 256.0;
    double ey = (rj>=y_region_num-1) ? 255.0 : 256.0;
    double u  = (ii + 0.5)/TRNT_TEXTURE_SIZE;
    double v  = 1.0 - (jj + 0.5)/TRNT_TEXTURE_SIZE;
    UNUSED(x_lsize);
    UNUSED(y_lsize);

    *x = ri*256.0 + u*ex;
    *y = rj*256.0 + v*ey;
}


//
// 合成テクスチャ（全体のサイズ x_lsize x y_lsize）の画素 (gi, gj) の RGB を計算する．
// 合成値のマップ cmap を画素の中心で補間した c から，隣接する 2層を線形に合成する（SL Viewer のベイクの基準）．
//   i = floor(c), j = min(i+1, 3), f = c - i, C = (1-f)*Texture[i] + f*Texture[j]
// テクスチャは周期 scale (m) で繰り返す（起点は noiseOriginX/Y を含むリージョン座標の原点．南西が起点）．
//
void  TerrainTool::WeightedTexturePixel(MSGraph<uByte>* vp, MSGraph<float>* cmap, int gi, int gj, int x_lsize, int y_lsize, uByte* rgb)
{
    double x, y;
    TexturePixelPosition(gi, gj, x_lsize, y_lsize, &x, &y);

    int li, lj;
    double f;
    TerrainLayerWeight(TerrainCompositionAt(cmap, x, y), &li, &lj, &f);

    double s = (noiseOriginX + x)/scale;
    double t = (noiseOriginY + y)/scale;
    for (int k=0; k<3; k++) {
        double ci = TerrainTextureSample(&vp[li], s, t, (vp[li].zs<3) ? 0 : k);     // グレースケール (+アルファ) はチャンネル 0
        double cj = ci;
        if (f>0.0) cj = TerrainTextureSample(&vp[lj], s, t, (vp[lj].zs<3) ? 0 : k);
        double cc = (1.0 - f)*ci + f*cj + 0.5;
        if (cc<0.0) cc = 0.0;
        if (cc>255.0) cc = 255.0;
        rgb[k] = (uByte)(int)cc;
    }
}


int  TerrainTool::GenerateTexture(tList* assets, const char* outpath)
{
    if (assets==NULL)  return JBXL_ARGS_ERROR;
    if (outpath==NULL) return JBXL_ARGS_ERROR;
    if (!CheckTerrainData("TerrainTool::GenerateTexture")) return JBXL_ERROR;      // 大きさ，標高データ（合成値のマップで使用する）

    MSGraph<uByte> vp[4];
    MSGraph<uByte> msg;
    MSGraph<float> cmap;            // 合成値のマップ（mode==0）

    char num[L_OCT];
    int  count = 0;

    //
    // Textureデータの読み込みと変換
    for (int i=0; i<4; i++) {
        char* asset_path = get_resource_path((char*)texture[i].buf, assets);
        if (asset_path==NULL) asset_path = get_resource_path((char*)defaultTexture[i].buf, assets);
        if (asset_path==NULL) { // texture genaration is failed
            PRINT_MESG("TerrainTool::GenerateTexture: ERROR: texture %s is lost!\n", defaultTexture[i].buf);
            for (int j=0; j<=i; j++) vp[j].free();
            return JBXL_ERROR;
        }
        DEBUG_MODE PRINT_MESG("Terrain Texture %d is %s\n", i, asset_path);
        //
        JPEG2KImage jpg = readJPEG2KFile(asset_path);
        vp[i] = JPEG2KImage2MSGraph<uByte>(jpg);
        jpg.free();
        if (vp[i].isNull()) {   // texture decode is failed
            PRINT_MESG("TerrainTool::GenerateTexture: ERROR: texture %s is invalid!\n", asset_path);
            for (int j=0; j<=i; j++) vp[j].free();
            return JBXL_ERROR;
        }
    }

    //
    // Texture の生成
    // テクスチャ全体を 1枚の画像として扱えない大きなリージョン（2048m 四方以上）では，全体の画像を作らずに，
    // サブリージョンごとに画素を計算する（従来の大きさのリージョンは，従来どおり全体の画像から切り出す）．
    int  mode  = GetDioramaMode();
    bool whole = is_valid_image_size((long long)TRNT_TEXTURE_SIZE*x_region_num, (long long)TRNT_TEXTURE_SIZE*y_region_num, 3);
    if (directTexture) whole = false;
    int  x_lsize = 0;
    int  y_lsize = 0;
    MSGraph<uByte> src;             // 大きなリージョンの Diorama の元画像
    double dscale = 0.0;            // 大きなリージョンの Diorama の拡大率

    if (mode==0) {
        for (int i=0; i<4; i++) {
            if (vp[i].xs<=0 || vp[i].ys<=0 || vp[i].zs<=0) {
                PRINT_MESG("TerrainTool::GenerateTexture: ERROR: invalid texture size (%d, %d, %d)\n", vp[i].xs, vp[i].ys, vp[i].zs);
                for (int j=0; j<4; j++) vp[j].free();
                return JBXL_ERROR;
            }
        }
        cmap = GenerateCompositionMap();
        if (cmap.isNull()) {
            for (int i=0; i<4; i++) vp[i].free();
            return JBXL_ERROR;
        }
    }

    if (whole) {
        if (mode==0) msg = GenerateWeightedTexture(vp, &cmap);
        else         msg = GenerateDioramaTexture (vp, mode);
        //
        for (int i=0; i<4; i++) vp[i].free();
        cmap.free();
        if (msg.isNull()) return JBXL_ERROR;
        if (msg.zs<=0 || !is_valid_image_size(msg.xs, msg.ys, msg.zs)) {
            PRINT_MESG("TerrainTool::GenerateTexture: ERROR: invalid texture size (%d, %d, %d)\n", msg.xs, msg.ys, msg.zs);
            msg.free();
            return JBXL_ERROR;
        }
        if ((long long)msg.xs<(long long)TRNT_TEXTURE_SIZE*x_region_num || (long long)msg.ys<(long long)TRNT_TEXTURE_SIZE*y_region_num) {
            PRINT_MESG("TerrainTool::GenerateTexture: ERROR: generated texture is too small (%d, %d)\n", msg.xs, msg.ys);
            msg.free();
            return JBXL_ERROR;
        }
    }
    else {
        if (x_region_num<=0 || y_region_num<=0 ||
            (long long)TRNT_TEXTURE_SIZE*x_region_num>INT_MAX || (long long)TRNT_TEXTURE_SIZE*y_region_num>INT_MAX) {
            PRINT_MESG("TerrainTool::GenerateTexture: ERROR: invalid region number (%d, %d)\n", x_region_num, y_region_num);
            for (int i=0; i<4; i++) vp[i].free();
            cmap.free();
            return JBXL_ERROR;
        }
        x_lsize = TRNT_TEXTURE_SIZE * x_region_num;
        y_lsize = TRNT_TEXTURE_SIZE * y_region_num;
        PRINT_MESG("TerrainTool::GenerateTexture: large region (%d, %d). sub region textures are generated directly.\n", xsize, ysize);
        //
        if (mode>4) {
            src = combine_diorama_texture(vp);
            if (src.isNull()) {
                for (int i=0; i<4; i++) vp[i].free();
                return JBXL_ERROR;
            }
            dscale = diorama_scale(src, 4.0, x_lsize, y_lsize);                                     // 従来の倍率は 4.0
        }
        else if (mode>0) {
            src = vp[mode-1];       // 参照のみ（vp[] と一緒に解放する）
            dscale = diorama_scale(src, (double)Max(x_lsize/(float)src.xs, y_lsize/(float)src.ys), x_lsize, y_lsize);   // 従来の倍率
        }
        // 補間の引数を画素のループの前に 1回だけ検査する（ループでは検査なしの _scaledPixelMSGraph2D() を使う）．
        // 座標は 0<=x<x_lsize，0<=y<y_lsize，成分は 0 または 0..2（src.zs>=3 の場合）
        if (mode>0 && (!isValidScaledMSGraph2D(&src, dscale) ||
                       !((double)(x_lsize-1) < (double)src.xs*dscale) || !((double)(y_lsize-1) < (double)src.ys*dscale))) {
            PRINT_MESG("TerrainTool::GenerateTexture: ERROR: invalid diorama texture or scale (%d, %d, %d) x %f\n", src.xs, src.ys, src.zs, dscale);
            if (mode>4) src.free();
            for (int i=0; i<4; i++) vp[i].free();
            cmap.free();
            return JBXL_ERROR;
        }
    }

    //
    // Textureファイルの生成（256x256以上のTerrainは分割される）
    int ret = JBXL_NORMAL;
    char* image_type = GetTextureExtension();
    for (int rj=0; rj<y_region_num && ret==JBXL_NORMAL; rj++) {
        for (int ri=0; ri<x_region_num; ri++) {
            DEBUG_MODE {
                if (x_region_num>1 || y_region_num>1) {
                    PRINT_MESG("TerrainTool::GenerateTexture: generating sub region texture. %02d/%d\n", count, x_region_num*y_region_num);
                }
                else {
                    PRINT_MESG("TerrainTool::GenerateTexture: generating region texture file.\n");
                }
            }
#ifdef WIN32
            jbxwl::DisPatcher();   // Windows用ディスパッチャー
#endif
            MSGraph<uByte> region;
            region.set(TRNT_TEXTURE_SIZE, TRNT_TEXTURE_SIZE, 3);
            if (region.isNull()) {
                PRINT_MESG("TerrainTool::GenerateTexture: ERROR: no more memory!\n");
                ret = JBXL_MALLOC_ERROR;
                break;
            }

            if (whole) {
                int yy = (y_region_num-rj-1)*TRNT_TEXTURE_SIZE*msg.xs;
                int xx = ri*TRNT_TEXTURE_SIZE + yy;
                for (int k=0; k<3; k++) {
                    int kk = k*region.xs*region.ys;
                    int cl = (msg.zs<3) ? 0 : k;                // グレースケール (+アルファ) の場合はチャンネル 0 を使う
                    int vv = cl*msg.xs*msg.ys;
                    for (int j=0; j<region.ys; j++) {
                        int jj = j*region.xs + kk;
                        int ww = j*msg.xs + xx + vv;
                        for (int i=0; i<region.xs; i++) {
                            region.gp[jj + i] = msg.gp[ww + i];
                        }
                    }
                }
            }
            else {
                // 全体の画像での位置 (gi, gj) の画素を計算する（従来の切り出しと同じ位置）
                int gx = ri*TRNT_TEXTURE_SIZE;
                int gy = (y_region_num-rj-1)*TRNT_TEXTURE_SIZE;
                if (mode==0) {
                    int ps = region.xs*region.ys;
                    uByte rgb[3];
                    for (int j=0; j<region.ys; j++) {
#ifdef WIN32
                        jbxwl::DisPatcher();
#endif
                        int jj = j*region.xs;
                        for (int i=0; i<region.xs; i++) {
                            WeightedTexturePixel(vp, &cmap, gx + i, gy + j, x_lsize, y_lsize, rgb);
                            region.gp[jj + i]        = rgb[0];
                            region.gp[jj + i + ps]   = rgb[1];
                            region.gp[jj + i + ps*2] = rgb[2];
                        }
                    }
                }
                else {
                    for (int k=0; k<3; k++) {
                        int kk = k*region.xs*region.ys;
                        int cl = (!src.isNull() && src.zs<3) ? 0 : k;   // グレースケール (+アルファ) の場合はチャンネル 0 を使う
                        for (int j=0; j<region.ys; j++) {
#ifdef WIN32
                            jbxwl::DisPatcher();
#endif
                            int jj = j*region.xs + kk;
                            for (int i=0; i<region.xs; i++) {
                                region.gp[jj + i] = diorama_scaled_pixel(&src, dscale, gx + i, gy + j, cl);
                            }
                        }
                    }
                }
            }
            region.color = GRAPH_COLOR_RGB;

            Buffer trrntex = dup_Buffer(terrainName);
            bool ok = (trrntex.buf!=NULL);
            if (ok && (x_region_num>1 || y_region_num>1)) {
                snprintf(num, L_OCT-1, "_%02d", count);
                if (cat_s2Buffer(num, &trrntex)<0) ok = false;
            }
            Buffer texfile = make_Buffer_bystr(outpath);
            if (texfile.buf==NULL) ok = false;
            if (!ok) {
                PRINT_MESG("TerrainTool::GenerateTexture: ERROR: memory allocation error!\n");
                region.free();
                free_Buffer(&trrntex);
                free_Buffer(&texfile);
                ret = JBXL_MALLOC_ERROR;
                break;
            }

            MaterialParam param;
            param.setTextureName((char*)trrntex.buf);
            //param.setTransparent(1.0f);
            param.texture.setColor(1.0f, 1.0f, 1.0f, 1.0f);
            //
            param.setKind('E');                         // E: Earth
            char* paramstr = param.getBase64Params();
            param.setParamString(paramstr);
            param.setFullName(image_type);
            if (paramstr!=NULL) ::free(paramstr);

            Buffer filename = make_Buffer_str(param.getTextureName());
            if (filename.buf==NULL) ok = false;
            else {
                canonical_filename_Buffer(&filename, TRUE);
                if (cat_Buffer(&filename, &texfile)<0) ok = false;
            }

            if (!ok) {
                PRINT_MESG("TerrainTool::GenerateTexture: ERROR: memory allocation error!\n");
                ret = JBXL_MALLOC_ERROR;
            }
            else {
                // 画像の変換に失敗した場合は，書き出し関数がデータ無しのエラーを返す
                int wret = 0;
                if (textureFormat==JBXL_TEXTURE_TGA) {
                    TGAImage tga = MSGraph2TGAImage(region, true);
                    wret = writeTGAFile((char*)texfile.buf, &tga);
                    tga.free();
                }
                else {  // default
                    PNGImage png = MSGraph2PNGImage(region);
                    wret = writePNGFile((char*)texfile.buf, &png);
                    png.free();
                }
                if (wret!=0) {
                    PRINT_MESG("TerrainTool::GenerateTexture: ERROR: failed to write texture file %s (%d)\n", (char*)texfile.buf, wret);
                    ret = JBXL_FILE_WRITE_ERROR;
                }
            }

            param.free();
            region.free();
            free_Buffer(&filename);
            free_Buffer(&trrntex);
            free_Buffer(&texfile);
            if (ret!=JBXL_NORMAL) break;

            count++;
        }
    }
    msg.free();
    if (!whole) {
        if (mode>4) src.free();
        for (int i=0; i<4; i++) vp[i].free();
        cmap.free();
    }
    return ret;
}


//
// for DAE/OBJ/STL/glTF
//
//
// 戻り値は，生成したサブリージョンのメッシュの数（出力に失敗したものは数えない）．
// 全て生成できた場合は x_region_num*y_region_num（1以上）に等しい．
// 対応しない大きさ，標高データが無い・大きさが合わない場合は 0 を返す（呼び出し側は 0 を成功としないこと）．
//
int  TerrainTool::GenerateTerrain(const char* outpath, Vector<double> offset)
{
    if (outpath==NULL) return 0;
    if (!CheckTerrainData("TerrainTool::GenerateTerrain")) return 0;

    char num[L_OCT];
    int  count = 0;
    int  gnum  = 0;

    bool left;
    bool right;
    bool top;
    bool bottom;

    //
    DEBUG_MODE PRINT_MESG("TerrainTool::GenerateTerrain: generating sub region mesh.\n");
    char* image_type = GetTextureExtension();
    for (int rj=0; rj<y_region_num; rj++) {
        top = bottom = false;
        int jsize = 257;                // 境界用
        if (rj==0) top = true;
        if (rj==y_region_num-1) {
            bottom = true;
            jsize = 256;
        }
        int yy = rj*256*xsize;
        //
        for (int ri=0; ri<x_region_num; ri++) {
            left = right = false;
            int isize = 257;            // 境界用
            if (ri==0) left = true;
            if (ri==x_region_num-1) {
                right = true;
                isize = 256;
            }
            int xx = ri*256 + yy;

            if (x_region_num>1 || y_region_num>1) {
                PRINT_MESG("TerrainTool::GenerateTerrain: generating sub region mesh. %02d/%d\n", count, x_region_num*y_region_num);
            }

            MSGraph<float> region;
            region.getm(isize, jsize);
            if (region.isNull()) {
                PRINT_MESG("TerrainTool::GenerateTerrain: ERROR: no more memory! sub region mesh %02d is skipped.\n", count);
                count++;
                continue;
            }
            for (int j=0; j<jsize; j++) {
                int jj = j*isize;
                int ww = j*xsize + xx;
                for (int i=0; i<isize; i++) {
                    region.gp[jj + i] = r32.gp[ww + i];
                }
            }

            Vector<float>  shift = Vector<float>(ri*256.0f + (float)offset.x, rj*256.0f + (float)offset.y, (float)offset.z);
            Vector<float> center = Vector<float>(128.0f, 128.0f, waterHeight);
            shift = shift + center;
            // 極端な有限値（水面の高さ，移動量，標高）から非有限の座標ができる場合は，このサブリージョンを生成しない
            if (!std::isfinite(shift.x) || !std::isfinite(shift.y) || !std::isfinite(shift.z) || !std::isfinite(center.z)) {
                PRINT_MESG("TerrainTool::GenerateTerrain: ERROR: shift of sub region mesh %02d is not finite (water height = %f). skipped.\n", count, (double)waterHeight);
                region.free();
                count++;
                continue;
            }
            ContourBaseData* facetdata = ContourBaseDataFromTerrainImage(region, -center, left, right, top, bottom, false);
            if (facetdata==NULL) {
                PRINT_MESG("TerrainTool::GenerateTerrain: ERROR: failed to generate sub region mesh %02d.\n", count);
                region.free();
                count++;
                continue;
            }
            if (!IsFiniteContourBaseData(facetdata)) {
                PRINT_MESG("TerrainTool::GenerateTerrain: ERROR: sub region mesh %02d has non-finite coordinates (water height = %f). skipped.\n", count, (double)waterHeight);
                freeContourBaseData(facetdata);
                region.free();
                count++;
                continue;
            }
            //
            Buffer objname = dup_Buffer(terrainName);
            bool ok = (objname.buf!=NULL);
            if (ok && (x_region_num>1 || y_region_num>1)) {
                snprintf(num, L_OCT-1, "_%02d", count);
                if (cat_s2Buffer(num, &objname)<0) ok = false;
            }

            Buffer path = make_Buffer_bystr(outpath);
            Buffer texfile = dup_Buffer(objname);
            if (path.buf==NULL || texfile.buf==NULL) ok = false;
            if (!ok) {
                PRINT_MESG("TerrainTool::GenerateTerrain: ERROR: memory allocation error! sub region mesh %02d is skipped.\n", count);
                free_Buffer(&objname);
                free_Buffer(&path);
                free_Buffer(&texfile);
                region.free();
                freeContourBaseData(facetdata);
                count++;
                continue;
            }

            MaterialParam param;
            param.setTextureName(get_file_name((char*)texfile.buf));
            //param.setTransparent(1.0f);
            param.texture.setColor(1.0f, 1.0f, 1.0f, 1.0f);
            //
            param.setKind('E');                             // E: Earth
            char* paramstr = param.getBase64Params();
            param.setParamString(paramstr);
            param.setFullName(image_type);                  // + .png/.tga
            if (paramstr!=NULL) ::free(paramstr);

            // create Geometory Data
            MeshObjectData* data = new MeshObjectData();
            data->addData(facetdata, &param);
            data->setMaterialParam(param);
            data->data_name = dup_Buffer(objname);
            data->alt_name  = dup_Buffer(objname);
            cat_s2Buffer("_Node", &data->alt_name);
            //if (engine==JBXL_3D_ENGINE_UE) ins_s2Buffer(OART_UE_COLLIDER_PREFIX, &objname);
            //
            data->affineTrans = new AffineTrans<double>();
            data->affineTrans->setShift((double)shift.x, (double)shift.y, (double)shift.z);
            data->affineTrans->computeMatrix();

            // 縮退状態
            if (noOffset) {
                setDegenerateFname(&objname, engine, data->affineTrans->getShift(), OART_LOCATION_MAGIC_STR);
            }
/*
            if (noOffset) {
                float position[3];
                int len = sizeof(float) * 3;
                memset(position, 0, len);
                //
                if (engine==JBXL_3D_ENGINE_UE) {
                    position[0] =  (float)(data->affineTrans->shift.x*100.0);    // 100 is Unreal Unit
                    position[1] = -(float)(data->affineTrans->shift.y*100.0);
                    position[2] =  (float)(data->affineTrans->shift.z*100.0);
                }
                else {
                    position[0] = -(float)(data->affineTrans->shift.x);
                    position[1] =  (float)(data->affineTrans->shift.z);
                    position[2] = -(float)(data->affineTrans->shift.y);
                }
                char* params = (char*)encode_base64_filename((unsigned char*)position, len, '-');
                del_file_extension_Buffer(&objname);
                cat_s2Buffer("_", &objname);
                cat_s2Buffer(OART_LOCATION_MAGIC_STR, &objname);
                cat_s2Buffer(params, &objname);
                cat_s2Buffer(".", &objname);
                DEBUG_MODE PRINT_MESG("TerrainTool::GenerateTerrain: offset (%f, %f, %f) to filename (%s).\n", position[0], position[1], position[2], params);
                ::free(params);
            }
*/
            //
            bool           out_ok = true;   // 出力に失敗した場合は false（全ての形式）．生成数に数えない
            ColladaXML*    dae  = NULL;
            OBJData*       obj  = NULL;
            GLTFData*      gltf = NULL;
            FBXData*       fbx  = NULL;
            BrepSolidList* stl  = NULL;

            // DAE
            if (dataFormat==JBXL_3D_FORMAT_DAE) {
                dae = new ColladaXML();
                dae->no_offset   = noOffset;
                dae->phantom_out = false;
                dae->has_joints  = false;
                dae->setBlankTexture(PRIM_OS_BLANK_TEXTURE);
                //
                dae->addShell(data, true, NULL);
                dae->closeSolid();
                out_ok = dae->outputFile((char*)objname.buf, (char*)path.buf, XML_SPACE_FORMAT);
                freeColladaXML(dae);
            }
            // OBJ
            else if (dataFormat==JBXL_3D_FORMAT_OBJ) {
                obj = new OBJData();        // アンカー
                obj->no_offset   = noOffset;
                obj->phantom_out = false;
                obj->setEngine(engine);
                //
                obj->addShell(data, true);
                Vector<double> offset = obj->execAffineTrans();         // no_offset==true の場合，原点縮退
                obj->affineTrans->setShift(offset);
                obj->affineTrans->computeMatrix();
                obj->closeSolid();
                //obj->outputFile((char*)objname.buf, (char*)path.buf, OART_DEFAULT_PTM_DIR, OART_DEFAULT_TEX_DIR, OART_DEFAULT_MTL_DIR);
                out_ok = obj->outputFile((char*)objname.buf, (char*)path.buf, OART_DEFAULT_TEX_DIR, OART_DEFAULT_MTL_DIR);
                freeOBJData(obj);
            }
            // GLTF
            else if (dataFormat==JBXL_3D_FORMAT_GLTF || dataFormat==JBXL_3D_FORMAT_GLB) {
                gltf = new GLTFData();
                gltf->no_offset   = noOffset;
                gltf->phantom_out = false;
                gltf->setEngine(engine);
                gltf->glb_out = false;
                if (dataFormat==JBXL_3D_FORMAT_GLB) gltf->glb_out = true;
                gltf->addShell(data, true);
                gltf->closeSolid();
                //
                //gltf->outputFile((char*)objname.buf, (char*)path.buf, OART_DEFAULT_PTM_DIR, OART_DEFAULT_TEX_DIR, OART_DEFAULT_BIN_DIR);
                out_ok = gltf->outputFile((char*)objname.buf, (char*)path.buf, OART_DEFAULT_TEX_DIR, OART_DEFAULT_BIN_DIR);
                freeGLTFData(gltf);
            }
            // FBX
            else if (dataFormat==JBXL_3D_FORMAT_FBX) {
                fbx = new FBXData();
                fbx->no_offset   = noOffset;
                fbx->phantom_out = false;
                fbx->setEngine(engine);
                fbx->addShell(data, true);
                fbx->closeSolid();
                //
                //fbx->outputFile((char*)objname.buf, (char*)path.buf, OART_DEFAULT_PTM_DIR, OART_DEFAULT_TEX_DIR, OART_DEFAULT_BIN_DIR);
                out_ok = fbx->outputFile((char*)objname.buf, (char*)path.buf, OART_DEFAULT_TEX_DIR, OART_DEFAULT_BIN_DIR);
                freeFBXData(fbx);
            }
            // STL
            else if (dataFormat==JBXL_3D_FORMAT_STL_A || dataFormat==JBXL_3D_FORMAT_STL_B) {
                bool ascii = true;
                if (dataFormat==JBXL_3D_FORMAT_STL_B) ascii = false;
                stl = new BrepSolidList();
                stl->addShell(data);
                stl->closeSolid();
                out_ok = stl->outputFile(get_file_name((char*)objname.buf), (char*)path.buf, ascii);
                freeBrepSolidList(stl);
            }
            //
            free_Buffer(&objname);
            free_Buffer(&path);
            param.free();
            region.free();
            free_Buffer(&texfile);
            freeContourBaseData(facetdata);
            freeMeshObjectData(data);
            count++;
            if (out_ok) gnum++;
        }
    }
    return gnum;
}



///////////////////////////////////////////////////////////////////////////////////////////////
// Tools
//

/**
int  jbxl::TerrainWrapIndex(long long v, int n)

添字 v を 0～n-1 の範囲に繰り返して戻す（負の v も可）．剰余を求め，負の場合だけ n を加える（あふれない）．
n が 0以下の場合は 0 を返す．
*/
int  jbxl::TerrainWrapIndex(long long v, int n)
{
    if (n<=0) return 0;
    long long r = v % (long long)n;         // -(n-1)～n-1
    if (r<0) r += n;
    return (int)r;
}


/**
float  jbxl::TerrainTextureScaleFromString(const char* str, bool* valid)

テクスチャの繰り返しの周期 (m) の文字列（CLI の -t，OARConvWin の設定ファイルと設定ダイアログ）を float にする．
前後の空白を除いた文字列全体が有限の数値でなければならない（str_to_double_finite()．"7garbage"，"7 8"，空文字は不正）．
数値に変換できた場合は TerrainTextureScale() で範囲を確認する．不正な場合は既定値 TRNT_DEFAULT_TEX_SCALE．
valid が NULL でなければ，入力値が有効だったかを返す．
*/
float  jbxl::TerrainTextureScaleFromString(const char* str, bool* valid)
{
    double val = 0.0;
    if (str==NULL || !str_to_double_finite(str, &val)) {
        if (valid!=NULL) *valid = false;
        return (float)TRNT_DEFAULT_TEX_SCALE;
    }
    return TerrainTextureScale(val, valid);
}


/**
bool  jbxl::IsFiniteContourBaseData(ContourBaseData* facet)

ContourBaseData の頂点，法線，UV が全て有限かどうか．facet が NULL の場合は false．
*/
bool  jbxl::IsFiniteContourBaseData(ContourBaseData* facet)
{
    if (facet==NULL) return false;
    for (int i=0; i<facet->num_data; i++) {
        if (facet->vertex!=NULL) {
            if (!std::isfinite(facet->vertex[i].x) || !std::isfinite(facet->vertex[i].y) || !std::isfinite(facet->vertex[i].z)) return false;
        }
        if (facet->normal!=NULL) {
            if (!std::isfinite(facet->normal[i].x) || !std::isfinite(facet->normal[i].y) || !std::isfinite(facet->normal[i].z)) return false;
        }
        if (facet->texcrd!=NULL) {
            if (!std::isfinite(facet->texcrd[i].u) || !std::isfinite(facet->texcrd[i].v)) return false;
        }
    }
    return true;
}


/**
float  jbxl::TerrainTextureScale(double val, bool* valid)

テクスチャの繰り返しの周期 (m) の入力値（CLI の -t，OARConvWin の設定）を float にする．
有限で 0 < val <= FLT_MAX の場合はその値．それ以外（0以下，NaN，Inf，float の範囲外）は既定値 TRNT_DEFAULT_TEX_SCALE．
float への変換の前に範囲を確認する．valid が NULL でなければ，入力値が有効だったかを返す．
*/
float  jbxl::TerrainTextureScale(double val, bool* valid)
{
    bool ok = std::isfinite(val) && val>0.0 && val<=(double)FLT_MAX;
    if (valid!=NULL) *valid = ok;
    if (!ok) return (float)TRNT_DEFAULT_TEX_SCALE;
    float sc = (float)val;
    if (!(sc>0.0f)) {                       // 正の極小値が float で 0 になった場合
        if (valid!=NULL) *valid = false;
        return (float)TRNT_DEFAULT_TEX_SCALE;
    }
    return sc;
}


/**
四隅の値 corner[TRNT_CORNER_SW/SE/NW/NE] を双線形補間する（SL Viewer の llvlcomposition.cpp の bilinear() と同じ式）．
u は東向き（西端 0），v は北向き（南端 0）の 0～1 の位置．範囲外の u, v は 0～1 に制限する．

    F = (1-u)*(1-v)*F_SW + u*(1-v)*F_SE + (1-u)*v*F_NW + u*v*F_NE
*/
double  jbxl::TerrainBilinear(const float* corner, double u, double v)
{
    if (!(u>0.0)) u = 0.0;          // NaN も 0
    if (u>1.0) u = 1.0;
    if (!(v>0.0)) v = 0.0;
    if (v>1.0) v = 1.0;

    return (1.0-u)*(1.0-v)*corner[TRNT_CORNER_SW] + u*(1.0-v)*corner[TRNT_CORNER_SE]
         + (1.0-u)*v*corner[TRNT_CORNER_NW] + u*v*corner[TRNT_CORNER_NE];
}


/**
高度 h (m)，ノイズによる補正 n (m)，開始高度 L，高度範囲 R から合成値 c を求める（SL Viewer の generateHeights()）．

    c = clamp(4*(h + n - L)/R, 0, 3)

c=0,1,2,3 が Texture1～4 に対応する．R が正でない，結果が NaN になる等の場合は 0 を返す（呼出し側で R>0 にしておくこと）．
*/
double  jbxl::TerrainComposition(double h, double n, double start, double range)
{
    if (!(range>0.0)) return 0.0;

    double c = 4.0*(h + n - start)/range;
    if (!(c>0.0)) return 0.0;       // NaN も 0
    if (c>3.0) return 3.0;
    return c;
}


/**
ノイズによる高度の補正 n (m)．x, y は起点を含む座標 (m)．SL Viewer の generateHeights() と同じ式．

    p = (x/4.9215, y/4.9215)
    n = 2.0*(6.5*N((2/9)*p) + 2.25*(N(p) + 0.5*N(2*p)))

N は2次元の古典的な勾配ノイズ（JunkBox_Lib の perlin_noise2d()）．N(p) + 0.5*N(2p) は perlin_turbulence2d(p, 2)．
2.25 は Viewer の slope_squared（1.5*1.5 の定数）．表は JunkBox_Lib の PRNG で作るので，ノイズの値は Viewer とは一致しない．
*/
double  jbxl::TerrainNoiseHeight(const PerlinNoise2D* pn, double x, double y)
{
    double px = x/TRNT_NOISE_XY_SCALE;
    double py = y/TRNT_NOISE_XY_SCALE;

    double n = 6.5*perlin_noise2d(pn, px*(2.0/9.0), py*(2.0/9.0)) + 2.25*perlin_turbulence2d(pn, px, py, 2.0);
    return 2.0*n;
}


/**
合成値のマップ cmap（gp[y*xs + x]，1m 間隔）を座標 (x, y) で双線形補間する（SL Viewer の LLViewerLayer::getValueScaled() と同様）．
座標はマップの範囲（0～xs-1, 0～ys-1）に制限する．結果は 0～3．
*/
double  jbxl::TerrainCompositionAt(MSGraph<float>* cmap, double x, double y)
{
    if (cmap==NULL || cmap->isNull() || cmap->xs<=0 || cmap->ys<=0) return 0.0;

    double mx = (double)(cmap->xs - 1);
    double my = (double)(cmap->ys - 1);
    if (!(x>0.0)) x = 0.0;
    if (x>mx) x = mx;
    if (!(y>0.0)) y = 0.0;
    if (y>my) y = my;

    int x0 = (int)x;
    int y0 = (int)y;
    int x1 = (x0+1<cmap->xs) ? x0+1 : x0;
    int y1 = (y0+1<cmap->ys) ? y0+1 : y0;
    double fx = x - x0;
    double fy = y - y0;

    long long xs = cmap->xs;
    double c00 = cmap->gp[y0*xs + x0];
    double c10 = cmap->gp[y0*xs + x1];
    double c01 = cmap->gp[y1*xs + x0];
    double c11 = cmap->gp[y1*xs + x1];

    double c = (1.0-fx)*(1.0-fy)*c00 + fx*(1.0-fy)*c10 + (1.0-fx)*fy*c01 + fx*fy*c11;
    if (!(c>0.0)) c = 0.0;
    if (c>3.0) c = 3.0;
    return c;
}


/**
合成値 c (0～3) から，合成する隣接する 2層 i, j（0～3．Texture1～4）と j の重み f を求める．

    i = floor(c), j = min(i+1, 3), f = c - i

c=3 の場合は i=j=3, f=0．範囲外，NaN の c は 0～3 に制限する．
*/
void  jbxl::TerrainLayerWeight(double c, int* i, int* j, double* f)
{
    if (!(c>0.0)) c = 0.0;
    if (c>3.0) c = 3.0;

    int ii = (int)floor(c);
    if (ii>3) ii = 3;
    double ff = c - ii;
    if (ii==3) ff = 0.0;

    *i = ii;
    *j = (ii<3) ? ii+1 : 3;
    *f = ff;
}


/**
テクスチャ vp を，繰り返し（wrap）と双線形補間で座標 (s, t) で標本化した値（0～255）を返す．
s は東向き，t は北向きのテクスチャ座標（1 で 1周期）．画像の上端（行 0）が北になる向き（従来と同じ）．
負の座標，大きな座標も floor() で周期内に戻す．有限でない座標は 0 とする．
*/
double  jbxl::TerrainTextureSample(MSGraph<uByte>* vp, double s, double t, int col)
{
    if (vp==NULL || vp->isNull() || vp->xs<=0 || vp->ys<=0 || col<0 || col>=vp->zs) return 0.0;
    if (!std::isfinite(s)) s = 0.0;
    if (!std::isfinite(t)) t = 0.0;

    s = s - floor(s);                       // 0<=s<1（丸めで 1 になる場合は下で処理する）
    t = t - floor(t);

    double px = s*vp->xs - 0.5;             // 画素の中心が整数
    double py = (1.0 - t)*vp->ys - 0.5;     // 北（t が大きい）が画像の上
    double fx = floor(px);
    double fy = floor(py);
    double ax = px - fx;
    double ay = py - fy;

    // fx は -1～xs の範囲の整数値．繰り返しの添字は範囲安全な TerrainWrapIndex() で求める（寸法を加えてあふれさせない）
    int x0 = TerrainWrapIndex((long long)fx, vp->xs);
    int y0 = TerrainWrapIndex((long long)fy, vp->ys);
    int x1 = TerrainWrapIndex((long long)x0 + 1, vp->xs);
    int y1 = TerrainWrapIndex((long long)y0 + 1, vp->ys);

    long long xs = vp->xs;
    long long cc = (long long)col*vp->xs*vp->ys;
    double v00 = vp->gp[cc + y0*xs + x0];
    double v10 = vp->gp[cc + y0*xs + x1];
    double v01 = vp->gp[cc + y1*xs + x0];
    double v11 = vp->gp[cc + y1*xs + x1];

    return (1.0-ax)*(1.0-ay)*v00 + ax*(1.0-ay)*v10 + (1.0-ax)*ay*v01 + ax*ay*v11;
}

