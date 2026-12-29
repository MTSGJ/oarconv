/** 
@brief   Convert OAR Files to Collada Files

@author  Fumi.Iseki and Austin Tate
@date    2026/12/28
@version 1.20.0
*/

#include "oarconv.h"


using namespace jbxl;


int main(int argc, char** argv)
{
    setlocale(LC_NUMERIC, "");      // 数字表記．システムから．
    int exitcode = 0;

    Buffer inpdir  = init_Buffer();
    Buffer outdir  = init_Buffer();
    Buffer astdir  = init_Buffer();
    Buffer infile  = init_Buffer();
    Buffer oarfile = init_Buffer();
    Buffer cmmnd   = init_Buffer();
    Buffer tscale  = init_Buffer();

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
        else if (!strcmp(argv[i], "-t")) { if (i!=argc-1){ copy_s2Buffer(argv[i+1], &tscale); i++;}}
        else if (!strcmp(argv[i], "-c")) { if (i!=argc-1){ copy_s2Buffer(argv[i+1], &cmmnd);  i++;}}
        else if (!strcmp(argv[i], "-s")) { if (i!=argc-1){ strtnum = atoi(argv[i+1]); i++;}}
        else if (!strcmp(argv[i], "-e")) { if (i!=argc-1){ stopnum = atoi(argv[i+1]); i++;}}
        else if (!strcmp(argv[i], "-x")) { if (i!=argc-1){ xshift = (float)atof(argv[i+1]); i++;}}
        else if (!strcmp(argv[i], "-y")) { if (i!=argc-1){ yshift = (float)atof(argv[i+1]); i++;}}
        else if (!strcmp(argv[i], "-z")) { if (i!=argc-1){ zshift = (float)atof(argv[i+1]); i++;}}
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
        else if (!strcmp(argv[i], "--fbx"))  { format  = JBXL_3D_FORMAT_FBX;}    // FBXデータを出力（静的なメッシュ．スキンは未対応で，--joint は無視する）
        else if (!strcmp(argv[i], "--stl"))  { format  = JBXL_3D_FORMAT_STL_A;}  // STLデータを出力
        else if (!strcmp(argv[i], "--tga"))  { texture = JBXL_TEXTURE_TGA;}      // テクスチャとして TGA ファイルを使う
        else if (!strcmp(argv[i], "--png"))  { texture = JBXL_TEXTURE_PNG;}      // テクスチャとして PNG ファイルを使う
        else if (!strcmp(argv[i], "--dg"))   { degeneracy = true;}
        else if (!strcmp(argv[i], "--nooffset")) { degeneracy = true;}
        else if (!strcmp(argv[i], "--joint")){ procJoints = true;}
        else if (!strcmp(argv[i], "--ltree")){ lindenTree = true;}   // リンデンツリーを生成する
        else if (!strcmp(argv[i], "--noavatar")){ systemAvatar = false;}   // 外見ノートカードからアバターを出力しない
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
    if (tscale.buf!=NULL) {
        scale = (float)atof((char*)tscale.buf);
        if (scale<=0.0f) scale = (float)TRNT_DEFAULT_TEX_SCALE;
    }
    if (format==JBXL_3D_FORMAT_FBX && procJoints) {
        // FBX のジョイント（スキン）は未対応．静的なメッシュだけを出力する
        PRINT_MESG("%s : WARNING: joints (skins) are not supported for FBX yet. --joint is ignored and static meshes are output.\n", argv[0]);
        procJoints = false;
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
            oar.ReadTerrainData();
            oar.SetTerrainTextureScale(scale);
            int tnum = oar.GenerateTerrainDataFile();
            if (tnum<oar.terrainNum) {
                // 一部の地形を生成できなかった場合は，残りの変換を続けて，終了コードで知らせる
                PRINT_MESG("%s : ERROR: failed to convert terrain data (%d/%d)\n", argv[0], tnum, oar.terrainNum);
                exitcode = 1;
            }
            strtnum = 1;
        }
        if (stopnum!=0) {
            oar.GenerateObjectFromDataIndex(strtnum, stopnum, useBrep, (char*)cmmnd.buf);
        }
    }
    if (oar.GetOutputErrorNum()>0) {
        // ファイルの出力に失敗した場合（現在は FBX だけ）は，終了コードで知らせる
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

