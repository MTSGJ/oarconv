
/**
@brief 非メッシュアバター（システムアバター）のサポート（既定で有効．--noavatar で無効）
@file  AvatarTool.cpp

外見ノートカード（osAgentSaveAppearance で保存した LLSD）を読み，アバターの体（ベースメッシュ）と装着物を
MeshObjectData として生成する．形状の計算は LindenAvatar.cpp（Second Life Viewer のコードの移植）で行う．

- 体の各部分は，ノートカードのベイクテクスチャが IMG_INVISIBLE の場合は出力しない（メッシュボディ等で隠している）．
  スカートは，スカートのベイクテクスチャが定義されている（IMG_DEFAULT_AVATAR，IMG_DEFAULT でない）場合のみ出力する
  （LLVOAvatar::isWearingWearableType(), isTextureDefined() と同じ判定）．
- アバターは，ノートカードを持つプリムの位置（X, Y）に置き，プリムの底面（位置の Z − スケールの Z / 2）を地面として，
  ペルビスを地面から LindenAvatar::getPelvisHeight() の高さに置く．回転はプリムの回転の Z軸周り（ヨー）のみを使う．
  姿勢は T ポーズ（アニメーション無し）である．
- 装着物（attachments）はアセットのオブジェクトを読み込み，装着点に置く．リグ付きメッシュは，アバターの骨格
  （視覚パラメータとリグ付きメッシュの関節位置の上書きを反映したもの）に合わせて頂点を変形する．
  HUD，未知の装着点，不正な形状・スキン情報を持つ装着物は，関節位置の上書きを行う前に除外する．
  変形に失敗したリグ付きメッシュは出力せず，その関節位置の上書きを除いて骨格を計算し直す．

このファイルは OAR Converter のオリジナルのコード（BSD 3-Clause License）であり，Second Life Viewer のコードはコピーしていない．
ただし，次の判定や計算は Second Life Viewer Source Code（https://github.com/secondlife/viewer, commit e88338301a9f8ef8f2b32cd49eebe757309c5531）
の動作を参考にして実装した．
  - ベイクテクスチャの番号と体の部分の対応，IMG_INVISIBLE 等の判定（llavatarappearancedefines.cpp, llvoavatar.cpp）
  - アルファマスクの閾値 0.2（LLDrawPoolAvatar::sMinimumAlpha, lldrawpoolavatar.cpp）
  - 装着物の位置（装着点の座標系でのルートプリムの位置と回転）（llviewerjointattachment.cpp, llvoavatar.cpp）
  - リグ付きメッシュの頂点の変形と重みの正規化，骨格に無い関節を mPelvis（関節番号 0）として扱うこと（llskinningutil.cpp）．
    重みを持たない頂点を最初の関節に割り当てること（llvolume.cpp）
  - 関節位置の上書きの条件（alt_inverse_bind_matrix の数が joint_names の数と一致する場合のみ）（llvoavatar.cpp,
    LLVOAvatar::addAttachmentOverridesForObject()），スキン情報の行列の数の検査（llmodel.cpp, LLMeshSkinInfo::fromLLSD()）
アバターの形状の計算（Viewer のコードの移植）は LindenAvatar.cpp（LGPL 2.1）にある．

@author  Fumi.Iseki
@date    2026 12/29
*/

#include "AvatarTool.h"
#include "GeneralTool.h"
#include "LogDocTool.h"

#include <cmath>
#include <cfloat>
#include <cstdio>
#include <cstring>
#include <cerrno>
#include <climits>
#include <set>
#include <stdexcept>


using namespace jbxl;


///////////////////////////////////////////////////////////////////////////////////////////////
// Utilities
//

/**
UUID の文字列（8-4-4-4-12 の16進数）か．ファイル名の生成に使う前に検査する．
*/
bool  jbxl::isUUIDString(const char* str)
{
    if (str==NULL || strlen(str)!=36) return false;
    for (int i=0; i<36; i++) {
        char c = str[i];
        if (i==8 || i==13 || i==18 || i==23) {
            if (c!='-') return false;
        }
        else if (!((c>='0' && c<='9') || (c>='a' && c<='f') || (c>='A' && c<='F'))) {
            return false;
        }
    }
    return true;
}


static std::string  lower_string(const std::string& s)
{
    std::string r = s;
    for (size_t i=0; i<r.size(); i++) {
        if (r[i]>='A' && r[i]<='Z') r[i] = (char)(r[i] - 'A' + 'a');
    }
    return r;
}


static bool  is_space_char(char c)
{
    return (c==' ' || c=='\t' || c=='\r' || c=='\n');
}


static std::string  trim_string(const std::string& s)
{
    size_t b = 0, e = s.size();
    while (b<e && is_space_char(s[b])) b++;
    while (e>b && is_space_char(s[e-1])) e--;
    return s.substr(b, e - b);
}


// tXML の最初の子（ネームノード）
static tXML*  first_name_child(tXML* node)
{
    if (node==NULL) return NULL;
    for (tXML* nd=node->next; nd!=NULL; nd=nd->ysis) {
        if (nd->ldat.id==XML_NAME_NODE) return nd;
    }
    return NULL;
}

// 次の姉妹（ネームノード）
static tXML*  next_name_sibling(tXML* node)
{
    if (node==NULL) return NULL;
    for (tXML* nd=node->ysis; nd!=NULL; nd=nd->ysis) {
        if (nd->ldat.id==XML_NAME_NODE) return nd;
    }
    return NULL;
}

static bool  is_node(tXML* node, const char* name)
{
    return (node!=NULL && node->ldat.id==XML_NAME_NODE && node->ldat.key.buf!=NULL && !strcmp((const char*)node->ldat.key.buf, name));
}

// ノードの内容（前後の空白を除く）
static std::string  node_text(tXML* node)
{
    if (node==NULL) return "";
    for (tXML* nd=node->next; nd!=NULL; nd=nd->ysis) {
        if (nd->ldat.id==XML_CONTENT_NODE && nd->ldat.key.buf!=NULL) {
            return trim_string(std::string((const char*)nd->ldat.key.buf));
        }
    }
    return "";
}


/**
LLSD のスカラー要素（<integer>，<uuid> 等）の内容．子は内容ノードだけ（または空）でなければならない．
前後の空白は除く．
*/
static bool  leaf_text(tXML* node, std::string& text)
{
    text = "";
    if (node==NULL || node->ldat.id!=XML_NAME_NODE) return false;
    for (tXML* nd=node->next; nd!=NULL; nd=nd->ysis) {
        if (nd->ldat.id==XML_CONTENT_NODE) {
            if (nd->ldat.key.buf!=NULL) text += (const char*)nd->ldat.key.buf;
        }
        else if (nd->ldat.id==XML_COMMENT_NODE) {
            continue;
        }
        else {
            return false;
        }
    }
    text = trim_string(text);
    return true;
}


// 10進数の 32bit 整数（LLSD の integer）．文字列全体が整数でなければならない．
static bool  parse_int32(const std::string& str, int& val)
{
    std::string s = trim_string(str);
    if (s.empty()) return false;
    const char* p = s.c_str();
    char* end = NULL;
    errno = 0;
    long long v = strtoll(p, &end, 10);
    if (end==p || *end!='\0' || errno==ERANGE) return false;
    if (v<INT_MIN || v>INT_MAX) return false;
    val = (int)v;
    return true;
}


// 有限の実数（LLSD の real または integer）．文字列全体が数値でなければならない．
static bool  parse_real(const std::string& str, double& val)
{
    std::string s = trim_string(str);
    if (s.empty()) return false;
    const char* p = s.c_str();
    char* end = NULL;
    errno = 0;
    double v = strtod(p, &end);
    if (end==p || *end!='\0' || !std::isfinite(v)) return false;
    val = v;
    return true;
}


/**
厳密な Base64 のデコード．空白（改行を含む）は無視する．それ以外の文字，不正なパディングはエラー．
*/
static bool  decode_base64_strict(const std::string& str, std::vector<unsigned char>& out)
{
    out.clear();
    std::string s;
    for (size_t i=0; i<str.size(); i++) {
        if (!is_space_char(str[i])) s += str[i];
    }
    if (s.size()%4!=0) return false;

    for (size_t i=0; i<s.size(); i+=4) {
        int v[4];
        int pad = 0;
        for (int k=0; k<4; k++) {
            char c = s[i+k];
            if (c=='=') {
                // パディングは最後のブロックの 3, 4 文字目のみ
                if (i+4!=s.size() || k<2) return false;
                v[k] = 0;
                pad++;
                continue;
            }
            if (pad>0) return false;        // パディングの後にデータ
            if      (c>='A' && c<='Z') v[k] = c - 'A';
            else if (c>='a' && c<='z') v[k] = c - 'a' + 26;
            else if (c>='0' && c<='9') v[k] = c - '0' + 52;
            else if (c=='+') v[k] = 62;
            else if (c=='/') v[k] = 63;
            else return false;
        }
        unsigned int w = (unsigned int)((v[0]<<18) | (v[1]<<12) | (v[2]<<6) | v[3]);
        out.push_back((unsigned char)((w>>16) & 0xff));
        if (pad<2) out.push_back((unsigned char)((w>>8) & 0xff));
        if (pad<1) out.push_back((unsigned char)(w & 0xff));
    }
    return true;
}


/*
node の子が「名前 name の要素 1つ」と空白・コメントだけであるか．その要素を返す（条件を満たさない場合は NULL）．
LLSD のルート（文書の直下の llsd，llsd の直下の map）の検査に使う．空白以外の文字列，他の要素，
<? ?> 等のノードは許さない．
*/
static tXML*  single_child_element(tXML* node, const char* name)
{
    if (node==NULL) return NULL;
    tXML* found = NULL;
    for (tXML* nd=node->next; nd!=NULL; nd=nd->ysis) {
        if (nd->ldat.id==XML_COMMENT_NODE) continue;
        if (nd->ldat.id==XML_CONTENT_NODE) {
            if (nd->ldat.key.buf!=NULL && !trim_string((const char*)nd->ldat.key.buf).empty()) return NULL;
            continue;
        }
        if (nd->ldat.id!=XML_NAME_NODE || found!=NULL || !is_node(nd, name)) return NULL;
        found = nd;
    }
    return found;
}


