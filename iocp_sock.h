
// ToolsLib Project

/* ToolsLib library for RusRoute firewall and other projects of
 * Andrey A. Moiseenko / IE Moiseenko A.A. (Russia)
 * e-mail: support@maasoftware.ru, maa2002@mail.ru
 * web: http://maasoftware.ru, http://maasoftware.com, http://maasoft.ru, http://maasoft.org
 * Author's full name: Andrey Alekseevitch Moiseenko
 * (russian name: Моисеенко Андрей Алексеевич)
 */

// ToolsLib/iocp_sock.h

/* Copyright (C) 2002-2024 Andrey A. Moiseenko (support@maasoftware.ru)
 * All rights reserved.
 *
 * This library contains cross-platform classes for working with
 * sockets (TCP, UDP), IPv4 addresses, shapers, connections and
 * servers templates, perfect timers, htonq/ntohq functions for qword.
 * The library implementation written
 * by Andrey A. Moiseenko (support@maasoftware.ru).
 * This library and applications are
 * FREE FOR COMMERCIAL AND NON-COMMERCIAL USE
 * as long as the following conditions are aheared to.
 *
 * Copyright remains Andrey A. Moiseenko, and as such any Copyright notices in
 * the code are not to be removed.  If this code is used in a product,
 * Andrey A. Moiseenko should be given attribution as the author of the parts used.
 * This can be in the form of a textual message at program startup or
 * in documentation (online or textual) provided with the package.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. All advertising materials mentioning features or use of this software
 *    must display the following acknowledgement:
 *    This product includes software developed by Andrey A. Moiseenko (support@maasoftware.ru)
 *
 * THIS SOFTWARE IS PROVIDED BY ANDREY A. MOISEENKO ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 *
 * The licence and distribution terms for any publically available version or
 * derivative of this code cannot be changed.  i.e. this code cannot simply be
 * copied and put under another distribution licence
 * [including the GNU Public Licence.]
 */

struct IOContext;
class CMaaIOCPTcpSocket;
class CMaaIOCPUdpSocket;
class CMaaIOCPSocketTimer;
struct CMaaIOCPSession;

enum OpType
{
    OP_ACCEPT,
    OP_CONNECT,
    OP_READ,
    OP_WRITE,
    OP_RECVFROM,
    OP_SENDTO
};
// Динамический контекст операции
static inline constexpr int BUF_SIZE = 128 * 1024;// 4096;
struct IOContextBufferBase
{
    virtual void ReturnToPool() noexcept = 0;
};

struct IOContextBase0 : public CMaaDLink
{
    WSAOVERLAPPED overlapped;
    OpType opType;
};

struct IOContextBase : public IOContextBase0
{
    DWORD flags;
    WSABUF wsaBuf;
    CMaaIOCPSocket* pSock;
    CMaaIOCPSession* m_pSession;
};

// TCP
struct IOContext : public IOContextBase
{
    CMaaIOCPTcpSocket* m_pSock;
    IOContextBufferBase* m_pBuf;
    //WSABUF wsaBuf;
    //DWORD flags;
    DWORD bytesSent;
    //char data[BUF_SIZE];
    IOContext() noexcept
    {
        //memset(this, 0, (char*)data - (char*)this);
        memset(this, 0, sizeof(IOContext));
    }
    IOContext* Reuse() noexcept
    {
        memset(&overlapped, 0, sizeof(WSAOVERLAPPED));
        return this;
    }
};

// UDP
static constexpr int MAX_UDP_BUFFER_SIZE = 65535 - 20 - 8; // = 65507; // Максимальный размер UDP-пакета
struct IOContextUdp : public IOContextBase
{
    //CMaaIOCPUdpSocket* m_pSock;

    sockaddr_storage remoteAddr;
    int remoteAddrLen;// = sizeof(sockaddr_storage);
    sockaddr_storage forwardAddr;       // Адрес назначения для пересылки
    int forwardAddrLen;
    SOCKET sourceSocket;// = INVALID_SOCKET; // Сокет, на котором произошла операция
    SOCKET targetSocket;// = INVALID_SOCKET; // Сокет, куда нужно переслать данные

    char data[MAX_UDP_BUFFER_SIZE];

    IOContextUdp() noexcept
    {
        memset(this, 0, (char*)data - (char*)this);
        remoteAddrLen = sizeof(sockaddr_storage);
        targetSocket = sourceSocket = INVALID_SOCKET;
        wsaBuf.buf = data;
        wsaBuf.len = sizeof(data);
    }
    /*
    IOContextUdp* Reuse() noexcept
    {
        memset(&overlapped, 0, sizeof(WSAOVERLAPPED));
        return this;
    }
    */
};

