// ProcessState.h : 時間のかかる処理（読み込み，変換，プレビューの作成）の実行状態と，終了要求の管理
//
#pragma once


/**
class CProcessState

時間のかかる処理の実行中かどうかと，その間に受けた終了要求を管理する．

処理中は DisPatcher() によってウィンドウメッセージが処理されるので，次の対策が必要になる．
- 処理への再入を防ぐ．コマンドの入口で isBusy() を確認する．
- 処理中にメインウィンドウを破棄しない．

終了要求の状態は次のように移る．CLOSE_NONE 以外の間は isBusy() が true になり，新しい処理を開始できない．
- CLOSE_NONE      : 終了要求は無い．
- CLOSE_REQUESTED : 処理中に WM_CLOSE を受けて保留した．処理が全て終わったら，終了の通知を送る必要がある．
- CLOSE_POSTED    : 終了の通知を送った．まだ処理されていない．
- CLOSE_EXECUTING : 通常の終了処理を実行している．
通常の終了処理を実行してもウィンドウが残った（終了が取り消された）場合は，CLOSE_NONE に戻る．

終了の通知には，WM_CLOSE ではなく専用のメッセージを使い，newCloseId() の番号を付ける．通知が処理される前に，
別の WM_CLOSE による終了処理が行われて取り消された場合，キューに残った古い通知は beginPostedClose() が無視する．

begin() と end() は CProcessGuard を，beginClose() 又は beginPostedClose() と endClose() は CCloseGuard を
介して使用する（早期 return や例外でも必ず対になる）．処理は入れ子にできる．
メインスレッドだけで使用すること．
*/
class CProcessState
{
public:
    enum CloseState { CLOSE_NONE, CLOSE_REQUESTED, CLOSE_POSTED, CLOSE_EXECUTING };

    CProcessState() : depth(0), closeState(CLOSE_NONE), closeId(0) {}

    /// 処理の実行中か
    bool  isProcessing(void)     const { return depth>0;}

    /// 終了要求を受けているか．終了処理が終わるまで true のまま
    bool  isCloseRequested(void) const { return closeState!=CLOSE_NONE;}

    /// 処理中か，終了待ち．新しい処理を開始してはならない
    bool  isBusy(void)           const { return isProcessing() || isCloseRequested();}

    /// 通常の終了処理の実行中か．新しいドキュメントやウィンドウを作ってはならない
    bool  isClosing(void)        const { return closeState==CLOSE_EXECUTING;}

    void  begin(void) { depth++;}
    void  end(void)   { if (depth>0) depth--;}

    /// 終了の通知を送る必要があるか．newCloseId() の番号を付けて送り，成功したら setClosePosted() を呼ぶ．
    /// 失敗したら要求は残るので，後でもう一度確認する．
    bool  needPostClose(void) const { return depth==0 && closeState==CLOSE_REQUESTED;}
    unsigned int  newCloseId(void) { return ++closeId;}
    void  setClosePosted(void) { if (needPostClose()) closeState = CLOSE_POSTED;}

    /// WM_CLOSE を受けた時に呼ぶ．true を返した場合だけ通常の終了処理を実行し，その後で endClose() を呼ぶ．
    /// 処理中なら要求を保留して false を返す．終了処理の中で再び呼ばれた場合も false を返す．何度呼んでもよい．
    bool  beginClose(void)
    {
        if (closeState==CLOSE_EXECUTING) return false;
        if (depth>0) {
            closeState = CLOSE_REQUESTED;
            return false;
        }
        closeState = CLOSE_EXECUTING;
        return true;
    }

    /// 終了の通知を受けた時に呼ぶ．最後に送った有効な通知の場合だけ beginClose() と同じ動作をする．古い通知は無視して false を返す．
    bool  beginPostedClose(unsigned int id)
    {
        if (closeState!=CLOSE_POSTED || id!=closeId) return false;
        return beginClose();
    }

    /// @param closed ウィンドウが破棄されたか．破棄されていなければ，終了は取り消されたものとして，操作できる状態に戻す．
    void  endClose(bool closed) { if (!closed && closeState==CLOSE_EXECUTING) closeState = CLOSE_NONE;}

private:
    int           depth;
    CloseState    closeState;
    unsigned int  closeId;      // 最後に発行した終了の通知の番号
};


/**
template class CProcessGuard

スコープの間，処理中とする．T は beginProcess() と endProcess() を持つクラス．NULL の場合は何もしない．
*/
template <class T> class CProcessGuard
{
public:
    explicit CProcessGuard(T* p) : obj(p) { if (obj!=NULL) obj->beginProcess();}
    ~CProcessGuard() { if (obj!=NULL) obj->endProcess();}

private:
    T*  obj;

    CProcessGuard(const CProcessGuard&);
    CProcessGuard& operator=(const CProcessGuard&);
};


/**
template class CCloseGuard

終了処理の間，終了処理中とする．canClose() が true の場合だけ，通常の終了処理を実行すること．
begun には T の beginClose() 又は beginPostedClose() の戻り値を渡す．true の場合は，必ず endClose(bool) を呼ぶ．
p が NULL の場合，endClose() は呼ばない．
ウィンドウのオブジェクトは終了処理の中で delete されるので，ハンドルだけを使用する．
*/
template <class T> class CCloseGuard
{
public:
    CCloseGuard(T* p, HWND h, bool begun) : obj(p), hwnd(h), ok(begun) {}
    ~CCloseGuard() { if (obj!=NULL && ok) obj->endClose(!::IsWindow(hwnd));}

    bool  canClose(void) const { return ok;}

private:
    T*    obj;
    HWND  hwnd;
    bool  ok;

    CCloseGuard(const CCloseGuard&);
    CCloseGuard& operator=(const CCloseGuard&);
};