/**
LLSD XML の値の要素の形式の検査（再帰）．map は key と値の対で，key は重複しない．
スカラーの要素は子に要素を持たない．
*/
static bool  valid_llsd_value(tXML* node, int depth)
{
    if (node==NULL || node->ldat.id!=XML_NAME_NODE || node->ldat.key.buf==NULL) return false;
    if (depth>OART_AVATAR_MAX_LLSD_DEPTH) return false;
    const char* name = (const char*)node->ldat.key.buf;

    if (!strcmp(name, "map") || !strcmp(name, "array")) {
        bool map = !strcmp(name, "map");
        std::set<std::string> keys;
        bool expect_key = true;
        for (tXML* nd=node->next; nd!=NULL; nd=nd->ysis) {
            if (nd->ldat.id==XML_COMMENT_NODE) continue;
            if (nd->ldat.id==XML_CONTENT_NODE) {
                // 要素の間の空白以外の内容は不正
                if (nd->ldat.key.buf!=NULL && !trim_string((const char*)nd->ldat.key.buf).empty()) return false;
                continue;
            }
            if (nd->ldat.id!=XML_NAME_NODE) return false;
            if (map && expect_key) {
                std::string k;
                if (!is_node(nd, "key") || !leaf_text(nd, k)) return false;
                if (keys.find(k)!=keys.end()) return false;     // 重複するキー
                keys.insert(k);
                expect_key = false;
            }
            else {
                if (!valid_llsd_value(nd, depth + 1)) return false;
                expect_key = true;
            }
        }
        return (!map || expect_key);        // map の最後のキーに値が無い
    }

    static const char* scalars[] = { "undef", "boolean", "integer", "real", "uuid", "string", "date", "uri", "binary", NULL };
    for (int i=0; scalars[i]!=NULL; i++) {
        if (!strcmp(name, scalars[i])) {
            std::string t;
            return leaf_text(node, t);
        }
    }
    return false;
}


// map の key に対応する値の要素
static tXML*  llsd_map_value(tXML* map, const char* key)
{
    for (tXML* k=first_name_child(map); k!=NULL; ) {
        tXML* v = next_name_sibling(k);
        if (v==NULL) break;
        std::string kn;
        if (is_node(k, "key") && leaf_text(k, kn) && kn==key) return v;
        k = next_name_sibling(v);
    }
    return NULL;
}


// LLSD の uuid 要素．空の要素は NULL UUID．
static bool  llsd_uuid(tXML* node, std::string& uuid)
{
    std::string t;
    if (!is_node(node, "uuid") || !leaf_text(node, t)) return false;
    if (t.empty()) t = "00000000-0000-0000-0000-000000000000";
    if (!isUUIDString(t.c_str())) return false;
    uuid = lower_string(t);
    return true;
}


#define  READ_FILE_ERROR     -1      // ファイルが無い，読み込みエラー
#define  READ_FILE_TOO_LARGE -2      // maxsz を超える

// ファイルを読み込む．成功した場合は 0
static int  read_file_data(const char* path, std::string& data, size_t maxsz)
{
    data.clear();
    if (path==NULL) return READ_FILE_ERROR;
    FILE* fp = fopen(path, "rb");
    if (fp==NULL) return READ_FILE_ERROR;
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), fp))>0) {
        data.append(buf, n);
        if (data.size()>maxsz) {
            fclose(fp);
            data.clear();
            return READ_FILE_TOO_LARGE;
        }
    }
    bool err = (ferror(fp)!=0);
    fclose(fp);
    if (err) {
        data.clear();
        return READ_FILE_ERROR;
    }
    return 0;
}

static bool  read_file(const char* path, std::string& data, size_t maxsz)
{
    return (read_file_data(path, data, maxsz)==0);
}


// TaskInventoryItem の子 name の子 UUID（<AssetID><UUID>...</UUID></AssetID>）または内容
static std::string  item_value(tXML* item, const char* name, bool uuid)
{
    for (tXML* nd=first_name_child(item); nd!=NULL; nd=next_name_sibling(nd)) {
        if (!is_node(nd, name)) continue;
        if (!uuid) return node_text(nd);
        tXML* u = first_name_child(nd);
        if (is_node(u, "UUID")) return node_text(u);
        return node_text(nd);
    }
    return "";
}

static void  find_notecard_items(tXML* node, std::vector<AvatarNotecardItem>& items, std::set<std::string>& seen, int depth)
{
    if (depth>64) return;
    for (tXML* nd=node; nd!=NULL; nd=nd->ysis) {
        if (nd->ldat.id!=XML_NAME_NODE) continue;
        if (is_node(nd, "TaskInventoryItem")) {
            if (item_value(nd, "InvType", false)=="7") {           // 7: Notecard (LLInventoryType::IT_NOTECARD)
                AvatarNotecardItem it;
                it.asset = lower_string(item_value(nd, "AssetID", true));
                it.part  = lower_string(item_value(nd, "ParentPartID", true));
                if (isUUIDString(it.asset.c_str()) && isUUIDString(it.part.c_str())) {
                    // 同じプリムの同じアセットのノートカード（インベントリの複製）は 1つとする
                    std::string key = it.part + "/" + it.asset;
                    if (seen.find(key)==seen.end()) {
                        seen.insert(key);
                        items.push_back(it);
                    }
                }
            }
        }
        else {
            find_notecard_items(nd->next, items, seen, depth + 1);
        }
    }
}


/**
オブジェクトの XML（SceneObjectGroup）のインベントリからノートカードを探す．外見ノートカードかどうかは調べない．
同じプリムに同じアセットのノートカードが複数ある場合は 1つとする．順番は XML の中の順番．
*/
std::vector<AvatarNotecardItem>  jbxl::FindNotecardItems(tXML* xml)
{
    std::vector<AvatarNotecardItem> items;
    std::set<std::string> seen;
    if (xml!=NULL) find_notecard_items(xml->next, items, seen, 0);
    return items;
}


///////////////////////////////////////////////////////////////////////////////////////////////
// AvatarAppearance
//

// 本文の先頭が LLSD か（空白と <?xml ...?> は飛ばす）．外見ノートカードの候補かどうかの判定に使う
static bool  llsd_like_text(const std::string& data, size_t pos)
{
    size_t e = data.size();
    while (pos<e && is_space_char(data[pos])) pos++;
    if (!data.compare(pos, 5, "<?xml")) {
        size_t d = data.find("?>", pos);
        if (d==std::string::npos) return false;
        pos = d + 2;
        while (pos<e && is_space_char(data[pos])) pos++;
    }
    return !data.compare(pos, 6, "<llsd>");
}


// 1行を読む（改行は \n．直前の \r は除く）
static bool  read_line(const std::string& data, size_t& pos, std::string& line)
{
    if (pos>=data.size()) return false;
    size_t e = data.find('\n', pos);
    if (e==std::string::npos) return false;
    line = data.substr(pos, e - pos);
    if (!line.empty() && line[line.size()-1]=='\r') line.erase(line.size()-1);
    pos = e + 1;
    return true;
}


