/**
@brief  OAR用の 汎用ツール
@file   GeneralTool.cpp

@author Fumi.Iseki 
@date   2027/01/01
*/

#include "GeneralTool.h"
#include "image_check.h"

#include <new>


using namespace jbxl;


tList*  jbxl::AlphaChannelList = NULL;  // テクスチャがアルファチャンネルを持つかどうかの情報を格納したリスト


///////////////////////////////////////////////////////////////////////////////////////////////////
//

// 画像（4成分または2成分）の最後の成分（アルファ）に 255（不透明）以外の値があるか．JunkBox_Lib の image_plane_has_value_except()
static bool  msgraph_alpha_is_used(MSGraph<uByte>& vp)
{
    if ((vp.zs!=4 && vp.zs!=2) || vp.gp==NULL || vp.xs<=0 || vp.ys<=0) return false;
    size_t psz = (size_t)vp.xs*(size_t)vp.ys;
    return image_plane_has_value_except(vp.gp + psz*(vp.zs-1), psz, 255)==TRUE;
}



/**
void  jbxl::setOARPNGLimit(PNGCheckLimit* lim)

OAR の画像（信頼できないデータ）の PNG の検査と読み込みの制限値を設定する．
JunkBox_Lib の既定値（png_init_check_limit()）と同じ値を明示する．
*/
void  jbxl::setOARPNGLimit(PNGCheckLimit* lim)
{
    if (lim==NULL) return;
    png_init_check_limit(lim);
    lim->max_dim   = OART_TEXFILE_MAX_DIM;
    lim->max_raw   = OART_TEXFILE_MAX_RAW;
    lim->max_alloc = OART_PNG_MAX_ALLOC;
    lim->max_chunk = OART_PNG_MAX_CHUNK;
}


bool  jbxl::hasValidAlphaChannel(const char* texture, tList* resourceList)
{
    bool ret = false;
    if (texture==NULL) return ret;

    Buffer inppath = make_Buffer_bystr(texture);
#ifndef WIN32
    rewrite_sBuffer_str(&inppath, " ", "\\ ");
#endif

    tList* pp = strncasecmp_tList(AlphaChannelList, (char*)inppath.buf, 0, 1);
    if (pp!=NULL) {
        free_Buffer(&inppath);
        if (pp->ldat.lv) return true;
        else             return false;
    }

    //
    char* path = get_resource_path((char*)inppath.buf, resourceList);
    char* extn = get_file_extension(path);
    //
    if (path!=NULL && extn!=NULL) {
        // for Jpeg
        if (!strcasecmp(extn, "jpeg") || !strcasecmp(extn, "jpg")) {
            ret = false;
        }

        // for PNG
        else if (!strcasecmp(extn, "png")) {
            PNGCheckLimit lim;
            setOARPNGLimit(&lim);
            PNGImage png = readPNGFileLimit(path, &lim);       // OAR の画像なので資源の制限付きで読む
            MSGraph<uByte> vp = PNGImage2MSGraph<uByte>(png);

            ret = msgraph_alpha_is_used(vp);
            vp.free();
            png.free();
        }

        // for TGA
        else if (!strcasecmp(extn, "tga")) {
            TGAImage tga = readTGAFile(path);
            MSGraph<uByte> vp = TGAImage2MSGraph<uByte>(tga);

            ret = msgraph_alpha_is_used(vp);
            vp.free();
            tga.free();
        }

        // for Jpeg2000
        else if (extn[0]=='j' || extn[0]=='J') {
            JPEG2KImage jpg = readJPEG2KFile(path);
            MSGraph<uByte> vp = JPEG2KImage2MSGraph<uByte>(jpg);

            ret = msgraph_alpha_is_used(vp);
            vp.free();
            jpg.free();
        }
    }

    // List
    int lv = FALSE;
    if (ret) lv = TRUE;
    pp = add_tList_node_bystr(AlphaChannelList, 0, lv, (char*)inppath.buf, NULL, NULL, 0);
    if (AlphaChannelList==NULL) AlphaChannelList = pp;

    free_Buffer(&inppath);
    return ret;
}


