// OARConvWin.cpp : アプリケーションのクラス動作を定義します。
//

#include  "stdafx.h"

#include  "OARConvWin.h"
#include  "MainFrm.h"

#include  "Tools.h"
#include  "Dx9.h"
#include  "Graph.h"
#include  "WinTools.h"

#include  "BREPView.h"
#include  "BREPDoc.h"
#include  "BREPFrame.h"
#include  "BREP_MFCLib.h"

#include  "ShowOARInfoDLG.h"
#include  "ShowOBJInfoDLG.h"
#include  "SetParamDLG.h"
#include  "OutFormatDLG.h"
#include  "ObjectsListDLG.h"

/*
#include  "tar32api.h"

#ifdef WIN64
#pragma comment(lib, "tar64.lib")
#else
#pragma comment(lib, "tar32.lib")
#endif
*/

using namespace jbxl;
using namespace jbxwl;


// COARConvWinApp
BEGIN_MESSAGE_MAP(COARConvWinApp, CWinApp)
    ON_COMMAND(ID_APP_ABOUT, &COARConvWinApp::OnAppAbout)
    // 標準のファイル基本ドキュメント コマンド
    //ON_COMMAND(ID_FILE_NEW, CWinApp::OnFileNew)
    //ON_COMMAND(ID_FILE_OPEN, CWinApp::OnFileOpen)
    // 標準の印刷セットアップ コマンド
    //ON_COMMAND(ID_FILE_PRINT_SETUP, CWinApp::OnFilePrintSetup)
    //ON_COMMAND(ID_FILE_OPEN, OnFileOpenBrep)
    //ON_COMMAND(ID_FILE_SAVE_AS, OnFileSaveAs)
    //ON_COMMAND(ID_APP_EXIT, OnAppExit)
    ON_COMMAND(ID_FILE_OPEN, &COARConvWinApp::OnFileOpen)
    ON_COMMAND(ID_FOLDER_OPEN, &COARConvWinApp::OnFolderOpen)
    ON_COMMAND(ID_CONVERT_DATA, &COARConvWinApp::OnConvertData)
    ON_COMMAND(ID_FILE_QUICK, &COARConvWinApp::OnFileOpenQuick)
    ON_COMMAND(ID_FOLDER_QUICK, &COARConvWinApp::OnFolderOpenQuick)
    ON_COMMAND(ID_LOG_WINDOW, &COARConvWinApp::OnLogWindow)
    ON_COMMAND(ID_OUTPUT_FORMAT, &COARConvWinApp::OnOutFormatDialog)
    ON_COMMAND(ID_SETTING_DIALOG, &COARConvWinApp::OnSettingDialog)
    ON_COMMAND(ID_OBJ_LIST, &COARConvWinApp::OnObjectsList)
END_MESSAGE_MAP()


// COARConvWinApp コンストラクション
COARConvWinApp::COARConvWinApp()
{
    pDocTemplLOG = NULL;
    pDocTemplBREP = NULL;

    pMainFrame = NULL;
    pLogFrame = NULL;
    pLogDoc = NULL;
    aboutBox = NULL;
    objListBox = NULL;

    memset(&windowSize, -1, sizeof(RECT));
    appParam.init();

    char* prgfld = GetProgramFolderA();
    homeFolder = make_Buffer_bystr(prgfld);
    ::free(prgfld);

    assetsFolder = make_Buffer(64);
    Buffer pathAST = make_Buffer_bystr(OART_DEFAULT_AST_DIR);
    Buffer* dirs = awk_Buffer_dim(pathAST, '|');
    if (dirs != NULL) {
        int num = dirs->state;
        for (int i = 0; i < num; i++) {
            if (dirs[i].buf[strlen((char*)dirs[i].buf) - 1] != '\\') cat_s2Buffer("\\", &dirs[i]);
            if (i!=0) cat_s2Buffer("|", &assetsFolder);
            cat_Buffer(&homeFolder, &assetsFolder);
            cat_Buffer(&dirs[i],    &assetsFolder);
            free_Buffer(&dirs[i]);
        }
    }
    free_Buffer(&pathAST);

    comDecomp = dup_Buffer(homeFolder);
    cat_s2Buffer(OART_JP2_DECOMP_COM, &comDecomp);

    hasData = false;
    isConverting = false;
}


//
COARConvWinApp::~COARConvWinApp()
{
    DEBUG_INFO("DESTRUCTOR: COARConvWinApp START\n");

    free_Buffer(&homeFolder);
    free_Buffer(&assetsFolder);
    free_Buffer(&comDecomp);

    appParam.saveConfigFile();
    appParam.free();
    oarTool.free();

    deleteNull(objListBox);
    deleteNull(aboutBox);
    Dx9ReleaseInterface();

    DEBUG_INFO("DESTRUCTOR: COARConvWinApp END\n");
}


//
COARConvWinApp theApp;