/**
外見ノートカード（Linden text version 2 の中の LLSD）を読み込む．

ノートカードの形式（Linden text version 2，埋め込みアイテム無し，Text length のバイト数の本文と最後の "}"．"}" の後の空白と NUL は許す），
本文の先頭が LLSD でないもの（通常のノートカード）は，形式の検査の前に外見ノートカードではないと判定する．
LLSD の形式（ルートは llsd の下の map 1つ，map のキーは重複しない），必要な項目の型と値を検査する．
外見ノートカードでない場合，形式が不正な場合は false を返す（reason に理由を入れる）．

- visualparams: binary（Base64）．2〜OART_AVATAR_MAX_VISUALPARAMS バイト．必須．
- textures:     uuid の array．OART_AVATAR_MAX_TEXTURES 個以下．必須．
- attachments:  map の array．各 map は point（integer）と asset（uuid）を持つ．任意．
  装着点の番号の妥当性（HUD，未知の装着点）はここでは判定しない（AvatarTool::GenerateAvatar() で判定する）．
その他のキー（serial, height, wearables 等）は形式だけを検査する．
*/
bool  AvatarAppearance::readNotecard(const char* path, std::string* reason)
{
    visualparams.clear();
    textures.clear();
    attachments.clear();
    std::string dummy;
    std::string& why = (reason!=NULL) ? *reason : dummy;
    why = "";
    if (path==NULL) { why = "no path"; return false;}

    std::string data;
    int rd = read_file_data(path, data, OART_AVATAR_MAX_NOTECARD_SIZE);
    if (rd==READ_FILE_TOO_LARGE) { why = "the notecard is too large"; return false;}
    if (rd!=0) { why = "file not found or read error"; return false;}

    // Linden text version 2 のヘッダ
    size_t pos = 0;
    std::string line;
    if (!read_line(data, pos, line) || line!="Linden text version 2") { why = "not a Linden text version 2 notecard"; return false;}
    if (!read_line(data, pos, line) || line!="{") { why = "invalid notecard header"; return false;}
    if (!read_line(data, pos, line) || line.compare(0, 23, "LLEmbeddedItems version")) { why = "invalid notecard header"; return false;}
    if (!read_line(data, pos, line) || line!="{") { why = "invalid notecard header"; return false;}
    if (!read_line(data, pos, line) || line!="count 0") { why = "notecard has embedded items"; return false;}
    if (!read_line(data, pos, line) || line!="}") { why = "invalid notecard header"; return false;}
    if (!read_line(data, pos, line) || line.compare(0, 12, "Text length ")) { why = "invalid notecard header"; return false;}
    // 本文が LLSD でないもの（通常のノートカード）は，本文の長さ等の形式に関わらず外見ノートカードではない
    if (!llsd_like_text(data, pos)) { why = "the notecard is not an LLSD document"; return false;}

    int tlen = -1;
    if (!parse_int32(line.substr(12), tlen) || tlen<=0 || (size_t)tlen>data.size()-pos) { why = "invalid text length"; return false;}
    std::string body = data.substr(pos, (size_t)tlen);
    // 本文の後は "}"．その後の空白と NUL（ノートカードの末尾に付く場合がある）は許す
    std::string tail = data.substr(pos + (size_t)tlen);
    while (!tail.empty() && tail[tail.size()-1]=='\0') tail.erase(tail.size()-1);
    tail = trim_string(tail);
    if (tail!="}") { why = "text length does not match the notecard body"; return false;}

    // 本文は LLSD（<?xml ...?> は省略可）だけ
    std::string text = trim_string(body);
    if (!text.compare(0, 5, "<?xml")) {
        size_t e = text.find("?>");
        if (e==std::string::npos) { why = "invalid XML declaration"; return false;}
        text = trim_string(text.substr(e + 2));
    }
    if (text.size()<13 || text.compare(0, 6, "<llsd>") || text.compare(text.size()-7, 7, "</llsd>")) {
        why = "the notecard is not an LLSD document";
        return false;
    }
    if (text.find("visualparams")==std::string::npos) { why = "no visualparams"; return false;}
    // tXML はタグ名の直後の改行を受け付けないので，改行とタブを空白にする
    for (size_t i=0; i<text.size(); i++) {
        if (text[i]=='\r' || text[i]=='\n' || text[i]=='\t') text[i] = ' ';
        else if (text[i]=='\0') { why = "NUL character in the notecard"; return false;}
    }

    std::vector<char> buf(text.begin(), text.end());
    buf.push_back('\0');
    tXML* xml = xml_parse(&buf[0]);
    if (xml==NULL) { why = "XML parse error"; return false;}
    if (xml->state!=JBXL_XML_PARSED) {
        del_all_xml(&xml);
        why = "XML parse error";
        return false;
    }

    // ルートは <llsd> 1つ，その子は <map> 1つ（それ以外は空白とコメントだけ．llsd の直下の文字列等は不正）
    tXML* llsd = single_child_element(xml, "llsd");
    tXML* map  = single_child_element(llsd, "map");
    bool ok = (llsd!=NULL && map!=NULL);
    if (ok) ok = valid_llsd_value(map, 0);
    if (!ok) {
        del_all_xml(&xml);
        why = "invalid LLSD structure";
        return false;
    }

    // visualparams
    tXML* val = llsd_map_value(map, "visualparams");
    std::string t;
    if (!is_node(val, "binary") || !leaf_text(val, t)) ok = false;
    if (ok) {
        char* attr = xml_get_node_attr(val, "encoding");
        if (attr!=NULL) {
            std::string enc = attr;
            if (enc.size()>=2 && (enc[0]=='"' || enc[0]=='\'') && enc[enc.size()-1]==enc[0]) enc = enc.substr(1, enc.size()-2);
            if (enc!="base64") ok = false;
        }
    }
    if (ok && !decode_base64_strict(t, visualparams)) ok = false;
    if (ok && (visualparams.size()<2 || visualparams.size()>OART_AVATAR_MAX_VISUALPARAMS)) ok = false;
    if (!ok) {
        del_all_xml(&xml);
        visualparams.clear();
        why = "invalid visualparams";
        return false;
    }

    // textures
    val = llsd_map_value(map, "textures");
    if (!is_node(val, "array")) ok = false;
    for (tXML* u=first_name_child(val); ok && u!=NULL; u=next_name_sibling(u)) {
        std::string uuid;
        if (!llsd_uuid(u, uuid) || textures.size()>=OART_AVATAR_MAX_TEXTURES) ok = false;
        else textures.push_back(uuid);
    }
    if (!ok) {
        del_all_xml(&xml);
        visualparams.clear();
        textures.clear();
        why = "invalid textures";
        return false;
    }

    // attachments（任意）
    val = llsd_map_value(map, "attachments");
    if (val!=NULL) {
        if (!is_node(val, "array")) ok = false;
        for (tXML* m=first_name_child(val); ok && m!=NULL; m=next_name_sibling(m)) {
            Attachment at;
            at.point = -1;
            tXML* pt = is_node(m, "map") ? llsd_map_value(m, "point") : NULL;
            tXML* as = is_node(m, "map") ? llsd_map_value(m, "asset") : NULL;
            if (!is_node(pt, "integer") || !leaf_text(pt, t) || !parse_int32(t, at.point) || !llsd_uuid(as, at.asset)) {
                ok = false;
                break;
            }
            tXML* it = llsd_map_value(m, "item");
            std::string item;
            if (it!=NULL && !llsd_uuid(it, item)) { ok = false; break;}
            attachments.push_back(at);
        }
        if (!ok) {
            del_all_xml(&xml);
            visualparams.clear();
            textures.clear();
            attachments.clear();
            why = "invalid attachments";
            return false;
        }
    }
    del_all_xml(&xml);

    return true;
}


///////////////////////////////////////////////////////////////////////////////////////////////
// Baked textures
//

/**
ベイクテクスチャが有効なアルファチャンネルを持つか．OARTool::ConvertTexture() の bake=true の場合と同じ成分の解釈で判定する．
JPEG 2000 の 5成分（RGBA + モーフマスク）と 4成分は 4番目，2成分は 2番目の成分をアルファとする．それ以外の成分数は false．
JPEG 2000 以外は hasValidAlphaChannel() と同じ．
*/
bool  jbxl::hasValidBakedAlphaChannel(const char* texture, tList* resourceList)
{
    if (texture==NULL) return false;
    char* path = get_resource_path((char*)texture, resourceList);
    char* extn = get_file_extension(path);
    if (path==NULL || extn==NULL) return false;
    if (!(extn[0]=='j' || extn[0]=='J')) return hasValidAlphaChannel(texture, resourceList);

    bool ret = false;
    JPEG2KImage jpg = readJPEG2KFile(path);
    if (jpg.state==0) {
        MSGraph<uByte> vp = JPEG2KImage2MSGraph<uByte>(jpg);
        int apl = -1;
        if (vp.zs==5 || vp.zs==4) apl = 3;
        else if (vp.zs==2)        apl = 1;
        if (apl>0 && vp.gp!=NULL) {
            int   psz = vp.xs*vp.ys;
            uByte* pp = vp.gp + psz*apl;
            for (int i=0; i<psz; i++) {
                if (pp[i]!=255) {
                    ret = true;
                    break;
                }
            }
        }
        vp.free();
    }
    jpg.free();
    return ret;
}


///////////////////////////////////////////////////////////////////////////////////////////////
// AvatarTool
//

void  AvatarTool::free(void)
{
    if (base!=NULL) delete base;
    base = NULL;
    tried = false;
}


/**
アバターの共通データを読み込む．アセットディレクトリ（OARTool の pathAST．Windows は '|'，それ以外は ':' 区切り）の
下の character ディレクトリから，最初に読み込めたものを使う．読み込みは最初の一回だけ試みる．
*/
bool  AvatarTool::loadBase(const char* astdirs)
{
    if (isLoaded()) return true;
    if (tried) return false;
    tried = true;
    if (astdirs==NULL) return false;

#ifdef WIN32
    const char sep = '|';
    const char* dsep = "\\";
#else
    const char sep = ':';
    const char* dsep = "/";
#endif
    std::string dirs(astdirs);
    size_t p = 0;
    while (p<=dirs.size()) {
        size_t e = dirs.find(sep, p);
        if (e==std::string::npos) e = dirs.size();
        std::string dir = dirs.substr(p, e - p);
        p = e + 1;
        if (dir.empty()) continue;
        if (dir[dir.size()-1]!='/' && dir[dir.size()-1]!='\\') dir += dsep;
        dir += OART_AVATAR_CHARACTER_DIR;

        LindenAvatarBase* b = new LindenAvatarBase();
        if (b->load(dir.c_str())) {
            base = b;
            PRINT_MESG("AvatarTool::loadBase: avatar data are loaded from %s\n", dir.c_str());
            return true;
        }
        delete b;
    }
    // 有効な外見ノートカードが最初に見つかった時にだけ呼ばれる（OARTool::generateAvatarData()）．一度だけ表示する
    PRINT_MESG("AvatarTool::loadBase: WARNING: appearance notecards are found, but valid avatar data (%s/avatar_lad.xml etc.) are not found in the assets directories.\n", OART_AVATAR_CHARACTER_DIR);
    PRINT_MESG("AvatarTool::loadBase: WARNING: avatars are not exported. place the avatar data of the Second Life Viewer (see assets/character/README.txt), or use --noavatar.\n");
    return false;
}


//
// リグ付きメッシュの変形（MeshObjectDataFromPrimShape() から呼ばれる）
//
class  AvatarSkinDeformer : public MeshVertexDeformer
{
public:
    const LindenAvatar*  avatar;
    Vector<double>       shift;     // アバターの位置
    Quaternion<double>   rotate;    // アバターの回転
    int                  failed;    // DEFORM_FAILED を返した回数
    SkinJointData*       skin;      // 次に変形するメッシュのスキン情報（check_mesh_skin() が検査したもの．NULL はスキン情報無し．所有権は呼び出し側）

    AvatarSkinDeformer(const LindenAvatar* av, Vector<double> s, Quaternion<double> q) { avatar = av; shift = s; rotate = q; failed = 0; skin = NULL;}

    int   deform(TriPolygonData* tridata, int tri_num, SkinJointData* skin, AffineTrans<double>& affine);
    int   deform_body(TriPolygonData* tridata, int tri_num, SkinJointData* skin, AffineTrans<double>& affine);
    // MeshObjectDataFromPrimShape() にメッシュファイルのスキン情報を読ませず，検査済みのスキン情報を使わせる
    bool  getSkin(SkinJointData** sk) { if (sk!=NULL) *sk = skin; return true;}

private:
    int   fail(const char* msg) { PRINT_MESG("AvatarSkinDeformer::deform: WARNING: %s\n", msg); failed++; return DEFORM_FAILED;}
};


static bool  finite_vector_xyz(double x, double y, double z)
{
    return (std::isfinite(x) && std::isfinite(y) && std::isfinite(z) &&
            fabs(x)<=OART_AVATAR_MAX_COORD && fabs(y)<=OART_AVATAR_MAX_COORD && fabs(z)<=OART_AVATAR_MAX_COORD);
}


#ifdef AVATARTOOL_TEST_HOOKS
// 試験専用の失敗の注入（AVATARTOOL_TEST_HOOKS を定義して，このソースを試験プログラムに取り込んだ場合だけ有効）．
// 1: 一時領域の確保の後，2 番目の三角形の計算中に std::bad_alloc を投げる．2: 出力時のアフィン変換の行列を失わせる
// (Matrix の確保の失敗と同じ状態)．製品のビルドでは何もしない．
static int  _avatar_test_point = 0;
#endif


static bool  finite_matrix(const double m[4][4])
{
    for (int r=0; r<4; r++) for (int c=0; c<4; c++) {
        if (!std::isfinite(m[r][c])) return false;
    }
    return true;
}