void  jbxl::setDegenerateFname(Buffer* out_fname, int engine, Vector<double> shift, const char* magic_str)
{
    float offset[3];
    int len = sizeof(float) * 3;
    memset(offset, 0, len);
    if (engine==JBXL_3D_ENGINE_UE) {  // UE
        offset[0] =  (float)(shift.x * 100.);    // 100 is Unreal Unit
        offset[1] = -(float)(shift.y * 100.);
        offset[2] =  (float)(shift.z * 100.);
    }
    else {                                  // Unity or others
        offset[0] = -(float)(shift.x);
        offset[1] =  (float)(shift.z);
        offset[2] = -(float)(shift.y);
    }
    //
    char* params = (char*)encode_base64_filename((unsigned char*)offset, len, '-');
    del_file_extension_Buffer(out_fname);
    cat_s2Buffer("_", out_fname);
    if (magic_str!=NULL) cat_s2Buffer(magic_str, out_fname);
    cat_s2Buffer(params, out_fname);
    cat_s2Buffer(".", out_fname);
    DEBUG_MODE PRINT_MESG("jbxl::setDegenerateFname: offset (%f, %f, %f) to filename (%s).\n", offset[0], offset[1], offset[2], params);
    ::free(params);

    return;
}


/**
tList*  jbxl::selectJointsFromXMLTemplate(SkinJointData* joints, tXML* joints_template)

XMLのJointのテンプレート joints_template から，必要な jount の情報だけ抜き出して tListにして返す．

@param  joints  ジョイントの名前の配列パラメータ．
@param  joints_template  ジョイントのテンプレートデータ．XML形式．

@retval list->ldat.id   ジョイントの ID
@retval list->ldat.lv   ジョイントの親の ID
@retval list->ldat.key  "name" 固定．
@retval list->ldat.val  ジョイントの名前．文字の最初と最後に " が付く．例："\"mPelvis\""
@retval list->ldat.ptr  ジョイントの座標．Vector<float>* として格納（Blender 用）
@retval list->ldat.sz   *ldat.ptr のサイズ．
*/
tList*  jbxl::selectJointsFromXMLTemplate(SkinJointData* joints, tXML* joints_template)
{
    if (joints==NULL || joints_template==NULL) return NULL;
    Buffer name = make_Buffer(L_32);

    int id = 0;
    for (int i=0; i<joints->num_joints; i++) {
        copy_s2Buffer("\"", &name);
        cat_s2Buffer(joints->joint_names.get_value(i), &name);
        cat_s2Buffer("\"", &name);
        tXML* xml = get_xml_attr_node(joints_template, "name", (char*)name.buf);
        if (xml!=NULL) {
            //
            xml->ldat.id = id;
            copy_s2Buffer("name", &xml->ldat.key);
            copy_Buffer(&name, &xml->ldat.val);
            del_xml(&(xml->ldat.lst));
            xml->ldat.lst = NULL;

            // ldat.ptr は free() で解放される (clear_tList_data()) ので，malloc() で確保した領域に構築する
            Vector<float>* vec = (Vector<float>*)malloc(sizeof(Vector<float>));
            if (vec!=NULL) {
                new(vec) Vector<float>();
                // <technique profile="blender"><tip_x>．要素が無い場合は従来どおり 0.0．数値でない値（ロケールに依存しない変換ができない
                // 場合を含む）は NaN 等を使わず，警告して要素が無い場合と同じ 0.0 にする（tip はボーンの向きの表示用で，変形には使わない）．
                const char* tip_tag[3] = {"<extra><technique><tip_x>", "<extra><technique><tip_y>", "<extra><technique><tip_z>"};
                float tip[3] = {0.0f, 0.0f, 0.0f};
                for (int k=0; k<3; k++) {
                    if (get_xml_float_content_bystr_checked(xml, tip_tag[k], &tip[k])<0) {
                        PRINT_MESG("JBXL::selectJointsFromXMLTemplate: WARNING: invalid number in %s of joint %s. use 0.0\n", tip_tag[k], (char*)name.buf);
                        tip[k] = 0.0f;
                    }
                }
                vec->x = tip[0];
                vec->y = tip[1];
                vec->z = tip[2];
                xml->ldat.ptr = (void*)vec;
                xml->ldat.sz  = sizeof(Vector<float>);
            }
            //
            xml->ctrl_alt = TREE_KEEP_NODE;         // ctrl は get_xml_float_content_bystr_checked() で使用しているので，使用不可
            id++;
        }
    }
    free_Buffer(&name);

    del_non_keep_node_tTree(&joints_template);      // using ctrl_alt  see ttree.h

    tList* list = new_tList_anchor_node();
    _set_parent_joins((tTree*)joints_template, list);
    return list;
}


