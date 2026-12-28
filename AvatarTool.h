#ifndef  __JBXL_OS_AVATAR_TOOL_H_
#define  __JBXL_OS_AVATAR_TOOL_H_

/**
@brief 非メッシュアバター（システムアバター）のサポート（既定で有効．--noavatar で無効）
@file  AvatarTool.h

外見ノートカード（osAgentSaveAppearance で保存した LLSD）から，Second Life Viewer の形状生成アルゴリズムを移植した
静的なアバター（T ポーズ）を生成する．アバターの形状の計算は LindenAvatar.cpp（Second Life Viewer のコードの移植．LGPL 2.1）で行う．
実際の Viewer の表示との数値・画像による比較は行っていない．未対応の処理（モーフマスク付きのモーフ等）は LindenAvatar.cpp を参照．

@author  Fumi.Iseki
@date    2026 12/27
*/

#include <string>
#include <vector>

#include "Vector.h"
#include "Rotation.h"
#include "AffineTrans.h"
#include "txml.h"
#include "MeshObjectData.h"

#include "PrimShape.h"
#include "MeshMaker.h"
#include "LindenAvatar.h"


#define  OART_AVATAR_CHARACTER_DIR      "character"     ///< アセットディレクトリの下のアバターのデータのディレクトリ
#define  OART_AVATAR_MAX_ATTACHMENTS    256             ///< 1体のアバターの装着物の最大数
#define  OART_AVATAR_MAX_NOTECARD_SIZE  (1024*1024)     ///< 外見ノートカードの最大サイズ
#define  OART_AVATAR_MAX_VISUALPARAMS   4096            ///< visualparams の最大バイト数（不正なデータの検出用）
#define  OART_AVATAR_MAX_TEXTURES       256             ///< textures の最大数（同上）
#define  OART_AVATAR_MAX_LLSD_DEPTH     32              ///< 外見ノートカードの LLSD の入れ子の深さの上限
#define  OART_AVATAR_MAX_MESH_SIZE      (256*1024*1024) ///< 装着物のメッシュファイルの最大サイズ
#define  OART_AVATAR_MAX_SKIN_SIZE      (16*1024*1024)  ///< 装着物のメッシュのスキン情報の解凍後の最大サイズ（gz_decode_data_limit() の上限）
#define  OART_AVATAR_MAX_JOINT_OFFSET   256.0           ///< 関節位置の上書き（alt_inverse_bind_matrix の平行移動）の絶対値の上限
#define  OART_AVATAR_MAX_COORD          1.0e6           ///< 置く位置等の絶対値の上限（不正なデータの検出用）
#define  OART_AVATAR_MIN_SCALE          1.0e-5          ///< プリム（容器，装着物）のスケールの各成分の下限（0 以下と非有限は不正）
#define  OART_AVATAR_MAX_SCALE          1.0e4           ///< プリム（容器，装着物）のスケールの各成分の上限（不正なデータの検出用）
#define  OART_AVATAR_BAKE_SUFFIX        "bake"          ///< ベイクテクスチャの変換後のファイル名の追加文字列（<UUID>_bake.png）

#define  OART_AVATAR_IMG_INVISIBLE      "3a367d1c-bef1-6d43-7595-e88c1e3aadb3"  ///< IMG_INVISIBLE（indra_constants.cpp）
#define  OART_AVATAR_IMG_DEFAULT_AVATAR "c228d1cf-4b5d-4ba8-84f4-899a0796aa97"  ///< IMG_DEFAULT_AVATAR
#define  OART_AVATAR_IMG_DEFAULT        "d2114404-dd59-4a4d-8e6c-49359e91bbf0"  ///< IMG_DEFAULT


namespace  jbxl {


/// 外見ノートカードの内容
class  AvatarAppearance
{
public:
    struct Attachment {
        int          point;
        std::string  asset;
    };

    std::vector<unsigned char>  visualparams;
    std::vector<std::string>    textures;
    std::vector<Attachment>     attachments;

public:
    AvatarAppearance(void) {}
    bool  readNotecard(const char* path, std::string* reason=NULL);
    std::string  getTexture(int idx) const { if (idx>=0 && idx<(int)textures.size()) return textures[idx]; return "";}
};


/// オブジェクトのインベントリのノートカード
struct  AvatarNotecardItem
{
    std::string  part;      ///< ノートカードを持つプリム（SceneObjectPart）の UUID
    std::string  asset;     ///< ノートカードのアセットの UUID
};


/// アバターを置くプリム（ノートカードを持つプリム）の位置，スケール，回転．位置は地形のシフトを加えたもの．
struct  AvatarPlacement
{
    Vector<double>      pos;
    Vector<double>      scale;
    Quaternion<double>  rot;
    bool                rotFinite;
    std::string         name;       ///< プリムの名前（メッセージ用）
};


/// 生成したアバターのメッシュデータ
struct  AvatarMeshData
{
    MeshObjectData*  data;
    bool             bake;          ///< 体のメッシュで，ベイクテクスチャ（5成分の JPEG 2000 の場合がある）を使う
};


bool  isUUIDString(const char* str);
std::vector<AvatarNotecardItem>  FindNotecardItems(tXML* xml);
bool  hasValidBakedAlphaChannel(const char* texture, tList* resourceList);


/**
非メッシュアバターの生成．アバターの共通データ（avatar_lad.xml 等）は最初に必要になった時に一度だけ読み込む．
*/
class  AvatarTool
{
public:
    AvatarTool(void) { base = NULL; tried = false;}
    virtual ~AvatarTool(void) { free();}

    void  free(void);
    bool  loadBase(const char* astdirs);
    bool  isLoaded(void) { return (base!=NULL && base->loaded);}

    std::vector<AvatarMeshData>  GenerateAvatar(const AvatarAppearance& app, const AvatarPlacement& place, tList* assetsFiles, bool useBrep);

private:
    LindenAvatarBase* base;
    bool              tried;

    AvatarTool(const AvatarTool&) = delete;
    AvatarTool& operator=(const AvatarTool&) = delete;
};


}       // namespace

#endif