// COARConvWinApp 初期化
BOOL  COARConvWinApp::InitInstance()
{
    CWinApp::InitInstance();

    AfxEnableControlContainer();
    Enable3dControlsStatic();    // MFC と静的にリンクしている場合にはここを呼び出してください．

    SetRegistryKey(_T("OARConvWin by MTSGJ"));
    LoadStdProfileSettings(4);   // 標準の INI ファイルのオプションをロードします (MRU を含む)

    ///////////////////////////////////////////////////////////////////////////////
    //
    CMultiDocTemplate* pDocTemplate;

    // ログ ウィンドウ
    pDocTemplate = new CMultiDocTemplate(
        IDR_MAINFRAME,
        RUNTIME_CLASS(CLogWndDoc),
        RUNTIME_CLASS(CLogWndFrame),
        RUNTIME_CLASS(CLogWndView));
    if (!pDocTemplate) return FALSE;
    AddDocTemplate(pDocTemplate);
    pDocTemplLOG = pDocTemplate;

    // BREP ウィンドウ
    pDocTemplate = new CMultiDocTemplate(
        IDR_MAINFRAME,
        RUNTIME_CLASS(CBREPDoc),
        RUNTIME_CLASS(CBREPFrame),
        RUNTIME_CLASS(CBREPView));

    if (!pDocTemplate) return FALSE;
    AddDocTemplate(pDocTemplate);
    pDocTemplBREP = pDocTemplate;

    ///////////////////////////////////////////////////////////////////////////////
    // メイン MDI フレーム ウィンドウ
    pMainFrame = new CMainFrame;
    pMainFrame->pApp = this;
    if (!pMainFrame || !pMainFrame->LoadFrame(IDR_MAINFRAME)) return FALSE;
    m_pMainWnd = pMainFrame;
    m_pMainWnd->DragAcceptFiles(TRUE);

    ///////////////////////////////////////////////////////////////////////////////
    // Locale
    setSystemLocale();

    ///////////////////////////////////////////////////////////////////////////////
    // ウィンドウサイズ
    int wx = OARCONV_WND_XSIZE;
    int wy = OARCONV_WND_YSIZE;
    int rx = GetSystemMetrics(SM_CXSCREEN);         // X方向の解像度
    int ry = GetSystemMetrics(SM_CYSCREEN) - 14;    // Y方向の解像度（-ツールバー）

    // Default Size
    windowSize.left = rx / 2 - wx / 2;
    windowSize.right = wx;
    windowSize.top = ry / 2 - wy / 2;
    windowSize.bottom = wy;

    // read  windowSize
    appParam.readWindowSize(&windowSize);

    int sx, sy;
    if (windowSize.left <= rx) {
        sx = windowSize.left;
        wx = windowSize.right;
        if (wx <= 0 || wx >= rx) wx = OARCONV_WND_XSIZE;
    }
    else {
        sx = rx / 2 - OARCONV_WND_XSIZE / 2;
    }
    if (windowSize.top <= ry) {
        sy = windowSize.top;
        wy = windowSize.bottom;
        if (wy <= 0 || wy >= ry) wy = OARCONV_WND_YSIZE;
    }
    else {
        sy = ry / 2 - OARCONV_WND_YSIZE / 2;
    }
    pMainFrame->SetWindowPos(NULL, sx, sy, wx, wy, 0);

    ///////////////////////////////////////////////////////////////////////////////
    // メイン ウィンドウの表示と更新
    pMainFrame->ShowWindow(SW_SHOW);
    pMainFrame->UpdateWindow();

    ///////////////////////////////////////////////////////////////////////////////
    // DirectX9 の初期化
    BOOL rslt = Dx9CreateInterface(this);
    if (!rslt) {
        MessageBoxDLG(IDS_STR_ERROR, IDS_STR_FAIL_GET_DX9DEV, MB_OK, m_pMainWnd); // "DirectXの初期化に失敗しました"
        return FALSE;
    }

    ///////////////////////////////////////////////////////////////////////////////
    // 初期化
    appParam.readConfigFile();
    DebugMode = appParam.debugMode;

    oarTool.SetEngine(appParam.outputEngine);
    oarTool.SetDataFormat(appParam.outputFormat);
    oarTool.SetNoOffset(appParam.noOffset);
    oarTool.SetProcJoints(appParam.procJoints);
    oarTool.SetLindenTree(appParam.lindenTree ? true : false);
    oarTool.SetSystemAvatar(appParam.noAvatar ? false : true);    // noAvatar（GUI のチェック）が FALSE ならアバターを出力する
    //
    updateMenuBar();
    updateStatusBar(_T(""), _T(""));

    // この後，メッセージループに入る．
    return TRUE;
}


// CExTextFrame のディストラクト時のコールバック関数
void  COARConvWinApp::FrameDestructor(CExTextFrame* frm)
{
    // ログ ウィンドウ
    if (frm == pLogFrame) {
        DEBUG_INFO("COARConvWinApp::FrameDestructor(): STOP LOG FRAME");
        pLogFrame = NULL;
    }

    updateMenuBar();
    return;
}


// CExTextView のディストラクト時のコールバック関数
void  COARConvWinApp::ViewDestructor(CExTextView* view)
{
    // ログ ウィンドウ
    if (view == pLogFrame->pView) {
        DEBUG_INFO("COARConvWinApp::ViewDestructor(): STOP LOG VIEW");
        ClearGlobalTextDocument();
        pLogDoc = NULL;
    }

    updateMenuBar();
    return;
}