/**
リグ付きメッシュの頂点を v' = Σ w_j (World_j * InverseBind_j) * BindShape * v で変形する（LindenAvatar::getSkinningMatrix()）．
重みは関節ごとの重みの和で正規化する．重みの和が 0 の頂点は，最初の関節（関節番号 0）の行列で変換する（llvolume.cpp）．
骨格に無い関節は mPelvis として扱う（LLSkinningUtil::initJointNums(): 関節番号 0）．
頂点はアバター座標系になり，出力時のアフィン変換はアバターの位置と回転になる．

全ての頂点と法線を一時領域で計算し，全て成功した場合だけ tridata を書き換える．
スキン情報が無いメッシュは DEFORM_NONE，スキン情報があるが変形できない（重みが無い，行列が不正，非有限値が生じる等）メッシュは DEFORM_FAILED．
作業領域の確保に失敗した場合 (std::bad_alloc 等) も DEFORM_FAILED（tridata と affine は変更しない．メッシュは出力しない）．
出力時のアフィン変換も一時的な AffineTrans で作って検査し（Matrix の確保の失敗は例外にならず空の行列になるので，値で確認する），
全て成功した後に，確保を伴わない代入だけで tridata と affine を書き換える．
*/
int  AvatarSkinDeformer::deform(TriPolygonData* tridata, int tri_num, SkinJointData* skin, AffineTrans<double>& affine)
{
    try {
        return deform_body(tridata, tri_num, skin, affine);
    }
    catch (std::exception&) {
        return fail("no more memory (or too many vertices)");
    }
}


/// deform() の本体．tridata と affine は最後に（全ての計算が終わってから）書き換えるので，途中で例外が起きても変更されない
int  AvatarSkinDeformer::deform_body(TriPolygonData* tridata, int tri_num, SkinJointData* skin, AffineTrans<double>& affine)
{
    if (skin==NULL || skin->num_joints<=0) return DEFORM_NONE;       // リグ付きメッシュではない
    if (avatar==NULL) return fail("no avatar");
    if (tridata==NULL || tri_num<=0) return fail("no polygon data");
    if (skin->inverse_bind==NULL) return fail("no inverse bind matrices");

    bool has_weight = false;
    for (int t=0; t<tri_num; t++) {
        if (tridata[t].has_weight) { has_weight = true; break;}
    }
    if (!has_weight) return fail("the rigged mesh has no weights");

    int jnum = skin->num_joints;
    // 要素数の上限 (size_t が 32bit の場合も乗算が溢れないように，確保と添字の計算の前に検査する)．
    // 実際の関節数はスキン情報の大きさ (OART_AVATAR_MAX_SKIN_SIZE) で，三角形の数は確保済みの tridata で制限されているが，ここでも確認する
    if ((size_t)jnum > std::vector<double>().max_size()/16) return fail("too many joints");
    if ((size_t)tri_num > std::vector<Vector<double> >().max_size()/3) return fail("too many triangles");
    double bs[4][4];
    for (int i=0; i<4; i++) for (int j=0; j<4; j++) bs[i][j] = skin->bind_shape.element(i+1, j+1);
    if (!finite_matrix(bs)) return fail("invalid bind shape matrix");

    std::vector<double> mats(16*(size_t)jnum, 0.0);
    for (int j=0; j<jnum; j++) {
        size_t mj = 16*(size_t)j;
        const char* name = skin->joint_names.get_value(j);
        if (name==NULL) return fail("invalid joint name");
        double ib[4][4], m[4][4];
        for (int r=0; r<4; r++) for (int c=0; c<4; c++) ib[r][c] = skin->inverse_bind[j].element(r+1, c+1);
        if (!finite_matrix(ib)) return fail("invalid inverse bind matrix");
        if (!avatar->getSkinningMatrix(name, ib, m)) {
            DEBUG_MODE PRINT_MESG("AvatarSkinDeformer::deform: joint %s is not in the skeleton (mPelvis is used)\n", name);
            if (!avatar->getSkinningMatrix("mPelvis", ib, m)) return fail("mPelvis is not in the skeleton");
        }
        // m * bind_shape
        for (int r=0; r<4; r++) for (int c=0; c<4; c++) {
            mats[mj + 4*r + c] = m[r][0]*bs[0][c] + m[r][1]*bs[1][c] + m[r][2]*bs[2][c] + m[r][3]*bs[3][c];
        }
    }
    for (size_t e=0; e<mats.size(); e++) {
        if (!std::isfinite(mats[e])) return fail("non-finite skinning matrix");
    }

    // 一時領域で計算する
    std::vector<Vector<double> > vtx(3*(size_t)tri_num), nrm(3*(size_t)tri_num);
    for (int t=0; t<tri_num; t++) {
#ifdef AVATARTOOL_TEST_HOOKS
        if (_avatar_test_point==1 && t==1) throw std::bad_alloc();
#endif
        for (int v=0; v<3; v++) {
            size_t tv = 3*(size_t)t + v;
            double m[16];
            double sum = 0.0;
            for (int e=0; e<16; e++) m[e] = 0.0;
            if (tridata[t].has_weight) {
                // 重みの配列の長さは，重みに現れる関節の番号の最大値 + 1（joint_names の数以下）
                int wn = tridata[t].weight[v].get_size();
                for (int j=0; j<wn; j++) {
                    int w = tridata[t].weight[v].get_value(j);
                    if (w<0) return fail("negative weight");
                    if (w==0) continue;
                    if (j>=jnum) return fail("weight for a joint index out of joint_names");   // 別の関節には割り当てない
                    for (int e=0; e<16; e++) m[e] += mats[16*(size_t)j + e]*(double)w;
                    sum += (double)w;
                }
            }
            if (sum>0.0) {
                for (int e=0; e<16; e++) m[e] /= sum;
            }
            else {
                for (int e=0; e<16; e++) m[e] = mats[e];
            }

            Vector<double> p = tridata[t].vertex[v];
            Vector<double> q;
            q.x = m[0]*p.x + m[1]*p.y + m[2]*p.z  + m[3];
            q.y = m[4]*p.x + m[5]*p.y + m[6]*p.z  + m[7];
            q.z = m[8]*p.x + m[9]*p.y + m[10]*p.z + m[11];
            if (!finite_vector_xyz(q.x, q.y, q.z)) return fail("invalid (non-finite or too large) deformed vertex");
            vtx[tv] = q;

            if (tridata[t].has_normal) {
                // 法線は変形の行列の線形部分 M (3x3) の余因子行列 cof(M) = det(M) M^-T で変換する（拡大縮小が等方でない
                // bind_shape 等でも面に垂直になる．M が特異でも定義でき，det(M)<0 では頂点の順番による向きと一致する）
                Vector<double> n = tridata[t].normal[v];
                double c00 = m[5]*m[10] - m[6]*m[9],  c01 = m[6]*m[8]  - m[4]*m[10], c02 = m[4]*m[9] - m[5]*m[8];
                double c10 = m[2]*m[9]  - m[1]*m[10], c11 = m[0]*m[10] - m[2]*m[8],  c12 = m[1]*m[8] - m[0]*m[9];
                double c20 = m[1]*m[6]  - m[2]*m[5],  c21 = m[2]*m[4]  - m[0]*m[6],  c22 = m[0]*m[5] - m[1]*m[4];
                Vector<double> r;
                r.x = c00*n.x + c01*n.y + c02*n.z;      // cij は M の (i,j) 要素の余因子．(M a)x(M b) = cof(M) (a x b)
                r.y = c10*n.x + c11*n.y + c12*n.z;
                r.z = c20*n.x + c21*n.y + c22*n.z;
                double len = sqrt(r.x*r.x + r.y*r.y + r.z*r.z);
                if (len>0.0 && std::isfinite(len)) { r.x /= len; r.y /= len; r.z /= len;}
                else r = n;                 // 変換で潰れた法線は元の法線を使う
                if (!std::isfinite(r.x) || !std::isfinite(r.y) || !std::isfinite(r.z)) return fail("invalid normal");
                nrm[tv] = r;
            }
        }
    }

    // 出力時のアフィン変換（アバターの位置と回転）を一時的な AffineTrans で作る．Matrix の確保に失敗すると例外ではなく
    // 空の行列（要素は共通のダミー）になるので，計算した行列の値を検査する: 全て有限，最下行が (0,0,0,1)，平行移動が shift，
    // 回転の部分が正規直交 (R R^T = I)．
    AffineTrans<double> out;
    out.setShift(shift);
    out.setRotation(rotate);
    out.setScale(1.0, 1.0, 1.0);
    out.computeMatrix();
#ifdef AVATARTOOL_TEST_HOOKS
    if (_avatar_test_point==2) out.free();
#endif
    bool ok = true;
    double om[4][4];
    for (int r=0; r<4; r++) for (int c=0; c<4; c++) om[r][c] = out.element(r+1, c+1);
    if (!finite_matrix(om)) ok = false;
    if (ok && (om[3][0]!=0.0 || om[3][1]!=0.0 || om[3][2]!=0.0 || om[3][3]!=1.0)) ok = false;
    if (ok && (om[0][3]!=shift.x || om[1][3]!=shift.y || om[2][3]!=shift.z)) ok = false;
    for (int i=0; ok && i<3; i++) for (int k=0; k<3; k++) {
        double d = om[i][0]*om[k][0] + om[i][1]*om[k][1] + om[i][2]*om[k][2];
        if (fabs(d - (i==k ? 1.0 : 0.0)) > 1.0e-6) ok = false;
    }
    if (!ok) {
        out.free();
        return fail("cannot compute the output transform (no more memory?)");
    }

    // 全ての計算に成功したので書き換える（以下は確保を伴わない代入だけ）
    for (int t=0; t<tri_num; t++) {
        for (int v=0; v<3; v++) {
            size_t tv = 3*(size_t)t + v;
            tridata[t].vertex[v] = vtx[tv];
            if (tridata[t].has_normal) tridata[t].normal[v] = nrm[tv];
        }
    }
    affine.free();
    affine = out;           // 浅いコピー．out の行列の所有権を affine に移す（out は解放しない）
    return DEFORM_DONE;
}


///////////////////////////////////////////////////////////////////////////////////////////////
// スキン情報の検査（装着物の関節位置の上書き用）
//