struct CMaaIOCPSession : public CMaaDLink
{
    std::atomic<int> refCount;
    CMaaAtomicFastMutex2W lock;
    DWORD m_Time;
    //CMaaUnivHash<IOContext*, CMaaIOCPSocket*> m_hCtx;
    CMaaDList<IOContextBase> m_CtxList;
    CMaaIOCPSession() noexcept
    {
        refCount = 0;
        m_Time = 0;
        //++gIOCPSessCount;
    }
    //virtual bool OnDeleteSocket(CMaaIOCPTcpSocket* x) noexcept { return false; }
    ~CMaaIOCPSession();
    // 1 - ok, 0 - err, -1 - the other read is active
    int PostRead(CMaaIOCPTcpSocket* src) noexcept;
    bool Release() noexcept;
    bool Release_PutLocked() noexcept;
    bool IsDeleted() const noexcept
    {
        return m_Time;
    }
    int AddCtx(IOContext* ctx, CMaaIOCPSocket* pSock) noexcept
    {
        //return m_hCtx.Add(ctx, pSock);
        if (!ctx->Next)
        {
            ctx->pSock = pSock;
            m_CtxList.AddAtBack(ctx);
            return 0;
        }
        return 1;
    }
    int AddOverCtx(IOContext* ctx, CMaaIOCPSocket* pSock) noexcept
    {
        //return m_hCtx.AddOver(ctx, pSock);
        ctx->pSock = pSock;
        if (!ctx->Next)
        {
            m_CtxList.AddAtBack(ctx);
        }
        return 0;
    }
    /*int FindCtx(IOContext* ctx, CMaaIOCPSocket* pSock) const noexcept
    {
        CMaaIOCPSocket* p = nullptr;
        return !m_hCtx.Find(ctx, &p) && p == ctx->m_pSock ? 0 : 1;
    }*/
    CMaaIOCPSocket* FindCtxSock(IOContext* ctx) const noexcept
    {
        //return m_hCtx[ctx, nullptr];
        return ctx && ctx->Next ? ctx->pSock : nullptr;
    }
    /*
    int FindCtx(IOContext* ctx) const noexcept
    {
        return m_hCtx.Find(ctx);
    }
    */
    void RemoveRCtx(IOContextBase* ctx) noexcept;
    void RemoveWCtx(IOContextBase* ctx) noexcept;
    //int RemoveCtx(IOContext* ctx) noexcept;
    
    //int RemoveCtxBySock(CMaaIOCPSocket* pSock) noexcept;
    void NullCtxBySock(CMaaIOCPSocket* pSock) noexcept;

    ADD_ALLOCATOR(CMaaIOCPSession)
};

struct IOContextBuffer : public IOContextBufferBase
{
    int m_RLen;
    char data[BUF_SIZE];
    IOContextBuffer() noexcept
    {
        m_RLen = 0;
    }
    void ReturnToPool() noexcept override;
};
extern CMaaNetBuffer<IOContextBuffer> gIOBufferPool;

class CMaaIOCP : public CMaaEnum
{
public:
    // Контекст для пула асинхронных AcceptEx
    static inline constexpr int ACCEPT_BUF_SIZE = ((sizeof(SOCKADDR_IN6) + 16) * 2);
    struct AcceptContext : public IOContextBase0
    {
        //WSAOVERLAPPED overlapped;
        //OpType opType;
        CMaaIOCPTcpSocket* listenSock;
        CMaaIOCPTcpSocket* acceptSock;
        //SOCKET listenSock;
        //SOCKET acceptSock;
        char buffer[ACCEPT_BUF_SIZE];
    };
    static BOOL PostNewAccept(AcceptContext& a) noexcept;
    static IOContext* AllocateIOContext() noexcept;
    static void FreeIOContext(IOContext* ctx) noexcept;

    enum
    {
        e_fds_current_time = -1,
        e_fds_created_time = 0,
        e_fds_connected_at_time,
        e_fds_last_receive_time,
        e_fds_last_sent_time,
        e_fds_max_time
        //e_fds_user_time,
        //e_fds_max_time = e_fds_user_time + 7
    };
    _qword m_AbsTimeCreated;
    _qword m_hrTime[e_fds_max_time]; // e_fds_start_time, e_fds_last_receive_time, e_fds_last_sent_time and user time values (hrt)

