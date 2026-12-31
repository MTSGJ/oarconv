// OARConvWin.h : OARConvWin アプリケーションのメイン ヘッダー ファイル
//
#pragma once

#ifndef __AFXWIN_H__
#error このファイルを PCH に含める前に、'stdafx.h' を含めてください
#endif

#include  "resource.h"       // メイン シンボル
#include  "gz_tool.h"
#include  "ExClass.h"
#include  "MainFrm.h"

#include  "OARConvWin_config.h"

#include  "MFCLib.h"
#include  "ParameterSet.h"
#include  "MessageBoxDLG.h"
#include  "ProgressBarDLG.h"
#include  "ObjectsListDLG.h"
#include  "ProcessState.h"

#include  "OARTool.h"
#pragma comment(lib, "liboarconv.lib")


using namespace jbxl;
using namespace jbxwl;


// 保留した終了要求の通知（メインウィンドウ宛）．wParam は CProcessState::newCloseId() の番号
#define  WM_OARCONV_CLOSE    (WM_APP + 1)


//
class COARConvWinApp : public CWinApp, public CAppCallBack
{
public:
    COARConvWinApp();
    virtual ~COARConvWinApp();

    CMainFrame* pMainFrame;
    CLogWndFrame* pLogFrame;
    CLogWndDoc* pLogDoc;

    CMultiDocTemplate* pDocTemplLOG;
    CMultiDocTemplate* pDocTemplBREP;

    CMessageBoxDLG* aboutBox;
    CObjectsListDLG* objListBox;

    CParameterSet appParam;
    RECT          windowSize;

public:
    OARTool  oarTool;

    Buffer   homeFolder;
    Buffer   assetsFolder;
    Buffer   comDecomp;

    bool     hasData;
    bool     isConverting;

    CProcessState procState;    // 処理の実行状態と，処理中に受けた終了要求

public:
    // 処理中の再入と，メインウィンドウの破棄を防ぐ．begin/end は CProcessGuard を介して使用する．
    // 新しい処理の開始は isBusy() で判断する．処理中のほか，終了要求を受けてから閉じるまでの間も true になる．
    bool     isProcessing(void)     { return procState.isProcessing(); }
    bool     isCloseRequested(void) { return procState.isCloseRequested(); }
    bool     isBusy(void)           { return procState.isBusy(); }
    void     beginProcess(void);
    void     endProcess(void);

    // 終了処理．CCloseGuard を介して使用する．
    bool     isClosing(void)        { return procState.isClosing(); }
    bool     beginClose(void);
    bool     beginPostedClose(UINT id) { return procState.beginPostedClose(id); }
    void     endClose(bool closed);
    void     postPendingClose(void);

public:
    void     setOARName(LPCTSTR name) { appParam.oarName = name; }
    void     setBaseFolder(LPCTSTR fldr) { appParam.baseFolder = fldr; }
    void     setOARFolder(LPCTSTR fldr) { appParam.oarFolder = fldr; }
    void     setOutFolder(LPCTSTR fldr) { appParam.outFolder = fldr; }

    void     setupParameters(CString path, CString file, CString oarf);

    LPCTSTR  getOARName(void) { return (LPCTSTR)appParam.oarName; }
    LPCTSTR  getBaseFolder(void) { return (LPCTSTR)appParam.baseFolder; }
    LPCTSTR  getOARFolder(void) { return (LPCTSTR)appParam.oarFolder; }
    LPCTSTR  getOutFolder(void) { return (LPCTSTR)appParam.outFolder; }

    bool     fileOpen(CString);
    bool     fileOpenOAR(CString);
    bool     folderOpenOAR(CString);

    Buffer   extractOARfile(CString fname, int* filenum);

    //
    void     convertAllData(void);
    void     convertSelectedData(int* selectedObjs, int selectedNums);
    void     convertOneData(int index);

    int      _convertSelectedData(int* selectedObjs, int selectedNums);
    int      _convertAllData(void);
    int      _convertOneData(int index);

public:
    void    solidOpenBrep(BREP_SOLID* solid, LPCTSTR title, int num);
    //
    void    showOARInfoDLG(void);
    void    showOBJInfoDLG(char* objname);
    void    updateMenuBar(CMenu* menu = NULL);
    void    updateStatusBar(CString oar_path, CString out_path);

    //
    // オーバーライド
public:
    virtual BOOL InitInstance();
    virtual BOOL OnIdle(LONG lCount);
    virtual void FrameDestructor(CExTextFrame* frm);
    virtual void ViewDestructor(CExTextView* view);

    // 実装
    afx_msg void OnAppAbout();

    DECLARE_MESSAGE_MAP()
    afx_msg void OnFileOpen();
    afx_msg void OnFolderOpen();
    afx_msg void OnFileOpenQuick();
    afx_msg void OnFolderOpenQuick();
    afx_msg void OnSettingDialog();
    afx_msg void OnOutFormatDialog();
    afx_msg void OnLogWindow();
    afx_msg void OnConvertData();
    afx_msg void OnObjectsList();
};


extern COARConvWinApp theApp;