// getJointsHierarchyFromXMLTemplate() の本体．pp とその妹のノードを調べる．parent は最も近い祖先のジョイントの ID
static tList*  _get_joints_hierarchy(tXML* pp, int parent, tList* lt, int* id)
{
    for (tXML* xp=pp; xp!=NULL; xp=xp->ysis) {
        int pid = parent;
        if (xp->ldat.id==XML_NAME_NODE && xp->ldat.key.buf!=NULL && !strcmp((const char*)xp->ldat.key.buf, "node")) {
            char* type = xml_get_node_attr(xp, "type");
            char* name = xml_get_node_attr(xp, "name");
            if (type!=NULL && name!=NULL && !strcmp(type, "\"JOINT\"")) {
                lt = add_tList_node_bystr(lt, *id, parent, "name", name, NULL, 0);
                pid = *id;
                (*id)++;
            }
        }
        if (xp->next!=NULL) lt = _get_joints_hierarchy(xp->next, pid, lt, id);
    }
    return lt;
}


/**
tList*  jbxl::getJointsHierarchyFromXMLTemplate(tXML* joints_template)

XMLのJointのテンプレート joints_template の全てのジョイント (type="JOINT" の node) の階層を，selectJointsFromXMLTemplate() と
同じ形式のリストにして返す．FBXData/GLTFData::setJointsHierarchy() に渡す正規の階層 (間引く前の木) に使う．
selectJointsFromXMLTemplate() と違い，joints_template は変更しない (selectJointsFromXMLTemplate() より前に呼ぶこと)．

@retval list->ldat.id   ジョイントの ID (テンプレートの中の順番)
@retval list->ldat.lv   親ジョイント (最も近い祖先のジョイント) の ID．根は -1
@retval list->ldat.key  "name" 固定．
@retval list->ldat.val  ジョイントの名前．文字の最初と最後に " が付く．例："\"mPelvis\""
@retval NULL            joints_template が NULL
*/
tList*  jbxl::getJointsHierarchyFromXMLTemplate(tXML* joints_template)
{
    if (joints_template==NULL) return NULL;

    tList* list = new_tList_anchor_node();
    int id = 0;
    tXML* top = joints_template;
    if (top->ldat.id==XML_ANCHOR_NODE) top = top->next;
    _get_joints_hierarchy(top, -1, list, &id);
    return list;
}


tList*  jbxl::_set_parent_joins(tTree* pp, tList* list)
{
    if (pp!=NULL) {
        while(pp->esis!=NULL) pp = pp->esis;
        do {
            if (pp->ldat.id!=TREE_ANCHOR_NODE) {
                tList* lt = find_tList_end(list);
                //
                tList_data ldat = dup_tList_data(pp->ldat);
                ldat.lv = pp->prev->ldat.id;
                add_tList_node_bydata(lt, ldat);
            }
            //
            if (pp->next!=NULL) _set_parent_joins(pp->next, list);
            pp = pp->ysis;
        } while(pp!=NULL);
    }

    return list;
}


void  jbxl::makeFolders(const char* base, const char* sub)
{
    if (base==NULL) return;
    if (!file_exist(base)) {
        mkdir((char*)base, 0700);
    }

    if (sub!=NULL) {
        Buffer path = make_Buffer_bystr(base);
#ifdef WIN32
        if (path.buf[path.vldsz-1]!='\\') cat_s2Buffer("\\", &path);
#else
        if (path.buf[path.vldsz-1]!='/')  cat_s2Buffer("/",  &path);
#endif
        cat_s2Buffer(sub, &path);
        mkdir((char*)path.buf, 0700);                                // Terrain/Texture Folder
        free_Buffer(&path);
    }
    return;
}


void  jbxl::rmFolders(const char* base, const char* tex)
{
    if (base==NULL) return;
    //if (!file_exist(base)) return;
 
    Buffer path = make_Buffer_bystr(base);
    if (tex!=NULL) {
#ifdef WIN32
        if (path.buf[path.vldsz-1]!='\\') cat_s2Buffer("\\", &path);
#else
        if (path.buf[path.vldsz-1]!='/')  cat_s2Buffer("/",  &path);
#endif
        cat_s2Buffer(tex, &path);
    }
    
    rm_dir_rcsv((char*)path.buf);

    free_Buffer(&path);
    return;
}