    _qword UpdateHrTime(int index) noexcept;
    _qword SetHrTime(int index, _qword t) noexcept;
    _qword GetHrTime_(int index) noexcept;
    _qword GetHrTime(int index, int RelatedTo = e_fds_connected_at_time, bool bAbsoluteTime = false, int factor = 1000000) noexcept;
};

#ifdef TOOLSLIB_IOCP
class CMaaIOCPSockThread : public CMaaIOCP, public CMaaThread
{
public:
    HANDLE m_hIOCP = INVALID_HANDLE_VALUE;
    CMaaLiteMutex m_TimerMutex;

    CMaaTime m_Time;
    _qword GetTime() noexcept;

    struct SCmd : public CMaaDLink
    {
        int Cmd;
        CMaaIOCPSockThread* m_Par1;
        void* m_Par2;
        SCmd(int Command, CMaaIOCPSockThread* Par1 = nullptr, void* Par2 = nullptr)  noexcept
        {
            Cmd = Command;
            m_Par1 = Par1;
            m_Par2 = Par2;
        }
        ADD_ALLOCATOR(SCmd)
    };
    void Put(CMaaIOCPSession* p) noexcept
    {
        p->m_Time = GetTickCount();
        p->m_Time = p->m_Time ? p->m_Time : 1;
        m_TimerMutex.lock();
        m_OldSessions.AddAtBack(p);
        m_TimerMutex.unlock();
    }
    void Put_locked(CMaaIOCPSession* p) noexcept
    {
        p->m_Time = GetTickCount();
        p->m_Time = p->m_Time ? p->m_Time : 1;
        m_OldSessions.AddAtBack(p);
    }
protected:
    CMaaHeap<_qword, CMaaIOCPSocketTimer*> m_TimerHeap;
    CMaaDListAD<CMaaIOCPSession> m_OldSessions;

    CMaaDList<SCmd> m_List;
    CMaaDList<CMaaIOCPSockThread> m_ChildThreads;
    std::atomic<int> m_Refs;
    bool m_bExiting;
    CMaaLiteMutex m_Mutex;
    void CleanupOldSessions() noexcept
    {
        m_TimerMutex.lock();
        while (1)
        {
            CMaaIOCPSession* p = m_OldSessions.LookAtFront();
            if (p && (_sdword)(GetTickCount() - p->m_Time) > 2000)
            {
                delete m_OldSessions.GetFromFront();
                //__utf8_printf("сессия %p окончательно удалена, refs=%d\n", p, (int)CMaaIOCPSession::GetAllocator().GetRef());
            }
            else
            {
                break;
            }
        }
        m_TimerMutex.unlock();
    }
public:
    WSAEVENT m_hWakeup;
    std::atomic<unsigned char> m_WakeUpFlags;
public:
    CMaaIOCPSockThread* m_pParent;
    //CMaaFdSockets* m_pFdSockets;
    //void RemoveWakeUpPair() noexcept;

    int Id;
    
    //bool m_b_exit_flg = true; // main thr pre-exit flag

    CMaaIOCPSockThread(CMaaIOCPSockThread* pParent);
    /*virtual*/ ~CMaaIOCPSockThread();

    bool HeapLook(_qword* k = nullptr, CMaaIOCPSocketTimer** d = nullptr) const noexcept
    {
        return m_TimerHeap.Look(k, d);
    }
    CMaaHeap<_qword, CMaaIOCPSocketTimer*>::Handle HeapAdd(_qword nxt, CMaaIOCPSocketTimer* t) noexcept
    {
        return m_TimerHeap.Add(nxt, t);
    }
    void SetKeyByHandle(CMaaHeap<_qword, CMaaIOCPSocketTimer*>::Handle h, _qword nxt) noexcept
    {
        m_TimerHeap.SetKeyByHandle(h, nxt);
    }
    bool HeapDel(CMaaHeap<_qword, CMaaIOCPSocketTimer*>::Handle h) noexcept
    {
        return m_TimerHeap.Del(h);
    }
    bool HeapDel() noexcept
    {
        return m_TimerHeap.Del();
    }

    /*
    void AddToList(CMaaSocketTimer* p) noexcept
    {
        m_Timers.AddAtBack(p);
    }
    void ReleaseFromList(CMaaSocketTimer* p) noexcept
    {
        m_Timers.Release(p);
    }
    */
    void PreTimer() noexcept;
    int GetWaitForTime(int us) noexcept;