struct  SkinCheck
{
    bool  rigged;                       // スキン情報（joint_names）を持つ
    bool  valid;                        // スキン情報が正しい（またはスキン情報が無い）
    bool  overrides;                    // 関節位置の上書きを行う（alt_inverse_bind_matrix の数が関節の数と一致）
    std::vector<std::string>  names;    // 関節名
    std::vector<double>       offset;   // 関節位置（alt_inverse_bind_matrix の平行移動．3 x 関節数）
    SkinJointData*  skin;               // 検査したスキン情報から作成した変形用のデータ（rigged && valid の場合．所有権は受け取った側）
    std::string  reason;
};


static void  free_skin_joint(SkinJointData*& skin)
{
    if (skin!=NULL) {
        skin->free();
        delete skin;
        skin = NULL;
    }
}


// バイナリ LLSD の厳密な検査（メッシュファイルのスキン情報用）
//
// JunkBox_Lib の llsd_bin_get_real() は NaN を 0.0 にする（既存の動作）ので，XML に変換した後では NaN を検出できない．
// そこで，XML に変換する前のバイナリ LLSD を読み，構造（型，個数，長さ，バイト境界，入れ子の深さ）と
// 全ての real が有限であることを検査する．JunkBox_Lib の LLSD 解析は変更しない．
//
// JunkBox_Lib の LLSD→XML 変換はキー，string，uri を C 文字列として扱うので，埋め込み NUL を含むものは拒否する
// （長さ付きで検査したキー・文字列と，XML に変換された文字列が一致することを保証する）．
// 検査に合格したスキン情報の解凍データだけを XML に変換して後段で使用する（メッシュファイルを別の解析器で読み直さない）．
//
#define  LLSD_STRICT_MAX_DEPTH  32

struct  LLSDStrictHeader
{
    bool  has_skin;
    int   skin_offset;
    int   skin_size;
};


// key_state（llsd_strict_value() の引数）
#define  LLSD_KS_OTHER          0   // その他
#define  LLSD_KS_HDR_ROOT       1   // メッシュファイルのヘッダのルートの map
#define  LLSD_KS_HDR_SKIN       2   // ヘッダの "skin" の値（map）
#define  LLSD_KS_HDR_OFFSET     3   // "skin" の "offset"
#define  LLSD_KS_HDR_SIZE       4   // "skin" の "size"
#define  LLSD_KS_SKIN_ROOT      5   // スキン情報のルートの map
#define  LLSD_KS_SKIN_JNAMES    6   // スキン情報の "joint_names" の値（array）
#define  LLSD_KS_SKIN_JNAME     7   // "joint_names" の要素


static bool  llsd_read_i32(const uByte* p, const uByte* end, int& v)
{
    if (end - p < 4) return false;
    unsigned int u = ((unsigned int)p[0]<<24) | ((unsigned int)p[1]<<16) | ((unsigned int)p[2]<<8) | (unsigned int)p[3];
    v = (int)u;
    return true;
}


/*
バイナリ LLSD の値を1つ読む．成功した場合は次の位置を返す．失敗した場合は NULL．
hdr!=NULL の場合（メッシュファイルのヘッダ），ルートの map の "skin" の offset と size を hdr に入れる．
*/
static const uByte*  llsd_strict_value(const uByte* p, const uByte* end, int depth, std::string& why, LLSDStrictHeader* hdr, int key_state,
                                      std::vector<std::string>* jnames=NULL)
{
    // key_state: LLSD_KS_*．jnames!=NULL の場合（スキン情報），"joint_names" の文字列を長さ付きで jnames に入れる
    if (depth>LLSD_STRICT_MAX_DEPTH) { why = "LLSD is too deep"; return NULL;}
    if (p>=end) { why = "truncated LLSD"; return NULL;}
    uByte c = *p++;
    int n = 0;
    switch (c) {
      case '!': case '1': case '0':
        return p;
      case 'i':
        if (!llsd_read_i32(p, end, n)) { why = "truncated LLSD integer"; return NULL;}
        if (hdr!=NULL && key_state==LLSD_KS_HDR_OFFSET) hdr->skin_offset = n;
        if (hdr!=NULL && key_state==LLSD_KS_HDR_SIZE)   hdr->skin_size   = n;
        return p + 4;
      case 'r': {
        if (end - p < 8) { why = "truncated LLSD real"; return NULL;}
        unsigned long long u = 0;
        for (int i=0; i<8; i++) u = (u<<8) | (unsigned long long)p[i];
        double d;
        memcpy(&d, &u, sizeof(d));
        if (!std::isfinite(d)) { why = "non-finite real (NaN or Inf) in LLSD"; return NULL;}
        return p + 8;
      }
      case 'd':
        if (end - p < 8) { why = "truncated LLSD date"; return NULL;}
        return p + 8;
      case 'u':
        if (end - p < 16) { why = "truncated LLSD uuid"; return NULL;}
        return p + 16;
      case 's': case 'b': case 'l':
        if (!llsd_read_i32(p, end, n) || n<0 || end - (p + 4) < n) { why = "invalid LLSD string/binary length"; return NULL;}
        // string と uri は C 文字列として XML に変換される（binary は Base64 に変換されるので NUL を含んでもよい）
        if (c!='b' && n>0 && memchr(p + 4, 0, (size_t)n)!=NULL) { why = "embedded NUL in LLSD string"; return NULL;}
        if (jnames!=NULL && key_state==LLSD_KS_SKIN_JNAME) {
            if (c!='s') { why = "joint name is not a string"; return NULL;}
            jnames->push_back(std::string((const char*)(p + 4), (size_t)n));
        }
        return p + 4 + n;
      case '[': {
        if (!llsd_read_i32(p, end, n) || n<0 || end - (p + 4) < n) { why = "invalid LLSD array size"; return NULL;}  // 要素は1バイト以上
        p += 4;
        int es = (key_state==LLSD_KS_SKIN_JNAMES) ? LLSD_KS_SKIN_JNAME : LLSD_KS_OTHER;
        for (int i=0; i<n; i++) {
            p = llsd_strict_value(p, end, depth + 1, why, hdr, es, jnames);
            if (p==NULL) return NULL;
        }
        if (p>=end || *p!=']') { why = "invalid LLSD array end"; return NULL;}
        return p + 1;
      }
      case '{': {
        if (!llsd_read_i32(p, end, n) || n<0 || end - (p + 4) < n) { why = "invalid LLSD map size"; return NULL;}
        p += 4;
        std::set<std::string> keys;
        for (int i=0; i<n; i++) {
            if (p>=end || *p!='k') { why = "invalid LLSD map key"; return NULL;}
            int kl = 0;
            if (!llsd_read_i32(p + 1, end, kl) || kl<0 || end - (p + 5) < kl) { why = "invalid LLSD map key length"; return NULL;}
            // キーは C 文字列として比較・XML に変換される．埋め込み NUL を含むキーは拒否する
            if (kl>0 && memchr(p + 5, 0, (size_t)kl)!=NULL) { why = "embedded NUL in LLSD map key"; return NULL;}
            std::string key((const char*)(p + 5), (size_t)kl);
            p += 5 + kl;
            if (!keys.insert(key).second) { why = "duplicate key in LLSD map"; return NULL;}
            int ks = LLSD_KS_OTHER;
            if (hdr!=NULL) {
                if (key_state==LLSD_KS_HDR_ROOT && key=="skin") { ks = LLSD_KS_HDR_SKIN; hdr->has_skin = true;}  // ルートの map の "skin"
                else if (key_state==LLSD_KS_HDR_SKIN && key=="offset") ks = LLSD_KS_HDR_OFFSET;
                else if (key_state==LLSD_KS_HDR_SKIN && key=="size")   ks = LLSD_KS_HDR_SIZE;
            }
            if (jnames!=NULL && key_state==LLSD_KS_SKIN_ROOT && key=="joint_names") ks = LLSD_KS_SKIN_JNAMES;
            p = llsd_strict_value(p, end, depth + 1, why, hdr, ks, jnames);
            if (p==NULL) return NULL;
        }
        if (p>=end || *p!='}') { why = "invalid LLSD map end"; return NULL;}
        return p + 1;
      }
      default:
        break;
    }
    why = "unknown LLSD type";
    return NULL;
}


#define  SKIN_STRICT_ABSENT   0     // スキン情報が無い
#define  SKIN_STRICT_OK       1     // スキン情報があり，構造と実数が正しい
#define  SKIN_STRICT_BROKEN  -1     // ヘッダ又はスキン情報が壊れている（NaN/Inf，埋め込み NUL，余分なデータ，解凍後の大きさの上限超過を含む）