/////////////////////////////////////////////////////////////////////////////
// アプリケーションのバージョン情報で使われる CAboutDlg ダイアログ
//
// pfrm->pView->TimerStart() の値の影響でウィンドウが多数表示される場合，
// DoModal() が表示されない現象が発生するので，その対応処理.
void  COARConvWinApp::OnAppAbout()
{
    if (aboutBox == NULL) aboutBox = new CMessageBoxDLG(IDD_ABOUTBOX, NULL, m_pMainWnd);
    if (aboutBox != NULL) aboutBox->Display();
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////
// COARConvWinApp メッセージ ハンドラ
//

//
void  COARConvWinApp::OnFileOpen()
{
    if (isBusy()) return;               // 再入防止
    CString fname = EasyGetOpenFileName(_T("Open OAR File"), m_pMainWnd->m_hWnd);
    /*
    CFileDialog fileDialog(true);
    if (fileDialog.DoModal() == IDOK) {
        fname = fileDialog.GetPathName();
    }
    int err = CommDlgExtendedError();
    */

    if (fname.IsEmpty() || isBusy()) return;    // ダイアログの表示中に終了した場合もある
    CProcessGuard<COARConvWinApp> guard(this);
    bool ret = fileOpen(fname);
    if (ret && !isCloseRequested()) showOARInfoDLG();

    return;
}


//
void  COARConvWinApp::OnFolderOpen()
{
    if (isBusy()) return;               // 再入防止
    CString crntd = getOARFolder();
    CString foldr = EasyGetOpenFolderName(crntd, _T("Open OAR Folder"), m_pMainWnd->m_hWnd);
    if (foldr.IsEmpty() || isBusy()) return;    // ダイアログの表示中に終了した場合もある

    CProcessGuard<COARConvWinApp> guard(this);
    bool ret = folderOpenOAR(foldr);
    if (ret && !isCloseRequested()) showOARInfoDLG();

    return;
}


//
void  COARConvWinApp::OnConvertData()
{
    if (isBusy()) return;               // 再入防止
    convertAllData();
    return;
}


//
void  COARConvWinApp::OnFileOpenQuick()
{
    if (isBusy()) return;               // 再入防止
    CString fname = EasyGetOpenFileName(_T("Open OAR File"), m_pMainWnd->m_hWnd);
    if (fname.IsEmpty() || isBusy()) return;    // ダイアログの表示中に終了した場合もある

    CProcessGuard<COARConvWinApp> guard(this);
    bool ret = fileOpen(fname);
    if (!ret || isCloseRequested()) return;

    convertAllData();
    return;
}


//
void  COARConvWinApp::OnFolderOpenQuick()
{
    if (isBusy()) return;               // 再入防止
    CString crntd = getOARFolder();
    CString foldr = EasyGetOpenFolderName(crntd, _T("Open OAR Folder"), m_pMainWnd->m_hWnd);
    if (foldr.IsEmpty() || isBusy()) return;    // ダイアログの表示中に終了した場合もある

    CProcessGuard<COARConvWinApp> guard(this);
    bool ret = folderOpenOAR(foldr);
    if (!ret || isCloseRequested()) return;

    convertAllData();
    return;
}


//
void  COARConvWinApp::OnObjectsList()
{
    if (isBusy()) return;               // 再入防止
    if (objListBox == NULL) {
        tList* objlist = oarTool.GetObjectsList();
        if (objlist != NULL) {
            objListBox = new CObjectsListDLG(objlist, this, m_pMainWnd);
            if (objListBox == NULL) return;
            objListBox->Display();
        }
    }

    updateMenuBar();
    return;
}


//
void  COARConvWinApp::OnLogWindow()
{
    if (isClosing()) return;            // ドキュメントの破棄中に，新しいドキュメントを作らない
    if (pLogFrame == NULL) {
        pLogFrame = ExecLogWnd(pDocTemplLOG, _T("Log Window"), this);
        pLogDoc = pLogFrame->pDoc;
        SetGlobalTextDocument(pLogDoc);
    }

    updateMenuBar();
    return;
}


void  COARConvWinApp::OnOutFormatDialog()
{
    if (isBusy()) return;               // 処理中に出力形式やパスを変更しない
    COutFormatDLG* setdlg = new COutFormatDLG(&appParam, m_pMainWnd);
    if (setdlg == NULL) return;
    setdlg->DoModal();
    setdlg->getParameters(&appParam);
    delete (setdlg);

    CString path = get_file_path_t(appParam.oarFolder);
    CString outf = path + appParam.prefixOUT + getOARName();

    // No Offset の設定
    bool no_offset_flg = false;
    if (appParam.noOffset) {
        if (appParam.outputFormat == JBXL_3D_FORMAT_DAE) {
            no_offset_flg = true;
        }
        else if (appParam.outputFormat == JBXL_3D_FORMAT_OBJ) {
            no_offset_flg = true;
        }
        else if (appParam.outputFormat == JBXL_3D_FORMAT_GLTF) {
            no_offset_flg = true;
        }
        else if (appParam.outputFormat == JBXL_3D_FORMAT_GLB) {
            no_offset_flg = true;
        }
        else if (appParam.outputFormat == JBXL_3D_FORMAT_FBX) {
            no_offset_flg = true;
        }
    }
    if (no_offset_flg) outf += OART_DEFAULT_NOFST_DIR;
    appParam.outFolder = outf;

    char* op = ts2mbs(outf);
    oarTool.ChangePathInfo(NULL, op, NULL);
    ::free(op);
    //
    oarTool.SetEngine(appParam.outputEngine);
    oarTool.SetDataFormat(appParam.outputFormat);
    oarTool.SetNoOffset(appParam.noOffset);
    oarTool.SetProcJoints(appParam.procJoints);
    oarTool.SetLindenTree(appParam.lindenTree ? true : false);
    oarTool.SetSystemAvatar(appParam.noAvatar ? false : true);    // noAvatar（GUI のチェック）が FALSE ならアバターを出力する
    appParam.saveConfigFile();

    if (hasData) updateStatusBar(getOARFolder(), getOutFolder());  // appParam.outFolder
    else         updateStatusBar(_T(""), _T(""));

    return;
}


void  COARConvWinApp::OnSettingDialog()
{
    if (isBusy()) return;               // 処理中に設定やパスを変更しない
    CSetParamDLG* setdlg = new CSetParamDLG(&appParam, m_pMainWnd);
    if (setdlg == NULL) return;
    setdlg->DoModal();
    setdlg->getParameters(&appParam);
    delete (setdlg);

    CString path = get_file_path_t(appParam.oarFolder);
    CString outf = path + appParam.prefixOUT + getOARName();

    // No Offset の設定
    bool no_offset_flg = false;
    if (appParam.noOffset) {
        if (appParam.outputFormat == JBXL_3D_FORMAT_DAE) {
            no_offset_flg = true;
        }
        else if (appParam.outputFormat == JBXL_3D_FORMAT_OBJ) {
            no_offset_flg = true;
        }
        else if (appParam.outputFormat == JBXL_3D_FORMAT_GLTF) {
            no_offset_flg = true;
        }
        else if (appParam.outputFormat == JBXL_3D_FORMAT_GLB) {
            no_offset_flg = true;
        }
        else if (appParam.outputFormat == JBXL_3D_FORMAT_FBX) {
            no_offset_flg = true;
        }
    }
    if (no_offset_flg) outf += OART_DEFAULT_NOFST_DIR;
    appParam.outFolder = outf;

    char* op = ts2mbs(outf);
    oarTool.ChangePathInfo(NULL, op, NULL);
    ::free(op);

    DebugMode = appParam.debugMode;
    appParam.saveConfigFile();

    if (hasData) updateStatusBar(getOARFolder(), getOutFolder());  // appParam.outFolder
    else         updateStatusBar(_T(""), _T(""));

    return;
}


/////////////////////////////////////////////////////////////////////////////////////////////////////////
// 処理の実行状態の管理．ProcessState.h も参照
//

void  COARConvWinApp::beginProcess(void)
{
    procState.begin();
    updateMenuBar();
}


//
// 一番外側の処理が終わった時点で，処理中に受けた終了要求があれば，終了の通知を送る．
// デストラクタ（CProcessGuard）から呼ばれるので，ここでは WM_CLOSE の送信やウィンドウの破棄は行わない．
// ポストした通知は，呼び出し元の後処理が全て終わって，メッセージループに戻ってから処理される．
//
void  COARConvWinApp::endProcess(void)
{
    procState.end();

    if (!isProcessing()) isConverting = false;      // 例外などで途中で抜けた場合のため
    postPendingClose();
    updateMenuBar();
}


//
// 保留した終了要求があり，処理が全て終わっていれば，終了の通知（WM_OARCONV_CLOSE）をポストする．
// 失敗した場合（メッセージキューが一杯など）は要求を残し，OnIdle() でもう一度試みる．
//
void  COARConvWinApp::postPendingClose(void)
{
    if (!procState.needPostClose() || pMainFrame==NULL) return;

    if (pMainFrame->PostMessage(WM_OARCONV_CLOSE, (WPARAM)procState.newCloseId())) procState.setClosePosted();
}


BOOL  COARConvWinApp::OnIdle(LONG lCount)
{
    postPendingClose();

    return CWinApp::OnIdle(lCount);
}


//
// WM_CLOSE を受けた時に呼ばれる．true を返した場合だけ，通常の終了処理を実行してよい．
// 処理中の場合は，処理をキャンセルして false を返す（ウィンドウを破棄してはならない）．
//
bool  COARConvWinApp::beginClose(void)
{
    if (procState.beginClose()) return true;

    if (procState.isProcessing()) {
        // 処理のループは，グローバルカウンタ（子カウンタの場合もある）の cancel を確認している
        if (GLCounter!=NULL) GLCounter->cancel = true;
        CVCounter* counter = GetUsableGlobalCounter();
        if (counter!=NULL) counter->cancel = true;
    }
    return false;
}


//
// 通常の終了処理の後で呼ばれる．closed が false なら，終了が取り消されたので，再び操作できるようにする．
//
void  COARConvWinApp::endClose(bool closed)
{
    procState.endClose(closed);
    if (!closed) updateMenuBar();
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////
//

bool  COARConvWinApp::fileOpen(CString fname)
{
    bool ret;

    CString fn = get_file_name_t((LPCTSTR)fname);
    if (!fn.Compare(_T("archive.xml"))) {
        CString path = get_file_path_t(fname);
        ret = folderOpenOAR(path);
    }
    else {
        ret = fileOpenOAR(fname);
    }
    return ret;
}


Buffer  COARConvWinApp::extractOARfile(CString fname, int* filenum)
{
    char* fn = ts2mbs((LPCTSTR)fname);          // 要 free
    Buffer dec = init_Buffer();
    if (filenum!=NULL) *filenum = 0;
    //
    PRINT_MESG("COARConvWinApp::extractOARfile: Wait a minute. Extracting OAR file... (%s)\n", fn);
    jbxwl::DisPatcher();
    if (isCloseRequested()) {       // 終了するので，読み込みと解凍を始めない
        ::free(fn);
        return dec;
    }
    Buffer enc = read_Buffer_file(fn);
    if (!is_gz_data(enc)) {
        PRINT_MESG("COARConvWinApp::extractOARfile: %s is not OAR file!!\n", fn);
        PRINT_MESG("COARConvWinApp::extractOARfile: STATUS = %d, SIZE = %d / %d\n", enc.state, enc.vldsz, enc.bufsz);
        if (enc.vldsz > 2) {
            PRINT_MESG("COARConvWinApp::extractOARfile: File Head = 0x%02x, 0x%02x  (OAR is 0x1f, 0x8b)\n", enc.buf[0], enc.buf[1]);
        }
        ::free(fn);
        free_Buffer(&enc);
        return dec;
    }
    ::free(fn);
    //
    //CMessageBoxDLG* mbox = MessageBoxDLG(IDS_STR_INFO, IDS_STR_EXTRACT_GZIP, m_pMainWnd);
    //if (mbox != NULL) mbox->Display();
    dec = gz_decode_data(enc);
    free_Buffer(&enc);
    //if (mbox != NULL) delete mbox;

    // gz_decode_data() は解凍に失敗しても，解凍できたところまでのデータを返す
    if (dec.state<0 || dec.buf==NULL || dec.vldsz<=0) {
        PRINT_MESG("COARConvWinApp::extractOARfile: ERROR: failed to decode gzip data.\n");
        free_Buffer(&dec);
        return dec;
    }

    // count file num (tar データ全体の構造も検証する)
    int num = OARTool::CountTarFiles(dec);
    if (num<0) {
        PRINT_MESG("COARConvWinApp::extractOARfile: ERROR: invalid tar data (%d).\n", num);
        free_Buffer(&dec);
        return dec;
    }
    if (filenum!=NULL) *filenum = num;
    return dec;
}


//
// OARファイルをオープンする．
//
bool  COARConvWinApp::fileOpenOAR(CString fname)
{
    hasData = false;
    updateMenuBar();
    updateStatusBar(_T(""), _T(""));
/*
    // Check
    char* fc = ts2mbs((LPCTSTR)fname);        // 要 free
    int ret = TarCheckArchive(fc, 0);
    if (!ret) {
        PRINT_MESG("COARConvWinApp::fileOpenOAR: ERROR: Tar32/64 Check Error = 0x%04x [%s]\n", ret, fc);
        MessageBoxDLG(IDS_STR_ERROR, IDS_STR_ERR_OPEN_FILE, MB_OK, pMainFrame);
        ::free(fc);
        return false;
    }
    ::free(fc);

    CString path = get_file_path_t(fname);    // パス名
    CString file = get_file_name_t(fname);
    file = cut_file_extension_t(file);        // 拡張子なしファイル名

    CString oarf = path + appParam.prefixOAR + file;
    if (file_exist_t((LPCTSTR)oarf)) tunlink((LPCTSTR)oarf);

    // Extract
    CString mode = _T(" -zxvf \"") + fname + _T("\" -o \"") + oarf + _T("\"");
    char* md = ts2mbs((LPCTSTR)mode);
    ret = Tar(pMainFrame->m_hWnd, md, NULL, 0);
    if (ret) {
        PRINT_MESG("COARConvWinApp::fileOpenOAR: ERROR: Tar32/64 Extract Error = 0x%04x [%s]\n", ret, md);
        MessageBoxDLG(IDS_STR_ERROR, IDS_STR_ERR_EXTRACT, MB_OK, pMainFrame);
        ::free(md);
        return false;
    }
    ::free(md);
*/

    int filenum;
    Buffer dec = extractOARfile(fname, &filenum);
    if (isCloseRequested()) {       // カウンタを作る前に終了要求を受けた．エラーは表示しない
        free_Buffer(&dec);
        return false;
    }
    if (dec.vldsz<=0) {
        MessageBoxDLG(IDS_STR_ERROR, IDS_STR_NOT_OAR, MB_OK, pMainFrame);
        return false;
    }

    CProgressBarDLG* progress = new CProgressBarDLG(IDD_PROGBAR, _T(""), TRUE);
    if (progress != NULL) {
        progress->SetTitle("Saving files from OAR file...");
        progress->Start(filenum);
        SetGlobalCounter(progress);
        if (isCloseRequested()) progress->cancel = true;     // カウンタの設定前に終了要求を受けていた
    }
    
    CString path = get_file_path_t(fname);      // パス名
    CString file = get_file_name_t(fname);
    file = cut_file_extension_t(file);          // 拡張子なしファイル名
    CString oarpath = path + appParam.prefixOAR + file;

    if (file_exist_t((LPCTSTR)oarpath)) tunlink((LPCTSTR)oarpath);
    setupParameters(path, file, oarpath);

    char* fn = ts2mbs((LPCTSTR)oarpath);        // 要 free
    Buffer prefix = make_Buffer_bystr(fn);
    ::free(fn);
    
    int ret = oarTool.ExtractTar(dec, prefix, 0750);
    free_Buffer(&dec);
    free_Buffer(&prefix);

    if (progress != NULL) {
        if (ret>=0) progress->PutFill();
        //DisPatcher();
        delete progress;
        ClearGlobalCounter();
    }

    // 展開に失敗した，またはキャンセルされた場合は，展開済みのデータを使用しない（ファイルは削除しない）
    if (ret<0) {
        if (ret==JBXL_CANCEL) {
            PRINT_MESG("COARConvWinApp::fileOpenOAR: extracting OAR file is canceled.\n");
        }
        else {
            PRINT_MESG("COARConvWinApp::fileOpenOAR: ERROR: failed to extract OAR file (%d).\n", ret);
            if (!isCloseRequested()) MessageBoxDLG(IDS_STR_ERROR, IDS_STR_ERR_EXTRACT, MB_OK, pMainFrame);
        }
        return false;
    }
    if (isCloseRequested()) return false;       // 展開の最後で終了要求を受けた

    bool chk = oarTool.GetDataInfo();
    if (!chk) {
        MessageBoxDLG(IDS_STR_ERROR, IDS_STR_NOT_OAR, MB_OK, pMainFrame);
        return false;
    }

    hasData = true;
    updateMenuBar();
    updateStatusBar(getOARFolder(), getOutFolder());
    //
    //PRINT_MESG("COARConvWinApp::fileOpenOAR: File is opened %s\n", (char*)oarfile.buf);
    //free_Buffer(&oarfile);

    return chk;
}


//
// OARフォルダをオープンする．
//
bool  COARConvWinApp::folderOpenOAR(CString folder)
{
    hasData = false;
    updateMenuBar();
    updateStatusBar(_T(""), _T(""));

    CString oarf = folder;
    if (oarf.Right(1) == _T("\\")) oarf = oarf.Left(oarf.GetLength() - 1);

    int len = appParam.prefixOAR.GetLength();

    CString path = get_file_path_t(oarf);
    CString dirn = get_file_name_t(oarf);
    CString topd = dirn.Left(len);
    if (!topd.Compare(appParam.prefixOAR)) {
        dirn = dirn.Right(dirn.GetLength() - len);
    }
    //
    setupParameters(path, dirn, oarf);

    bool chk = oarTool.GetDataInfo();
    if (!chk) {
        MessageBoxDLG(IDS_STR_ERROR, IDS_STR_NOT_OAR, MB_OK, pMainFrame);
        return false;
    }

    hasData = true;
    updateMenuBar();
    updateStatusBar(getOARFolder(), getOutFolder());
    //
    char* fn = ts2mbs(folder);
    PRINT_MESG("COARConvWinApp::folderOpenOAR: Folder is opened %s\n", fn);
    free(fn);

    return chk;
}


void  COARConvWinApp::setupParameters(CString path, CString file, CString oarf)
{
    CString outf = path + appParam.prefixOUT + file;

    // No Offset の設定
    bool no_offset_flg = false;
    if (appParam.noOffset) {
        if (appParam.outputFormat == JBXL_3D_FORMAT_DAE) {
            no_offset_flg = true;
        }
        else if (appParam.outputFormat == JBXL_3D_FORMAT_OBJ) {
            no_offset_flg = true;
        }
        else if (appParam.outputFormat == JBXL_3D_FORMAT_GLTF) {
            no_offset_flg = true;
        }
        else if (appParam.outputFormat == JBXL_3D_FORMAT_GLB) {
            no_offset_flg = true;
        }
        else if (appParam.outputFormat == JBXL_3D_FORMAT_FBX) {
            no_offset_flg = true;
        }
    }
    if (no_offset_flg) outf += OART_DEFAULT_NOFST_DIR;
    appParam.outFolder = outf;
    
    char* op = ts2mbs(outf);
    oarTool.SetOutPath(op);
    ::free(op);
    setOARName((LPCTSTR)file);
    setBaseFolder((LPCTSTR)path);
    setOARFolder((LPCTSTR)oarf);
    setOutFolder((LPCTSTR)outf);
    appParam.saveConfigFile();

    ////////////////////////////////////////////////////////////////////
    char* oardir = ts2mbs(getOARFolder());
    char* outdir = ts2mbs(getOutFolder());
    oarTool.free();
    oarTool.init();
    oarTool.SetEngine(appParam.outputEngine);
    oarTool.SetDataFormat(appParam.outputFormat);
    oarTool.SetNoOffset(appParam.noOffset);
    oarTool.SetProcJoints(appParam.procJoints);
    oarTool.SetLindenTree(appParam.lindenTree ? true : false);
    oarTool.SetSystemAvatar(appParam.noAvatar ? false : true);    // noAvatar（GUI のチェック）が FALSE ならアバターを出力する
    oarTool.SetPathInfo(oardir, outdir, (char*)assetsFolder.buf);
    ::free(oardir);
    ::free(outdir);

    return;
}


//
void  COARConvWinApp::convertAllData()
{
    CProcessGuard<COARConvWinApp> guard(this);

    isConverting = true;
    updateMenuBar();

    oarTool.MakeOutputFolder();
    oarTool.ClearOutputErrorNum();

    int num = _convertAllData();
    if (isCloseRequested()) {
        // 終了するので，結果は表示しない
    }
    else if (num >= 0) {
        // 出力に失敗したファイルがある場合は知らせる（全ての形式）
        if (oarTool.GetOutputErrorNum() > 0) {
            CString errformat;
            CString errmesg;
            errformat.LoadString(IDS_STR_ERR_OUTPUT);
            errmesg.Format(errformat, oarTool.GetOutputErrorNum());
            MessageBoxDLG(IDS_STR_ERROR, errmesg, MB_OK, m_pMainWnd);
        }
        CString format;
        CString mesg;
        format.LoadString(IDS_STR_CONVERT_NUM);
        mesg.Format(format, num);
        MessageBoxDLG(IDS_STR_CNFRM, mesg, MB_OK, m_pMainWnd);
    }
    else {
        MessageBoxDLG(IDS_STR_CANCEL, IDS_STR_CANCEL_TRNS_DATA, MB_OK, m_pMainWnd);
    }

    isConverting = false;
    updateMenuBar();

    return;
}



/////////////////////////////////////////////////////////////////////////////////////////
// Convert
//

//
int   COARConvWinApp::_convertAllData()
{
    int strtnum = appParam.startNum;
    int stopnum = appParam.stopNum;

    // 処理データ数の推測（Terrainは除く）
    int prognum = oarTool.objectsNum;
    if (stopnum > 0) prognum = Min(prognum, stopnum);
    if (strtnum < 1) strtnum = 1;
    prognum -= strtnum + 1;
    //
    oarTool.SetTerrainShift(appParam.xShift, appParam.yShift, appParam.zShift);

    //////////////////////////////////////////////////////////////////////////////
    // Convert
    int num = 0;
    if (appParam.outputTerrain) {
        CMessageBoxDLG* mbox = MessageBoxDLG(IDS_STR_INFO, IDS_STR_CONV_TERRAIN, m_pMainWnd);
        if (mbox != NULL) mbox->Display();
        //
        int rret = oarTool.ReadTerrainData();   // 確保の失敗，構築数の不足は負数（terrainNum は構築した数）
        oarTool.SetTerrainTextureScale(appParam.terrainScale);
        num = oarTool.GenerateTerrainDataFile();
        //
        if (mbox != NULL) delete mbox;
        // 一部の地形を生成できなかった場合は知らせて，オブジェクトの変換を続ける
        if ((rret < 0 || num < oarTool.terrainNum) && !isCloseRequested()) {
            MessageBoxDLG(IDS_STR_ERROR, IDS_STR_ERR_TERRAIN, MB_OK, m_pMainWnd);
        }
    }
    // 地形の生成にはカウンタが無く，途中ではキャンセルできない．終了要求があれば，オブジェクトの変換は始めない
    if (isCloseRequested()) return -1;
    //
    if (stopnum != 0) {
        CProgressBarDLG* progress = new CProgressBarDLG(IDD_PROGBAR, _T(""), TRUE);
        if (progress != NULL) {
            if      (appParam.outputFormat==JBXL_3D_FORMAT_DAE)  progress->SetTitle("Convert to DAE Files");
            else if (appParam.outputFormat==JBXL_3D_FORMAT_OBJ)  progress->SetTitle("Convert to OBJ Files");
            else if (appParam.outputFormat==JBXL_3D_FORMAT_GLTF) progress->SetTitle("Convert to GLTF Files");
            else if (appParam.outputFormat==JBXL_3D_FORMAT_GLB)  progress->SetTitle("Convert to GLB Files");
            else if (appParam.outputFormat==JBXL_3D_FORMAT_FBX)  progress->SetTitle("Convert to FBX Files");
            else                                                 progress->SetTitle("Convert to STL Files");
            progress->Start(prognum);
            SetGlobalCounter(progress);
            if (isCloseRequested()) progress->cancel = true;     // カウンタの設定前に終了要求を受けていた
        }
        //
        num = oarTool.GenerateObjectFromDataIndex(strtnum, stopnum, false, (char*)comDecomp.buf);
        if (appParam.outputFormat==JBXL_3D_FORMAT_GLB) oarTool.RmTextureFolder();
        //
        if (progress != NULL) {
            progress->PutFill();
            delete progress;
            ClearGlobalCounter();
        }
    }

    return num;
}


void  COARConvWinApp::convertSelectedData(int* selectedObjs, int selectedNums)
{
    CProcessGuard<COARConvWinApp> guard(this);

    isConverting = true;
    updateMenuBar();
    oarTool.MakeOutputFolder();
    oarTool.ClearOutputErrorNum();

    //
    int num = _convertSelectedData(selectedObjs, selectedNums);
    if (isCloseRequested()) {
        // 終了するので，結果は表示しない
    }
    else if (num >= 0) {
        // 出力に失敗したファイルがある場合は知らせる（全ての形式）
        if (oarTool.GetOutputErrorNum() > 0) {
            CString errformat;
            CString errmesg;
            errformat.LoadString(IDS_STR_ERR_OUTPUT);
            errmesg.Format(errformat, oarTool.GetOutputErrorNum());
            MessageBoxDLG(IDS_STR_ERROR, errmesg, MB_OK, m_pMainWnd);
        }
        CString format;
        CString mesg;
        format.LoadString(IDS_STR_CONVERT_NUM);
        mesg.Format(format, num);
        MessageBoxDLG(IDS_STR_CNFRM, mesg, MB_OK, m_pMainWnd);
    }
    else {
        MessageBoxDLG(IDS_STR_CANCEL, IDS_STR_CANCEL_TRNS_DATA, MB_OK, m_pMainWnd);
    }

    isConverting = false;
    updateMenuBar();

    return;
}


//
int   COARConvWinApp::_convertSelectedData(int* selectedObjs, int objNums)
{
    if (selectedObjs == NULL) return 0;

    DebugMode = appParam.debugMode;
    int prognum = objNums;
    oarTool.SetTerrainShift(appParam.xShift, appParam.yShift, appParam.zShift);

    //////////////////////////////////////////////////////////////////////////////
    // Convert
    int num = 0;
    CProgressBarDLG* progress = new CProgressBarDLG(_T(""), TRUE);
    if (progress != NULL) {
        if (appParam.outputFormat == JBXL_3D_FORMAT_DAE)      progress->SetTitle("Convert to DAE Files");
        else if (appParam.outputFormat == JBXL_3D_FORMAT_OBJ) progress->SetTitle("Convert to OBJ Files");
        else                                                  progress->SetTitle("Convert to STL Files");
        progress->Start(prognum);
        SetGlobalCounter(progress);
        if (isCloseRequested()) progress->cancel = true;     // カウンタの設定前に終了要求を受けていた
    }
    //
    num = oarTool.GenerateObjectFromDataList(selectedObjs, objNums, false, (char*)comDecomp.buf);
    if (appParam.outputFormat==JBXL_3D_FORMAT_GLB) oarTool.RmTextureFolder();
    //
    if (progress != NULL) {
        progress->PutFill();
        delete progress;
        ClearGlobalCounter();
    }

    return num;
}


void  COARConvWinApp::convertOneData(int index)
{
    if (isBusy()) return;               // 再入防止
    CProcessGuard<COARConvWinApp> guard(this);

    isConverting = true;
    updateMenuBar();
    oarTool.MakeOutputFolder();
    oarTool.ClearOutputErrorNum();
    //
    int num = _convertOneData(index);
    if (isCloseRequested()) {
        // 終了するので，結果は表示しない
    }
    else if (num >= 0) {
        // 出力に失敗したファイルがある場合は知らせる（全ての形式）
        if (oarTool.GetOutputErrorNum() > 0) {
            CString errformat;
            CString errmesg;
            errformat.LoadString(IDS_STR_ERR_OUTPUT);
            errmesg.Format(errformat, oarTool.GetOutputErrorNum());
            MessageBoxDLG(IDS_STR_ERROR, errmesg, MB_OK, m_pMainWnd);
        }
        CString strformat;
        CString mesg;
        strformat.LoadString(IDS_STR_CONVERT_NUM);
        mesg.Format(strformat, num);
        MessageBoxDLG(IDS_STR_CNFRM, mesg, MB_OK, m_pMainWnd);
    }
    else {
        MessageBoxDLG(IDS_STR_CANCEL, IDS_STR_CANCEL_TRNS_DATA, MB_OK, m_pMainWnd);
    }

    isConverting = false;
    updateMenuBar();

    return;
}


//
int   COARConvWinApp::_convertOneData(int index)
{
    DebugMode = appParam.debugMode;
    oarTool.SetTerrainShift(appParam.xShift, appParam.yShift, appParam.zShift);

    //////////////////////////////////////////////////////////////////////////////
    // Convert
    int num = oarTool.GenerateObjectFromDataIndex(index, index, false, (char*)comDecomp.buf);
    if (appParam.outputFormat==JBXL_3D_FORMAT_GLB) oarTool.RmTextureFolder();

    return num;
}



/////////////////////////////////////////////////////////////////////////////////////////
//

void  COARConvWinApp::solidOpenBrep(BREP_SOLID* solid, LPCTSTR title, int num)
{
    if (solid == NULL) return;
    if (isCloseRequested()) {       // 終了するので，プレビューを開かない
        delete solid;
        return;
    }

    CExFrame* pfrm = CreateDocFrmView(pDocTemplBREP, this);
    if (pfrm != NULL) {
        CBREPDoc* pdoc = (CBREPDoc*)(pfrm->pDoc);
        // CBREPDoc のコンストラクタが作った空のソリッドを解放してから置き換える．solid はドキュメントが解放する．
        if (pdoc->Solid != NULL && pdoc->Solid != solid) delete pdoc->Solid;
        pdoc->Solid = solid;
        pdoc->DataNum = num;
        pdoc->WinApp = this;
        int ret = ExecDocFrmView(pfrm);
        if (ret == 0) {
            if (pfrm->pDoc->pView != NULL) pfrm->pDoc->pView->SetTitle(title);
            pfrm->pView->TimerStart();
        }
        else {
            // 失敗した場合，フレームは ExecDocFrmView() の中で破棄されている（pfrm は使えない）．
            ExecDocFrmViewError(m_pMainWnd->m_hWnd, ret);
        }
    }
    else {
        delete solid;       // ドキュメントを作れなかった
    }

    return;
}


void  COARConvWinApp::showOARInfoDLG()
{
    CShowOARInfoDLG* shwdlg = new CShowOARInfoDLG(oarTool, m_pMainWnd);
    if (shwdlg == NULL) return;
    shwdlg->DoModal();
    delete (shwdlg);

    return;
}


void  COARConvWinApp::showOBJInfoDLG(char* obj)
{
    CShowOBJInfoDLG* shwdlg = new CShowOBJInfoDLG(obj, oarTool, m_pMainWnd);
    if (shwdlg == NULL) return;
    shwdlg->DoModal();
    delete (shwdlg);

    return;
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Tools
//

void  COARConvWinApp::updateMenuBar(CMenu* menu)
{
    if (menu == NULL) {
        if (pMainFrame == NULL) return;
        menu = pMainFrame->GetMenu();
        if (menu == NULL) return;
    }

    // default
    menu->EnableMenuItem(ID_FILE_OPEN, MF_BYCOMMAND | MF_ENABLED);
    menu->EnableMenuItem(ID_FOLDER_OPEN, MF_BYCOMMAND | MF_ENABLED);
    menu->EnableMenuItem(ID_FILE_QUICK, MF_BYCOMMAND | MF_ENABLED);
    menu->EnableMenuItem(ID_FOLDER_QUICK, MF_BYCOMMAND | MF_ENABLED);
    menu->EnableMenuItem(ID_CONVERT_DATA, MF_BYCOMMAND | MF_ENABLED);
    menu->EnableMenuItem(ID_OBJ_LIST, MF_BYCOMMAND | MF_ENABLED);

    //
    if (isConverting || isBusy()) {
        menu->EnableMenuItem(ID_FILE_OPEN, MF_BYCOMMAND | MF_DISABLED | MF_GRAYED);
        menu->EnableMenuItem(ID_FOLDER_OPEN, MF_BYCOMMAND | MF_DISABLED | MF_GRAYED);
        menu->EnableMenuItem(ID_FILE_QUICK, MF_BYCOMMAND | MF_DISABLED | MF_GRAYED);
        menu->EnableMenuItem(ID_FOLDER_QUICK, MF_BYCOMMAND | MF_DISABLED | MF_GRAYED);
        menu->EnableMenuItem(ID_CONVERT_DATA, MF_BYCOMMAND | MF_DISABLED | MF_GRAYED);
        menu->EnableMenuItem(ID_OBJ_LIST, MF_BYCOMMAND | MF_DISABLED | MF_GRAYED);
    }
    else {
        if (!hasData) {
            menu->EnableMenuItem(ID_CONVERT_DATA, MF_BYCOMMAND | MF_DISABLED | MF_GRAYED);
            menu->EnableMenuItem(ID_OBJ_LIST, MF_BYCOMMAND | MF_DISABLED | MF_GRAYED);
        }
    }

    if (objListBox != NULL) {
        menu->EnableMenuItem(ID_FILE_OPEN, MF_BYCOMMAND | MF_DISABLED | MF_GRAYED);
        menu->EnableMenuItem(ID_FOLDER_OPEN, MF_BYCOMMAND | MF_DISABLED | MF_GRAYED);
        menu->EnableMenuItem(ID_FILE_QUICK, MF_BYCOMMAND | MF_DISABLED | MF_GRAYED);
        menu->EnableMenuItem(ID_FOLDER_QUICK, MF_BYCOMMAND | MF_DISABLED | MF_GRAYED);
        menu->EnableMenuItem(ID_CONVERT_DATA, MF_BYCOMMAND | MF_DISABLED | MF_GRAYED);
        menu->EnableMenuItem(ID_OBJ_LIST, MF_BYCOMMAND | MF_DISABLED | MF_GRAYED);
    }

    return;
}


void  COARConvWinApp::updateStatusBar(CString oar_path, CString out_path)
{
    if (pMainFrame == NULL) return;

    bool no_offset_flg = false;
    CString prefix;
    if (appParam.outputFormat == JBXL_3D_FORMAT_DAE) {
        prefix = _T(" DAE | ");
        if (appParam.procJoints) prefix += _T("JOINTS | ");
        if (appParam.noOffset) {
            no_offset_flg = true;
            prefix += _T("NO_OFFSET | ");
        }
    }
    else if (appParam.outputFormat == JBXL_3D_FORMAT_OBJ) {
        prefix = _T(" OBJ | ");
        if (appParam.noOffset) {
            no_offset_flg = true;
            prefix += _T("NO_OFFSET | ");
        }
    }
    else if (appParam.outputFormat == JBXL_3D_FORMAT_GLTF) {
        prefix = _T(" GLTF | ");
        if (appParam.procJoints) prefix += _T("JOINTS | ");
        if (appParam.noOffset) {
            no_offset_flg = true;
            prefix += _T("NO_OFFSET | ");
        }
    }
    else if (appParam.outputFormat == JBXL_3D_FORMAT_GLB) {
        prefix = _T(" GLB | ");
        if (appParam.procJoints) prefix += _T("JOINTS | ");
        if (appParam.noOffset) {
            no_offset_flg = true;
            prefix += _T("NO_OFFSET | ");
        }
    }
    else if (appParam.outputFormat == JBXL_3D_FORMAT_FBX) {
        prefix = _T(" FBX | ");
        if (appParam.procJoints) prefix += _T("JOINTS | ");
        if (appParam.noOffset) {
            no_offset_flg = true;
            prefix += _T("NO_OFFSET | ");
        }
    }
    // STL は元々 OFFSETなし．
    else if (appParam.outputFormat == JBXL_3D_FORMAT_STL_A) prefix = _T(" STL | ");
    else if (appParam.outputFormat == JBXL_3D_FORMAT_STL_B) prefix = _T(" STL | ");
    else                                                    prefix = _T(" NONE | ");

    if (appParam.lindenTree) prefix += _T("LTREE | ");
    if (appParam.noAvatar) prefix += _T("NOAVATAR | ");

    if (appParam.outputEngine == JBXL_3D_ENGINE_UNITY)   prefix += _T("UNITY | ");
    else if (appParam.outputEngine == JBXL_3D_ENGINE_UE) prefix += _T("UE | ");

    //CString mesg = prefix + _T("OAR-Path: ") + oar_path + " | " + _T("OUT-Path: ") + out_path;
    CString mesg = prefix + _T("OUT: ") + out_path;
    pMainFrame->SetStausBarText(mesg);

    return;
}