    int AddRef() noexcept;
    int DelRef() noexcept;
    virtual CMaaIOCPSockThread* CreateNewThread();
    void AddCommand(int Cmd, CMaaIOCPSockThread* Par1 = nullptr, void* Par2 = nullptr);
    void AddCommand(SCmd* c) noexcept;
    //virtual void OnCommand(SCmd * /*c*/) {}
    virtual void OnExitCommand(SCmd* c) noexcept;
    unsigned Run();
    virtual void Process();
    virtual bool Process1();
    virtual bool WorkProcess();
    void WakeUp(unsigned char flags = 0) noexcept;
    void WakeUpChildThreads() noexcept;
    void SetExitChildThreads() noexcept;

    ADD_ALLOCATOR(CMaaIOCPSockThread)
};
//---------------------------------------------------------------------------
extern CMaaIOCPSockThread* gpIOCPSockThread;
//---------------------------------------------------------------------------
class CMaaIOCPSocketTimer : public CMaaDLink
{
    _qword m_PeriodUs;
    //CMaaFdSockets* m_pFdSockets = nullptr;
    _qword m_Next = 0;
    CMaaHeap<_qword, CMaaIOCPSocketTimer*>::Handle m_Handle = nullptr;
public:
    void ResetHandle() noexcept
    {
        m_Handle = nullptr;
    }
    _qword GetNext() const noexcept { return m_Next; }

private:
    bool m_bActive = false, m_Padding[7];
public:

    CMaaIOCPSocketTimer(int PeriodUs = 0) noexcept;
    virtual ~CMaaIOCPSocketTimer();
    void Attach(/*CMaaFdSockets* pFdSockets*/) noexcept;
    bool Start2(_qword PeriodUs, int iWakeUp) noexcept;
    bool Start1(_qword PeriodUs = 0) noexcept
    {
        return Start2(PeriodUs, 0);
    }
    bool StartExt(_qword PeriodUs = 0) noexcept
    {
        return Start2(PeriodUs, 1);
    }
    bool Start_(_qword PeriodUs = 0) noexcept // if doubt
    {
        return Start2(PeriodUs, 1);
    }
    /*
    bool Start(_qword PeriodUs = 0, bool bWakeUp = true) noexcept
    {
        return Start(PeriodUs, bWakeUp ? 1 : 0);
    }
    bool WeakStart(_qword PeriodUs = 0, bool bWakeUp = true) noexcept // не синхронный мягкий старт: если таймер не запущен или период другой, запустить его
    {
        if (GetPeriod() != PeriodUs || !IsStarted())
        {
            return Start(PeriodUs, bWakeUp ? 1 : 0);
        }
        return true;
    }
    */
    bool WeakStart2(_qword PeriodUs = 0, bool bWakeUp = false) noexcept // не синхронный мягкий старт: если таймер не запущен или период другой, запустить его
    {
        if (GetPeriod() != PeriodUs || !IsStarted())
        {
            return Start2(PeriodUs, bWakeUp ? 1 : 0);
        }
        return true;
    }
    bool WeakStart1(_qword PeriodUs = 0) noexcept // не синхронный мягкий старт: если таймер не запущен или период другой, запустить его
    {
        if (GetPeriod() != PeriodUs || !IsStarted())
        {
            return Start2(PeriodUs, 0);
        }
        return true;
    }
    bool WeakStart_(_qword PeriodUs = 0) noexcept // не синхронный мягкий старт: если таймер не запущен или период другой, запустить его
    {
        if (GetPeriod() != PeriodUs || !IsStarted())
        {
            return Start2(PeriodUs, 1);
        }
        return true;
    }
    bool WeakStartExt(_qword PeriodUs = 0) noexcept // не синхронный мягкий старт: если таймер не запущен или период другой, запустить его
    {
        if (GetPeriod() != PeriodUs || !IsStarted())
        {
            return Start2(PeriodUs, 1);
        }
        return true;
    }
    /*
    void ReStart() noexcept
    {
        Start(m_PeriodUs);
    }
    */
    void ReStart0() noexcept
    {
        Start2(m_PeriodUs, 0);
    }
    void ReStart1() noexcept
    {
        Start2(m_PeriodUs, 0);
    }
    void ReStart_() noexcept // if doubt
    {
        Start2(m_PeriodUs, 1);
    }
    void Stop() noexcept;
    void Detach() noexcept;

    void PreTimer(_qword t);
    int GetWaitForTime0(int us, _qword t) const noexcept;
    int GetWaitForTime(int us, _qword t) const noexcept;
    virtual void OnTimer() = 0;