/*
メッシュファイルのヘッダとスキン情報のバイナリ LLSD を検査する．
- ヘッダはファイルの先頭の LLSD の map 1つ（その後には圧縮ブロックが続くので，ファイル全体はヘッダとして扱わない）．
- ヘッダの "skin" の offset/size の範囲を確認し，そのブロックを gz_decode_data_limit() で解凍する（上限 OART_AVATAR_MAX_SKIN_SIZE）．
- 解凍データは完全な LLSD の map 1つであること（解析の終点が解凍データの終点と一致すること）．
- 全ての値（real の有限性，キー・文字列の埋め込み NUL，重複キーを含む）を確認する．
SKIN_STRICT_OK の場合，検査した解凍データそのものを XML に変換して *skin_xml に返す（呼び出し側で del_all_xml()）．
jnames には joint_names の文字列を長さ付きで返す（XML に変換された文字列と比較するため）．
*/
static int  check_mesh_skin_strict(const std::string& data, std::string& why, tXML** skin_xml=NULL, std::vector<std::string>* jnames=NULL)
{
    if (skin_xml!=NULL) *skin_xml = NULL;
    if (jnames!=NULL) jnames->clear();
    const uByte* top = (const uByte*)data.data();
    const uByte* end = top + data.size();
    LLSDStrictHeader hdr;
    hdr.has_skin = false;
    hdr.skin_offset = -1;
    hdr.skin_size   = -1;
    if (data.empty() || data[0]!='{') { why = "invalid mesh header"; return SKIN_STRICT_BROKEN;}
    const uByte* body = llsd_strict_value(top, end, 0, why, &hdr, LLSD_KS_HDR_ROOT);
    if (body==NULL) { why = "invalid mesh header: " + why; return SKIN_STRICT_BROKEN;}
    if (!hdr.has_skin) return SKIN_STRICT_ABSENT;
    if (hdr.skin_offset<0 || hdr.skin_size<=0 || hdr.skin_offset > end - body || hdr.skin_size > end - body - hdr.skin_offset) {
        why = "invalid skin offset/size in the mesh header";
        return SKIN_STRICT_BROKEN;
    }
#ifndef DISABLE_ZLIB
    Buffer enc = set_Buffer((void*)(body + hdr.skin_offset), hdr.skin_size);
    if (enc.buf==NULL) {
        why = "out of memory";
        return SKIN_STRICT_BROKEN;
    }
    Buffer dec = gz_decode_data_limit(enc, (size_t)OART_AVATAR_MAX_SKIN_SIZE);
    free_Buffer(&enc);
    if (dec.state!=JBXL_NORMAL || dec.buf==NULL || dec.vldsz<=0) {
        char msg[128];
        if (dec.state==JBXL_TOOLS_BUFSZ_ERROR) {
            snprintf(msg, sizeof(msg), "skin data exceeds the size limit (%d bytes) after decompression", (int)OART_AVATAR_MAX_SKIN_SIZE);
        }
        else if (dec.state==JBXL_NORMAL) snprintf(msg, sizeof(msg), "skin data is empty");
        else snprintf(msg, sizeof(msg), "skin data cannot be decompressed (state %d)", dec.state);
        free_Buffer(&dec);
        why = msg;
        return SKIN_STRICT_BROKEN;
    }
    const uByte* sp = (const uByte*)dec.buf;
    const uByte* se = sp + dec.vldsz;
    std::string w;
    std::vector<std::string> jn;
    const uByte* next = (*sp=='{') ? llsd_strict_value(sp, se, 0, w, NULL, LLSD_KS_SKIN_ROOT, &jn) : NULL;
    if (next==NULL) {
        free_Buffer(&dec);
        why = "invalid skin data: " + (w.empty() ? std::string("not an LLSD map") : w);
        return SKIN_STRICT_BROKEN;
    }
    if (next!=se) {             // 解放前に，解凍データを全て消費したことを確認する
        free_Buffer(&dec);
        why = "invalid skin data: extra data after the LLSD map";
        return SKIN_STRICT_BROKEN;
    }
    if (skin_xml!=NULL) {
        // 検査した解凍データ（全体）だけを XML に変換する
        tXML* xml = llsd_bin_parse(dec.buf, dec.vldsz);
        if (xml==NULL || xml->state!=JBXL_XML_PARSED) {
            if (xml!=NULL) del_all_xml(&xml);
            free_Buffer(&dec);
            why = "skin data cannot be parsed";
            return SKIN_STRICT_BROKEN;
        }
        *skin_xml = xml;
    }
    free_Buffer(&dec);
    if (jnames!=NULL) *jnames = jn;
    return SKIN_STRICT_OK;
#else
    why = "skin data cannot be checked (zlib is disabled)";
    return SKIN_STRICT_BROKEN;
#endif
}


// LLSD の 4x4 行列（ちょうど 16個の有限の real/integer の array．先頭の要素から順に m[0]～m[15]）
// MeshMaker の SkinJointDataFromSkinXML() も，bind_shape_matrix と inverse_bind_matrix を array の先頭から順に読む（E-02）．
static bool  llsd_matrix16(tXML* node, double m[16])
{
    if (!is_node(node, "array")) return false;
    int n = 0;
    for (tXML* e=first_name_child(node); e!=NULL; e=next_name_sibling(e)) {
        std::string t;
        if (n>=16 || !(is_node(e, "real") || is_node(e, "integer")) || !leaf_text(e, t) || !parse_real(t, m[n])) return false;
        n++;
    }
    return (n==16);
}


// SkinJointData の行列（element(i, j)，idx = (j-1)*4 + (i-1) の順に読まれる）が，検査した値 m と同一か
static bool  same_skin_matrix(AffineTrans<double>& mx, const double m[16])
{
    for (int idx=0; idx<16; idx++) {
        if (mx.element(idx%4 + 1, idx/4 + 1)!=m[idx]) return false;
    }
    return true;
}


/**
メッシュファイルのスキン情報を検査する．
- 最初に check_mesh_skin_strict() でバイナリ LLSD を検査する（全ての real の有限性，埋め込み NUL，余分なデータ，解凍後の大きさの上限．
  スキン情報の不存在と破損を区別する）．以下の検査と変形用のデータ（sc.skin）には，check_mesh_skin_strict() が検査した解凍データから
  作成した XML だけを使用する（メッシュファイルを別の解析器で読み直さない）．
- XML は，ルートの map の直下の要素だけを参照する（MeshMaker の GetLLsdSkinRootMap()，GetLLsdMapValue()．SkinJointDataFromSkinXML() と同じ関数）．
  下の階層の map にある同名のキーは，検査にも変換にも使用しない．
- joint_names: string の array（1個以上）
- inverse_bind_matrix: joint_names と同数の 4x4 行列（16個の有限の数値）．必須（LLMeshSkinInfo::fromLLSD() は数が違えばスキンを破棄する）
- bind_shape_matrix: 16個の有限の数値（real/integer）（任意．ビューアーと同じく integer も受け付ける．E-02）
- alt_inverse_bind_matrix: 4x4 行列の array（任意）．各行列は 16個の有限の数値で，平行移動の絶対値は OART_AVATAR_MAX_JOINT_OFFSET 以下．
  数が joint_names と違う場合は，ビューアーと同じく関節位置の上書きを行わない（不正なメッシュとはしない）．
*/
static SkinCheck  check_mesh_skin(const char* path)
{
    SkinCheck sc;
    sc.rigged = false;
    sc.valid  = false;
    sc.overrides = false;
    sc.skin   = NULL;

    std::string data;
    if (path==NULL || !read_file(path, data, (size_t)OART_AVATAR_MAX_MESH_SIZE) || data.empty() || data.size()>(size_t)INT_MAX) {
        sc.reason = "mesh file read error";
        return sc;
    }
    // XML に変換する前に，バイナリ LLSD を厳密に検査する（NaN の検出，スキン情報の不存在と破損の区別）
    std::string why;
    tXML* skin = NULL;
    std::vector<std::string> jnames;    // 長さ付きで検査した joint_names
    int strict = check_mesh_skin_strict(data, why, &skin, &jnames);
    if (strict==SKIN_STRICT_ABSENT) {
        sc.valid = true;            // スキン情報の無いメッシュ
        return sc;
    }
    if (strict!=SKIN_STRICT_OK) {
        sc.rigged = true;           // リグ無しのメッシュとして出力しない
        sc.reason = why;
        return sc;
    }
    if (skin==NULL) {
        sc.rigged = true;
        sc.reason = "skin data cannot be parsed";
        return sc;
    }

    // ルートの map（<llsd><map> または <map>）．以下，ルートの map の直下だけを参照する
    tXML* map = GetLLsdSkinRootMap(skin);
    if (!is_node(map, "map")) {
        del_all_xml(&skin);
        sc.rigged = true;
        sc.reason = "invalid skin data";
        return sc;
    }

    tXML* names = GetLLsdMapValue(map, "joint_names");
    if (names==NULL) {
        del_all_xml(&skin);
        sc.valid = true;            // joint_names の無いスキン情報（リグ付きメッシュとして扱わない）
        return sc;
    }
    sc.rigged = true;
    bool ok = is_node(names, "array");
    for (tXML* n=first_name_child(names); ok && n!=NULL; n=next_name_sibling(n)) {
        std::string t;
        if (!is_node(n, "string") || !leaf_text(n, t) || t.empty()) ok = false;
        else sc.names.push_back(t);
    }
    if (ok && sc.names.empty()) ok = false;
    if (ok && sc.names!=jnames) ok = false;    // XML の関節名が長さ付きで検査した関節名と一致すること
    if (!ok) {
        del_all_xml(&skin);
        sc.reason = "invalid joint_names";
        return sc;
    }
    size_t jnum = sc.names.size();

    tXML* ib = GetLLsdMapValue(map, "inverse_bind_matrix");
    size_t cnt = 0;
    std::vector<double> ibv;            // 検査した inverse_bind_matrix（16 x 関節数）
    if (!is_node(ib, "array")) ok = false;
    for (tXML* a=first_name_child(ib); ok && a!=NULL; a=next_name_sibling(a)) {
        double m[16];
        if (!llsd_matrix16(a, m)) ok = false;
        else ibv.insert(ibv.end(), m, m + 16);
        cnt++;
    }
    if (ok && cnt!=jnum) ok = false;
    if (!ok) {
        del_all_xml(&skin);
        sc.reason = "invalid inverse_bind_matrix";
        return sc;
    }

    tXML* bsm = GetLLsdMapValue(map, "bind_shape_matrix");
    double bsv[16];                     // 検査した bind_shape_matrix
    if (bsm!=NULL) {
        if (!llsd_matrix16(bsm, bsv)) {
            del_all_xml(&skin);
            sc.reason = "invalid bind_shape_matrix";
            return sc;
        }
    }

    tXML* alt = GetLLsdMapValue(map, "alt_inverse_bind_matrix");
    if (alt!=NULL) {
        std::vector<double> ofs;
        if (!is_node(alt, "array")) ok = false;
        for (tXML* a=first_name_child(alt); ok && a!=NULL; a=next_name_sibling(a)) {
            double m[16];
            if (!llsd_matrix16(a, m)) { ok = false; break;}
            // LLSD の行列は行優先（LLMatrix4 の mMatrix[j][k] = [j*4+k]）．平行移動は 12, 13, 14 番目
            for (int i=0; i<3; i++) {
                if (fabs(m[12+i])>OART_AVATAR_MAX_JOINT_OFFSET) ok = false;
                ofs.push_back(m[12+i]);
            }
        }
        if (!ok) {
            del_all_xml(&skin);
            sc.reason = "invalid alt_inverse_bind_matrix";
            return sc;
        }
        if (ofs.size()==3*jnum) {
            sc.overrides = true;
            sc.offset = ofs;
        }
        else if (!ofs.empty()) {
            PRINT_MESG("AvatarTool: WARNING: the number of alt_inverse_bind_matrix (%d) does not match the number of joints (%d). joint overrides are ignored\n",
                                                                                                        (int)(ofs.size()/3), (int)jnum);
        }
    }

    // 変形用のデータ（MeshMaker の SkinJointDataFromLLMesh() と同じ処理）を，検査した同じ XML から作成する
    // 作成した関節名，inverse_bind_matrix，bind_shape_matrix が，上で検査した値と同一であることを確認する
    SkinJointData* sj = SkinJointDataFromSkinXML(skin);
    del_all_xml(&skin);
    ok = (sj!=NULL && sj->num_joints==(int)jnum && sj->inverse_bind!=NULL && ibv.size()==16*jnum);
    for (size_t j=0; ok && j<jnum; j++) {
        const char* nm = sj->joint_names.get_value((int)j);
        if (nm==NULL || strlen(nm)!=sc.names[j].size() || memcmp(nm, sc.names[j].data(), sc.names[j].size())!=0) ok = false;
        else if (!same_skin_matrix(sj->inverse_bind[j], &ibv[16*j])) ok = false;
    }
    if (ok && bsm!=NULL && !same_skin_matrix(sj->bind_shape, bsv)) ok = false;
    if (!ok) {
        free_skin_joint(sj);
        sc.overrides = false;
        sc.offset.clear();
        sc.reason = "skin data cannot be converted";
        return sc;
    }
    sc.skin  = sj;
    sc.valid = true;
    return sc;
}


