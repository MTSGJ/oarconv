#ifndef  __JBXL_OAR_GENERAL_TOOL_H_
#define  __JBXL_OAR_GENERAL_TOOL_H_

/**
@brief   OARConverter用の汎用ツール
@file    GeneralTool.h

@author  Fumi.Iseki 
@date    2026/12/30
*/

#include "tools++.h"
#include "xtools.h"
#include "tlist.h"
#include "tjson.h"
#include "txml.h"
#include "Gdata.h"

#include "Jpeg2KTool.h"
#include "TgaTool.h"
#include "PngTool.h"
#include "image_check.h"

#include "MaterialParam.h"
#include "MeshObjectData.h"


// OAR の画像（信頼できないデータ）の PNG の検査と読み込みの制限値．画像キャッシュの検査（OARTool.cpp），
// hasValidAlphaChannel()，スカルプト画像の読み込み（MeshMaker.cpp）で共通に使う（setOARPNGLimit()）．
#define  OART_TEXFILE_MAX_DIM       32768                       ///< 画像の幅・高さの最大値
#define  OART_TEXFILE_MAX_RAW       ((uint64_t)1<<32)           ///< PNG の解凍後の画像データの最大サイズ
#define  OART_PNG_MAX_CHUNK         ((size_t)8*1024*1024)       ///< libpng の補助チャンク1個の展開の上限
#define  OART_PNG_MAX_ALLOC         ((size_t)32*1024*1024)      ///< libpng が確保する領域の合計の上限

//#define  MTRL_DEFAULT_ALPHA         0.90    // 0.99 is not Transparent
#define  MTRL_DEFAULT_COLOR         0.0001



namespace  jbxl {


extern tList* AlphaChannelList;


///////////////////////////////////////////////////////////////////////////////////////////////
//

// OAR の画像の PNG の検査と読み込みの制限値を設定する（OART_TEXFILE_MAX_DIM 等）
void  setOARPNGLimit(PNGCheckLimit* lim);

// 有効なαチャンネルを持っているかどうか調べる．
bool  hasValidAlphaChannel(const char* texture, tList* resourceList);

// Degenerate（縮退）状態時に，ファイル名の座標情報を載せる．
void  setDegenerateFname(Buffer* out_fname, int engine, Vector<double> shift, const char* magic_str);

// XMLのJointのテンプレートから，必要な jount の情報だけ抜き出して返す
tList*  selectJointsFromXMLTemplate(SkinJointData* joints, tXML* joints_template);
tList*  _set_parent_joins(tXML* joints_template, tList* list);
// XMLのJointのテンプレートから，全てのジョイントの階層（間引く前の正規の階層）を返す．テンプレートは変更しない
tList*  getJointsHierarchyFromXMLTemplate(tXML* joints_template);

void  makeFolders(const char* base, const char* sub);
void  rmFolders(const char* base, const char* tex);

}       // namespace


#endif