    _qword GetPeriod() const noexcept;// {return m_PeriodUs;}
    bool IsStarted() const noexcept;// {return m_bActive;}
    virtual CMaaIOCPSession* GetSession() const noexcept { return nullptr; }
};
//---------------------------------------------------------------------------
template<class S> class CMaaIOCPSockTimerT : public CMaaIOCPSocketTimer
{
    S* pS;
    int f;
public:
    CMaaIOCPSockTimerT(S* s, int Func = 1) noexcept
    {
        pS = s;
        f = Func;
    }
    ~CMaaIOCPSockTimerT()
    {
    }
    void OnTimer() override
    {
        pS->OnTimer(f);
    }
    int Id() const noexcept
    {
        return f;
    }
    CMaaIOCPSession* GetSession() const noexcept override { return pS->m_pSession; }

    //ADD_ALLOCATOR(CMaaIOCPSockTimerT<S>)
};
//---------------------------------------------------------------------------
class CMaaIOCPSocket : public CMaaIOCP
{
public:
    union sin46
    {
        struct sockaddr_in m_sin;
        struct sockaddr_in6 m_sin6;
    };
    SOCKET m_Socket;// = INVALID_SOCKET;
    int m_domain;// = -1; // AF_INET / AF_INET6
    //bool      m_bIsClosing;
    DWORD m_dwCloseError = (DWORD)-1;

    IOContext* m_rb2 = nullptr, * m_wb2 = nullptr;
    int m_PendingRecv = 0, m_PendingSend = 0;

#ifdef _WIN32
    //int m_Err = 0;
    //long m_wsa_ev = 0;
#endif

    //CMaaDLink_pItem<CMaaIOCPSocket> m_ListItem;
    CMaaIOCPSession* m_pSession;
    int m_bytesTransferred = 0;
    bool m_bSend = false;

    CMaaIOCPSocket(CMaaIOCPSession* pSession, int af, int type, int protocol);
    ~CMaaIOCPSocket();

    SOCKET GetSocket() const noexcept;
    SOCKET GetSocket2() const noexcept;
    void   SetSocket(SOCKET s, int domain = -1) noexcept /*~~~*/;
    void SwapSockets(SOCKET& s, int& domain) noexcept;

    virtual int Notify_Read();
    virtual int Notify_Write();
    virtual int Notify_Error();
    virtual void Notify_Act() noexcept;
    virtual int Notify_Accepted(_IP IpFrom, _Port Port);
    virtual int Notify_Connected(_IP Ip, _Port Port, const char* DnsName);
    //#ifdef TOOLSLIB_USE_IPV6
    virtual int Notify_Accepted6(_byte* Ip6From, _Port Port);
    virtual int Notify_Connected6(_byte* Ip6, _Port Port, const char* DnsName);
    //#endif
    virtual int Notify_SendComplete(int bytesTransferred) { m_bytesTransferred += bytesTransferred; m_bSend = false; return Notify_Write(); }
    virtual int Notify_RecvFromComplete(char* data, int len, _IP IpFrom, _Port PortFrom) { return 0; }
    virtual int Notify_RecvFromComplete6(char* data, int len, const _IP6 &IpFrom, _Port PortFrom) { return 0; }
    virtual int Notify_SendToComplete() { return 0; }
    virtual int Notify_SendToComplete6() { return 0; }
    virtual int Notify_PreDeletingByException(bool /*bGraceful*/) noexcept { return 0; }
    virtual int Notify_PreClosingByException(const char* /*msg*/) noexcept { return 0; }
    virtual CMaaString GetConnectionName() noexcept;

    void Error(const char* msg);
    static void StaticError(const char* msg);
    int CloseByException(const char* msg = nullptr);
    int Close();
    static void Delete(CMaaIOCPSocket *p) noexcept;
    void Delete() noexcept;
    int ResetByException(const char* msg = nullptr);

    //void AddFdSocket();
    //void RemoveFdSocket(bool bFromDestructor = false) noexcept;
    //void MoveToFront() noexcept;
    //void MoveToTail() noexcept;