///////////////////////////////////////////////////////////////////////////////////////////////
// GenerateAvatar
//

static bool  finite_vector(const Vector<double>& v, double lim)
{
    return (std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) && fabs(v.x)<=lim && fabs(v.y)<=lim && fabs(v.z)<=lim);
}

static bool  finite_quaternion(const Quaternion<double>& q)
{
    return (std::isfinite(q.s) && std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z));
}


// プリムのスケール（各成分が有限で OART_AVATAR_MIN_SCALE 以上 OART_AVATAR_MAX_SCALE 以下）
// XML のスケールは float の精度で読まれる（例えば 1e-5 は 9.99999974e-06 になる）ので，境界は float で比較する．
static bool  valid_prim_scale(const Vector<double>& v)
{
    const double c[3] = { v.x, v.y, v.z };
    for (int i=0; i<3; i++) {
        if (!std::isfinite(c[i]) || fabs(c[i])>FLT_MAX) return false;
        float f = (float)c[i];
        if (f<(float)OART_AVATAR_MIN_SCALE || f>(float)OART_AVATAR_MAX_SCALE) return false;
    }
    return true;
}


// 生成した装着物のメッシュデータ（頂点，法線，UV，アフィン変換，変換後の座標の範囲）が有限で範囲内か
static bool  valid_attachment_mesh(MeshObjectData* data)
{
    if (data==NULL) return false;
    Vector<double> sft(0.0, 0.0, 0.0), scl(1.0, 1.0, 1.0);
    Quaternion<double> rot;
    if (data->affineTrans!=NULL) {
        sft = data->affineTrans->getShift();
        scl = data->affineTrans->getScale();
        rot = data->affineTrans->getRotation();
    }
    if (!finite_vector(sft, OART_AVATAR_MAX_COORD) || !finite_vector(scl, OART_AVATAR_MAX_SCALE) || !finite_quaternion(rot)) return false;
    double smax = (std::max)((std::max)(fabs(scl.x), fabs(scl.y)), fabs(scl.z));
    for (MeshFacetNode* f=data->facet; f!=NULL; f=f->next) {
        for (int i=0; i<f->num_vertex; i++) {
            if (f->vertex_value!=NULL) {
                const Vector<double>& v = f->vertex_value[i];
                if (!finite_vector(v, OART_AVATAR_MAX_COORD)) return false;
                double r = sqrt(v.x*v.x + v.y*v.y + v.z*v.z)*smax;     // 変換後の座標の範囲
                if (!std::isfinite(r) || fabs(sft.x)+r>OART_AVATAR_MAX_COORD || fabs(sft.y)+r>OART_AVATAR_MAX_COORD || fabs(sft.z)+r>OART_AVATAR_MAX_COORD) return false;
            }
            if (f->normal_value!=NULL) {
                const Vector<double>& n = f->normal_value[i];
                if (!std::isfinite(n.x) || !std::isfinite(n.y) || !std::isfinite(n.z)) return false;
            }
        }
        for (int i=0; i<f->num_texcrd; i++) {
            if (f->texcrd_value!=NULL && (!std::isfinite(f->texcrd_value[i].u) || !std::isfinite(f->texcrd_value[i].v))) return false;
        }
    }
    return true;
}


// 装着物の 1プリムの位置と回転を，装着点とアバターの変換で合成する．s, q はプリムの元の位置と回転．
static bool  compose_attachment(PrimBaseShape& shape, Vector<double> s, Quaternion<double> q, const double ap_pos[3], const double ap_quat[4],
                                Vector<double> av_pos, Quaternion<double> av_quat)
{
    Quaternion<double> aq(ap_quat[0], ap_quat[1], ap_quat[2], ap_quat[3]);

    Vector<double> p = VectorRotation(s, aq);
    p.x += ap_pos[0];
    p.y += ap_pos[1];
    p.z += ap_pos[2];
    p = VectorRotation(p, av_quat);
    p.x += av_pos.x;
    p.y += av_pos.y;
    p.z += av_pos.z;
    Quaternion<double> r = av_quat*aq*q;
    if (!finite_vector(p, OART_AVATAR_MAX_COORD) || !finite_quaternion(r)) return false;

    shape.affineTrans.setShift(p);
    shape.affineTrans.setRotation(r);
    shape.affineTrans.computeMatrix();
    return true;
}


// 体の 1部分のメッシュデータ
static MeshObjectData*  body_mesh_data(const LindenAvatar& av, int m, const std::string& texture, bool bake, tList* assetsFiles,
                                       Vector<double> pos, Quaternion<double> rot, bool useBrep)
{
    const LindenAvatar::Mesh& mesh = av.mesh[m];
    int fnum = (int)mesh.faces.size()/3;
    if (fnum<=0) return NULL;

    std::vector<Vector<double> > vtx(3*fnum), nrm(3*fnum);
    std::vector<UVMap<double> >  uvm(3*fnum);
    int nv = (int)mesh.vertex.size()/3;
    for (int f=0; f<fnum; f++) {
        for (int k=0; k<3; k++) {
            int i = mesh.faces[3*f + k];
            if (i<0 || i>=nv) return NULL;
            vtx[3*f+k].set(mesh.vertex[3*i], mesh.vertex[3*i+1], mesh.vertex[3*i+2]);
            nrm[3*f+k].set(mesh.normal[3*i], mesh.normal[3*i+1], mesh.normal[3*i+2]);
            uvm[3*f+k].u = mesh.texcrd[2*i];
            uvm[3*f+k].v = mesh.texcrd[2*i+1];
        }
    }

    MaterialParam mparam;
    mparam.setTextureName(texture.c_str());
    mparam.texture.setColor(1.0f, 1.0f, 1.0f, 1.0f);
    if (bake) mparam.texture.setAlphaChannel(hasValidBakedAlphaChannel(texture.c_str(), assetsFiles));
    else      mparam.texture.setAlphaChannel(hasValidAlphaChannel(texture.c_str(), assetsFiles));
    mparam.texture.setAlphaMode(MATERIAL_ALPHA_MASKING);
    mparam.texture.setAlphaCutoff(LAVATAR_MINIMUM_ALPHA);          // LLDrawPoolAvatar::sMinimumAlpha
    mparam.setKind('O');
    mparam.setAvatar(true);
    char* paramstr = mparam.getBase64Params();
    if (paramstr!=NULL) {
        mparam.setParamString(paramstr);
        ::free(paramstr);
    }

    std::string name = std::string("Avatar_") + LindenAvatarMeshTypeName[m];
    MeshObjectData* data = new MeshObjectData(name.c_str());
    bool ret = data->addData(&vtx[0], &nrm[0], &uvm[0], NULL, 3*fnum, &mparam, useBrep);
    mparam.free();
    if (!ret) {
        freeMeshObjectData(data);
        return NULL;
    }

    AffineTrans<double> affine;
    affine.setShift(pos);
    affine.setRotation(rot);
    affine.computeMatrix();
    data->setAffineTrans(affine);
    affine.free();
    return data;
}


// 装着物の 1プリム
struct  AttachPrim
{
    PrimBaseShape       shape;
    int                 point;
    Vector<double>      orgShift;       // 元の位置と回転（装着点の座標系）
    Quaternion<double>  orgRot;
    bool                rigged;
    std::vector<std::string>  ovNames;  // 関節位置の上書き
    std::vector<double>       ovPos;
    std::string         ovKey;          // 上書きの優先順位のキー（メッシュの UUID）
    SkinJointData*      skin;           // 検査済みのスキン情報（変形に使用する．リグ付きメッシュの場合だけ）
    bool                excluded;
};


static void  free_meshes(std::vector<AvatarMeshData>& meshes)
{
    for (size_t i=0; i<meshes.size(); i++) freeMeshObjectData(meshes[i].data);
    meshes.clear();
}


