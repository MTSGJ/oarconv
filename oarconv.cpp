/** 
@brief   Convert OAR Files to Collada Files

@author  Fumi.Iseki and Austin Tate
@date    2027/01/01
@version 2.0.0
*/

#include "oarconv.h"


using namespace jbxl;


int main(int argc, char** argv)
{
    // setlocale(LC_NUMERIC, "") は呼ばない（"C" ロケールのまま）．ロケールによっては小数点が ',' になり，
    // DAE，OBJ，STL，glTF の数値が不正な書式になる．
    int exitcode = 0;

    Buffer inpdir  = init_Buffer();
    Buffer outdir  = init_Buffer();
    Buffer astdir  = init_Buffer();
    Buffer infile  = init_Buffer();
    Buffer oarfile = init_Buffer();
    Buffer cmmnd   = init_Buffer();
    Buffer tscale  = init_Buffer();
    bool   tscaleGiven = false;     // -t が指定された（空文字の場合 tscale.buf は NULL のまま）

    float xshift   = 0.0;
    float yshift   = 0.0;
    float zshift   = 0.0;

    int   strtnum  = 0;
    int   stopnum  = -1;
    int   format   = JBXL_3D_FORMAT_DAE;
    int   texture  = JBXL_TEXTURE_PNG;
    int   engine   = JBXL_3D_ENGINE_UNITY;

    bool  degeneracy = false;
    bool  useBrep = false;      // required
    bool  procJoints = false;
    bool  lindenTree = false;
    bool  systemAvatar = true;      // 外見ノートカードからアバターを出力する（既定．--noavatar で無効）

    for (int i=1; i<argc; i++) {
        if      (!strcmp(argv[i], "-i")) { if (i!=argc-1){ copy_s2Buffer(argv[i+1], &inpdir); i++;}}
        else if (!strcmp(argv[i], "-f")) { if (i!=argc-1){ copy_s2Buffer(argv[i+1], &infile); i++;}}
        else if (!strcmp(argv[i], "-o")) { if (i!=argc-1){ copy_s2Buffer(argv[i+1], &outdir); i++;}}
        else if (!strcmp(argv[i], "-a")) { if (i!=argc-1){ copy_s2Buffer(argv[i+1], &astdir); i++;}}
        else if (!strcmp(argv[i], "-t")) { if (i!=argc-1){ copy_s2Buffer(argv[i+1], &tscale); tscaleGiven = true; i++;}}
        else if (!strcmp(argv[i], "-c")) { if (i!=argc-1){ copy_s2Buffer(argv[i+1], &cmmnd);  i++;}}
        else if (!strcmp(argv[i], "-s")) { if (i!=argc-1){ strtnum = atoi(argv[i+1]); i++;}}
        else if (!strcmp(argv[i], "-e")) { if (i!=argc-1){ stopnum = atoi(argv[i+1]); i++;}}
        else if (!strcmp(argv[i], "-x") || !strcmp(argv[i], "-y") || !strcmp(argv[i], "-z")) {
            // 文字列全体が有限の数値であること（小数点は '.'．float の範囲外を含む不正な値は 0.0 にせずエラー）
            if (i!=argc-1) {
                float shift = 0.0f;
                if (!str_to_float_finite(argv[i+1], &shift)) {
                    PRINT_MESG("%s : ERROR: invalid value of option %s [%s]\n", argv[0], argv[i], argv[i+1]);
                    exit(1);
                }
                if      (argv[i][1]=='x') xshift = shift;
                else if (argv[i][1]=='y') yshift = shift;
                else                      zshift = shift;
                i++;
            }
        }
        //
        else if (!strcmp(argv[i], "-d")) { DebugMode = ON;}
        else if (!strcmp(argv[i], "-h")) { oarconv_help(stdout); exit(0);}
        else if (!strcmp(argv[i], "-v")) { fprintf(stdout, " Version is %s\n", OARCONV_VERSION); exit(0);}
        //
        else if (!strcmp(argv[i], "--oar"))  { if (i!=argc-1){ copy_s2Buffer(argv[i+1], &oarfile); i++;}}

        else if (!strcmp(argv[i], "--unity")){ engine  = JBXL_3D_ENGINE_UNITY;}  // for UNITY
        else if (!strcmp(argv[i], "--ue"))   { engine  = JBXL_3D_ENGINE_UE;}     // for UE
        else if (!strcmp(argv[i], "--dae"))  { format  = JBXL_3D_FORMAT_DAE;}    // DAEデータを出力
        else if (!strcmp(argv[i], "--obj"))  { format  = JBXL_3D_FORMAT_OBJ;}    // OBJデータを出力
        else if (!strcmp(argv[i], "--gltf")) { format  = JBXL_3D_FORMAT_GLTF;}   // glTFデータを出力
        else if (!strcmp(argv[i], "--glb"))  { format  = JBXL_3D_FORMAT_GLB;}    // glbデータを出力 // 未サポート
        else if (!strcmp(argv[i], "--fbx"))  { format  = JBXL_3D_FORMAT_FBX;}    // FBXデータを出力（--joint の場合はスケルトンとスキンも出力する）
        else if (!strcmp(argv[i], "--stl"))  { format  = JBXL_3D_FORMAT_STL_A;}  // STLデータを出力
        else if (!strcmp(argv[i], "--tga"))  { texture = JBXL_TEXTURE_TGA;}      // テクスチャとして TGA ファイルを使う
        else if (!strcmp(argv[i], "--png"))  { texture = JBXL_TEXTURE_PNG;}      // テクスチャとして PNG ファイルを使う
        else if (!strcmp(argv[i], "--nooffset")) { degeneracy = true;}           // オフセットを無視する
        else if (!strcmp(argv[i], "--dg"))   { degeneracy = true;}               // --nooffset と同じ
        else if (!strcmp(argv[i], "--joint")){ procJoints = true;}               // joint を処理する
        else if (!strcmp(argv[i], "--ltree")){ lindenTree = true;}               // リンデンツリーを生成する
        else if (!strcmp(argv[i], "--noavatar")){ systemAvatar = false;}         // 外見ノートカードからアバターを出力しない
        else if (!strcmp(argv[i], "--help")) { oarconv_help(stdout); exit(0);}
        else  {
            PRINT_MESG("%s : unknown option [%s]\n", argv[0], argv[i]);
            exit(1);
        }
    }

    OARTool oar;
    if (inpdir.buf==NULL && oarfile.buf!=NULL) {
        inpdir = oar.ExtractOAR(oarfile, 0750);
        if (inpdir.buf==NULL) {
            // 展開に失敗した場合は，カレントディレクトリのデータで代用しない
            PRINT_MESG("%s : ERROR: failed to extract OAR file [%s]\n", argv[0], (char*)oarfile.buf);
            exit(1);
        }
    }
    if (inpdir.buf==NULL) {
        inpdir = make_Buffer_bystr(".");
    }
    //
    float scale = (float)TRNT_DEFAULT_TEX_SCALE;
    if (tscaleGiven) {
        // 文字列全体が有限の数値であること，float への変換の前に範囲を確認する．数値でない，0以下，NaN，Inf，float の範囲外は既定値
        bool valid = true;
        scale = TerrainTextureScaleFromString((char*)tscale.buf, &valid);    // tscale.buf が NULL（空文字）なら不正
        if (!valid) PRINT_MESG("%s : WARNING: invalid terrain texture scale [%s]. use default value %f\n", argv[0], tscale.buf!=NULL ? (char*)tscale.buf : "", scale);
    }
    if (format==JBXL_3D_FORMAT_OBJ   ||
        format==JBXL_3D_FORMAT_STL_A || format==JBXL_3D_FORMAT_STL_B) procJoints = false;

    init_rand();

    //////////////////////////////////////////////////////////////////////////////////////////////
    // main process
    oar.SetEngine(engine);
    oar.SetDataFormat(format);
    oar.SetTextureFormat(texture);
    oar.SetNoOffset(degeneracy);
    oar.SetProcJoints(procJoints);
    oar.SetLindenTree(lindenTree);
    oar.SetSystemAvatar(systemAvatar);
    oar.SetPathInfo((char*)inpdir.buf, (char*)outdir.buf, (char*)astdir.buf);
    bool info = oar.GetDataInfo();
    if (!info && infile.buf==NULL) {
        // OAR の変換では，読み込みに失敗したら変換しない（出力フォルダも作らない）．
        // -f オプション（個別ファイル指定）の場合は，従来どおり成否を問わない．
        PRINT_MESG("%s : ERROR: failed to read OAR data [%s]\n", argv[0], (char*)inpdir.buf);
        exit(1);
    }
    oar.MakeOutputFolder();
    oar.SetTerrainShift(xshift, yshift, zshift);
 
#ifndef WIN32
    memory_check_start();
#endif

    if (infile.buf!=NULL) {
        oar.objectsNum = 1;
        oar.GenerateObjectFromDataFile((char*)infile.buf, useBrep, (char*)cmmnd.buf);
    }
    else {
        if (strtnum==0) {
            int rret = oar.ReadTerrainData();       // 確保の失敗，構築数の不足は負数（terrainNum は構築した数）
            oar.SetTerrainTextureScale(scale);
            int tnum = oar.GenerateTerrainDataFile();
            if (rret<0 || tnum<oar.terrainNum) {
                // 一部の地形を生成できなかった場合は，残りの変換を続けて，終了コードで知らせる
                if (rret<0) PRINT_MESG("%s : ERROR: failed to read terrain data (%d)\n", argv[0], rret);
                if (tnum<oar.terrainNum) PRINT_MESG("%s : ERROR: failed to convert terrain data (%d/%d)\n", argv[0], tnum, oar.terrainNum);
                exitcode = 1;
            }
            strtnum = 1;
        }
        if (stopnum!=0) {
            oar.GenerateObjectFromDataIndex(strtnum, stopnum, useBrep, (char*)cmmnd.buf);
        }
    }
    if (oar.GetOutputErrorNum()>0) {
        // ファイルの出力に失敗した場合（全ての形式）は，終了コードで知らせる
        PRINT_MESG("%s : ERROR: failed to output %d file(s)\n", argv[0], oar.GetOutputErrorNum());
        exitcode = 1;
    }
    if (format==JBXL_3D_FORMAT_GLB) oar.RmTextureFolder();
    oar.free();
    
    //
    free_Buffer(&inpdir);
    free_Buffer(&outdir);
    free_Buffer(&astdir);
    free_Buffer(&tscale);
    free_Buffer(&cmmnd);
    free_Buffer(&infile);
    free_Buffer(&oarfile);

    return exitcode;
}