    static const char* GetLocalHostName() noexcept;
    static _IP GetLocalHostIp();
    _IP GetHostByName(const char* DnsName, _Port* Port = nullptr, _IP* pAllIPs = nullptr, int* pAllIPsCount = nullptr);
    char* GetHostByAddr(_IP Ip, char* DnsName);
#ifdef TOOLSLIB_USE_IPV6
    static _byte* GetLocalHostIp6(_byte* RetIp);
    _byte* GetHostByName6(_byte* RetIp, const char* DnsName, _Port* Port = nullptr, _byte** pAllIPs = nullptr, int* pAllIPsCount = nullptr);
    char* GetHostByAddr6(_byte* Ip6, char* DnsName);
#endif
    void SetNonBlockingMode();
    int GetDomainSock() const noexcept;
};
//---------------------------------------------------------------------------
//
//  TCP sockets & services
//
//---------------------------------------------------------------------------
class CMaaIOCPTcpSocket : public CMaaIOCPSocket
{
    /*
    class CCloseTimer : public CMaaSocketTimer
    {
    public:
        CMaaTcpSocket* m_pSocket;

        CCloseTimer(int PeriodUs = 2000); // 2 ms repeatedly calling Notify_Read() after FD_CLOSE received on Windows
        ~CCloseTimer();
        void OnTimer() override;
        void OnClose(CMaaTcpSocket* pSocket, bool bShortPeriod);
    };
    */
    _qword m_BytesSend, m_BytesRecv;
    _qword m_BytesSend0, m_BytesRecv0;
    int m_SendSpeed, m_RecvSpeed;
public:
#ifdef _WIN32
    //DWORD m_dwLastSendErr = 0;
#endif
    //CCloseTimer m_CloseTimer;
    sin46 m_s; // m_sin, m_sin6
    IOContextBase0 m_io_connect;
    //WSAOVERLAPPED m_connectOverlapped;
    //OpType m_Connect_opType;
    AcceptContext* m_pAcceptContext = nullptr;
    std::atomic<int> m_AcceptingCount = 0;

    CMaaIOCPTcpSocket(CMaaIOCPSession* pSession, int domain = AF_INET);
    ~CMaaIOCPTcpSocket();
    bool SetSockOpts() noexcept;
    int SendData(const void* Buffer, int Size, IOContextBufferBase* wb);
    int RecvData(void* Buffer, int Size);
    virtual CMaaIOCPTcpSocket* CreateAcceptSocket() noexcept { try { return TL_NEW CMaaIOCPTcpSocket(nullptr, m_domain); } catch (...) {} return nullptr; }
    virtual CMaaIOCPTcpSocket* CreateAcceptSocket(CMaaIOCPSession* pSession, CMaaIOCPTcpSocket* x) noexcept
    {
        try
        {
            CMaaIOCPTcpSocket* p = TL_NEW CMaaIOCPTcpSocket(pSession, x->m_domain);
            p->SwapSockets(x->m_Socket, x->m_domain);
            delete x;
            return p;
        }
        catch (...)
        {
        }
        delete x;
        return nullptr;
    }
    virtual CMaaIOCPTcpSocket* CreateConnectSocket(CMaaIOCPSession* pSession, CMaaIOCPTcpSocket*x) { return TL_NEW CMaaIOCPTcpSocket(pSession, m_domain); }
    int Connect(_IP Ip, _Port Port);
    int Connect(const char* DnsName, _Port Port = (_Port)-1); // DnsName can be as "www.ru:80"
    int Connect(const CMaaString& DnsName, _Port Port = (_Port)-1); // DnsName can be as "www.ru:80"
#ifdef TOOLSLIB_USE_IPV6
    int Connect6(const _byte* Ip6, _Port Port);
    int Connect6(const char* DnsName, _Port Port = (_Port)-1); // DnsName can be as "www.ru:80"
    int Connect6(const CMaaString& DnsName, _Port Port = (_Port)-1); // DnsName can be as "www.ru:80"
#endif
    int Detect64(const CMaaString& DnsName_Port, CMaaString* pDnsName_Port = nullptr) noexcept;
    int Detect46(const CMaaString& DnsName_Port, CMaaString* pDnsName_Port = nullptr) noexcept;
    int AsyncConnect(_IP Ip, _Port Port);
    int AsyncConnect(const char* DnsName, _Port Port = (_Port)-1); // DnsName can be as "www.ru:80"
    int AsyncConnect(const CMaaString& DnsName, _Port Port = (_Port)-1); // DnsName can be as "www.ru:80"
#ifdef TOOLSLIB_USE_IPV6
    int AsyncConnect6(const _byte* Ip6, _Port Port);
    int AsyncConnect6(const char* DnsName, _Port Port = (_Port)-1); // DnsName can be as "www.ru:80"
    int AsyncConnect6(const CMaaString& DnsName, _Port Port = (_Port)-1); // DnsName can be as "www.ru:80"
#endif
    int Bind(_Port Port, _IP Ip = 0, bool bReuse = false);              // 0 - ok
    int Bind(const CMaaString& strIpPort, bool bReuse = false);              // 0 - ok
#ifdef TOOLSLIB_USE_IPV6
    int Bind6(_Port Port, const _byte* Ip6 = nullptr, bool bReuse = false);              // 0 - ok
    int Bind6(const CMaaString& strIpPort, bool bReuse = false);              // 0 - ok
#endif
    int Listen(int PendingAccepts = 32, int QueenDepth = SOMAXCONN);      // 0 - ok
    virtual void Accept(CMaaIOCPTcpSocket* x) noexcept;
    //SOCKET Accept(_IP* IpFrom = nullptr, _Port* Port = nullptr);
#ifdef TOOLSLIB_USE_IPV6
    //SOCKET Accept6(_byte* Ip6From = nullptr, _Port* Port = nullptr);
#endif
    int GetBindedPort();                  // returns binded port number
    bool GetConnInfo(_IP* pLocalIp, _Port* pLocalPort, _IP* pRemoteIp, _Port* pRemotePort, bool bThrow = true);
#ifdef TOOLSLIB_USE_IPV6
    bool GetConnInfo6(_byte* pLocalIp, _Port* pLocalPort, _byte* pRemoteIp, _Port* pRemotePort, bool bThrow = true);
#endif
    int Notify_Accepted(_IP IpFrom, _Port Port) override;
    //int Notify_Connected(_IP Ip, _Port Port, const char* DnsName);
    int Notify_Accepted6(_byte* Ip6From, _Port Port) override;
    //int Notify_Connected6(_byte* Ip6, _Port Port, const char* DnsName);
    /*
    bool IsClosed(int LastReceivedLen) const noexcept;
    int RealRcvSndLen(int LastReceivedLen, bool* pbIsClosed = nullptr) const noexcept
    {
        if (pbIsClosed)
        {
            *pbIsClosed = IsClosed(LastReceivedLen);
        }
        return LastReceivedLen >= 0 ? LastReceivedLen : -1 - LastReceivedLen;
    }
    */
    virtual void InitCounters(bool bConnected = true) noexcept;
    virtual void Timer1sSpeed() noexcept;
    void GetStatistics(_qword* pSentBytes, _qword* pRecvBytes, int* pSendSpeed, int* pRecvSpeed, bool bShapersSpeed =
#ifdef __SHAPERS
        true
#else
        false
#endif
    ) const noexcept;
    bool DisableNagleAlgoritm(bool bDisable = true, SOCKET s = INVALID_SOCKET) const noexcept;
    _qword GetDataSentSize() const noexcept { return m_BytesSend; }
    _qword GetReceivedDataSize() const noexcept { return m_BytesRecv; }