/**
1体のアバター（体と装着物）のメッシュデータを生成する．

@param app          外見ノートカードの内容
@param place        ノートカードを持つプリムの位置，スケール，回転（位置は地形のシフトを加えたもの）
@param assetsFiles  アセットのリスト
@param useBrep      BREP を使用するか

@return メッシュデータの配列．受け取った側が freeMeshObjectData() で解放する．不正なデータの場合は空．
*/
std::vector<AvatarMeshData>  AvatarTool::GenerateAvatar(const AvatarAppearance& app, const AvatarPlacement& place, tList* assetsFiles, bool useBrep)
{
    std::vector<AvatarMeshData> result;
    if (!isLoaded() || app.visualparams.size()<=1) return result;

    const char* cname = place.name.empty() ? "(unknown)" : place.name.c_str();

    // 置く位置と回転（ヨーのみ）
    Vector<double>     cpos = place.pos;
    Vector<double>     cscl = place.scale;
    Quaternion<double> crot = place.rot;
    if (!place.rotFinite || !finite_vector(cpos, OART_AVATAR_MAX_COORD) || !valid_prim_scale(cscl) || !finite_quaternion(crot)) {
        PRINT_MESG("AvatarTool::GenerateAvatar: ERROR: invalid (non-finite or too large) position, rotation or scale of %s. skip the avatar\n", cname);
        return result;
    }
    Vector<double> ex = VectorRotation(Vector<double>(1.0, 0.0, 0.0), crot);
    double yaw = 0.0;
    if (std::isfinite(ex.x) && std::isfinite(ex.y) && (ex.x!=0.0 || ex.y!=0.0)) yaw = atan2(ex.y, ex.x);
    Quaternion<double> av_rot(cos(yaw*0.5), 0.0, 0.0, sin(yaw*0.5));

    LindenAvatar avatar(base);
    avatar.setAppearance(&app.visualparams[0], (int)app.visualparams.size());

    //
    // 装着物の読み込みと検査．HUD，未知の装着点，不正な形状・スキン情報の装着物は，関節位置の上書きの前に除外する．
    std::vector<AttachPrim*> prims;
    int valid_attachments = 0;
    for (size_t a=0; a<app.attachments.size(); a++) {
        int point = app.attachments[a].point;
        const char* asset = app.attachments[a].asset.c_str();
        if (!base->isValidAttachmentPoint(point)) {
            DEBUG_MODE PRINT_MESG("AvatarTool::GenerateAvatar: attachment %s: point %d is HUD or unknown (skip)\n", asset, point);
            continue;
        }
        if (valid_attachments>=OART_AVATAR_MAX_ATTACHMENTS) {
            PRINT_MESG("AvatarTool::GenerateAvatar: WARNING: too many attachments in %s. attachments after %d are skipped\n", cname, OART_AVATAR_MAX_ATTACHMENTS);
            break;
        }
        valid_attachments++;

        char* path = get_resource_path((char*)asset, assetsFiles);
        if (path==NULL) {
            PRINT_MESG("AvatarTool::GenerateAvatar: WARNING: attachment %s is not found in the assets (skip)\n", asset);
            continue;
        }
        tXML* xml = xml_parse_file(path);
        if (xml==NULL || xml->state!=JBXL_XML_PARSED) {
            PRINT_MESG("AvatarTool::GenerateAvatar: WARNING: XML file %s read error (skip)\n", path);
            if (xml!=NULL) del_all_xml(&xml);
            continue;
        }
        int num = 0;
        PrimBaseShape* shapes = CreatePrimBaseShapesFromXML(xml, assetsFiles, &num);
        del_all_xml(&xml);
        if (shapes==NULL || num<=0) {
            if (shapes!=NULL) ::free(shapes);
            PRINT_MESG("AvatarTool::GenerateAvatar: WARNING: no shape data in attachment %s (skip)\n", asset);
            continue;
        }

        for (int s=0; s<num; s++) {
            PrimBaseShape& sh = shapes[s];
            bool ok = (sh.PCode==PRIM_PCODE_PRIM && sh.RotationFinite &&
                       finite_vector(sh.affineTrans.getShift(), OART_AVATAR_MAX_COORD) && finite_quaternion(sh.affineTrans.getRotation()) &&
                       valid_prim_scale(sh.affineTrans.getScale()));
            if (!ok) {
                PRINT_MESG("AvatarTool::GenerateAvatar: WARNING: attachment %s: invalid prim (PCode %d) or invalid position/rotation/scale (skip)\n", asset, sh.PCode);
                sh.free();
                continue;
            }

            SkinCheck sc;
            sc.rigged = false;
            sc.valid  = true;
            sc.overrides = false;
            sc.skin   = NULL;
            if ((sh.SculptType&0x07)==SCULPT_TYPE_MESH) {
                char* mpath = (sh.SculptTexture.buf!=NULL) ? get_resource_path((char*)sh.SculptTexture.buf, assetsFiles) : NULL;
                if (mpath!=NULL) sc = check_mesh_skin(mpath);
                if (mpath==NULL || !sc.valid) {
                    free_skin_joint(sc.skin);
                    PRINT_MESG("AvatarTool::GenerateAvatar: WARNING: attachment %s: mesh %s: %s (skip)\n", asset,
                                        (sh.SculptTexture.buf!=NULL) ? (const char*)sh.SculptTexture.buf : "(none)", mpath==NULL ? "not found" : sc.reason.c_str());
                    sh.free();
                    continue;
                }
                // メッシュとして読み込めるか
                int fnum = 0, tnum = 0;
                TriPolygonData* tri = TriPolygonDataFromLLMeshFile(mpath, &fnum, &tnum, NULL);
                if (tri==NULL || tnum<=0) {
                    if (tri!=NULL) freeTriPolygonData(tri, tnum);
                    free_skin_joint(sc.skin);
                    PRINT_MESG("AvatarTool::GenerateAvatar: WARNING: attachment %s: mesh %s has no polygon data (skip)\n", asset, (const char*)sh.SculptTexture.buf);
                    sh.free();
                    continue;
                }
                freeTriPolygonData(tri, tnum);
            }

            AttachPrim* ap = new AttachPrim();
            ap->point    = point;
            ap->excluded = false;
            ap->rigged   = sc.rigged;
            ap->skin     = sc.skin;         // 所有権を移す
            if (sc.rigged && sc.overrides) {
                ap->ovNames = sc.names;
                ap->ovPos   = sc.offset;
                ap->ovKey   = lower_string((const char*)sh.SculptTexture.buf);
            }
            ap->shape.free();           // コンストラクタが確保したもの
            ap->shape    = sh;          // 所有権を移す（sh は解放しない）
            ap->orgShift = sh.affineTrans.getShift();
            ap->orgRot   = sh.affineTrans.getRotation();
            prims.push_back(ap);
        }
        ::free(shapes);             // 各要素の所有権は prims に移した（または解放した）
    }

    //
    // 骨格の計算と装着物の生成．変形に失敗したリグ付きメッシュが関節位置の上書きを持つ場合は，それを除いて計算し直す．
    std::vector<AvatarMeshData> attach;
    Vector<double> av_pos;
    bool built = false;
    for (size_t iter=0; iter<=prims.size(); iter++) {
        avatar.clearJointPositionOverrides();
        for (size_t i=0; i<prims.size(); i++) {
            if (prims[i]->excluded) continue;
            for (size_t j=0; j<prims[i]->ovNames.size(); j++) {
                avatar.addJointPositionOverride(prims[i]->ovNames[j].c_str(), &prims[i]->ovPos[3*j], prims[i]->ovKey);
            }
        }
        if (!avatar.build()) break;

        double ground = cpos.z - fabs(cscl.z)*0.5;
        av_pos.set(cpos.x, cpos.y, ground + avatar.getPelvisHeight());
        if (!finite_vector(av_pos, OART_AVATAR_MAX_COORD)) break;

        AvatarSkinDeformer deformer(&avatar, av_pos, av_rot);
        bool rebuild = false;
        for (size_t i=0; i<prims.size() && !rebuild; i++) {
            AttachPrim* ap = prims[i];
            if (ap->excluded) continue;
            double ap_pos[3], ap_quat[4];
            if (!avatar.getAttachmentPoint(ap->point, ap_pos, ap_quat) ||
                !compose_attachment(ap->shape, ap->orgShift, ap->orgRot, ap_pos, ap_quat, av_pos, av_rot)) {
                PRINT_MESG("AvatarTool::GenerateAvatar: WARNING: invalid attachment position in %s (skip)\n", cname);
                ap->excluded = true;
                rebuild = !ap->ovNames.empty();
                continue;
            }
            int before = deformer.failed;
            deformer.skin = ap->skin;       // 検査済みのスキン情報だけを使う（メッシュファイルのスキン情報を読み直さない）
            MeshObjectData* data = MeshObjectDataFromPrimShape(ap->shape, assetsFiles, useBrep, NULL, &deformer);
            deformer.skin = NULL;
            if (deformer.failed!=before) {
                // 変形に失敗したリグ付きメッシュ（MeshObjectDataFromPrimShape() は NULL を返す）
                if (data!=NULL) freeMeshObjectData(data);
                ap->excluded = true;
                rebuild = !ap->ovNames.empty();
                if (rebuild) PRINT_MESG("AvatarTool::GenerateAvatar: WARNING: the joint overrides of the excluded mesh are removed. rebuild the avatar in %s\n", cname);
                continue;
            }
            if (data!=NULL && !valid_attachment_mesh(data)) {
                // 不正な値（非有限，範囲外）を持つ装着物は出力しない．関節位置の上書きを持つ場合は除いて計算し直す
                PRINT_MESG("AvatarTool::GenerateAvatar: WARNING: attachment mesh in %s has invalid (non-finite or too large) values (skip)\n", cname);
                freeMeshObjectData(data);
                ap->excluded = true;
                rebuild = !ap->ovNames.empty();
                continue;
            }
            if (data!=NULL) {
                AvatarMeshData md;
                md.data = data;
                md.bake = false;
                attach.push_back(md);
            }
        }
        if (rebuild) {
            free_meshes(attach);
            continue;
        }
        built = true;
        break;
    }

    for (size_t i=0; i<prims.size(); i++) {
        prims[i]->shape.free();
        free_skin_joint(prims[i]->skin);
        delete prims[i];
    }
    if (!built) {
        PRINT_MESG("AvatarTool::GenerateAvatar: ERROR: failed to build the avatar in %s (invalid avatar data or appearance). skip the avatar\n", cname);
        free_meshes(attach);
        return result;
    }

    double ground = cpos.z - fabs(cscl.z)*0.5;
    PRINT_MESG("AvatarTool::GenerateAvatar: avatar in %s: height %.3fm, position (%.3f, %.3f, %.3f), %d attachment(s)\n",
                                        cname, avatar.getBodyHeight(), cpos.x, cpos.y, ground, (int)attach.size());

    // 体
    for (int m=0; m<LAVATAR_MESH_NUM; m++) {
        std::string tex = app.getTexture(LindenAvatarMeshBakedTexture[m]);
        if (tex==OART_AVATAR_IMG_INVISIBLE) continue;
        bool defined = isUUIDString(tex.c_str()) && tex!=OART_AVATAR_IMG_DEFAULT_AVATAR && tex!=OART_AVATAR_IMG_DEFAULT &&
                       tex!="00000000-0000-0000-0000-000000000000";
        if (m==LAVATAR_MESH_SKIRT && !defined) continue;        // スカートを着用していない
        bool bake = true;
        if (!defined || get_resource_path((char*)tex.c_str(), assetsFiles)==NULL) {
            tex  = PRIM_OS_BLANK_TEXTURE;
            bake = false;
        }

        MeshObjectData* data = body_mesh_data(avatar, m, tex, bake, assetsFiles, av_pos, av_rot, useBrep);
        if (data!=NULL) {
            AvatarMeshData md;
            md.data = data;
            md.bake = bake;
            result.push_back(md);
        }
    }
    // 装着物
    for (size_t i=0; i<attach.size(); i++) result.push_back(attach[i]);

    return result;
}