    //ADD_ALLOCATOR(CMaaIOCPTcpSocket)
};
//---------------------------------------------------------------------------
class CMaaIOCPUdpSocket : public CMaaIOCPSocket
{
protected:
    sin46 m_s; // m_sin, m_sin6
    sin46 m_t; // m_tmp, m_tmp6
public:
    CMaaIOCPUdpSocket(CMaaIOCPSession* pSession, int domain = AF_INET);
    ~CMaaIOCPUdpSocket();
    void PostSend(const void* data, int len, _IP Ip, _Port Port);
    void PostSend6(const void* data, int len, const _IP6 &Ip, _Port Port);

#if 0
    void Send(const void* pBuffer, int BufferSize, _IP Ip, _Port Port);

    // returns size of received datagram
    int Recv(void* pBuffer, int BufferSize);

    int Recv(void* pBuffer, int BufferSize, _IP* pIp/*returns Ip of source*/, _Port* pPort = nullptr /*returns port of source*/);

    // returns source IP address of the last received datagram
    _IP GetSourceIp() const noexcept;

    // returns source port of the last received datagram
    _Port GetSourcePort() const noexcept;

    // returns binded port
    _Port GetBindedPort() const noexcept;

#ifdef TOOLSLIB_USE_IPV6
    void Send6(const void* pBuffer, int BufferSize, const _byte* Ip6, _Port Port);

    // returns size of received datagram
    int Recv6(void* pBuffer, int BufferSize);

    int Recv6(void* pBuffer, int BufferSize, _byte* pIp/*returns Ip of source*/, _Port* pPort = nullptr /*returns port of source*/);

    // returns source IP address of the last received datagram
    void GetSourceIp6(_byte* pIp6) const noexcept;

    // returns source port of the last received datagram
    _Port GetSourcePort6() const noexcept;

    // returns binded port
    _Port GetBindedPort6() const noexcept;
#endif
#endif
};
//---------------------------------------------------------------------------
#if 0
class CMaaIOCPUdpClient : public CMaaIOCPUdpSocket
{
    _Port  m_Port;
    _IP    m_Ip;

public:
    CMaaIOCPUdpClient(CMaaIOCPSession* pSession);
    CMaaIOCPUdpClient(CMaaIOCPSession* pSession, _Port Port, _IP Ip = 0);
    CMaaIOCPUdpClient(CMaaIOCPSession* pSession, _Port Port, const char* DnsName);

    void Send(const void* pBuffer, int BufferSize, _IP Ip);
    void Send(const void* pBuffer, int BufferSize);
};
//---------------------------------------------------------------------------
class CMaaIOCPUdpBroadcast : public CMaaIOCPUdpClient
{
public:
    CMaaIOCPUdpBroadcast(CMaaIOCPSession* pSession, _Port Port = 0);

    void Send(const void* pBuffer, int BufferSize);
    void Send(const void* pBuffer, int BufferSize, _Port Port);
};
#endif
//---------------------------------------------------------------------------
class CMaaIOCPUdpServer : public CMaaIOCPUdpSocket
{
public:
    CMaaIOCPUdpServer(CMaaIOCPSession* pSession, _Port Port, _IP BindIp = 0 /*INADDR_ANY*/, bool bReuse = false);
    CMaaIOCPUdpServer(CMaaIOCPSession* pSession, _Port Port, const _IP6 &BindIp, bool bReuse = false);

    void PostRecv();

    /*
    int Notify_RecvFromComplete(char* data, int len, _IP IpFrom, _Port PortFrom) override { return 0; }
    int Notify_RecvFromComplete6(char* data, int len, const _IP6& IpFrom, _Port PortFrom) override { return 0; }
    int Notify_SendToComplete() override { return 0; }
    int Notify_SendToComplete6() override { return 0; }
    */

    // For UDP multicast receiving
    void AddMembership(_IP MulticastAddr /*= CMaaIpAddress(224,0,0,0)*/, _IP InterfaceIpOrIndex = 0);
    void DropMembership(_IP MulticastAddr /*= CMaaIpAddress(224,0,0,0)*/, _IP InterfaceIpOrIndex = 0);
    void JoinGroup6(_IP6 MulticastAddr, unsigned int InterfaceIndex = 0);
    void LeaveGroup6(_IP6 MulticastAddr, unsigned int InterfaceIndex = 0);

    // For UDP multicast sending
    void SetIpMulticastIfaceAndTTL(_IP IfaceIpOrIfIndex = 0, int ttl = 64); // use Sent//sendto internally// to send to multicast IP and port later
    void SetIpMulticastIfaceAndHop6(unsigned int InterfaceIndex, int ttl = 1); // use Sent//sendto internally// to send to multicast IP and port later
};
//---------------------------------------------------------------------------
class CMaaUnivIOCPServer : public CMaaIOCPTcpSocket
{
    virtual CMaaIOCPTcpSocket* CreateNewConnection(CMaaIOCPSession* pSession, CMaaIOCPTcpSocket* x) noexcept
    {
        return CreateAcceptSocket(pSession, x);
    }
    //int Notify_Read() override;
    //int Notify_Write() override;
    int Notify_Error() override;

    CMaaString m_ServerName;
    CMaaString GetConnectionName() noexcept override;
    //CMaaIOCPTcpSocket* CreateAcceptSocket() noexcept override { try { return TL_NEW CMaaIOCPTcpSocket2(nullptr, m_domain); } catch (...) {} return nullptr; }
    //CMaaIOCPTcpSocket* CreateAcceptSocket(CMaaIOCPSession* pSession, CMaaIOCPTcpSocket* x) noexcept override;
    void Accept(CMaaIOCPTcpSocket* x) noexcept override;

protected:
    _Port m_Port;
public:
    CMaaUnivIOCPServer(CMaaIOCPSession* pSession, int Port, const char* ServerName = nullptr);
    CMaaUnivIOCPServer(CMaaIOCPSession* pSession, int Port, int domain, const char* ServerName = nullptr);
    //CMaaUnivIOCPServer(CMaaIOCPSession* pSession, CMaaString strIpPort, const char* ServerName = nullptr);
    CMaaUnivIOCPServer(CMaaIOCPSession* pSession, int Port, const CMaaString& ServerName);
    CMaaUnivIOCPServer(CMaaIOCPSession* pSession, int Port, int domain, const CMaaString& ServerName);
    //CMaaUnivIOCPServer(CMaaIOCPSession* pSession, CMaaString strIpPort, const CMaaString& ServerName);
    ~CMaaUnivIOCPServer();
};
//---------------------------------------------------------------------------
#endif
