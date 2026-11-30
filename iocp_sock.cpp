
// ToolsLib Project

/* ToolsLib library for RusRoute firewall and other projects of
 * Andrey A. Moiseenko / IE Moiseenko A.A. (Russia)
 * e-mail: support@maasoftware.ru, maa2002@mail.ru
 * web: http://maasoftware.ru, http://maasoftware.com, http://maasoft.ru, http://maasoft.org
 * Author's full name: Andrey Alekseevitch Moiseenko
 * (russian name: Моисеенко Андрей Алексеевич)
 */

// ToolsLib/iocp_sock.cpp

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

//#include "stdafx.h"
#include "perm.h"
#ifdef _WIN32
#ifndef ___ToolsLibQT___
#include "ToolsLib\temp.h"
#else
#include "temp.h"
#endif

#else
#include "temp.h"
#endif

#ifdef TOOLSLIB_IOCP
#define TOOLSLIB_IOCP_TEST

#define IOCP_WARN(x) //

//---------------------------------------------------------------------------
static std::atomic<int> gIOCPTcpSockCount = 0/*, gIOCPSessCount = 0*/, gErr1 = 0, gErr2 = 0;
//---------------------------------------------------------------------------

static int DebugLevel = 0;

//#define IfDebug(x) if ( x <= DebugLevel )
#define IfDebug(x) if ( false )

#define LOG1(x) //m_C == 1 && log1(x)
#define LOG1_(x) //m_pFdSockets->m_C == 1 && m_pFdSockets->log1(x)
#define DP(x) //x
#define DP1(x) x
#define DP2(x) //x

// Глобальные указатели на расширения Winsock (загружаются динамически)
LPFN_ACCEPTEX gfnAcceptEx = nullptr;
LPFN_CONNECTEX gfnConnectEx = nullptr;

//DEF_ALLOCATOR(CMaaIOCP::CMaaIOCPSession)
DEF_ALLOCATOR(CMaaIOCPSession)
//DEF_ALLOCATOR(CMaaIOCPTcpSocket)
DEF_ALLOCATOR_CMaaHeap(_qword, CMaaIOCPSocketTimer*)

// Вспомогательная функция для загрузки расширений API
bool LoadWinsockExtensions()//SOCKET sock)
{
    SOCKET sock = WSASocket(AF_INET, SOCK_STREAM, IPPROTO_TCP, NULL, 0, WSA_FLAG_OVERLAPPED);

    if (sock != INVALID_SOCKET)
    {
        DWORD bytes = 0;
        GUID guidAcceptEx = WSAID_ACCEPTEX;
        const int i1 = WSAIoctl(sock, SIO_GET_EXTENSION_FUNCTION_POINTER, &guidAcceptEx, sizeof(guidAcceptEx), &gfnAcceptEx, sizeof(gfnAcceptEx), &bytes, NULL, NULL);

        GUID guidConnectEx = WSAID_CONNECTEX;
        const int i2 = WSAIoctl(sock, SIO_GET_EXTENSION_FUNCTION_POINTER, &guidConnectEx, sizeof(guidConnectEx), &gfnConnectEx, sizeof(gfnConnectEx), &bytes, NULL, NULL);

        closesocket(sock);
        return !i1 && !i2;
    }
    return false;
}

//---------------------------------------------------------------------------
DEF_ALLOCATOR(CMaaIOCPSockThread::SCmd)
DEF_ALLOCATOR(CMaaIOCPSockThread)
//---------------------------------------------------------------------------
CMaaIOCPSockThread* gpIOCPSockThread = nullptr;
//---------------------------------------------------------------------------
typedef IOContext* pIOContext;
typedef CMaaIOCPSocket* pCMaaIOCPSocket;
//static bool DelCtxBySockEnumerateProc(const pIOContext& K, pCMaaIOCPSocket& D, void* Param) noexcept
//{
//    return Param == D;
//}
void IOContextBuffer::ReturnToPool() noexcept
{
    gIOBufferPool.Put(this);
}
/*
static void EnumCtxBySockEnumerateProc(const pIOContext& K, pCMaaIOCPSocket& D, void* Param) noexcept
{
    if (K->m_pBuf)
    {
        K->m_pBuf->ReturnToPool();
    }
    CMaaIOCP::FreeIOContext(K);
}
static void EnumNullCtxBySockEnumerateProc(const pIOContext& K, pCMaaIOCPSocket& D, void* Param) noexcept
{
    if (Param == D)
    {
        D = nullptr;
    }
}
*/
//int CMaaIOCPSession::RemoveCtxBySock(CMaaIOCPSocket* pSock) noexcept
//{
//    return m_hCtx.DelByEnumerateByProc(DelCtxBySockEnumerateProc, pSock);
//}
/*
CMaaIOCPSession::CMaaIOCPSession() noexcept
{
    refCount = 0;
    m_Time = 0;
    ++gIOCPSessCount;
}
*/
CMaaIOCPSession::~CMaaIOCPSession()
{
    //m_hCtx.EnumerateByProc(EnumCtxBySockEnumerateProc, nullptr);
    ////--gIOCPSessCount;
    IOContextBase* p;
    while ((p = m_CtxList.GetFromFront()))
    {
        if (p->opType == OP_RECVFROM || p->opType == OP_SENDTO)
        {
            IOContextUdp* u = (IOContextUdp*)p;
            delete u;
        }
        else
        {
            IOContext* t = (IOContext*)p;
            if (t->m_pBuf)
            {
                t->m_pBuf->ReturnToPool();
            }
            CMaaIOCP::FreeIOContext(t);
        }
    }
}
void CMaaIOCPSession::NullCtxBySock(CMaaIOCPSocket* pSock) noexcept
{
    //m_hCtx.EnumerateByProc(EnumNullCtxBySockEnumerateProc, pSock);
    for (IOContextBase* p = m_CtxList.LookAtFront(); p; p = m_CtxList.Next(p))
    {
        if (p->pSock == pSock)
        {
            p->pSock = nullptr;
        }
    }
}
void CMaaIOCPSession::RemoveRCtx(IOContextBase* ctx) noexcept
{
    if (ctx && ctx->Next)
    {
        m_CtxList.Release(ctx);
        CMaaIOCPSocket* p = ctx->pSock;
        if (p && p->m_rb2 == ctx)
        {
            p->m_rb2 = nullptr;
        }
        if (ctx->opType == OP_RECVFROM)
        {
            IOContextUdp* u = (IOContextUdp*)ctx;
            delete u;
        }
        else
        {
            IOContext* t = (IOContext*)ctx;
            /*
            if (t->m_pBuf)
            {
                t->m_pBuf->ReturnToPool();
            }
            */
            CMaaIOCP::FreeIOContext(t);
        }
    }
}
void CMaaIOCPSession::RemoveWCtx(IOContextBase* ctx) noexcept
{
    if (ctx && ctx->Next)
    {
        m_CtxList.Release(ctx);
        CMaaIOCPSocket* p = ctx->pSock;
        if (p && p->m_wb2 == ctx)
        {
            p->m_wb2 = nullptr;
        }
        if (ctx->opType == OP_SENDTO)
        {
            IOContextUdp* u = (IOContextUdp*)ctx;
            delete u;
        }
        else
        {
            IOContext* t = (IOContext*)ctx;
            if (t->m_pBuf)
            {
                t->m_pBuf->ReturnToPool();
            }
            CMaaIOCP::FreeIOContext(t);
        }
    }
}
//---------------------------------------------------------------------------
static _qword __GetTime0AndResetHrt(CMaaTime& hrTimer) noexcept
{
    hrTimer.StartWatch();
    return GetCurrentTime_us();
}
//---------------------------------------------------------------------------
_qword CMaaIOCP::UpdateHrTime(int index) noexcept
{
    static CMaaTime hrTimer(GetHRTime());
    static _qword t0 = __GetTime0AndResetHrt(hrTimer);
    if ((unsigned)index < e_fds_max_time)
    {
        return m_hrTime[index] = hrTimer.GetTime(1000000) + t0;
    }
    if (index == e_fds_current_time)
    {
        return hrTimer.GetTime(1000000) + t0;
    }
    return -1;
}
_qword CMaaIOCP::SetHrTime(int index, _qword t) noexcept
{
    if ((unsigned)index < e_fds_max_time)
    {
        return m_hrTime[index] = t;
    }
    return -1;
}
_qword CMaaIOCP::GetHrTime_(int index) noexcept
{
    if ((unsigned)index < e_fds_max_time)
    {
        return m_hrTime[index];
    }
    //if (index == e_fds_current_time)
    //{
    return UpdateHrTime(e_fds_current_time);
    //}
    //return -1;
}
_qword CMaaIOCP::GetHrTime(int index, int RelatedTo, bool /*bAbsoluteTime*/, int factor) noexcept
{
    const _qword t2 = GetHrTime_(RelatedTo);
    if (t2 <= 0)
    {
        return -1;
    }
    _qword t = GetHrTime_(index);
    if ((t -= t2) < 0)
    {
        return -1;
    }
    /*
     if   (bAbsoluteTime)
     {
          t += m_AbsTimeCreated;
     }
    */
    if (factor == 1000000)
    {
    }
    else if (factor == 1000)
    {
        t /= 1000;
    }
    else if (factor == 1)
    {
        t /= 1000000;
    }
    else
    {
        t = MaaMulDiv64(t, factor, 1000000);
    }
    return t;
}

BOOL CMaaIOCP::PostNewAccept(AcceptContext& a) noexcept
{
    // Для поддержки Dual-Stack аксепт-сокет обязан быть AF_INET6
    a.acceptSock = a.listenSock->CreateAcceptSocket(); // WSASocket(domain, SOCK_STREAM, IPPROTO_TCP, NULL, 0, WSA_FLAG_OVERLAPPED);
    if (!a.acceptSock) // == INVALID_SOCKET)
    {
        return FALSE;
    }
    DWORD bytesReceived = 0; // a.bytesReceived = 0;
    memset(&a.overlapped, 0, sizeof(WSAOVERLAPPED));
    const BOOL rc = gfnAcceptEx(a.listenSock->m_Socket, a.acceptSock->m_Socket, a.buffer, 0, a.listenSock->m_domain == AF_INET6 ? sizeof(SOCKADDR_IN6) + 16 : sizeof(SOCKADDR_IN) + 16, a.listenSock->m_domain == AF_INET6 ? sizeof(SOCKADDR_IN6) + 16 : sizeof(SOCKADDR_IN) + 16, &bytesReceived, &a.overlapped);
    if (!rc && WSAGetLastError() != ERROR_IO_PENDING)
    {
        delete a.acceptSock; // closesocket(a.acceptSock);
        a.acceptSock = nullptr; // a.acceptSock = INVALID_SOCKET;
        return FALSE;
    }
    ++a.listenSock->m_AcceptingCount;
    return TRUE;
}
//---------------------------------------------------------------------------
CMaaIOCPSockThread::CMaaIOCPSockThread(CMaaIOCPSockThread * pParent)
:   m_Refs(0),
    m_WakeUpFlags(0),
    m_pParent(pParent),
    m_Time(!gpSockStartup ? GetHRTime(true) : gpSockStartup->m_Time)
{
    if (!pParent)
    {
        m_hIOCP = CreateIoCompletionPort(INVALID_HANDLE_VALUE, NULL, 0, 0);
        LoadWinsockExtensions();
        gpIOCPSockThread = this;
    }
    else
    {
        m_hIOCP = pParent->m_hIOCP;
    }

    CMaaWin32Locker_Locker_gLock;
    Locker_Lock;
    gSockThreads++;
    static int _Id = 0;
    Id = ++_Id;
    Locker_UnLock;
    m_bExiting = false;
    //m_pFdSockets = TL_NEW CMaaFdSockets(this);
    ////m_pFdSockets->SetTimeOut(0, 10 * 1000);
    //m_hWakeup = CreateEvent(nullptr, TRUE, FALSE, nullptr);
    m_hWakeup = WSACreateEvent();

    //CMaaWin32Locker_Locker_gLock;
    Locker_Lock;
    if (pParent)
    {
        pParent->m_ChildThreads.AddAtBack(this);
    }
    Locker_UnLock;
}

int CMaaIOCPSockThread::AddRef() noexcept
{
    return ++m_Refs;
}

int CMaaIOCPSockThread::DelRef() noexcept
{
    return --m_Refs;
}

void CMaaIOCPSockThread::AddCommand(int Cmd, CMaaIOCPSockThread * Par1, void* Par2)
{
    AddCommand(TL_NEW SCmd(Cmd, Par1, Par2));
}

void CMaaIOCPSockThread::AddCommand(SCmd * c) noexcept
{
    if (c)
    {
        m_Mutex.LockM();
        m_List.AddAtBack(c);
        m_Mutex.UnLockM();

        WakeUp();
    }
}
CMaaIOCPSockThread::~CMaaIOCPSockThread()
{
    try
    {
        AddCommand(-1);
    }
    catch (...)
    {
    }

    Join();


    //CMaaWin32Locker_Locker_gLock;
    Locker_Lock;

    //CloseHandle(m_hWakeup); m_hWakeup = nullptr;
    WSACloseEvent(m_hWakeup); m_hWakeup = nullptr;

    gSockThreads--;

    if (m_pParent)
    {
        m_pParent->m_ChildThreads.Release(this);
        m_pParent = nullptr;
    }
    Locker_UnLock;

    //try
    //{
//    m_pFdSockets->DeleteAllSockets(); // let sockets be in unlocked mode in ~   (2016)
    //}
    //catch(...)
    //{
    //}

    Locker_Lock; //??

    //delete m_pFdSockets; // sync need?

    Locker_UnLock; //?? //27.03.2025

    for (;;)
    {
        m_Mutex.LockM();
        SCmd* p = m_List.GetFromFront();
        m_Mutex.UnLockM();

        if (!p)
        {
            break;
        }
        delete p;
    }

    //if  (m_pParent)
    //{
        //m_pParent->m_ChildThreads.Release(this);
    //}

    //Locker_UnLock;
    if (gpIOCPSockThread == this)
    {
        gpIOCPSockThread = nullptr;
    }
}

void CMaaIOCPSockThread::WakeUpChildThreads() noexcept
{
    //CMaaWin32Locker_Locker_gLock;
    Locker_Lock;

    for (CMaaIOCPSockThread* t = m_ChildThreads.LookAtFront(); t; t = m_ChildThreads.Next(t))
    {
        t->WakeUp();
    }

    Locker_UnLock;
}

void CMaaIOCPSockThread::SetExitChildThreads() noexcept
{
    //CMaaWin32Locker_Locker_gLock;
    Locker_Lock;

    try
    {
        for (CMaaIOCPSockThread* t = m_ChildThreads.LookAtFront(); t; t = m_ChildThreads.Next(t))
        {
            //t->AddCommand(-1);
            t->Exit(0);
        }
    }
    catch (...)
    {
    }

    Locker_UnLock;
}

//void CMaaIOCPSockThread::RemoveWakeUpPair() noexcept
//{
//}
void CMaaIOCPSockThread::WakeUp(unsigned char flags) noexcept
{
    m_WakeUpFlags |= flags;
    //SetEvent(m_hWakeup);
    WSASetEvent(m_hWakeup);
}

unsigned CMaaIOCPSockThread::Run()
{
    SetThreadName(-1, "CMaaIOCPSockThread");
    int Ret = 0;

    try
    {
        Process();
    }
    catch (const char* Msg)
    {
        //printf("catch(\"%s\");\n", Msg);
        XTOOWsaErr  WsaErr;
        XTOOErrno   Errno;
        XTOOIOCPSockErr ErrMsg(Msg, nullptr);
        Ret = 1;
    }
    catch (XTOOError&/*x*/)
    {
        //printf("catch(XTOOError &);\n", x.GetMsg());
        XTOOErrMsg  ErrMsg("\n");
        Ret = 2;
    }
    catch (eExitThread&)
    {
        //printf("catch(eExitThread &);\n");
        //printf("catch(eExitThread &)\r\n");
        Ret = 4;
    }
    catch (...)
    {
        //printf("catch(...)\r\n");
        try
        {
            XTOOWsaErr  WsaErr;
            XTOOErrno   Errno;
            XTOOErrMsg  ErrMsg("\nUnknown error.");
        }
        catch (...)
        {
            char* p = strerror(errno);
            printf("\nUnknown error. Errno = %d %s\n", errno, p ? p : ""); //!!! printf
        }
        Ret = 3;
    }
    /*--------------------------------*/
    //m_pFdSockets->DeleteAllSockets();
    /*--------------------------------*/
    if (m_pParent)
    {
        m_pParent->AddCommand(1, this);
    }
    return (unsigned)Ret;
}

CMaaIOCPSockThread* CMaaIOCPSockThread::CreateNewThread()
{
    return TL_NEW CMaaIOCPSockThread(this);
}

void CMaaIOCPSockThread::Process()
{
    if (!m_pParent)
    {
        const int N = 2 * CMaaGetHardwareConcurrency(1, 64);
        for (int i = 0; i < N; i++)
        {
            CMaaIOCPSockThread * t = CreateNewThread();
            t && t->Create();
        }
    }

    while (Process1())
    {
    }
}

void CMaaIOCPSockThread::OnExitCommand(SCmd*) noexcept
{
    m_bExiting = true;
    //m_pFdSockets->DeleteAllSockets();
}

bool CMaaIOCPSockThread::Process1()
{
    for (;;)
    {
        //CMaaWin32Locker_Locker_gLock;
        for (;;)
        {
            //Locker_Lock;
            m_Mutex.LockM();
            SCmd* c = m_List.GetFromFront();
            m_Mutex.UnLockM();
            //Locker_UnLock;
            //printf("Got command: %p\r\n", c); fflush(stdout);

            if (!c)
            {
                break;
            }
            //printf("Got command: %d, %p, %p\r\n", c->Cmd, c->m_Par1, c->m_Par2); fflush(stdout);

            switch (c->Cmd)
            {
            case 1:
                //printf("c->Cmd == 1 - Join()\r\n");fflush(stdout);//P
                c->m_Par1->Join();
                //__utf8_printf("c->Cmd == 1 - Join() - ok\r\n");//fflush(stdout);
                delete c->m_Par1;
                //printf("c->Cmd == 1 - delete - ok\r\n");fflush(stdout);//P
                break;
            case -1:
                //printf("OnExitCommand();\n");
                OnExitCommand(c);
            }
            delete c;
        }

        if (!m_pParent)
        {
            //printf("000: point\r\n");fflush(stdout);//P
        }
        else
        {
            //printf("111: point\r\n");fflush(stdout);//P
        }

        //if (m_ChildThreads.IsNotEmpty() && m_pFdSockets->GetSockCount() <= 0)
        {
            //Log("if (m_ChildThreads.IsNotEmpty() && m_pFdSockets->GetSockCount() <= 0) { }");
        }
        Locker_Lock;
        //if (m_Refs <= 0 && m_ChildThreads.IsEmpty())
        if (m_pParent)
        {
            Locker_UnLock;
            if (m_bExiting)
            {
                break;
            }
            /*
            if (m_pFdSockets->GetSockCount() <= 0)
            {
                //printf("Point n3\n");
                //if (m_pParent)
                {
                    break;
                }
            }
            */
            //if (m_pParent || gSockThreads <= 1)
            {
                WorkProcess();
                CheckPoint(0);
            }
        }
        else
        {
            Locker_UnLock;
            //if (!m_pParent)
            {
                if (!m_bExiting)
                {
                    const int us = GetWaitForTime(2 * 1000000);
                    WSAEVENT hh[2] = { m_hExit, m_hWakeup };
                    const DWORD w = us < 0 ? WAIT_OBJECT_0 : WSAWaitForMultipleEvents(2, hh, FALSE, us / 1000, FALSE);
                    if (w == WAIT_OBJECT_0)
                    {
                        m_bExiting = true;
                        SetExitChildThreads();
                    }
                    else
                    {
                        if (w == WAIT_OBJECT_0 + 1)
                        {
                            WSAResetEvent(m_hWakeup);
                        }
                        PreTimer();
                    }
                }
                else
                {
                    if (m_Refs <= 0 && m_ChildThreads.IsEmpty())
                    {
                        throw eExitThread();
                    }
                    /*
                    if (m_bExiting)
                    {
                        break;
                    }
                    //Sleep(10);
                    Sleep(1);
                    */
                    CheckPoint(10);
                }
                CleanupOldSessions();
            }
            /*
            else
            {
                CheckPoint(100);
            }
            */
        }

        /*
        if (m_pFdSockets->Select() < 0)
        {
        }
        */
        //m_pFdSockets->PreTimer();
        return true;
    }
    //printf("Point n5\n");
    return false;
}
//---------------------------------------------------------------------------
CMaaNetBuffer<IOContext> sIOPool;
CMaaNetBuffer<IOContextBuffer> gIOBufferPool;
//---------------------------------------------------------------------------
IOContext* CMaaIOCP::AllocateIOContext() noexcept
{
    return sIOPool.GetNE();
}
//---------------------------------------------------------------------------
void CMaaIOCP::FreeIOContext(IOContext* ctx) noexcept
{
    sIOPool.Put(ctx);
}
//---------------------------------------------------------------------------
bool CMaaIOCPSession::Release() noexcept
{
    if (!--refCount)
    {
        //__utf8_printf("CMaaIOCPSession: --%p->refCount=%d\n", this, x);
        gpIOCPSockThread->Put(this);
        // __utf8_printf(u8"%p: [Proxy]~ Сессия завершена.\n", this);
        return false;
    }
    return true;
}
//---------------------------------------------------------------------------
bool CMaaIOCPSession::Release_PutLocked() noexcept
{
    if (!--refCount)
    {
        //__utf8_printf("CMaaIOCPSession: --%p->refCount=%d\n", this, x);
        gpIOCPSockThread->Put_locked(this);
        // __utf8_printf(u8"%p: [Proxy]~ Сессия завершена.\n", this);
        return false;
    }
    return true;
}
//---------------------------------------------------------------------------
// --- Запуск асинхронного чтения ---
// 1 - ok, 0 - err, -1 - the other read is active
int CMaaIOCPSession::PostRead(CMaaIOCPTcpSocket* src) noexcept
{
    if (src->m_rb2)
    {
        return -1;
    }
    IOContext* ctx = CMaaIOCP::AllocateIOContext(); // BufferPool.Get();
    if (!ctx)
    {
        return 0;
    }

    ctx->opType = OP_READ;
    ctx->m_pSock = src;
    ctx->m_pSession = this;
    ctx->wsaBuf.buf = (char *)"";
    ctx->wsaBuf.len = 0;// BUF_SIZE;
    ctx->flags = 0;

    int x = ++refCount;
    //__utf8_printf("CMaaIOCPSession: ++%p->refCount=%d\n", this, x);
    AddCtx(ctx, src);
    src->m_rb2 = ctx;
    if (WSARecv(ctx->m_pSock->m_Socket, &ctx->wsaBuf, 1, NULL, &ctx->flags, &ctx->overlapped, NULL) == SOCKET_ERROR)
    {
        if (WSAGetLastError() != WSA_IO_PENDING)
        {
            RemoveRCtx(ctx);
            //CMaaIOCP::FreeIOContext(ctx);
            x = --refCount;
            //__utf8_printf("--%p->refCount=%d\n", this, x);
            return 0;
        }
    }
    return 1;
}
//---------------------------------------------------------------------------
void CMaaIOCPTcpSocket::Accept(CMaaIOCPTcpSocket* x) noexcept
{
    CMaaIOCPSession* newSession = nullptr;
    try
    {
        newSession = TL_NEW CMaaIOCPSession;
        if (newSession)
        {
            CMaaManualMutexLocker1 lk(newSession->lock);
            lk.Lock();
            CMaaIOCPTcpSocket* pConnection = CreateAcceptSocket(newSession, x); // noexcept
            x = nullptr;
            if (pConnection)
            {
                setsockopt(pConnection->m_Socket, SOL_SOCKET, SO_UPDATE_ACCEPT_CONTEXT, (char*)&m_Socket, sizeof(SOCKET));
                CreateIoCompletionPort((HANDLE)pConnection->m_Socket, gpIOCPSockThread->m_hIOCP, (ULONG_PTR)newSession, 0);
                if (pConnection->GetDomainSock() == AF_INET6)
                {
                    _IP6 IpFrom;
                    _Port Port = 0;
                    if (pConnection->GetConnInfo6(nullptr, nullptr, IpFrom.ptr(), &Port))
                    {
                        pConnection->Notify_Accepted6(IpFrom.ptr(), Port);
                        /*
                        if (!newSession->PostRead(pConnection))
                        {
                            pConnection->CloseByException("xx");
                        }
                        */
                        lk.UnLock();
                        return;
                    }
                }
                else
                {
                    _IP IpFrom = 0;
                    _Port Port = 0;
                    if (pConnection->GetConnInfo(nullptr, nullptr, &IpFrom, &Port, false))
                    {
                        pConnection->Notify_Accepted(IpFrom, Port);
                        /*
                        if (!newSession->PostRead(pConnection))
                        {
                            pConnection->CloseByException("xx");
                        }
                        */
                        lk.UnLock();
                        return;
                    }
                }
                lk.UnLock();
                delete pConnection;
            }
            lk.UnLock();
            delete newSession;
        }
    }
    catch(...)
    {
    }
    delete x;
}
bool CMaaIOCPSockThread::WorkProcess()
{
    DWORD bytesTransferred = 0;
    ULONG_PTR completionKey = 0;
    LPOVERLAPPED lpOverlapped = NULL;

    //while (TRUE) 
    {
        const BOOL res = GetQueuedCompletionStatus(m_hIOCP, &bytesTransferred, &completionKey, &lpOverlapped, 1000);// INFINITE);
        if (!res && !lpOverlapped)
        {
            return true;
        }
        if (!lpOverlapped)
        {
            return true;
        }

        if ((!res || bytesTransferred == 0))
        {
            const OpType t = CONTAINING_RECORD(lpOverlapped, IOContextBase, overlapped)->opType;
            switch (t)
            {
            case OP_RECVFROM:
            {
                IOContextUdp* u = CONTAINING_RECORD(lpOverlapped, IOContextUdp, overlapped);
                CMaaManualMutexLocker1 lk(u->m_pSession->lock);
                lk.Lock();
                CMaaIOCPUdpServer* s = (CMaaIOCPUdpServer*)u->pSock;
                u->m_pSession->RemoveRCtx(u);
                if (s)
                {
                    SOCKET sk = s->GetSocket2();
                    if (!--s->m_PendingRecv && !s->m_PendingSend && sk == INVALID_SOCKET)
                    {
                        delete s;
                    }
                    else if (sk != INVALID_SOCKET)
                    {
                        try
                        {
                            s->PostRecv();
                        }
                        catch (...)
                        {
                        }
                    }
                }
                lk.UnLock();
                return true;
            }
            case OP_SENDTO:
            {
                IOContextUdp* u = CONTAINING_RECORD(lpOverlapped, IOContextUdp, overlapped);
                CMaaManualMutexLocker1 lk(u->m_pSession->lock);
                lk.Lock();
                CMaaIOCPUdpServer* s = (CMaaIOCPUdpServer*)u->pSock;
                u->m_pSession->RemoveWCtx(u);
                if (s)
                {
                    SOCKET sk = s->GetSocket2();
                    if (!--s->m_PendingSend && !s->m_PendingRecv && sk == INVALID_SOCKET)
                    {
                        delete s;
                    }
                    else
                    {
                        try
                        {
                            s->Notify_Error();
                        }
                        catch (...)
                        {
                        }
                    }
                }
                lk.UnLock();
                return true;
            }
            }
        }
        {
            const OpType t = CONTAINING_RECORD(lpOverlapped, IOContextBase, overlapped)->opType;
            switch (t)
            {
            case OP_RECVFROM:
            {
                IOContextUdp* u = CONTAINING_RECORD(lpOverlapped, IOContextUdp, overlapped);
                CMaaManualMutexLocker1 lk(u->m_pSession->lock);
                lk.Lock();
                CMaaIOCPUdpServer* s = (CMaaIOCPUdpServer*)u->pSock;
                if (s)
                {
                    SOCKET sk = s->GetSocket2();
                    if (!--s->m_PendingRecv && !s->m_PendingSend && sk == INVALID_SOCKET)
                    {
                        //u->m_pSession->RemoveRCtx(u);
                        delete s;
                    }
                    else if (sk != INVALID_SOCKET)
                    {
                        try
                        {
                            if (//s->GetDomainSock() == AF_INET6 
                                u->remoteAddr.ss_family == AF_INET6)
                            {
                                const sockaddr_in6* a = (const sockaddr_in6*)&u->remoteAddr;
                                const _IP6* pIp6 = (const _IP6*)&a->sin6_addr;
                                s->Notify_RecvFromComplete6(u->data, (int)bytesTransferred, *pIp6, ntohs(a->sin6_port));
                            }
                            else
                            {
                                const sockaddr_in* a = (const sockaddr_in*)&u->remoteAddr;
                                s->Notify_RecvFromComplete(u->data, (int)bytesTransferred, ntohl(a->sin_addr.s_addr), ntohs(a->sin_port));
                            }
                        }
                        catch (...)
                        {
                        }
                    }
                    u->m_pSession->RemoveRCtx(u);
                }
                lk.UnLock();
                return true;
            }
            case OP_SENDTO:
            {
                IOContextUdp* u = CONTAINING_RECORD(lpOverlapped, IOContextUdp, overlapped);
                CMaaManualMutexLocker1 lk(u->m_pSession->lock);
                lk.Lock();
                CMaaIOCPUdpSocket* s = (CMaaIOCPUdpSocket*)u->pSock;
                u->m_pSession->RemoveWCtx(u);
                if (s)
                {
                    SOCKET sk = s->GetSocket2();
                    if (!--s->m_PendingSend && !s->m_PendingRecv && sk == INVALID_SOCKET)
                    {
                        delete s;
                    }
                    else if (sk != INVALID_SOCKET)
                    {
                        try
                        {
                            s->GetDomainSock() == AF_INET6 ? s->Notify_SendToComplete6() : s->Notify_SendToComplete();
                        }
                        catch (...)
                        {
                        }
                    }
                }
                lk.UnLock();
                return true;
            }
            }
        }

        // 1. ОБРАБОТКА СИСТЕМНЫХ СОБЫТИЙ: AcceptEx / ConnectEx
        if (completionKey == 0)
        {
            if (lpOverlapped && CONTAINING_RECORD(lpOverlapped, IOContextBase, overlapped)->opType == OP_ACCEPT)
            {
                AcceptContext* acceptCtx = CONTAINING_RECORD(lpOverlapped, AcceptContext, overlapped);
                //--acceptCtx->listenSock->m_AcceptingCount;
                if (!res)
                {
                    CMaaIOCPTcpSocket* x = acceptCtx->acceptSock;
                    PostNewAccept(*acceptCtx);
                    delete x;
                }
                else
                {
                    CMaaManualMutexLocker1 lk(acceptCtx->listenSock->m_pSession->lock);
                    lk.Lock();
                    acceptCtx->listenSock->Accept(acceptCtx->acceptSock);
                    lk.UnLock();
                    PostNewAccept(*acceptCtx);
                }
                --acceptCtx->listenSock->m_AcceptingCount;
                //return true;
            }
            //continue;
            return true;
        }

        CMaaIOCPSession* session = (CMaaIOCPSession*)completionKey;

        // 2. ОБРАБОТКА СИСТЕМНОГО СОБЫТИЯ: Завершение асинхронного ConnectEx
        //if (lpOverlapped->Internal == (ULONG_PTR)OP_CONNECT) // nulls!!
        if (lpOverlapped && CONTAINING_RECORD(lpOverlapped, IOContextBase, overlapped)->opType == OP_CONNECT)
        //if (lpOverlapped == &session->serverSock->m_connectOverlapped) // 1st
        {
            IOContextBase* b = CONTAINING_RECORD(lpOverlapped, IOContextBase, overlapped);
            CMaaIOCPTcpSocket * p = CONTAINING_RECORD(b, CMaaIOCPTcpSocket, m_io_connect);
            if (res)
            {
                setsockopt(p->m_Socket, SOL_SOCKET, SO_UPDATE_CONNECT_CONTEXT, NULL, 0);

                CMaaManualMutexLocker1 lk(session->lock);
                lk.Lock();
                try
                {
                    char pip[256];
                    if (p->GetDomainSock() == AF_INET6)
                    {
                        _byte* Ip6 = p->m_s.m_sin6.sin6_addr.s6_addr;
                        const _Port Port = ntohs(p->m_s.m_sin6.sin6_port);
                        p->Notify_Connected6(Ip6, Port, CMaaIpToTextEx(pip, Ip6, 0));
                    }
                    else
                    {
                        const _IP Ip = ntohl(p->m_s.m_sin.sin_addr.s_addr);
                        const _Port Port = ntohs(p->m_s.m_sin.sin_port);
                        p->Notify_Connected(Ip, Port, CMaaIpToTextEx(pip, Ip, 0));
                    }
                }
                catch (XTOOIOCPSockClose&)
                {
                }
                catch (XTOOIOCPSockErr&)
                {
                }
                catch (...)
                {
                    delete p;
                    lk.UnLock();
                    session->Release();
                    return true;
                }
                lk.UnLock();
                //setsockopt(session->serverSock->m_Socket, SOL_SOCKET, SO_UPDATE_CONNECT_CONTEXT, NULL, 0);
                /*
                if (!session->PostRead(session->clientSock, session->serverSock) || !session->PostRead(session->serverSock, session->clientSock))
                {
                    session->CloseSockets();
                }
                */
                //p->PostReads();
            }
            else
            {
#if 1
                ///* error access violation
                CMaaManualMutexLocker1 lk(session->lock);
                lk.Lock();
                const DWORD dw = WSAGetLastError();
                //__utf8_printf("dw = %d , %d?\n", (int)dw, (int)ERROR_OPERATION_ABORTED);
                if (dw != ERROR_OPERATION_ABORTED)
                {
                    try
                    {
                        p->Notify_Error();
                    }
                    catch (XTOOIOCPSockClose&)
                    {
                    }
                    catch (XTOOIOCPSockErr&)
                    {
                    }
                    catch (...)
                    {
                        delete p;
                        //session->CloseSockets();
                        //session->Release();
                    }
                }
                lk.UnLock();
                //*/
                //session->CloseSockets();
#else
                session->CloseSockets();
#endif
            }
            session->Release();
            ////continue;
            return true;
        }

        // --- 3. ОБРАБОТКА ДИНАМИЧЕСКИХ КОНТЕКСТОВ ТРАФИКА (READ / WRITE) ---
        IOContext* ctx = CONTAINING_RECORD(lpOverlapped, IOContext, overlapped);

        // ПРАВИЛЬНОЕ И БЕЗОПАСНОЕ ЗАКРЫТИЕ СТРИМОВ
        if (!res)// || bytesTransferred == 0)
        {
            if (session)
            {
                //__utf8_printf("[%d] on err: session->Release()\n", __LINE__);
                CMaaManualMutexLocker1 lk(session->lock);
                lk.Lock();
                CMaaIOCPTcpSocket* srcSock = (CMaaIOCPTcpSocket*)session->FindCtxSock(ctx);
                ctx->opType == OP_READ ? session->RemoveRCtx(ctx) : session->RemoveWCtx(ctx);
                if (srcSock)
                {
                    try
                    {
                        srcSock->ResetByException();
                    }
                    catch (...)
                    {
                    }
                }
                else
                {
                    //++gErr1;
                }
                lk.UnLock();
                session->Release();
            }
            //continue;
            return true;
        }

        // Строгий асинхронный пинг-понг
        switch (ctx->opType)
        {
        case OP_READ:
            {
                CMaaManualMutexLocker1 lk(session->lock);
                lk.Lock();
                CMaaIOCPTcpSocket* srcSock = (CMaaIOCPTcpSocket*)session->FindCtxSock(ctx);
                if (!srcSock || srcSock != ctx->m_pSock)
                {
                    session->RemoveRCtx(ctx);
                    //++gErr1;
                    //__utf8_printf(">OP R  sIOPool.m_Ref=%d, sIOPool.m_TotalCount=%d, CMaaIOCPTcpSocket2::tot=%d\n", (int)sIOPool.m_Ref, (int)sIOPool.m_TotalCount, -11);// (int)CMaaIOCPTcpSocket2::GetAllocator().GetTotalCount());
                    lk.UnLock();
                }
                else
                {
                    //CMaaIOCPTcpSocket* srcSock = ctx->m_pSock;
                    session->RemoveRCtx(ctx);
                    //int Ret = 1;
                    try
                    {
                        if (srcSock->GetSocket() == (SOCKET)-2)
                        {
                            srcSock->ResetByException();
                        }
                        else
                        {
                            srcSock->Notify_Read();
                        }
                        //Ret = 0;
                    }
                    catch (XTOOIOCPSockClose&)
                    {
                    }
                    catch (XTOOIOCPSockErr&)
                    {
                    }
                    catch (...)
                    {
                        try
                        {
                            srcSock->ResetByException();
                        }
                        catch (...)
                        {
                        }
                    }
                    //session->RemoveCtx(ctx);
                    //__utf8_printf(">OP R2 sIOPool.m_Ref=%d, sIOPool.m_TotalCount=%d, CMaaIOCPTcpSocket2::tot=%d\n", (int)sIOPool.m_Ref, (int)sIOPool.m_TotalCount, -11);// (int)CMaaIOCPTcpSocket2::GetAllocator().GetTotalCount());
                    lk.UnLock();
                    //if (Ret)
                    {
                        //session->Release();
                    }
                    //__utf8_printf("[%d] OP_READ: session->Release()\n", __LINE__);
                }
                session->Release();
                break;
            }
        case OP_WRITE:
            {
                if (bytesTransferred == 0)
                {
                    IOCP_WARN(__utf8_printf("[%d] OP_WRITE: on err session->Release()\n", __LINE__));
                    //CMaaManualMutexLocker1 lk(session->lock);
                    //lk.Lock();
                    //session->RemoveCtx(ctx);
                    //lk.UnLock();
                    session->Release();
                    break;
                }
                CMaaManualMutexLocker1 lk(session->lock);
                lk.Lock();
                CMaaIOCPTcpSocket* s = (CMaaIOCPTcpSocket*)session->FindCtxSock(ctx);
                if (!s || s != ctx->m_pSock)
                {
                    //++gErr2;
                    //__utf8_printf("[%d] OP_WRITE: s=%p != %p\n", __LINE__, s, ctx->m_pSock);
                    session->RemoveWCtx(ctx);
                    //__utf8_printf(">OP W  sIOPool.m_Ref=%d, sIOPool.m_TotalCount=%d, CMaaIOCPTcpSocket2::tot=%d\n", (int)sIOPool.m_Ref, (int)sIOPool.m_TotalCount, -11);// (int)CMaaIOCPTcpSocket2::GetAllocator().GetTotalCount());
                }
                else
                {
                    //session->RemoveCtx(ctx);
                    try
                    {
                        /*
                        // make reset in SendData()

                        if (s->GetSocket() == (SOCKET)-2)
                        {
                            s->ResetByException();
                        }
                        else
                        */
                        {
                            s->Notify_SendComplete(bytesTransferred);
                        }
                    }
                    catch (XTOOIOCPSockClose&)
                    {
                    }
                    catch (XTOOIOCPSockErr&)
                    {
                    }
                    catch (...)
                    {
                        try
                        {
                            s->ResetByException();
                        }
                        catch (...)
                        {
                        }
                    }
                }
                lk.UnLock();
                //__utf8_printf("[%d] OP_WRITE: session->Release()\n", __LINE__);
                //__utf8_printf(">OP W2 sIOPool.m_Ref=%d, sIOPool.m_TotalCount=%d, CMaaIOCPTcpSocket2::tot=%d\n", (int)sIOPool.m_Ref, (int)sIOPool.m_TotalCount, -11);// (int)CMaaIOCPTcpSocket2::GetAllocator().GetTotalCount());
                session->Release();
                break;
#if 0
                //SOCKET originalSrc = ctx->m_pSock;
                //SOCKET originalDst = ctx->dstSock;
                CMaaIOCPTcpSocket* originalSrc = ctx->m_pSock;
                CMaaIOCPTcpSocket* originalDst = ctx->dstSock;

                FreeIOContext(ctx);

                CMaaManualMutexLocker1 lk(session->lock);
                lk.Lock();
                if (session->serverSock && session->clientSock)
                {
                    // Возобновляем чтение на источнике.
                    // Если сокет источника уже прислал FIN, функция PostRead вернет FALSE, 
                    // так как сокет полузакрыт, и мы безопасно проигнорируем этот шаг.
                    if (!session->PostRead(originalSrc, originalDst))
                    {
                        // Не паникуем и не закрываем сокеты здесь — закрытие произойдет штатно через bytesTransferred == 0
                    }
                }
                lk.UnLock();
                session->Release();
                break;
#endif
            }
        default:
            break;
        }
    }
    return true;
    //return 0;
}
//---------------------------------------------------------------------------
CMaaIOCPSocket::CMaaIOCPSocket(CMaaIOCPSession* pSession, int af, int type, int protocol)
:   m_pSession(pSession)
{
    /*m_ModeChangeItem.m_pItem =*/ //m_ListItem.m_pItem = this;
    if ((m_Socket = WSASocket(m_domain = af, type, protocol, nullptr, 0, WSA_FLAG_OVERLAPPED)) == INVALID_SOCKET)
    {
        Error("WSASocket()");
    }
}
//---------------------------------------------------------------------------
CMaaIOCPSocket::~CMaaIOCPSocket()
{
    //m_TcpSocketFlag = false;
    //RemoveFdSocket(true);
    if (m_Socket != INVALID_SOCKET && m_Socket != (SOCKET)-2)
    {
        closesocket(m_Socket);
    }
    if (m_pSession)
    {
        if (m_rb2)
        {
            m_pSession->AddOverCtx(m_rb2, nullptr);
        }
        if (m_wb2)
        {
            m_pSession->AddOverCtx(m_wb2, nullptr);
        }
    }
}
//---------------------------------------------------------------------------
void CMaaIOCPSocket::Error(const char* msg)
{
    throw XTOOIOCPSockErr(msg, nullptr, GetConnectionName());
}
//---------------------------------------------------------------------------
void CMaaIOCPSocket::StaticError(const char* msg)
{
    throw XTOOIOCPSockErr(msg, nullptr, nullptr);
}
//---------------------------------------------------------------------------
int CMaaIOCPSocket::GetDomainSock() const noexcept
{
    return m_domain;
}
//---------------------------------------------------------------------------
SOCKET CMaaIOCPSocket::GetSocket() const noexcept
{
    return m_Socket;
}
//---------------------------------------------------------------------------
SOCKET CMaaIOCPSocket::GetSocket2() const noexcept
{
    return m_Socket != INVALID_SOCKET && m_Socket != (SOCKET)-2 ? m_Socket : INVALID_SOCKET;
}
//---------------------------------------------------------------------------
void CMaaIOCPSocket::SetSocket(SOCKET s, int domain) noexcept
{
    //ChangeFdModeEx(eDisableAll);
    if (m_Socket != INVALID_SOCKET)
    {
        closesocket(m_Socket);
    }
    m_Socket = s;
    if (domain != -1)
    {
        m_domain = domain;
    }
#ifdef _WIN32
    //m_LastMode = sNegResetMode;
#endif
}
//---------------------------------------------------------------------------
void CMaaIOCPSocket::SwapSockets(SOCKET & s, int& d) noexcept // domain
{
    SOCKET s1 = m_Socket;
    m_Socket = s;
    s = s1;

    int d1 = m_domain;
    m_domain = d;
    d = d1;

#ifdef _WIN32
    //m_LastMode = sNegResetMode;
#endif
}
//---------------------------------------------------------------------------
int CMaaIOCPSocket::CloseByException(const char* msg)
{
    msg && msg[0] && Notify_PreClosingByException(msg);
    if (m_rb2 || m_wb2 || m_PendingRecv || m_PendingSend)
    {
        m_dwCloseError = m_dwCloseError == (DWORD)-1 ? 0 : m_dwCloseError;
        if (m_Socket != INVALID_SOCKET && m_Socket != (SOCKET)-2)
        {
            closesocket(m_Socket);
        }
        m_Socket = (SOCKET)-2;
        XTOOError err(new XTOOErrMsgImp("Pending close"));
        XTOOSubstError s(err, -2);
        //__utf8_printf("Pending close\n");
        throw XTOOIOCPSockErr(msg, nullptr, GetConnectionName(), -2);
    }
    else
    {
        throw XTOOIOCPSockErr(msg, this, GetConnectionName(), 0);
    }
    //throw XTOOIOCPSockClose(this);
    return 0;// eDisableAll;
}
//---------------------------------------------------------------------------
int CMaaIOCPSocket::ResetByException(const char* msg)
{
    msg && msg[0] && Notify_PreClosingByException(msg);
    if (m_rb2 || m_wb2 || m_PendingRecv || m_PendingSend)
    {
        m_dwCloseError = m_dwCloseError == (DWORD)-1 ? WSAGetLastError() : m_dwCloseError;
        if (m_Socket != INVALID_SOCKET && m_Socket != (SOCKET)-2)
        {
            closesocket(m_Socket);
        }
        m_Socket = (SOCKET)-2;
        XTOOError err(new XTOOErrMsgImp("Pending reset"));
        XTOOSubstError s(err, -2);
        //__utf8_printf("Pending reset\n");
        throw XTOOIOCPSockErr(msg, nullptr, GetConnectionName(), -2);
    }
    else
    {
        throw XTOOIOCPSockErr(msg, this, GetConnectionName(), m_dwCloseError);
    }
    return 0;// eDisableAll;
}
//---------------------------------------------------------------------------
/*
void CMaaIOCPSocket::AddFdSocket()
{
    //m_pFdSockets->AddSocket(this);
}
//---------------------------------------------------------------------------
void CMaaIOCPSocket::RemoveFdSocket(bool bFromDestructor) noexcept
{
    //m_pFdSockets->RemoveSocket(this, bFromDestructor);
}
*/
//---------------------------------------------------------------------------
int CMaaIOCPSocket::Notify_Read()
{
    return 0;// eDisableRead;
}
//---------------------------------------------------------------------------
void CMaaIOCPSocket::Notify_Act() noexcept
{
    //ChangeFdModeEx(0);
}
//---------------------------------------------------------------------------
int CMaaIOCPSocket::Notify_Write()
{
    return 0;// eDisableWrite;
}
//---------------------------------------------------------------------------
int CMaaIOCPSocket::Notify_Connected(_IP /*Ip*/, _Port /*Port*/, const char* /*DnsName*/)
{
    return 0;// eAll;
}
//---------------------------------------------------------------------------
int CMaaIOCPSocket::Notify_Connected6(_byte* /*Ip6*/, _Port /*Port*/, const char* /*DnsName*/)
{
    return 0;// eAll;
}
//---------------------------------------------------------------------------
int CMaaIOCPSocket::Notify_Error()
{
    return ResetByException("Some socket error occured");
}
//---------------------------------------------------------------------------
int CMaaIOCPSocket::Notify_Accepted(_IP /*IpFrom*/, _Port /*Port*/)
{
    return 0;
}
//---------------------------------------------------------------------------
int CMaaIOCPSocket::Notify_Accepted6(_byte* /*Ip6From*/, _Port /*Port*/)
{
    return 0;
}
//---------------------------------------------------------------------------
CMaaString CMaaIOCPSocket::GetConnectionName() noexcept
{
    return CMaaStringZ;
}
//---------------------------------------------------------------------------
_IP CMaaIOCPSocket::GetHostByName(const char* DnsName, _Port * pPort, _IP * pAllIPs, int* pAllIPsCount)
{
    int xAI = 10;
    if (!pAllIPsCount)
    {
        pAllIPsCount = &xAI;
    }
    if (!pAllIPs)
    {
        *pAllIPsCount = 0;
    }
    _IP Ip = 0;
    CMaaString txt(DnsName);
    int x = CMaaIpToLongEx(txt, &Ip, ":");
    if (x >= 0)
    {
        if (txt[x] == ':' && pPort)
        {
            int Port = 0;
            dsscanf(x + 1 + (const char*)txt, "%d", &Port);
            *pPort = Port;
        }
        if (*pAllIPsCount > 1)
        {
            pAllIPs[1] = 0;
        }
        if (*pAllIPsCount > 0)
        {
            pAllIPs[0] = Ip;
            *pAllIPsCount = 1;
        }
    }
    else
    {
        x = (warning_int)txt.ReverseFind(':');
        if (x >= 0 && pPort)
        {
            int Port = 0;
            dsscanf(x + 1 + (const char*)txt, "%d", &Port);
            *pPort = Port;
            txt = txt.Left(x);
        }
        // It is not numerical address as name given
        struct hostent* h = gethostbyname(txt);
        if (!h)
        {
            txt.Format("gethostbyname(\"%S\")", &txt);
            throw XTOOIOCPSockDnsErr(txt, nullptr, GetConnectionName());
            //Error ( txt );
            return 0;
        }
        Ip = ntohl(*(_IP*)h->h_addr_list[0]);
        int i;
        for (i = 0; h->h_addr_list[i] && i < *pAllIPsCount; i++)
        {
            pAllIPs[i] = ntohl(*(_IP*)h->h_addr_list[i]);
        }
        if (i < *pAllIPsCount)
        {
            pAllIPs[i] = 0;
        }
        *pAllIPsCount = i;
    }
    return Ip;
}
//---------------------------------------------------------------------------
char* CMaaIOCPSocket::GetHostByAddr(_IP Ip, char* DnsName)
{
    _IP ip = htonl(Ip);
    struct hostent* h = gethostbyaddr((char*)&ip, sizeof(ip), AF_INET);
    if (!h)
    {
        CMaaString txt;
        txt.Format("gethostbyaddrname (\"%I\")", Ip);
        throw XTOOIOCPSockDnsErr(txt, nullptr, GetConnectionName());
        //Error ( txt );
        return 0;
    }
    strcpy(DnsName, h->h_name);
    return DnsName;
}
//---------------------------------------------------------------------------
#ifdef TOOLSLIB_USE_IPV6
_byte* CMaaIOCPSocket::GetHostByName6(_byte * RetIp, const char* DnsName, _Port * pPort, _byte * *pAllIPs, int* pAllIPsCount)
{
    int xAI = 10;
    if (!pAllIPsCount)
    {
        pAllIPsCount = &xAI;
    }
    if (!pAllIPs)
    {
        *pAllIPsCount = 0;
    }
    CMaaString txt(DnsName);
    _byte Ip[16];
    memset(Ip, 0, sizeof(Ip));
    int x = CMaaIpToLongEx(txt, Ip, ":");
    if (x >= 0)
    {
        if (txt[x] == ':' && pPort)
        {
            int Port = 0;
            dsscanf(x + 1 + (const char*)txt, "%d", &Port);
            *pPort = Port;
        }
        if (*pAllIPsCount > 1)
        {
            memset(pAllIPs[1], 0, 16);
        }
        if (*pAllIPsCount > 0)
        {
            memcpy(pAllIPs[0], Ip, 16);
            *pAllIPsCount = 1;
        }
    }
    else
    {
        x = (warning_int)txt.ReverseFind(':');
        if (x >= 0 && pPort)
        {
            int Port = 0;
            dsscanf(x + 1 + (const char*)txt, "%d", &Port);
            *pPort = Port;
            txt = txt.Left(x);
        }
#ifdef _WIN32
        CMaaString buffer;
        CMaaHe1* h = CMaa_gethostbyname2(txt, buffer);
        if (!h)
        {
            txt.Format("ipv6 CMaa_gethostbyname2(\"%S\")", &txt);
            throw XTOOIOCPSockDnsErr(txt, nullptr, GetConnectionName());
            //Error ( txt );
            return 0;
        }
        memcpy(Ip, h->h_addr_list[0], 16);
        int i;
        for (i = 0; h->h_addr_list[i] && i < *pAllIPsCount; i++)
        {
            memcpy(pAllIPs[i], h->h_addr_list[i], 16);
        }
        if (i < *pAllIPsCount)
        {
            memset(pAllIPs[i], 0, 16);
        }
        *pAllIPsCount = i;
#else
        // It is not numerical address as name given
        struct hostent* h = gethostbyname2(txt, AF_INET6);
        if (!h)
        {
            txt.Format("ipv6 gethostbyname2(\"%S\")", &txt);
            throw XTOOIOCPSockDnsErr(txt, nullptr, GetConnectionName());
            //Error ( txt );
            return 0;
        }
        //int h_length; // Length of address.
        memcpy(Ip, h->h_addr_list[0], 16);
        int i;
        for (i = 0; h->h_addr_list[i] && i < *pAllIPsCount; i++)
        {
            memcpy(pAllIPs[i], h->h_addr_list[i], 16);
        }
        if (i < *pAllIPsCount)
        {
            memset(pAllIPs[i], 0, 16);
        }
        *pAllIPsCount = i;
#endif
    }
    memcpy(RetIp, Ip, 16);
    return RetIp;
}
//---------------------------------------------------------------------------
char* CMaaIOCPSocket::GetHostByAddr6(_byte * Ip6, char* DnsName)
{
    _byte Ip[16];
    memcpy(Ip, Ip6, 16);
    struct hostent* h = gethostbyaddr((char*)Ip, sizeof(Ip), AF_INET6);
    if (!h)
    {
        CMaaString txt;
        txt.Format("gethostbyaddrname (\"%J\")", Ip6);
        throw XTOOIOCPSockDnsErr(txt, nullptr, GetConnectionName());
        //Error ( txt );
        return 0;
    }
    strcpy(DnsName, h->h_name);
    return DnsName;
}
#endif // #ifdef TOOLSLIB_USE_IPV6
//---------------------------------------------------------------------------
int CMaaIOCPSocket::Close()
{
    //shutdown(m_Socket, 0);
    if (m_rb2 || m_wb2 || m_PendingRecv || m_PendingSend)
    {
        m_dwCloseError = m_dwCloseError == (DWORD)-1 ? -2 : m_dwCloseError;
        if (m_Socket != INVALID_SOCKET && m_Socket != (SOCKET)-2)
        {
            closesocket(m_Socket);
        }
        m_Socket = (SOCKET)-2;
        //XTOOError err(new XTOOErrMsgImp("Pending Close()"));
        //XTOOSubstError s(err, -2);
        //throw XTOOIOCPSockErr(msg, nullptr, GetConnectionName(), -2);
        throw XTOOIOCPSockClose(nullptr);
    }
    else
    {
        throw XTOOIOCPSockClose(this);
    }
    return 0;
}
//---------------------------------------------------------------------------
void CMaaIOCPSocket::Delete(CMaaIOCPSocket* p) noexcept
{
    if (p)
    {
        //shutdown(m_Socket, 0);
        if (p->m_rb2 || p->m_wb2 || p->m_PendingRecv || p->m_PendingSend)
        {
            //m_dwCloseError = m_dwCloseError == (DWORD)-1 ? -2 : m_dwCloseError;
            closesocket(p->m_Socket);  p->m_Socket = (SOCKET)-2;
            //__utf8_printf("~~~ Pending Delete()\n");
        }
        else
        {
            delete p;
        }
    }
}
//---------------------------------------------------------------------------
void CMaaIOCPSocket::Delete() noexcept
{
    Delete(this);
}
//---------------------------------------------------------------------------

int gIOCPDisableNagleAlgoritm = -1;
//---------------------------------------------------------------------------
CMaaIOCPTcpSocket::CMaaIOCPTcpSocket(CMaaIOCPSession* pSession, int domain) // AF_INET
:   CMaaIOCPSocket(pSession, domain, SOCK_STREAM, IPPROTO_TCP)
{
    //m_TcpSocketFlag = true;

    InitCounters(false);
    memset(&m_s, 0, sizeof(m_s));
    memset(&m_io_connect, 0, sizeof(m_io_connect)); //(WSAOVERLAPPED));

    SetNonBlockingMode();

    // Variable to set the SO_KEEPALIVE option with setsockopt ().
    BOOL fKeepAlive = 1;//TRUE;

    if (setsockopt(m_Socket, SOL_SOCKET, SO_KEEPALIVE, (char*)&fKeepAlive, sizeof(BOOL))) // == SOCKET_ERROR)
    {
        Error("setsockopt ()");
    }

    if (gIOCPDisableNagleAlgoritm >= 0)
    {
        DisableNagleAlgoritm(gIOCPDisableNagleAlgoritm != 0);
    }

    /*
     char txt[1024];
     sprintf(txt, "CMaaIOCPTcpSocket::CMaaIOCPTcpSocket(): this = %p\n", this);
     ExtLog(txt);
    */
    if (pSession)
    {
        int x = ++pSession->refCount;
        //__utf8_printf("[%d] pSession: ++%p->refCount=%d\n", __LINE__, pSession, x);
    }
}
CMaaIOCPTcpSocket::~CMaaIOCPTcpSocket()
{
    //__utf8_printf("CMaaIOCPTcpSocket::~CMaaIOCPTcpSocket()\n");
    if (m_pAcceptContext)
    {
        bool b = false;
        if (m_Socket != INVALID_SOCKET)
        {
            closesocket(m_Socket); m_Socket = INVALID_SOCKET;
            b = true;
            while (m_AcceptingCount > 0)
            {
                //Sleep(10);
                Sleep(1);
            }
        }
        delete[] m_pAcceptContext; m_pAcceptContext = nullptr;
        b && m_pSession && m_pSession->Release();
    }
    else if (m_Socket != INVALID_SOCKET)
    {
        ////shutdown(m_Socket, 0);
        //closesocket(m_Socket);
        //m_Socket = INVALID_SOCKET;
        m_pSession && m_pSession->Release();
    }
}
bool CMaaIOCPTcpSocket::SetSockOpts() noexcept
{
    BOOL chNoDelay = TRUE;
    struct linger chLinger = { 1, 5 };

    return m_Socket != INVALID_SOCKET && 
        !setsockopt(m_Socket, IPPROTO_TCP, TCP_NODELAY, (const char*)&chNoDelay, sizeof(chNoDelay)) &&
        !setsockopt(m_Socket, SOL_SOCKET, SO_LINGER, (const char*)&chLinger, sizeof(chLinger));
}
//---------------------------------------------------------------------------
bool CMaaIOCPTcpSocket::DisableNagleAlgoritm(bool bDisable, SOCKET s) const noexcept
{
#ifdef __unix__
    int x = bDisable ? 1 : 0;
#else
    BOOL x = bDisable ? TRUE : FALSE;
#endif
    struct linger chLinger = { 1, 5 }; // Включить linger, таймаут 5 секунд на очистку буферов

    return !setsockopt(s != INVALID_SOCKET ? s : m_Socket, IPPROTO_TCP, TCP_NODELAY, (char*)&x, sizeof(x)) &&
        !setsockopt(s != INVALID_SOCKET ? s : m_Socket, SOL_SOCKET, SO_LINGER, (const char*)&chLinger, sizeof(chLinger));
}
void CMaaIOCPTcpSocket::InitCounters(bool bConnected) noexcept
{
    m_BytesSend = m_BytesRecv = m_BytesSend0 = m_BytesRecv0 = 0;
    m_SendSpeed = m_RecvSpeed = bConnected ? 0 : -1;
}
//---------------------------------------------------------------------------
void CMaaIOCPTcpSocket::Timer1sSpeed() noexcept
{
    m_SendSpeed = m_BytesSend != (_qword)0 ? (int)(m_BytesSend - m_BytesSend0) : m_SendSpeed;
    m_BytesSend0 = m_BytesSend;

    m_RecvSpeed = m_BytesRecv != (_qword)0 ? (int)(m_BytesRecv - m_BytesRecv0) : m_RecvSpeed;
    m_BytesRecv0 = m_BytesRecv;
}
//---------------------------------------------------------------------------
void CMaaIOCPTcpSocket::GetStatistics(_qword * pSentBytes, _qword * pRecvBytes, int* pSendSpeed, int* pRecvSpeed, bool bShapersSpeed) const noexcept
{
    if (pSentBytes)
    {
        *pSentBytes = m_BytesSend;
    }
    if (pRecvBytes)
    {
        *pRecvBytes = m_BytesRecv;
    }
    if (pSendSpeed)
    {
        *pSendSpeed = m_SendSpeed;
    }
    if (pRecvSpeed)
    {
        *pRecvSpeed = m_RecvSpeed;
    }
    if (bShapersSpeed)
    {
        if (pSendSpeed)
        {
            *pSendSpeed = 0;
        }
        if (pRecvSpeed)
        {
            *pRecvSpeed = 0;
        }
    }
}
//---------------------------------------------------------------------------
int CMaaIOCPTcpSocket::SendData(const void* Buffer, int Size, IOContextBufferBase* wb)
{
    if (m_bSend || Size <= 0)
    {
        return 0;
    }
    
    if (m_bytesTransferred)
    {
        if (m_wb2)
        {
            if (m_pSession)
            {
                if (m_Socket != (SOCKET)-2)
                {
                    m_wb2->m_pBuf = nullptr;
                }
                m_pSession->RemoveWCtx(m_wb2);
            }
            else // impossible
            {
                //m_wb2->m_pBuf = nullptr;
                if (m_wb2->m_pBuf)
                {
                    m_wb2->m_pBuf->ReturnToPool();
                }
                FreeIOContext(m_wb2);
            }
            m_wb2 = nullptr;
        }
        if (m_Socket == (SOCKET)-2)
        {
            //__utf8_printf("pending close error send()\n");
            ResetByException("pending close error send()");
        }

        const int r = Size <= m_bytesTransferred ? Size : m_bytesTransferred;
        if (r)
        {
            //UpdateHrTime(e_fds_last_sent_time);
            if (m_BytesSend == (_qword)-1)
            {
                m_BytesSend = 0;
            }
            m_BytesSend += r;
        }
        m_bytesTransferred -= r;
        return r;
    }

#ifdef TOOLSLIB_IO_PROFILE
    if (m_domain == AF_INET)
    {
        ++g_nTcp4SendIO;
    }
    else
    {
        ++g_nTcp6SendIO;
    }
#endif

    m_pSession && ++m_pSession->refCount;
    m_bSend = true;

    IOContext* ctx = m_wb2 ? m_wb2->Reuse() : AllocateIOContext();
    if (!ctx)
    {
        CloseByException("buff");
    }
    ctx->m_pSock = this;
    ctx->m_pSession = m_pSession;
    ctx->m_pBuf = wb;
    ctx->opType = OP_WRITE;
    ctx->wsaBuf.len = (ULONG)Size;
    ctx->wsaBuf.buf = (char *)Buffer;
    ctx->bytesSent = 0;
    ctx->flags = 0;
    m_pSession && m_pSession->AddOverCtx(ctx, this);
    m_wb2 = ctx;
    //__utf8_printf(">W2 sIOPool.m_Ref=%d, sIOPool.m_TotalCount=%d, CMaaIOCPTcpSocket2::tot=%d\n", (int)sIOPool.m_Ref, (int)sIOPool.m_TotalCount, (int)CMaaIOCPTcpSocket2::GetAllocator().GetTotalCount());
    if (WSASend(m_Socket, &m_wb2->wsaBuf, 1, &m_wb2->bytesSent, 0, &m_wb2->overlapped, NULL) == SOCKET_ERROR)
    {
        if (WSAGetLastError() != WSA_IO_PENDING)
        {
            //__utf8_printf("++send: err// m_pSession && --m_pSession->refCount;\n");
            if (m_pSession)
            {
                --m_pSession->refCount;
                m_pSession->RemoveWCtx(m_wb2);
            }
            else // impossible
            {
                FreeIOContext(m_wb2);
            }
            m_wb2 = nullptr;
            //__utf8_printf(">W3 sIOPool.m_Ref=%d, sIOPool.m_TotalCount=%d, CMaaIOCPTcpSocket2::tot=%d\n", (int)sIOPool.m_Ref, (int)sIOPool.m_TotalCount, (int)CMaaIOCPTcpSocket2::GetAllocator().GetTotalCount());
            //Notify_Error();
            ResetByException("send()");
        }
    }
    return 0;
}
//---------------------------------------------------------------------------
int CMaaIOCPTcpSocket::RecvData(void* Buffer, int Size)
{
#ifdef TOOLSLIB_IO_PROFILE
    if (m_domain == AF_INET)
    {
        ++g_nTcp4RecvIO;
    }
    else
    {
        ++g_nTcp6RecvIO;
    }
#endif
    const int r = recv(m_Socket, (char*)Buffer, Size, 0);
    if (r < 0)
    {
        if (WSAGetLastError() != WSAEWOULDBLOCK)
        {
            ResetByException("recv()");
        }
    }
    else if (r)
    {
        //UpdateHrTime(e_fds_last_receive_time);
        if (m_BytesRecv == (_qword)-1)
        {
            m_BytesRecv = 0;
        }
        m_BytesRecv += r;
    }
    return r;
}
//---------------------------------------------------------------------------
int CMaaIOCPTcpSocket::Connect(_IP Ip, _Port Port)
{
    if (GetDomainSock() == AF_INET6)
    {
        Error("Connect() on IPv6 socket called");
    }
    m_s.m_sin.sin_family = AF_INET;
    m_s.m_sin.sin_port = htons(Port);
    m_s.m_sin.sin_addr.s_addr = htonl(Ip);

    if (!m_pSession)
    {
        CMaaString txt;
        txt.Format("connect (%I, %d): !m_pSession", Ip, Port);
        Error(txt);
        return -1;
    }

    //CMaaIOCP::CMaaIOCPSession* pSession = (CMaaIOCP::CMaaIOCPSession*)m_pSession;
    m_io_connect.overlapped.Internal = (ULONG_PTR)OP_CONNECT;
    m_io_connect.opType = OP_CONNECT;
    int x = ++m_pSession->refCount;
    //__utf8_printf("m_pSession: %p->refCount=%d\n", m_pSession, x);

    //SOCKET s = newSession->serverSock->m_Socket;
    if (!gfnConnectEx(m_Socket, (const sockaddr*)&m_s.m_sin, (int)sizeof(m_s.m_sin), NULL, 0, NULL, &m_io_connect.overlapped) && WSAGetLastError() != ERROR_IO_PENDING)
    {
        //try
        {
            //pSession->CloseSockets();
            CMaaString txt;
            txt.Format("connect (%I, %d)", Ip, Port);
            ResetByException(txt);
        }
        //catch (...)
        //{
        //}
        //pSession->Release();
        return -1;
    }

    return 0;
}
//---------------------------------------------------------------------------
int CMaaIOCPTcpSocket::Connect(const char* DnsName, _Port Port)
{
    const _IP Ip = GetHostByName(DnsName, &Port);
    return Connect(Ip, Port);
}
//---------------------------------------------------------------------------
int CMaaIOCPTcpSocket::Connect(const CMaaString & DnsName, _Port Port)
{
    const _IP Ip = GetHostByName((const char*)DnsName.Str0Copy(), &Port);
    return Connect(Ip, Port);
}
//---------------------------------------------------------------------------
int CMaaIOCPTcpSocket::AsyncConnect(_IP Ip, _Port Port)
{
    //ChangeFdModeEx(eConnect | eExept);
    Connect(Ip, Port);
    return 1;
}
//---------------------------------------------------------------------------
int CMaaIOCPTcpSocket::Detect64(const CMaaString & DnsName_Port, CMaaString * pDnsName_Port) noexcept
{
    if (pDnsName_Port)
    {
        *pDnsName_Port = DnsName_Port;
    }
#ifndef TOOLSLIB_USE_IPV6
    return AF_INET;
#else
    {
        _IP6 tmp;
        if (CMaaIpToLongEx46(DnsName_Port, tmp.ptr(), ":") >= 0)
        {
            bool b;
            tmp.v4(&b);
            return b ? AF_INET : AF_INET6;
        }
        else
        {
            _Port Port = 0;
            _IP Ip = 0;
            try
            {
                /*const _byte* Ip6 =*/ GetHostByName6(tmp.ptr(), DnsName_Port, &Port);
                bool b;
                Ip = tmp.v4(&b);
                if (!b)
                {
                    if (pDnsName_Port)
                    {
                        pDnsName_Port->Format("[%J]:%d", tmp.ptr(), (int)Port);
                    }
                    return AF_INET6;
                }
                if (pDnsName_Port)
                {
                    pDnsName_Port->Format("[%I]:%d", Ip, (int)Port);
                }
                return AF_INET;
            }
            catch (...)
            {
            }
            try
            {
                Ip = GetHostByName(DnsName_Port, &Port);
                if (pDnsName_Port)
                {
                    pDnsName_Port->Format("[%I]:%d", Ip, (int)Port);
                }
                return AF_INET;
            }
            catch (...)
            {
            }
        }
    }
    return -1;
#endif
}
//---------------------------------------------------------------------------
int CMaaIOCPTcpSocket::Detect46(const CMaaString & DnsName_Port, CMaaString * pDnsName_Port) noexcept
{
    if (pDnsName_Port)
    {
        *pDnsName_Port = DnsName_Port;
    }
#ifndef TOOLSLIB_USE_IPV6
    return AF_INET;
#else
    {
        _IP6 tmp;
        if (CMaaIpToLongEx46(DnsName_Port, tmp.ptr(), ":") >= 0)
        {
            bool b;
            tmp.v4(&b);
            return b ? AF_INET : AF_INET6;
        }
        else
        {
            _Port Port = 0;
            _IP Ip = 0;
            try
            {
                Ip = GetHostByName(DnsName_Port, &Port);
                if (pDnsName_Port)
                {
                    pDnsName_Port->Format("[%I]:%d", Ip, (int)Port);
                }
                return AF_INET;
            }
            catch (...)
            {
            }
            try
            {
                /*const _byte* Ip6 =*/ GetHostByName6(tmp.ptr(), DnsName_Port, &Port);
                bool b;
                Ip = tmp.v4(&b);
                if (!b)
                {
                    if (pDnsName_Port)
                    {
                        pDnsName_Port->Format("[%J]:%d", tmp.ptr(), (int)Port);
                    }
                    return AF_INET6;
                }
                if (pDnsName_Port)
                {
                    pDnsName_Port->Format("[%I]:%d", Ip, (int)Port);
                }
                return AF_INET;
            }
            catch (...)
            {
            }
        }
    }
    return -1;
#endif
}
#ifdef TOOLSLIB_USE_IPV6
int CMaaIOCPTcpSocket::Connect6(const _byte * Ip6, _Port Port)
{
    if (GetDomainSock() != AF_INET6)
    {
        Error("Connect() on not IPv6 socket called");
    }
    m_s.m_sin6.sin6_family = AF_INET6;
    m_s.m_sin6.sin6_port = htons(Port);
    memcpy(m_s.m_sin6.sin6_addr.s6_addr, Ip6, 16);

    if (!m_pSession)
    {
        CMaaString txt;
        txt.Format("connect (%J, %d): !m_pSession", Ip6, Port);
        Error(txt);
        return -1;
    }

    //CMaaIOCP::CMaaIOCPSession* pSession = (CMaaIOCP::CMaaIOCPSession*)m_pSession;
    m_io_connect.overlapped.Internal = (ULONG_PTR)OP_CONNECT;
    m_io_connect.opType = OP_CONNECT;
    int x = ++m_pSession->refCount;
    //__utf8_printf("m_pSession: ++%p->refCount=%d\n", m_pSession, x);

    //SOCKET s = newSession->serverSock->m_Socket;
    if (!gfnConnectEx(m_Socket, (const sockaddr*)&m_s.m_sin6, (int)sizeof(m_s.m_sin6), NULL, 0, NULL, &m_io_connect.overlapped) && WSAGetLastError() != ERROR_IO_PENDING)
    {
        //try
        {
            //pSession->CloseSockets();
            CMaaString txt;
            txt.Format("connect (%J, %d)", Ip6, Port);
            ResetByException(txt);
        }
        //catch (...)
        //{
        //}
        //pSession->Release();
        return -1;
    }
    return 0;
}
//---------------------------------------------------------------------------
int CMaaIOCPTcpSocket::Connect6(const char* DnsName, _Port Port)
{
    _byte b[16];
    _byte* Ip6 = GetHostByName6(b, DnsName, &Port);
    return Connect6(Ip6, Port);
}
//---------------------------------------------------------------------------
int CMaaIOCPTcpSocket::Connect6(const CMaaString & DnsName, _Port Port)
{
    _byte b[16];
    _byte* Ip6 = GetHostByName6(b, (const char*)DnsName.Str0Copy(), &Port);
    return Connect6(Ip6, Port);
}
//---------------------------------------------------------------------------
int CMaaIOCPTcpSocket::AsyncConnect6(const _byte * Ip6, _Port Port)
{
    //ChangeFdModeEx(eConnect | eExept);
    Connect6(Ip6, Port);
    return 1;
}
//---------------------------------------------------------------------------
int CMaaIOCPTcpSocket::AsyncConnect6(const char* DnsName, _Port Port)
{
    //ChangeFdModeEx(eConnect | eExept);
    Connect6(DnsName, Port);
    return 1;
}
//---------------------------------------------------------------------------
int CMaaIOCPTcpSocket::AsyncConnect6(const CMaaString & DnsName, _Port Port)
{
    //ChangeFdModeEx(eConnect | eExept);
    Connect6(DnsName, Port);
    return 1;
}
//---------------------------------------------------------------------------
#endif //#ifdef TOOLSLIB_USE_IPV6
//---------------------------------------------------------------------------
int CMaaIOCPTcpSocket::AsyncConnect(const char* DnsName, _Port Port)
{
    //ChangeFdModeEx(eConnect | eExept);
    Connect(DnsName, Port);
    return 1;
}
//---------------------------------------------------------------------------
int CMaaIOCPTcpSocket::AsyncConnect(const CMaaString & DnsName, _Port Port)
{
    //ChangeFdModeEx(eConnect | eExept);
    Connect(DnsName, Port);
    return 1;
}
//---------------------------------------------------------------------------
int CMaaIOCPTcpSocket::Bind(_Port Port, _IP Ip, bool bReuse)
{
    if (GetDomainSock() == AF_INET6)
    {
        Error("Bind() on IPv6 socket called");
    }
    m_s.m_sin.sin_family = AF_INET;
    m_s.m_sin.sin_port = htons(Port);
    m_s.m_sin.sin_addr.s_addr = htonl(Ip);
    if (bReuse)
    {
#ifndef __unix__
        BOOL On = true;
#define P_PARAM (const char *)
#else
        int On = 1;
#define P_PARAM
#endif
        setsockopt(m_Socket, SOL_SOCKET, SO_REUSEADDR, P_PARAM & On, sizeof(On));
    }
    if (::bind(m_Socket, (struct sockaddr*)&m_s.m_sin, sizeof(m_s.m_sin))) // == SOCKET_ERROR)
    {
        Error("bind ()");
        return 2;
    }
    socklen_t len = sizeof(m_s.m_sin);
    if (getsockname(m_Socket, (struct sockaddr*)&m_s.m_sin, &len))
    {
        Error("getsockname()");
        return 22;
    }
    //SetAcceptFlag();
    return 0;
}
//---------------------------------------------------------------------------
#ifdef TOOLSLIB_USE_IPV6
int CMaaIOCPTcpSocket::Bind6(_Port Port, const _byte * Ip6, bool bReuse)
{
    if (GetDomainSock() != AF_INET6)
    {
        Error("Bind() on not IPv6 socket called");
    }

    //__utf8_printf("Bind6(%d, %J, %s)\n", Port, Ip6, bReuse ? "true" : "false");

    m_s.m_sin6.sin6_family = AF_INET6;
    m_s.m_sin6.sin6_port = htons(Port);
    if (Ip6)
    {
        memcpy(m_s.m_sin6.sin6_addr.s6_addr, Ip6, 16);
    }
    else
    {
        memset(m_s.m_sin6.sin6_addr.s6_addr, 0, 16);
    }
    if (bReuse)
    {
#ifndef __unix__
        BOOL On = true;
#define P_PARAM (const char *)
#else
        int On = 1;
#define P_PARAM
#endif
        setsockopt(m_Socket, SOL_SOCKET, SO_REUSEADDR, P_PARAM & On, sizeof(On));
    }
    if (::bind(m_Socket, (struct sockaddr*)&m_s.m_sin6, sizeof(m_s.m_sin6))) // == SOCKET_ERROR)
    {
        Error("bind ()");
        return 2;
    }
    socklen_t len = sizeof(m_s.m_sin6);
    if (getsockname(m_Socket, (struct sockaddr*)&m_s.m_sin6, &len))
    {
        Error("getsockname()");
        return 22;
    }
    //SetAcceptFlag();
    return 0;
}
//---------------------------------------------------------------------------
int CMaaIOCPTcpSocket::Bind6(const CMaaString& strIpPort, bool bReuse)
{
    _IP6 BindIp;
    int Port = 0;
    const int trailer_pos = CMaaIpToLongEx(strIpPort, BindIp.ptr(), ":");
    strIpPort.RefMid(trailer_pos > 0 ? trailer_pos + 1 : 1).sscanfInt(&Port);
    return Bind6(Port, BindIp.const_ptr(), strIpPort.LastChar() == 'r');
}
#endif //#ifdef TOOLSLIB_USE_IPV6
//---------------------------------------------------------------------------
int CMaaIOCPTcpSocket::Bind(const CMaaString& strIpPort, bool bReuse)
{
    _IP BindIp = 0;
    int Port = 0;
    const int trailer_pos = CMaaIpToLongEx(strIpPort, &BindIp, ":");
    strIpPort.RefMid(trailer_pos > 0 ? trailer_pos + 1 : 1).sscanfInt(&Port);
    return Bind(Port, BindIp, strIpPort.LastChar() == 'r');
}
//---------------------------------------------------------------------------
int CMaaIOCPTcpSocket::GetBindedPort()
{
    if (GetDomainSock() == AF_INET6)
    {
        socklen_t len = sizeof(m_s.m_sin6);
        if (getsockname(m_Socket, (struct sockaddr*)&m_s.m_sin6, &len))
        {
            Error("getsockname()");
            return 22;
        }
        return ntohs(m_s.m_sin6.sin6_port);
    }

    socklen_t len = sizeof(m_s.m_sin);
    if (getsockname(m_Socket, (struct sockaddr*)&m_s.m_sin, &len))
    {
        Error("getsockname()");
        return 22;
    }
    return ntohs(m_s.m_sin.sin_port);
}
//---------------------------------------------------------------------------
bool CMaaIOCPTcpSocket::GetConnInfo(_IP * pLocalIp, _Port * pLocalPort, _IP * pRemoteIp, _Port * pRemotePort, bool bThrow)
{
    bool Ret = (pLocalIp || pLocalPort || pRemoteIp || pRemotePort);
    struct sockaddr_in s;
    socklen_t len;
    if (pLocalIp || pLocalPort)
    {
        memset(&s, 0, sizeof(s));
        len = sizeof(s);
        if (getsockname(m_Socket, (struct sockaddr*)&s, &len))
        {
            if (bThrow)
            {
                Error("getsockname()");
            }
            Ret = false;
        }
        else
        {
            if (pLocalIp)
            {
                *pLocalIp = ntohl(s.sin_addr.s_addr);
            }
            if (pLocalPort)
            {
                *pLocalPort = ntohs(s.sin_port);
            }
        }
    }
    if (pRemoteIp || pRemotePort)
    {
        memset(&s, 0, sizeof(s));
        len = sizeof(s);
        if (getpeername(m_Socket, (struct sockaddr*)&s, &len))
        {
            if (bThrow)
            {
                Error("getpeername()");
            }
            Ret = false;
        }
        else
        {
            if (pRemoteIp)
            {
                *pRemoteIp = ntohl(s.sin_addr.s_addr);
            }
            if (pRemotePort)
            {
                *pRemotePort = ntohs(s.sin_port);
            }
        }
    }
    return Ret;
}
//---------------------------------------------------------------------------
#ifdef TOOLSLIB_USE_IPV6
bool CMaaIOCPTcpSocket::GetConnInfo6(_byte * pLocalIp, _Port * pLocalPort, _byte * pRemoteIp, _Port * pRemotePort, bool bThrow)
{
    bool Ret = (pLocalIp || pLocalPort || pRemoteIp || pRemotePort);
    struct sockaddr_in6 s;
    socklen_t len;
    if (pLocalIp || pLocalPort)
    {
        memset(&s, 0, sizeof(s));
        len = sizeof(s);
        if (getsockname(m_Socket, (struct sockaddr*)&s, &len))
        {
            if (bThrow)
            {
                Error("getsockname()");
            }
            Ret = false;
        }
        else
        {
            if (pLocalIp)
            {
                memcpy(pLocalIp, s.sin6_addr.s6_addr, 16);
            }
            if (pLocalPort)
            {
                *pLocalPort = ntohs(s.sin6_port);
            }
        }
    }
    if (pRemoteIp || pRemotePort)
    {
        memset(&s, 0, sizeof(s));
        len = sizeof(s);
        if (getpeername(m_Socket, (struct sockaddr*)&s, &len))
        {
            if (bThrow)
            {
                Error("getpeername()");
            }
            Ret = false;
        }
        else
        {
            if (pRemoteIp)
            {
                memcpy(pRemoteIp, s.sin6_addr.s6_addr, 16);
            }
            if (pRemotePort)
            {
                *pRemotePort = ntohs(s.sin6_port);
            }
        }
    }
    return Ret;
}
//---------------------------------------------------------------------------
int CMaaIOCPTcpSocket::Notify_Accepted(_IP IpFrom, _Port Port)
{
    InitCounters();
    if (!m_pSession->PostRead(this))
    {
        CloseByException("PostRead()");
    }
    return 0;
}
//---------------------------------------------------------------------------
int CMaaIOCPTcpSocket::Notify_Accepted6(_byte* Ip6From, _Port Port)
{
    InitCounters();
    if (!m_pSession->PostRead(this))
    {
        CloseByException("PostRead()");
    }
    return 0;
}
//---------------------------------------------------------------------------
_byte* CMaaIOCPSocket::GetLocalHostIp6(_byte * RetIp)
{
    char txt[256];
    txt[0] = 0;
    gethostname(txt, sizeof(txt));
#ifdef _WIN32
    CMaaString buffer;
    CMaaHe1* h = CMaa_gethostbyname2(txt, buffer);
    if (!*txt)
    {
        strcpy(txt, "<unknown>");
    }
    if (!h)
    {
        CMaaString msg;
        msg.Format("gethostbyname(\"%s\")", txt);
        throw XTOOIOCPSockDnsErr(msg, nullptr, "CMaaIOCPSocket::GetLocalHostIp()");
        //StaticError("gethostbyname() in CMaaIOCPSocket::GetLocalHostIp()");
        //memset(RetIp, 0, sizeof(RetIp);
        return nullptr;//RetIp; // 1? // !!!!!!!!!2017
    }
    /*
     printf("Host name: %s", txt);
     if   ( h -> h_name )
     {
          printf ( " (%s)", h -> h_name );
     }
     printf ( "\n" );
     int i;
     for   ( i = 0; h -> h_aliases [ i ] != nullptr; i++ )
     {
          printf ( "Alias: %s\n", h -> h_aliases [ i ] );
     }
     for   ( i = 0; h -> h_addr_list [ i ] != nullptr; i++ )
     {
          printf ( "IP address: %s\n", CMaaIpToText ( htonl ( * ( _IP * ) h -> h_addr_list [ i ] ) ) );
     }
     */
    memcpy(RetIp, h->h_addr_list[0], 16);
#else
    struct hostent* h = gethostbyname2(txt, AF_INET6);
    if (!*txt)
    {
        strcpy(txt, "<unknown>");
    }
    if (!h)
    {
        CMaaString msg;
        msg.Format("gethostbyname(\"%s\")", txt);
        throw XTOOIOCPSockDnsErr(msg, nullptr, "CMaaIOCPSocket::GetLocalHostIp()");
        //StaticError("gethostbyname() in CMaaIOCPSocket::GetLocalHostIp ()");
        //memset(RetIp, 0, sizeof(RetIp);
        return nullptr;//RetIp; // 1? // !!!!!!!!!2017
    }
    /*
     printf("Host name: %s", txt);
     if   ( h -> h_name )
     {
          printf ( " (%s)", h -> h_name );
     }
     printf ( "\n" );
     int i;
     for   ( i = 0; h -> h_aliases [ i ] != nullptr; i++ )
     {
          printf ( "Alias: %s\n", h -> h_aliases [ i ] );
     }
     for   ( i = 0; h -> h_addr_list [ i ] != nullptr; i++ )
     {
          printf ( "IP address: %s\n", CMaaIpToText ( htonl ( * ( _IP * ) h -> h_addr_list [ i ] ) ) );
     }
     */
    memcpy(RetIp, h->h_addr_list[0], 16);
#endif
    return RetIp;
}
#endif // #ifdef TOOLSLIB_USE_IPV6
//---------------------------------------------------------------------------
_IP CMaaIOCPSocket::GetLocalHostIp()
{
    char txt[256];
    txt[0] = 0;
    gethostname(txt, sizeof(txt));
    struct hostent* h = gethostbyname(txt);
    if (!*txt)
    {
        strcpy(txt, "<unknown>");
    }
    if (!h)
    {
        CMaaString msg;
        msg.Format("gethostbyname(\"%s\")", txt);
        throw XTOOIOCPSockDnsErr(msg, nullptr, "CMaaIOCPSocket::GetLocalHostIp()");
        //StaticError("gethostbyname () in CMaaIOCPSocket::GetLocalHostIp()" );
        return 1; // 1?
    }
    /*
     printf("Host name: %s", txt);
     if   ( h -> h_name )
     {
          printf ( " (%s)", h -> h_name );
     }
     printf ( "\n" );
     int i;
     for   ( i = 0; h -> h_aliases [ i ] != nullptr; i++ )
     {
          printf ( "Alias: %s\n", h -> h_aliases [ i ] );
     }
     for   ( i = 0; h -> h_addr_list [ i ] != nullptr; i++ )
     {
          printf ( "IP address: %s\n", CMaaIpToText ( htonl ( * ( _IP * ) h -> h_addr_list [ i ] ) ) );
     }
     */
    return htonl(*(_IP*)h->h_addr_list[0]);
}
//---------------------------------------------------------------------------
const char* CMaaIOCPSocket::GetLocalHostName() noexcept
{
    static char txt[1024];
    txt[0] = 0;
    gethostname(txt, sizeof(txt));
    //struct hostent * h = gethostbyname ( txt );
    if (!*txt)
    {
        strcpy(txt, "<unknown>");
    }
    return txt;
}
//---------------------------------------------------------------------------
void CMaaIOCPSocket::SetNonBlockingMode()
{
#ifdef __unix__
    int flags = fcntl(m_Socket, F_GETFL);
    if (flags != -1)
    {
        if (fcntl(m_Socket, F_SETFL, flags | O_NONBLOCK))
        {
            Error("CMaaIOCPSocket::SetNonBlockingMode() fcntl F_SETFL");
            //Error("fcntl F_SETFL O_NONBLOCK failed");
        }
    }
    else
    {
        Error("CMaaIOCPSocket::SetNonBlockingMode() fcntl F_GETFL");
    }
#else
    const long cmd = FIONBIO;
    u_long IsNonBlocking = 1;     // zero for disabling
    if (ioctlsocket(m_Socket, cmd, &IsNonBlocking))
    {
        Error("CMaaIOCPSocket::SetNonBlockingMode()");
    }
#endif
}
//---------------------------------------------------------------------------
int CMaaIOCPTcpSocket::Listen(int PendingAccepts, int QueenDepth)
{
    if (listen(m_Socket, QueenDepth)) // == SOCKET_ERROR)
    {
        Error("listen ()");
        return 3;
    }
    CreateIoCompletionPort((HANDLE)m_Socket, gpIOCPSockThread->m_hIOCP, (ULONG_PTR)0, 0);
    PendingAccepts = PendingAccepts > 0 ? PendingAccepts : 32;
    m_pAcceptContext = TL_NEW AcceptContext[PendingAccepts];
    if (!m_pAcceptContext)
    {
        Error("new AcceptContext[]");
    }
    memset(m_pAcceptContext, 0, PendingAccepts * sizeof(AcceptContext)); // opt
    for (int i = 0; i < PendingAccepts; i++)
    {
        AcceptContext &a = m_pAcceptContext[i];
        a.opType = OP_ACCEPT;
        a.listenSock = this; // m_Socket;
        a.acceptSock = nullptr; // INVALID_SOCKET;
        PostNewAccept(a);
    }

    return 0;
}
//---------------------------------------------------------------------------

//---------------------------------------------------------------------------
CMaaIOCPUdpSocket::CMaaIOCPUdpSocket(CMaaIOCPSession* pSession, int domain)
:   CMaaIOCPSocket(pSession, domain, SOCK_DGRAM, IPPROTO_UDP)
{
    memset(&m_s, 0, sizeof(m_s));

    // Отключаем WSAECONNRESET (критично для UDP IOCP)
    BOOL bNewBehavior = FALSE;
    DWORD dwBytesReturned = 0;
    WSAIoctl(m_Socket, SIO_UDP_CONNRESET, &bNewBehavior, sizeof(bNewBehavior), nullptr, 0, &dwBytesReturned, nullptr, nullptr);
    if (pSession)
    {
        int x = ++pSession->refCount;
        //__utf8_printf("[%d] pSession: ++%p->refCount=%d\n", __LINE__, pSession, x);
    }
}
//---------------------------------------------------------------------------
CMaaIOCPUdpSocket::~CMaaIOCPUdpSocket()
{
    if (m_Socket != INVALID_SOCKET)
    {
        closesocket(m_Socket); m_Socket = INVALID_SOCKET;
        if (m_pSession)
        {
            m_pSession->NullCtxBySock(this);
            m_pSession->Release();
        }
    }
}
//---------------------------------------------------------------------------
#if 0
void CMaaIOCPUdpSocket::Send(const void* pBuffer, int BufferSize, _IP Ip, _Port Port)
{
#ifdef TOOLSLIB_IO_PROFILE
    ++g_nUdp4SendIO;
#endif
    m_s.m_sin.sin_family = AF_INET;
    m_s.m_sin.sin_port = htons(Port);
    m_s.m_sin.sin_addr.s_addr = htonl(Ip);
    const int Ret = sendto(m_Socket, (char*)pBuffer, BufferSize, 0, (struct sockaddr*)&m_s.m_sin, sizeof(m_s.m_sin));

#ifdef TL_EPOLL
    const int e = Ret < 0 ? errno : 0;
#ifndef TL_UDP_EPOLLET
    m_pFdSockets->ResetRAState(this, eWrite);
#endif
#endif
    if (Ret < 0) // == SOCKET_ERROR)
    {
#ifdef TL_UDP_EPOLLET
        if (e == EAGAIN)
        {
            m_pFdSockets->ResetRAState(this, eWrite);
        }
#endif
        Error("sendto()");
    }
    else
    {
        UpdateHrTime(e_fds_last_sent_time);
    }
}
//---------------------------------------------------------------------------
#ifdef TOOLSLIB_USE_IPV6
void CMaaIOCPUdpSocket::Send6(const void* pBuffer, int BufferSize, const _byte* Ip6, _Port Port)
{
#ifdef TOOLSLIB_IO_PROFILE
    ++g_nUdp6SendIO;
#endif
    m_s.m_sin6.sin6_family = AF_INET6;
    m_s.m_sin6.sin6_port = htons(Port);
    memcpy(m_s.m_sin6.sin6_addr.s6_addr, Ip6, 16);
    const int Ret = sendto(m_Socket, (char*)pBuffer, BufferSize, 0, (struct sockaddr*)&m_s.m_sin6, sizeof(m_s.m_sin6));

#ifdef TL_EPOLL
    const int e = Ret < 0 ? errno : 0;
#ifndef TL_UDP_EPOLLET
    m_pFdSockets->ResetRAState(this, eWrite);
#endif
#endif
    if (Ret < 0) // == SOCKET_ERROR)
    {
#ifdef TL_UDP_EPOLLET
        if (e == EAGAIN)
        {
            m_pFdSockets->ResetRAState(this, eWrite);
        }
#endif
        Error("sendto()");
    }
    else
    {
        UpdateHrTime(e_fds_last_sent_time);
    }
}
#endif
//---------------------------------------------------------------------------
CMaaIOCPUdpClient::CMaaIOCPUdpClient(CMaaIOCPSession* pSession, _Port Port, _IP Ip)
:   CMaaIOCPUdpSocket(pSession),
    m_Port(Port),
    m_Ip(Ip)
{
}
//---------------------------------------------------------------------------
CMaaIOCPUdpClient::CMaaIOCPUdpClient(CMaaIOCPSession* pSession, _Port Port, const char* DnsName)
:   CMaaIOCPUdpSocket(pSession),
    m_Port(Port)
{
    m_Ip = GetHostByName(DnsName);
}
//---------------------------------------------------------------------------
CMaaIOCPUdpClient::CMaaIOCPUdpClient(CMaaIOCPSession* pSession)
:   CMaaIOCPUdpSocket(pSession),
    m_Port(0),
    m_Ip(0)
{
}
//---------------------------------------------------------------------------
void CMaaIOCPUdpClient::Send(const void* pBuffer, int BufferSize)
{
    CMaaIOCPUdpSocket::Send(pBuffer, BufferSize, m_Ip, m_Port);
}
//---------------------------------------------------------------------------
void CMaaIOCPUdpClient::Send(const void* pBuffer, int BufferSize, _IP Ip)
{
    CMaaIOCPUdpSocket::Send(pBuffer, BufferSize, Ip, m_Port);
}
//---------------------------------------------------------------------------

//---------------------------------------------------------------------------
CMaaIOCPUdpBroadcast::CMaaIOCPUdpBroadcast(CMaaIOCPSession* pSession, _Port Port)
:   CMaaIOCPUdpClient(pSession, Port, (_IP)0)
{
    // Variable to set the broadcast option with setsockopt ().
    BOOL fBroadcast = 1;//TRUE;

    if (setsockopt(m_Socket, SOL_SOCKET, SO_BROADCAST, (char*)&fBroadcast, sizeof(BOOL))) // == SOCKET_ERROR)
    {
        Error("setsockopt()");
    }
}
//---------------------------------------------------------------------------
void CMaaIOCPUdpBroadcast::Send(const void* pBuffer, int BufferSize)
{
    CMaaIOCPUdpClient::Send(pBuffer, BufferSize, INADDR_BROADCAST);
}
//---------------------------------------------------------------------------
void CMaaIOCPUdpBroadcast::Send(const void* pBuffer, int BufferSize, _Port Port)
{
    CMaaIOCPUdpSocket::Send(pBuffer, BufferSize, INADDR_BROADCAST, Port);
}
//---------------------------------------------------------------------------
#endif

//---------------------------------------------------------------------------
CMaaIOCPUdpServer::CMaaIOCPUdpServer(CMaaIOCPSession* pSession, _Port Port, _IP BindIp, bool bReuse)
:   CMaaIOCPUdpSocket(pSession)
{
    m_s.m_sin.sin_family = AF_INET;
    m_s.m_sin.sin_port = htons(Port);
    m_s.m_sin.sin_addr.s_addr = htonl(BindIp);

    /*
    if (bReuse)
    {
#ifndef __unix__
        BOOL On = true;
        //#define P_PARAM (const char *)
#else
        int On = 1;
        //#define P_PARAM
#endif
        setsockopt(m_Socket, SOL_SOCKET, SO_REUSEADDR, P_PARAM & On, sizeof(On));
    }
    */

    if (::bind(m_Socket, (struct sockaddr*)&m_s.m_sin, sizeof(m_s.m_sin))) // == SOCKET_ERROR)
    {
        Error("bind()");
    }
    CreateIoCompletionPort((HANDLE)m_Socket, gpIOCPSockThread->m_hIOCP, 0, 0);
}
//---------------------------------------------------------------------------
CMaaIOCPUdpServer::CMaaIOCPUdpServer(CMaaIOCPSession* pSession, _Port Port, const _IP6 &BindIp, bool bReuse)
:   CMaaIOCPUdpSocket(pSession, AF_INET6)
{
    m_s.m_sin6.sin6_family = AF_INET6;
    m_s.m_sin6.sin6_port = htons(Port);
    memcpy(m_s.m_sin6.sin6_addr.s6_addr, BindIp.const_ptr(), 16);

    /*
    if (bReuse)
    {
#ifndef __unix__
        BOOL On = true;
        //#define P_PARAM (const char *)
#else
        int On = 1;
        //#define P_PARAM
#endif
        setsockopt(m_Socket, SOL_SOCKET, SO_REUSEADDR, P_PARAM & On, sizeof(On));
    }
    */

    // Запрещаем прием IPv4 через IPv6-сокет, так как у нас есть отдельный IPv4-сокет
    DWORD v6only = 1;
    setsockopt(m_Socket, IPPROTO_IPV6, IPV6_V6ONLY, (const char*)&v6only, sizeof(v6only));

    if (::bind(m_Socket, (struct sockaddr*)&m_s.m_sin6, sizeof(m_s.m_sin6))) // == SOCKET_ERROR)
    {
        Error("bind()");
    }
    CreateIoCompletionPort((HANDLE)m_Socket, gpIOCPSockThread->m_hIOCP, 0, 0);
}
// Вспомогательная функция запуска асинхронного чтения
void CMaaIOCPUdpServer::PostRecv()
{
    IOContextUdp * ctx = new IOContextUdp;
    if (!ctx)
    {
        Error("PostRecv() - new");
    }
    ctx->opType = OP_RECVFROM;
    ctx->m_pSession = m_pSession;
    ctx->pSock = this;

    m_pSession->m_CtxList.AddAtBack(ctx);
    int res = WSARecvFrom(m_Socket, &ctx->wsaBuf, 1, nullptr, &ctx->flags, (sockaddr*)&ctx->remoteAddr, &ctx->remoteAddrLen, &ctx->overlapped, nullptr);

    if (res == SOCKET_ERROR && WSAGetLastError() != WSA_IO_PENDING)
    {
        m_pSession->RemoveRCtx(ctx);
        Error("PostRecv(): WSARecvFrom()");
    }
    else
    {
        ++m_PendingRecv;
    }
}
// Вспомогательная функция запуска асинхронной отправки
void CMaaIOCPUdpSocket::PostSend(const void* data, int len, _IP Ip, _Port Port)
{
    IOContextUdp* ctx = new IOContextUdp;
    if (!ctx)
    {
        Error("PostSend() - new");
    }
    ctx->opType = OP_SENDTO;
    ctx->m_pSession = m_pSession;
    ctx->pSock = this;

    memcpy(ctx->data, data, len);
    ctx->wsaBuf.len = len;

#ifdef TOOLSLIB_IO_PROFILE
    ++g_nUdp4SendIO;
#endif
    m_s.m_sin.sin_family = AF_INET;
    m_s.m_sin.sin_port = htons(Port);
    m_s.m_sin.sin_addr.s_addr = htonl(Ip);

    m_pSession->m_CtxList.AddAtBack(ctx);
    const int res = WSASendTo(m_Socket, &ctx->wsaBuf, 1, nullptr, 0, (struct sockaddr*)&m_s.m_sin, sizeof(m_s.m_sin), &ctx->overlapped, nullptr);
    if (res == SOCKET_ERROR && WSAGetLastError() != WSA_IO_PENDING)
    {
        m_pSession->RemoveWCtx(ctx);
        Error("PostSend(): WSASendTo()");
    }
    else
    {
        ++m_PendingSend;
        //UpdateHrTime(e_fds_last_sent_time);
    }
}
// Вспомогательная функция запуска асинхронной отправки
void CMaaIOCPUdpSocket::PostSend6(const void* data, int len, const _IP6 &Ip6, _Port Port)
{
    IOContextUdp* ctx = new IOContextUdp;
    if (!ctx)
    {
        Error("PostSend6() - new");
    }
    ctx->opType = OP_SENDTO;
    ctx->m_pSession = m_pSession;
    ctx->pSock = this;

    memcpy(ctx->data, data, len);
    ctx->wsaBuf.len = len;

#ifdef TOOLSLIB_IO_PROFILE
    ++g_nUdp6SendIO;
#endif
    m_s.m_sin6.sin6_family = AF_INET6;
    m_s.m_sin6.sin6_port = htons(Port);
    memcpy(m_s.m_sin6.sin6_addr.s6_addr, Ip6.const_ptr(), 16);

    m_pSession->m_CtxList.AddAtBack(ctx);
    const int res = WSASendTo(m_Socket, &ctx->wsaBuf, 1, nullptr, 0, (struct sockaddr*)&m_s.m_sin6, sizeof(m_s.m_sin6), &ctx->overlapped, nullptr);
    if (res == SOCKET_ERROR && WSAGetLastError() != WSA_IO_PENDING)
    {
        m_pSession->RemoveWCtx(ctx);
        Error("PostSend6(): WSASendTo()");
    }
    else
    {
        ++m_PendingSend;
        //UpdateHrTime(e_fds_last_sent_time);
    }
}
void CMaaIOCPUdpServer::AddMembership(_IP MulticastAddr /*= CMaaIpAddress(224,0,0,0)*/, _IP InterfaceIpOrIndex /*= 0*/)
{
#ifdef _WIN32
    struct ip_mreq mreq;   // Used in adding or dropping multicasting addresses
    mreq.imr_multiaddr.s_addr = htonl(MulticastAddr);
    mreq.imr_interface.s_addr = htonl(InterfaceIpOrIndex);

    if (setsockopt(m_Socket, IPPROTO_IP, IP_ADD_MEMBERSHIP, (char FAR*) & mreq, sizeof(mreq))) // == SOCKET_ERROR)
    {
        //Error("setsockopt(for IPPROTO_IP, IP_ADD_MEMBERSHIP) failed");
        StaticError("setsockopt(for IPPROTO_IP, IP_ADD_MEMBERSHIP) failed");
    }
#else
    //StaticError("Not implemented");
    //https://www.tenouk.com/Module41c.html
    struct ip_mreq mreq;
    mreq.imr_multiaddr.s_addr = htonl(MulticastAddr);
    mreq.imr_interface.s_addr = htonl(InterfaceIpOrIndex);
    if (setsockopt(m_Socket, IPPROTO_IP, IP_ADD_MEMBERSHIP, (char*)&mreq, sizeof(mreq)) < 0)
    {
        StaticError("setsockopt(for IPPROTO_IP, IP_ADD_MEMBERSHIP) failed");
    }
#endif
}
void CMaaIOCPUdpServer::DropMembership(_IP MulticastAddr /*= CMaaIpAddress(224,0,0,0)*/, _IP InterfaceIpOrIndex /*= 0*/)
{
#ifdef _WIN32
    struct ip_mreq mreq;   // Used in adding or dropping multicasting addresses
    mreq.imr_multiaddr.s_addr = htonl(MulticastAddr);
    mreq.imr_interface.s_addr = htonl(InterfaceIpOrIndex);

    if (setsockopt(m_Socket, IPPROTO_IP, IP_DROP_MEMBERSHIP, (char FAR*) & mreq, sizeof(mreq))) // == SOCKET_ERROR)
    {
        //Error("setsockopt(for IPPROTO_IP, IP_DROP_MEMBERSHIP) failed");
        StaticError("setsockopt(for IPPROTO_IP, IP_DROP_MEMBERSHIP) failed");
    }
#else
    //StaticError("Not implemented");
    //https://www.tenouk.com/Module41c.html
    struct ip_mreq mreq;
    mreq.imr_multiaddr.s_addr = htonl(MulticastAddr);
    mreq.imr_interface.s_addr = htonl(InterfaceIpOrIndex);
    if (setsockopt(m_Socket, IPPROTO_IP, IP_DROP_MEMBERSHIP, (char*)&mreq, sizeof(mreq)) < 0)
    {
        StaticError("setsockopt(for IPPROTO_IP, IP_DROP_MEMBERSHIP) failed");
    }
#endif
}
void CMaaIOCPUdpServer::JoinGroup6(_IP6 MulticastAddr, unsigned int InterfaceIndex)
{
#ifdef _WIN32
    struct ipv6_mreq mreq;   // Used in adding or dropping multicasting addresses
    memcpy(mreq.ipv6mr_multiaddr.s6_addr, MulticastAddr.ptr(), 16);
    mreq.ipv6mr_interface = InterfaceIndex;

    if (setsockopt(m_Socket, IPPROTO_IPV6, IPV6_JOIN_GROUP, (char FAR*) & mreq, sizeof(mreq))) // == SOCKET_ERROR)
    {
        //Error("setsockopt(for IPPROTO_IP, IP_ADD_MEMBERSHIP) failed");
        StaticError("setsockopt(for IPPROTO_IPV6, IPV6_JOIN_GROUP) failed");
    }
#else
    //InterfaceIndex = if_nametoindex("enp3s0"); // 0 on error +errno set
    // TODO: IPv6
    //StaticError("Not implemented");
    //https://www.tenouk.com/Module41c.html
    struct ipv6_mreq mreq;   // Used in adding or dropping multicasting addresses
    memcpy(mreq.ipv6mr_multiaddr.s6_addr, MulticastAddr.ptr(), 16);
    mreq.ipv6mr_interface = InterfaceIndex;
    if (setsockopt(m_Socket, IPPROTO_IPV6, IPV6_JOIN_GROUP, (char*)&mreq, sizeof(mreq)) < 0)
    {
        StaticError("setsockopt(for IPPROTO_IPV6, IPV6_JOIN_GROUP) failed");
    }
#endif
}
void CMaaIOCPUdpServer::LeaveGroup6(_IP6 MulticastAddr, unsigned int InterfaceIndex)
{
#ifdef _WIN32
    struct ipv6_mreq mreq;   // Used in adding or dropping multicasting addresses
    memcpy(mreq.ipv6mr_multiaddr.s6_addr, MulticastAddr.ptr(), 16);
    mreq.ipv6mr_interface = InterfaceIndex;

    if (setsockopt(m_Socket, IPPROTO_IPV6, IPV6_LEAVE_GROUP, (char FAR*) & mreq, sizeof(mreq))) // == SOCKET_ERROR)
    {
        //Error("setsockopt(for IPPROTO_IP, IP_ADD_MEMBERSHIP) failed");
        StaticError("setsockopt(for IPPROTO_IPV6, IPV6_LEAVE_GROUP) failed");
    }
#else
    //InterfaceIndex = if_nametoindex("enp3s0"); // 0 on error +errno set
    // TODO: IPv6
    //StaticError("Not implemented");
    //https://www.tenouk.com/Module41c.html
    struct ipv6_mreq mreq;   // Used in adding or dropping multicasting addresses
    memcpy(mreq.ipv6mr_multiaddr.s6_addr, MulticastAddr.ptr(), 16);
    mreq.ipv6mr_interface = InterfaceIndex;
    if (setsockopt(m_Socket, IPPROTO_IPV6, IPV6_LEAVE_GROUP, (char*)&mreq, sizeof(mreq)) < 0)
    {
        StaticError("setsockopt(for IPPROTO_IPV6, IPV6_LEAVE_GROUP) failed");
    }
#endif
}
void CMaaIOCPUdpServer::SetIpMulticastIfaceAndTTL(_IP IfaceIpOrIfIndex, int ttl) // use Sent//sendto internally// to send to multicast IP and port later
{
#ifdef _WIN32
    DWORD dwIfaceIpOrIfIndex = htonl(IfaceIpOrIfIndex);
    if (setsockopt(m_Socket, IPPROTO_IP, IP_MULTICAST_IF, (char FAR*) & dwIfaceIpOrIfIndex, sizeof(DWORD))) // == SOCKET_ERROR)
    {
        //Error("setsockopt(for IPPROTO_IP, IP_MULTICAST_TTL) failed");
        StaticError("setsockopt(for IPPROTO_IP, IP_MULTICAST_IF) failed");
    }
    int iTTL = ttl;
    if (setsockopt(m_Socket, IPPROTO_IP, IP_MULTICAST_TTL, (char FAR*) & iTTL, sizeof(int))) // == SOCKET_ERROR)
    {
        //Error("setsockopt(for IPPROTO_IP, IP_MULTICAST_TTL) failed");
        StaticError("setsockopt(for IPPROTO_IP, IP_MULTICAST_TTL) failed");
    }
#else
    //StaticError("SetIpMulticastTTL for unix -- Not implemented");
    _IP nIfaceIp = htonl(IfaceIpOrIfIndex);
    if (setsockopt(m_Socket, IPPROTO_IP, IP_MULTICAST_IF, (char*)&nIfaceIp, sizeof(_IP)) < 0)
    {
        //Error("setsockopt(for IPPROTO_IP, IP_MULTICAST_TTL) failed");
        StaticError("setsockopt(for IPPROTO_IP, IP_MULTICAST_IF) failed");
    }
    int iTTL = ttl;
    if (setsockopt(m_Socket, IPPROTO_IP, IP_MULTICAST_TTL, (char*)&iTTL, sizeof(int)) < 0)
    {
        //Error("setsockopt(for IPPROTO_IP, IP_MULTICAST_TTL) failed");
        StaticError("setsockopt(for IPPROTO_IP, IP_MULTICAST_TTL) failed");
    }
#endif
}
void CMaaIOCPUdpServer::SetIpMulticastIfaceAndHop6(unsigned int InterfaceIndex, int ttl) // use Sent//sendto internally// to send to multicast IP and port later
{
#ifdef _WIN32
    unsigned int dwInterfaceIndex = InterfaceIndex;
    if (setsockopt(m_Socket, IPPROTO_IPV6, IPV6_MULTICAST_IF, (char FAR*) & dwInterfaceIndex, sizeof(dwInterfaceIndex))) // == SOCKET_ERROR)
    {
        StaticError("setsockopt(for IPPROTO_IPV6, IPV6_MULTICAST_IF) failed");
    }
    int iTTL = ttl;
    if (setsockopt(m_Socket, IPPROTO_IPV6, IPV6_MULTICAST_HOPS, (char FAR*) & iTTL, sizeof(int))) // == SOCKET_ERROR)
    {
        StaticError("setsockopt(for IPPROTO_IPV6, IPV6_MULTICAST_HOPS) failed");
    }
#else
    //InterfaceIndex = if_nametoindex("enp3s0"); // 0 on error +errno set
    // TODO: IPv6
    //StaticError("SetIpMulticastTTL for unix -- Not implemented");
    unsigned int nIfaceIp = InterfaceIndex;
    if (setsockopt(m_Socket, IPPROTO_IPV6, IPV6_MULTICAST_IF, (char*)&nIfaceIp, sizeof(_IP)) < 0)
    {
        StaticError("setsockopt(for IPPROTO_IPV6, IPV6_MULTICAST_IF) failed");
    }
    int iTTL = ttl;
    if (setsockopt(m_Socket, IPPROTO_IPV6, IPV6_MULTICAST_HOPS, (char*)&iTTL, sizeof(int)) < 0)
    {
        StaticError("setsockopt(for IPPROTO_IPV6, IPV6_MULTICAST_HOPS) failed");
    }
#endif
}
//---------------------------------------------------------------------------
#if 0
int CMaaIOCPUdpSocket::Recv(void* pBuffer, int BufferSize)
{
#ifdef TOOLSLIB_IO_PROFILE
    ++g_nUdp4RecvIO;
#endif
    socklen_t len = sizeof(m_t.m_sin);
    memset(&m_t.m_sin, 0, sizeof(m_t.m_sin));
    const int Ret = recvfrom(m_Socket, (char*)pBuffer, BufferSize, 0, (struct sockaddr*)&m_t.m_sin, &len);
#ifdef TL_EPOLL
    const int e = Ret < 0 ? errno : 0;
#ifndef TL_UDP_EPOLLET
    m_pFdSockets->ResetRAState(this, eRead);
#endif
#endif
#ifdef _WIN32
    m_pFdSockets->ResetRAState(this, eRead);
#endif
    if (Ret < 0) // == SOCKET_ERROR)
    {
#ifdef TL_UDP_EPOLLET
        if (e == EAGAIN)
        {
            m_pFdSockets->ResetRAState(this, eRead);
        }
#endif
        Error("recvfrom()");
    }
    else
    {
        UpdateHrTime(e_fds_last_receive_time);
    }
    int Mode;
    //if   (!m_pFdSockets->m_SockHash.Find(this, &Mode))
    //if  (!m_pFdSockets->SockHashFind(this, &Mode))
    Mode = m_pFdSockets->SockHashFindMode(this);
    {
        Mode &= ~eEventRead;
        //m_pFdSockets->m_SockHash.AddOver(this, Mode);
        m_pFdSockets->SockHashAddOver(this, Mode);
    }
    return Ret;
}
//---------------------------------------------------------------------------
int CMaaIOCPUdpSocket::Recv(void* pBuffer, int BufferSize, _IP* pIp, _Port* pPort)
{
    const int len = Recv(pBuffer, BufferSize);
    if (pIp)
    {
        *pIp = GetSourceIp();
    }
    if (pPort)
    {
        *pPort = GetSourcePort();
    }
    return len;
}
//---------------------------------------------------------------------------
_IP CMaaIOCPUdpSocket::GetSourceIp() const noexcept
{
    return htonl(m_t.m_sin.sin_addr.s_addr);
}
//---------------------------------------------------------------------------
_Port CMaaIOCPUdpSocket::GetSourcePort() const noexcept
{
    return htons(m_t.m_sin.sin_port);
}
//---------------------------------------------------------------------------
_Port CMaaIOCPUdpSocket::GetBindedPort() const noexcept
{
    return htons(m_s.m_sin.sin_port);
}
//---------------------------------------------------------------------------

// >> IPv6 UDP
#ifdef TOOLSLIB_USE_IPV6
//---------------------------------------------------------------------------
int CMaaIOCPUdpSocket::Recv6(void* pBuffer, int BufferSize)
{
#ifdef TOOLSLIB_IO_PROFILE
    ++g_nUdp6RecvIO;
#endif
    socklen_t len = sizeof(m_t.m_sin6);
    memset(&m_t.m_sin6, 0, sizeof(m_t.m_sin6));
    const int Ret = recvfrom(m_Socket, (char*)pBuffer, BufferSize, 0, (struct sockaddr*)&m_t.m_sin6, &len);
#ifdef TL_EPOLL
    const int e = Ret < 0 ? errno : 0;
#ifndef TL_UDP_EPOLLET
    m_pFdSockets->ResetRAState(this, eRead);
#endif
#endif
    if (Ret < 0) // == SOCKET_ERROR)
    {
#ifdef TL_UDP_EPOLLET
        if (e == EAGAIN)
        {
            m_pFdSockets->ResetRAState(this, eRead);
        }
#endif
        Error("recvfrom()");
    }
    else
    {
        UpdateHrTime(e_fds_last_receive_time);
    }
    int Mode;
    //if   (!m_pFdSockets->m_SockHash.Find(this, &Mode))
    //if  (!m_pFdSockets->SockHashFind(this, &Mode))
    Mode = m_pFdSockets->SockHashFindMode(this);
    {
        Mode &= ~eEventRead;
        //m_pFdSockets->m_SockHash.AddOver(this, Mode);
        m_pFdSockets->SockHashAddOver(this, Mode);
    }
    return Ret;
}
//---------------------------------------------------------------------------
int CMaaIOCPUdpSocket::Recv6(void* pBuffer, int BufferSize, _byte* pIp6, _Port* pPort)
{
    const int len = Recv6(pBuffer, BufferSize);
    if (pIp6)
    {
        GetSourceIp6(pIp6);
    }
    if (pPort)
    {
        *pPort = GetSourcePort6();
    }
    return len;
}
//---------------------------------------------------------------------------
void CMaaIOCPUdpSocket::GetSourceIp6(_byte* pIp6) const noexcept
{
    memcpy(pIp6, m_t.m_sin6.sin6_addr.s6_addr, 16);
}
//---------------------------------------------------------------------------
_Port CMaaIOCPUdpSocket::GetSourcePort6() const noexcept
{
    return htons(m_t.m_sin6.sin6_port);
}
//---------------------------------------------------------------------------
_Port CMaaIOCPUdpSocket::GetBindedPort6() const noexcept
{
    return htons(m_s.m_sin6.sin6_port);
}
//---------------------------------------------------------------------------
#endif
// << IPv6 UDP
#endif

//---------------------------------------------------------------------------
CMaaUnivIOCPServer::CMaaUnivIOCPServer(CMaaIOCPSession* pSession, int Port, const char* ServerName)
:   CMaaIOCPTcpSocket(pSession) //, AF_INET)
{
    ServerName = ServerName ? ServerName : "CMaaUniversalIOCPServer";
    m_ServerName.Format("%s on port %d", ServerName, Port);
    m_Port = Port;
    //Bind(Port);
    //Listen();
    //AddFdSocket();
}
CMaaUnivIOCPServer::CMaaUnivIOCPServer(CMaaIOCPSession* pSession, int Port, int domain, const char* ServerName)
:   CMaaIOCPTcpSocket(pSession, domain) //, AF_INET)
{
    ServerName = ServerName ? ServerName : domain == AF_INET6 ? "CMaaUniversalIOCPServer (ipv6)" : "CMaaUniversalIOCPServer";
    m_ServerName.Format("%s on port %d", ServerName, Port);
    m_Port = Port;
    /*
    if (domain == AF_INET6)
    {
        Bind6(Port);
    }
    else
    {
        Bind(Port);
    }
    Listen();
    */
    //AddFdSocket();
}
#if 0
CMaaUnivIOCPServer::CMaaUnivIOCPServer(CMaaIOCPSession* pSession, CMaaString Port, const char* ServerName)
:   CMaaIOCPTcpSocket(pSession, Port[0] == '[' ? AF_INET6 : AF_INET)
{
    ServerName = ServerName ? ServerName : "CMaaUniversalIOCPServer";
    m_ServerName.Format("%s on %S", ServerName, &Port);
    m_Port = Port;
    /*
    if (Port[0] == '[')
    {
        //__utf8_printf("Bind6(%S)...\n", &Port);
        Bind6(Port);
    }
    else
    {
        Bind(Port);
    }
    Listen();
    */
    //AddFdSocket();
}
#endif
CMaaUnivIOCPServer::CMaaUnivIOCPServer(CMaaIOCPSession* pSession, int Port, const CMaaString& ServerName)
:   CMaaIOCPTcpSocket(pSession) //, AF_INET)
{
    if (ServerName.IsEmpty())
    {
        m_ServerName.Format("%s on port %d", "CMaaUniversalIOCPServer", Port);
    }
    else
    {
        m_ServerName.Format("%S on port %d", &ServerName, Port);
    }
    m_Port = Port;
    //Bind(Port);
    //Listen();
    //AddFdSocket();
}
CMaaUnivIOCPServer::CMaaUnivIOCPServer(CMaaIOCPSession* pSession, int Port, int domain, const CMaaString& ServerName)
:   CMaaIOCPTcpSocket(pSession, domain) //, AF_INET)
{
    if (ServerName.IsEmpty())
    {
        m_ServerName.Format("%s on port %d", domain == AF_INET6 ? "CMaaUniversalIOCPServer (ipv6)" : "CMaaUniversalIOCPServer", Port);
    }
    else
    {
        m_ServerName.Format("%S on port %d", &ServerName, Port);
    }
    m_Port = Port;
    /*
    if (domain == AF_INET6)
    {
        Bind6(Port);
    }
    else
    {
        Bind(Port);
    }
    Listen();
    */
    //AddFdSocket();
}
#if 0
CMaaUnivIOCPServer::CMaaUnivIOCPServer(CMaaIOCPSession* pSession, CMaaString Port, const CMaaString& ServerName)
:   CMaaIOCPTcpSocket(pSession, Port[0] == '[' ? AF_INET6 : AF_INET)
{
    if (ServerName.IsEmpty())
    {
        m_ServerName.Format("%s on %S", "CMaaUniversalIOCPServer", &Port);
    }
    else
    {
        m_ServerName.Format("%S on %S", &ServerName, &Port);
    }
    m_Port = Port;
    /*
    if (Port[0] == '[')
    {
        //__utf8_printf("Bind6(%S)...\n", &Port);
        Bind6(Port);
    }
    else
    {
        Bind(Port);
    }
    Listen();
    */
    //AddFdSocket();
}
#endif
CMaaUnivIOCPServer::~CMaaUnivIOCPServer()
{
    //
}
CMaaString CMaaUnivIOCPServer::GetConnectionName() noexcept
{
    return m_ServerName;
}
int CMaaUnivIOCPServer::Notify_Error()
{
    ResetByException("Some error in listened socket...\n");
    return 0;
}
void CMaaUnivIOCPServer::Accept(CMaaIOCPTcpSocket* x) noexcept
{
    CMaaIOCPSession* newSession = nullptr;
    try
    {
        newSession = TL_NEW CMaaIOCPSession;
        if (newSession)
        {
            CMaaManualMutexLocker1 lk(newSession->lock);
            lk.Lock();
            CMaaIOCPTcpSocket* pConnection = CreateNewConnection(newSession, x); // noexcept
            x = nullptr;
            if (pConnection)
            {
                setsockopt(pConnection->m_Socket, SOL_SOCKET, SO_UPDATE_ACCEPT_CONTEXT, (char*)&m_Socket, sizeof(SOCKET));
                CreateIoCompletionPort((HANDLE)pConnection->m_Socket, gpIOCPSockThread->m_hIOCP, (ULONG_PTR)newSession, 0);
                if (pConnection->GetDomainSock() == AF_INET6)
                {
                    _IP6 IpFrom;
                    _Port Port = 0;
                    if (pConnection->GetConnInfo6(nullptr, nullptr, IpFrom.ptr(), &Port))
                    {
                        pConnection->Notify_Accepted6(IpFrom.ptr(), Port);
                        /*
                        if (!newSession->PostRead(pConnection))
                        {
                            pConnection->CloseByException("xx");
                        }
                        */
                        lk.UnLock();
                        return;
                    }
                }
                else
                {
                    _IP IpFrom = 0;
                    _Port Port = 0;
                    if (pConnection->GetConnInfo(nullptr, nullptr, &IpFrom, &Port, false))
                    {
                        pConnection->Notify_Accepted(IpFrom, Port);
                        /*
                        if (!newSession->PostRead(pConnection))
                        {
                            pConnection->CloseByException("xx");
                        }
                        */
                        lk.UnLock();
                        return;
                    }
                }
                lk.UnLock();
                delete pConnection;
            }
            lk.UnLock();
            delete newSession;
        }
    }
    catch (...)
    {
    }
    delete x;
}
//---------------------------------------------------------------------------


//---------------------------------------------------------------------------
CMaaIOCPSocketTimer::CMaaIOCPSocketTimer(int PeriodUs) noexcept
{
    //m_bActive = false;
    m_PeriodUs = PeriodUs;
    //m_pFdSockets = nullptr;

    //#ifdef __SOCK_NEW_TIMERS
        //m_Handle = nullptr;
    //#endif
}
CMaaIOCPSocketTimer::~CMaaIOCPSocketTimer()
{
    Detach();
}

_qword CMaaIOCPSocketTimer::GetPeriod() const noexcept
{
    _qword r;
    if (gpIOCPSockThread)
    {
        gpIOCPSockThread->m_TimerMutex.LockM();
        r = m_PeriodUs;
        gpIOCPSockThread->m_TimerMutex.UnLockM();
    }
    else
    {
        r = m_PeriodUs;
    }
    return r;
}
bool CMaaIOCPSocketTimer::IsStarted() const noexcept
{
    return m_bActive;
}

bool CMaaIOCPSocketTimer::Start2(_qword PeriodUs, int iWakeUp) noexcept
{
    if (gpIOCPSockThread)
    {
        gpIOCPSockThread->m_TimerMutex.LockM();
    }

    //const bool bActiveOld = m_bActive;

    if (PeriodUs)
    {
        m_PeriodUs = PeriodUs;
    }
    if (m_PeriodUs <= 0)
    {
        m_bActive = false;
        if (gpIOCPSockThread)
        {
            gpIOCPSockThread->m_TimerMutex.UnLockM();
        }
        return false;
    }

    bool bRet = true;

    _qword NextOld, Next;
    if (gpIOCPSockThread)
    {
        while (1)
        {
            CMaaIOCPSocketTimer* t;
            if (!gpIOCPSockThread->HeapLook(&NextOld, &t))
            {
                NextOld = Max_qword;
                break;
            }
            if (t->IsStarted())
            {
                break;
            }
            //if (t->m_Handle)
            {
                //m_pFdSockets->HeapDel(t->m_Handle);
                gpIOCPSockThread->HeapDel();
                t->m_Handle = nullptr; // t->ResetHandle();
            }
        }

        Next = m_Next = gpIOCPSockThread->GetTime() + m_PeriodUs;
        if (gpSockStartup)
        {
            //gpSockStartup->m_TimerMutex.LockM();
            if (m_Next != -1)
            {
                if (m_Handle)
                {
                    gpIOCPSockThread->SetKeyByHandle(m_Handle, m_Next);
                    m_bActive = true;
                }
                else
                {
                    m_Handle = gpIOCPSockThread->HeapAdd(m_Next, this);
                    if (!m_Handle)
                    {
                        m_bActive = bRet = false;
                        iWakeUp = 0;
                    }
                    else
                    {
                        m_bActive = true;
                    }
                }
            }
            else
            {
                if (m_Handle)
                {
                    gpIOCPSockThread->HeapDel(m_Handle);  m_Handle = nullptr;
                }
                m_bActive = bRet = false;
                iWakeUp = 0;
            }
            //gpSockStartup->m_TimerMutex.UnLockM();
        }
    }
    else
    {
        //NextOld = Next = 0;
        m_Next = -1;
        m_bActive = true;
        iWakeUp = 0;
    }

    if (gpIOCPSockThread)
    {
        gpIOCPSockThread->m_TimerMutex.UnLockM();
    }

    //if  (iWakeUp > 1 || (iWakeUp == 1 && (!bActiveOld || Next < NextOld)))
    if (iWakeUp > 1 || (iWakeUp == 1 && Next < NextOld))
    {
        if (gpIOCPSockThread)// && m_pFdSockets->m_pThread)
        {
            gpIOCPSockThread/*->m_pThread*/->WakeUp();
        }
    }

    return bRet;
}

void CMaaIOCPSocketTimer::Stop() noexcept
{
    m_bActive = false;
}

void CMaaIOCPSocketTimer::Attach(/*CMaaFdSockets* pFdSockets*/) noexcept
{
    Detach();
    //m_pFdSockets = gpIOCPSockThread;
    //gpIOCPSockThread->AddToList(this);

    if (m_bActive) // = never: Detach() --> Stop()
    {
        if (1) // (gpSockStartup)
        {
            const _qword t0 = gpIOCPSockThread->GetTime();
            if (m_Next == -1 || m_Next < t0)
            {
                m_Next = t0 + m_PeriodUs;
            }
            //if  (m_pFdSockets)
            {
                gpIOCPSockThread->m_TimerMutex.LockM();
                if (m_Next != -1)
                {
                    m_Handle = gpIOCPSockThread->HeapAdd(m_Next, this);
                    if (!m_Handle)
                    {
                        m_bActive = false;
                    }
                }
                gpIOCPSockThread->m_TimerMutex.UnLockM();
            }
        }
        else
        {
            m_Next = -1;
            m_bActive = false;
        }
    }
}

void CMaaIOCPSocketTimer::Detach() noexcept
{
    //if (m_pFdSockets)
    {
        //gpIOCPSockThread->ReleaseFromList(this);

        //if (m_pFdSockets)
        {
            gpIOCPSockThread->m_TimerMutex.LockM();
            if (m_Handle)
            {
                gpIOCPSockThread->HeapDel(m_Handle);  m_Handle = nullptr;
            }
            gpIOCPSockThread->m_TimerMutex.UnLockM();
        }
        //m_pFdSockets = nullptr;
    }
    Stop();
}

void CMaaIOCPSocketTimer::PreTimer(_qword t)
{
    if (!m_bActive)
    {
        return;
    }
    /*
     _qword tv;
     if   (!t)
     {
          t = &tv;
          *t = gpSockStartup ? gpSockStartup->GetTime() : 0;
     }
     */
    if (gpIOCPSockThread)
    {
        gpIOCPSockThread->m_TimerMutex.LockM();
    }
    if ((_qword)(t - m_Next) >= 0)
    {
        m_Next += m_PeriodUs;
        if ((_qword)(t - m_Next) >= 0)
        {
            m_Next = t + 1; // Some timer ticks have been skipped
        }
        if (gpIOCPSockThread && gpSockStartup)
        {
            //gpSockStartup->m_TimerMutex.LockM();
            if (m_Next != -1)
            {
                if (m_Handle)
                {
                    gpIOCPSockThread->SetKeyByHandle(m_Handle, m_Next);
                }
                else
                {
                    m_Handle = gpIOCPSockThread->HeapAdd(m_Next, this);
                    if (!m_Handle)
                    {
                        m_bActive = false;
                    }
                }
            }
            else
            {
                if (m_Handle)
                {
                    gpIOCPSockThread->HeapDel(m_Handle);  m_Handle = nullptr;
                }
                m_bActive = false;
            }
            //gpSockStartup->m_TimerMutex.UnLockM();
        }
        if (gpIOCPSockThread)
        {
            gpIOCPSockThread->m_TimerMutex.UnLockM();
        }
        OnTimer();
        return;
    }
    if (gpIOCPSockThread)
    {
        gpIOCPSockThread->m_TimerMutex.UnLockM();
    }
}

int CMaaIOCPSocketTimer::GetWaitForTime0(int us, _qword t) const noexcept
{
    if (!m_bActive)
    {
        return us;
    }
    /*
    _qword tv;
    if   (!t)
    {
        t = &tv;
        tv = gpSockStartup ? gpSockStartup->GetTime() : 0;
    }
    */
    _qword q;
    /*if (gpIOCPSockThread)
    {
        gpIOCPSockThread->m_TimerMutex.LockM();
        q = (_qword)(m_Next - t);
        gpIOCPSockThread->m_TimerMutex.UnLockM();
    }
    else
    */
    {
        q = (_qword)(m_Next - t);
    }
    //_qword max_dword = (((1 << 30) - 1) << 1) + 1;
    static constexpr _qword max_dword = ((1 << 30) - 1);
    const int u = (int)(q < max_dword ? q : max_dword);
    return us <= u ? us : u < 0 ? 0 : u;
}

int CMaaIOCPSocketTimer::GetWaitForTime(int us, _qword t) const noexcept
{
    if (!m_bActive)
    {
        return us;
    }
    /*
    _qword tv;
    if   (!t)
    {
        t = &tv;
        tv = gpSockStartup ? gpSockStartup->GetTime() : 0;
    }
    */
    _qword q;
    if (gpIOCPSockThread)
    {
        gpIOCPSockThread->m_TimerMutex.LockM();
        q = (_qword)(m_Next - t);
        gpIOCPSockThread->m_TimerMutex.UnLockM();
    }
    else
    {
        q = (_qword)(m_Next - t);
    }
    //_qword max_dword = (((1 << 30) - 1) << 1) + 1;
    static constexpr _qword max_dword = ((1 << 30) - 1);
    const int u = (int)(q < max_dword ? q : max_dword);
    return us <= u ? us : u < 0 ? 0 : u;
}

void CMaaIOCPSocketTimer::OnTimer()
{
}
//---------------------------------------------------------------------------
void CMaaIOCPSockThread::PreTimer() noexcept
{
    if (!gpSockStartup)
    {
        return;
    }
    const _qword tv = GetTime() + 1;
    CMaaIOCPSocketTimer* t, *t2;
    m_TimerMutex.LockM();
    while (1)
    {
        _qword tx;
        if (!m_TimerHeap.Look(&tx, &t) || tx > tv)
        {
            break;
        }
        if (t->IsStarted())
        {
            CMaaIOCPSession* s = t->GetSession();
            if (!s)
            {
                m_TimerHeap.Del();
                t->ResetHandle();
                continue;
            }
            int x = ++s->refCount;
            //__utf8_printf("s: ++%p->refCount=%d\n", s, x);
            const _qword n = t->GetNext();
            m_TimerMutex.UnLockM();
            s->lock.lock();
            m_TimerMutex.LockM();
            if (!m_TimerHeap.Look(&tx, &t2) || t2 != t || t2->GetNext() != n)
            {
                s->lock.unlock();
                s->Release_PutLocked();
                //__utf8_printf("s->Release() %p->refCount=%d\n", s, (int)s->refCount);
                continue;
            }
            m_TimerHeap.Del();
            t->ResetHandle();
            m_TimerMutex.UnLockM();
            try
            {
                t->PreTimer(tv);
            }
            catch (...)
            {
            }
            s->lock.unlock();
            s->Release();
            m_TimerMutex.LockM();
        }
        else
        {
            m_TimerHeap.Del();
            t->ResetHandle();
        }
    }
    m_TimerMutex.UnLockM();
}

int CMaaIOCPSockThread::GetWaitForTime(int us) noexcept
{
    if (!gpSockStartup)
    {
        return CMaaIOCPSession::GetAllocator().GetRef() > 0 ? us : -1;
    }
    const _qword tv = GetTime();
    CMaaIOCPSocketTimer* t;
    m_TimerMutex.LockM();
    while (1)
    {
        _qword tx;
        if (!m_TimerHeap.Look(&tx, &t))
        {
            t = nullptr;
            break;
        }
        if (!t->IsStarted())
        {
            m_TimerHeap.Del();
            t->ResetHandle();
        }
        else
        {
            break;
        }
    }
    ////m_TimerMutex.UnLockM();
    if (t)
    {
        int us2 = us;
#ifdef _WIN32
        if ((us2 -= 998) < 0) // 1 ms round next
        {
            us2 = 0;
        }
#endif
        us2 = t->GetWaitForTime0(us2, tv);
#ifdef _WIN32
        us2 += 998; // 1 ms (-1 us) round next
#endif
        // printf("us2 < us: %,D < %,D ?\n", (_qword)us2, (_qword)*us);
        us = us2 < us ? us2 : us;

        m_TimerMutex.UnLockM();
        return us;
    }
    m_TimerMutex.UnLockM();
    return CMaaIOCPSession::GetAllocator().GetRef() > 0 ? us : -1;
}

_qword CMaaIOCPSockThread::GetTime() noexcept
{
    //m_TimerMutex.LockM();
    //const _qword t = m_Time.GetTime(1000000);
    //m_TimerMutex.UnLockM();
    //return t;

    //return (_qword)m_Time.GetTimeEx(1000000);
    return (_qword)m_Time.GetTime(1000000);
}
//---------------------------------------------------------------------------





//---------------------------------------------------------------------------
#ifdef TOOLSLIB_IOCP_TEST
//extern CMaaNetBuffer<IOContext> sIOPool;
class CMaaIOCPTcpSocket2 : public CMaaIOCPTcpSocket
{
protected:
    IOContextBuffer* m_rb = nullptr, * m_wb = nullptr;
    int m_WLen = 0;
public:
    CMaaIOCPSockTimerT<CMaaIOCPTcpSocket2> m_Timer0, m_Timer1, m_Timer2, m_Timer3/*1 sec speed timer*/;
protected:
    CMaaIOCPTcpSocket2* m_pOtherSide;
public:
    CMaaIOCPTcpSocket2(CMaaIOCPSession* pSession, int domain = AF_INET, CMaaIOCPTcpSocket2* x = nullptr)
    :   CMaaIOCPTcpSocket(pSession, domain),
        m_Timer0(this, 0),
        m_Timer1(this, 1),
        m_Timer2(this, 2),
        m_Timer3(this, 3),
        m_pOtherSide(x)
    {
        m_Timer0.Attach();
        m_Timer1.Attach();
        m_Timer2.Attach();
        m_Timer3.Attach();
        m_Timer3.Start1(1000000);

        m_Timer1.Start1(3000000);
        if (x)
        {
            x->m_pOtherSide = this;
        }
        ++gIOCPTcpSockCount;
        /*
        if (m_pSession)
        {
            //__utf8_printf("+");
        }
        */
    }
    ~CMaaIOCPTcpSocket2()
    {
        --gIOCPTcpSockCount;
        if (m_pSession)
        {
            //__utf8_printf("~");
            m_pSession->NullCtxBySock(this);
        }
        if (m_pOtherSide)
        {
            m_pOtherSide->m_pOtherSide = nullptr;
            Delete(m_pOtherSide);
        }
        if (m_rb)
        {
            m_rb->ReturnToPool();
            m_rb = nullptr;
        }
        /*
        {
            m_pSession&& m_pSession->RemoveCtx(m_rb);
            FreeIOContext(m_rb);
            m_rb = nullptr;
        }
        */
    }
    CMaaIOCPTcpSocket* CreateAcceptSocket() noexcept override { try { return TL_NEW CMaaIOCPTcpSocket2(nullptr, m_domain); } catch (...) {} return nullptr; }
    CMaaIOCPTcpSocket* CreateAcceptSocket(CMaaIOCPSession* pSession, CMaaIOCPTcpSocket* x) noexcept override
    {
        try
        {
            CMaaIOCPTcpSocket2* p = TL_NEW CMaaIOCPTcpSocket2(pSession, x->m_domain);
            p->SwapSockets(x->m_Socket, x->m_domain);
            /*
            p->m_pSession = pSession;
            p->m_Timer0.Attach();
            p->m_Timer1.Attach();
            p->m_Timer1.Start1(3000000);
            */
            delete x;
            return p;
        }
        catch (...)
        {
        }
        delete x;
        return nullptr;
    }
    CMaaIOCPTcpSocket* CreateConnectSocket(CMaaIOCPSession* pSession, CMaaIOCPTcpSocket* x) override { return TL_NEW CMaaIOCPTcpSocket2(pSession, m_domain, (CMaaIOCPTcpSocket2*)x); }
    void OnTimer(int f)
    {
        switch (f)
        {
        case 3:
            Timer1sSpeed();
            //UpdateStatistics();
            break;
        case 2:
            __utf8_printf("Closing %s client socket\n", GetDomainSock() == AF_INET6 ? "TCPv6" : "TCPv4");
        case 0:
            CloseByException("Timer");
            break;
        case 1:
            if (/*!m_rb2 &&*/ m_wb2)
            {
                //__utf8_printf("emu close err on active m_rb2=%p, m_wb2=%p\n", m_rb2, m_wb2);
                CloseByException("Timer");
            }
            break;
        //case 2:
            //__utf8_printf("SockCount-66/T=%d/%d, e=%d/%d, sIOPool.R/T=%d/%d, gIOBufferPool.R/T=%d/%d\n", (int)gIOCPTcpSockCount-66, (int)CMaaIOCPTcpSocket2::GetAllocator().GetTotalCount(), (int)gErr1, (int)gErr2, (int)sIOPool.m_Ref, (int)sIOPool.m_TotalCount, (int)gIOBufferPool.m_Ref, (int)gIOBufferPool.m_TotalCount);
            //return;
        }
        //__utf8_printf("%p: CMaaIOCPTcpSocket2::OnTimer(%d)\n", this, f);
    }
    int Notify_Error() override
    {
        const DWORD dw = WSAGetLastError();
        XTOOIOCPSockErr err("Notify_Error()", nullptr, GetConnectionName(), dw);
        //__utf8_printf("%s\n", err.GetMsg());
        WSASetLastError(dw);
        ResetByException("Notify_Error()");
        return 0;
    }
    int Notify_Accepted(_IP IpFrom, _Port Port) override
    {
        //constexpr _IP Ip4ConnectTo = IPA(45, 150, 239, 36);
        //constexpr _IP Ip4ConnectTo = IPA(192, 168, 1, 29);
        constexpr _IP Ip4ConnectTo = IPA(10, 2, 2, 2);
        constexpr _Port Port4ConnectTo = 80;
        CMaaIOCPTcpSocket* serverSock = nullptr;
        try
        {
            serverSock = CreateConnectSocket(m_pSession, this);// WSASocket(resAddr->ai_family, SOCK_STREAM, IPPROTO_TCP, NULL, 0, WSA_FLAG_OVERLAPPED);
            if (serverSock)
            {
                CreateIoCompletionPort((HANDLE)serverSock->m_Socket, gpIOCPSockThread->m_hIOCP, (ULONG_PTR)m_pSession, 0);

                serverSock->SetSockOpts();
                bool bConnect = false;
                try
                {
                    if (1) //resAddr->ai_family == AF_INET)
                    {
                        serverSock->Bind(0, 0, false);
                    }
                    else
                    {
                        serverSock->Bind6(0, gIp6_0.const_ptr(), false);
                    }
                    bConnect = true;
                    serverSock->Connect(Ip4ConnectTo, Port4ConnectTo);
                }
                catch (XTOOIOCPSockErr err)
                {
                    if (!err.GetSock())
                    {
                        serverSock->ResetByException(bConnect ? "Connect4/6()" : "Bind4/6()");
                    }
                    else
                    {
                        m_pSession->Release();
                    }
                }
            }
        }
        catch (XTOOIOCPSockErr err)
        {
            throw;
        }
        catch (...)
        {
        }
        if (!serverSock)
        {
            CloseByException("CreateConnectSocket()");
        }
        return 0;
    }
    int Notify_Accepted6(_byte* Ip6From, _Port Port) override
    {
        return Notify_Accepted(0, Port);
    }
    int Notify_Connected(_IP Ip, _Port Port, const char* DnsName) override
    {
        InitCounters();
        //__utf8_printf("Connected to %I:%d\n", Ip, Port);
        if (!m_pOtherSide || !m_pSession->PostRead(this) || !m_pOtherSide->m_pSession->PostRead(m_pOtherSide))
        {
            CloseByException("xx");
        }
        return 0;
    }
    int Notify_Connected6(_byte* Ip6, _Port Port, const char* DnsName) override
    {
        InitCounters();
        //__utf8_printf("Connected to [%J]:%d\n", Ip6, Port);
        if (!m_pOtherSide || !m_pSession->PostRead(this) || !m_pOtherSide->m_pSession->PostRead(m_pOtherSide))
        {
            CloseByException("xx");
        }
        return 0;
    }
    int Notify_Read() override
    {
        //__utf8_printf(">R  sIOPool.m_Ref=%d, sIOPool.m_TotalCount=%d, CMaaIOCPTcpSocket2::tot=%d\n", (int)sIOPool.m_Ref, (int)sIOPool.m_TotalCount, (int)CMaaIOCPTcpSocket2::GetAllocator().GetTotalCount());
        //__utf8_printf("%p: Notify_Read()\n", this);
        if (!m_rb)
        {
            m_rb = gIOBufferPool.GetNE();
            if (!m_rb)
            {
                CloseByException("buff");
            }
            m_rb->m_RLen = 0;
        }
        if (m_rb->m_RLen >= BUF_SIZE)
        {
            return eDisableRead;
        }
        const int r = RecvData(m_rb->data + m_rb->m_RLen, BUF_SIZE - m_rb->m_RLen);
        //__utf8_printf("%p: RecvData %d\n", this, r);
        if (r < 0)
        {
            return eDisableRead;
        }
        if (!r)
        {
            //__utf8_printf(u8"[Proxy]F Получен FIN-пакет. Закрываем текущее плечо сокета...\n");

            //FreeIOContext(m_rb); m_rb = nullptr;

            //EnterCriticalSection(&session->lock);
            //session->lock.lock();
            if (m_pOtherSide)
            {
                shutdown(m_pOtherSide->m_Socket, SD_SEND); // Транслируем FIN клиенту
                m_pOtherSide->m_pOtherSide = nullptr;
                m_pOtherSide->m_Timer0.Start1(30000000);
                m_pOtherSide = nullptr;
            }
            CloseByException("Close");
            return 0;
        }
        m_rb->m_RLen += r;
        CMaaIOCPTcpSocket2* o = m_pOtherSide;
        if (!o)
        {
            CloseByException("!Close");
        }
        if (o->m_bSend)
        {
            return eDisableRead;
        }
        //o->m_bytesTransferred = 0;

        o->m_wb = m_rb; m_rb = nullptr;
        o->m_WLen = o->m_wb->m_RLen;
        return o->Notify_Write();
    }
    /*int Notify_SendComplete(int bytesTransferred) override
    {
        m_bytesTransferred += bytesTransferred; m_bSend = false; return Notify_Write();
    }*/
    int Notify_Write() override
    {
        //__utf8_printf(">W  sIOPool.m_Ref=%d, sIOPool.m_TotalCount=%d, CMaaIOCPTcpSocket2::tot=%d\n", (int)sIOPool.m_Ref, (int)sIOPool.m_TotalCount, (int)CMaaIOCPTcpSocket2::GetAllocator().GetTotalCount());
        //__utf8_printf("%p: Notify_Write() %d\n", this);
        if (!m_wb)
        {
            IOCP_WARN(__utf8_printf("%p: !Notify_Write %d\n", this, (int)m_bytesTransferred));
            //__utf8_printf(">W5 sIOPool.m_Ref=%d, sIOPool.m_TotalCount=%d, CMaaIOCPTcpSocket2::tot=%d\n", (int)sIOPool.m_Ref, (int)sIOPool.m_TotalCount, (int)CMaaIOCPTcpSocket2::GetAllocator().GetTotalCount());
            return 0; /**/
        }
        //__utf8_printf("%p: Notify_Write %d\n", this, (int)m_bytesTransferred);
        const int r = SendData(m_wb->data, m_WLen, m_wb);
        if (r)
        {
            if (!(m_WLen -= r))
            {
                //if (m_wb)
                {
                    m_wb->ReturnToPool();
                    m_wb = nullptr;
                }
                if (!m_pOtherSide)
                {
                    CloseByException("All sent");
                }
                if (!m_pSession->PostRead(m_pOtherSide))
                {
                    // Не паникуем и не закрываем сокеты здесь — закрытие произойдет штатно через bytesTransferred == 0
                    //__utf8_printf("%p: !\n", this);
                }
                // OK или уже есть активный read (m_rb2 != nullptr)
            //__utf8_printf(">W5 sIOPool.m_Ref=%d, sIOPool.m_TotalCount=%d, CMaaIOCPTcpSocket2::tot=%d\n", (int)sIOPool.m_Ref, (int)sIOPool.m_TotalCount, (int)CMaaIOCPTcpSocket2::GetAllocator().GetTotalCount());
            }
            else
            {
                memmove(m_wb->data, m_wb->data + r, m_WLen);
                /*r =*/ SendData(m_wb->data, m_WLen, m_wb);
            }
        }
        return 0;
    }
    int Notify_PreClosingByException(const char* msg) noexcept override
    {
        //__utf8_printf("%p: Notify_PreClosingByException(%s)\n", this, msg);
        return 0;
    }
    ADD_ALLOCATOR(CMaaIOCPTcpSocket2)
};

//---------------------------------------------------------------------------
class CMaaUnivIOCPServer2 : public CMaaUnivIOCPServer
{
    /*
    virtual CMaaIOCPTcpSocket* CreateNewConnection(CMaaIOCPSession* pSession, CMaaIOCPTcpSocket* x) noexcept
    {
        return CreateAcceptSocket(pSession, x);
    }
    */
    CMaaIOCPTcpSocket* CreateAcceptSocket() noexcept override { try { return TL_NEW CMaaIOCPTcpSocket2(nullptr, m_domain); } catch (...) {} return nullptr; }
    CMaaIOCPTcpSocket* CreateAcceptSocket(CMaaIOCPSession* pSession, CMaaIOCPTcpSocket* x) noexcept override
    {
        try
        {
            CMaaIOCPTcpSocket2* p = TL_NEW CMaaIOCPTcpSocket2(pSession, x->m_domain);
            p->SwapSockets(x->m_Socket, x->m_domain);
            /*
            p->m_pSession = pSession;
            p->m_Timer0.Attach();
            p->m_Timer1.Attach();
            p->m_Timer1.Start1(3000000);
            */
            delete x;
            return p;
        }
        catch (...)
        {
        }
        delete x;
        return nullptr;
    }

public:
    CMaaIOCPSockTimerT<CMaaUnivIOCPServer2> m_Timer0, m_Timer1, m_Timer2;

    CMaaUnivIOCPServer2(CMaaIOCPSession* pSession, int Port, const char* ServerName = nullptr)
    :   CMaaUnivIOCPServer(pSession, Port, ServerName),
        m_Timer0(this, 0),
        m_Timer1(this, 1),
        m_Timer2(this, 2)
    {
        m_Timer0.Attach();
        m_Timer1.Attach();
        m_Timer2.Attach();
        if (m_domain == AF_INET6)
        {
            Bind6(Port);
        }
        else
        {
            Bind(Port);
        }
        Listen();
    }
    CMaaUnivIOCPServer2(CMaaIOCPSession* pSession, int Port, int domain, const char* ServerName = nullptr)
    :   CMaaUnivIOCPServer(pSession, Port, domain, ServerName),
        m_Timer0(this, 0),
        m_Timer1(this, 1),
        m_Timer2(this, 2)
    {
        m_Timer0.Attach();
        m_Timer1.Attach();
        m_Timer2.Attach();
        if (domain == AF_INET6)
        {
            Bind6(Port);
        }
        else
        {
            Bind(Port);
        }
        Listen();
    }
    /*
    CMaaUnivIOCPServer2(CMaaIOCPSession* pSession, CMaaString strIpPort, const char* ServerName = nullptr);
    CMaaUnivIOCPServer2(CMaaIOCPSession* pSession, int Port, const CMaaString& ServerName);
    CMaaUnivIOCPServer2(CMaaIOCPSession* pSession, int Port, int domain, const CMaaString& ServerName);
    CMaaUnivIOCPServer2(CMaaIOCPSession* pSession, CMaaString strIpPort, const CMaaString& ServerName);
    ~CMaaUnivIOCPServer2();
    */
    void OnTimer(int f)
    {
        if (f == 2)
        {
            //__utf8_printf("SockCount-64/T=%d/%d, sess.R/T=%d/%d, e=%d/%d, sIOPool.R/T=%d/%d, gIOBufferPool.R/T=%d/%d\n", (int)gIOCPTcpSockCount - 64, (int)CMaaIOCPTcpSocket2::GetAllocator().GetTotalCount(), CMaaIOCPSession::GetAllocator().GetRef(), CMaaIOCPSession::GetAllocator().GetTotalCount(), (int)gErr1, (int)gErr2, (int)sIOPool.m_Ref, (int)sIOPool.m_TotalCount, (int)gIOBufferPool.m_Ref, (int)gIOBufferPool.m_TotalCount);
            //return;
            __utf8_printf("Closing %s server socket\n", GetDomainSock() == AF_INET6 ? "TCPv6" : "TCPv4");
        }
        //__utf8_printf("%p: CMaaIOCPTcpSocket2::OnTimer(%d)\n", this, f);
        CloseByException("Timer");
    }
};
//---------------------------------------------------------------------------

class CMaaIOCPUdpServer2 : public CMaaIOCPUdpServer
{
public:
    CMaaIOCPSockTimerT<CMaaIOCPUdpServer2> m_Timer0, m_Timer1, m_Timer2;
    CMaaIOCPUdpServer2(CMaaIOCPSession* pSession, _Port Port, _IP BindIp = 0 /*INADDR_ANY*/, bool bReuse = false)
    :   CMaaIOCPUdpServer(pSession, Port, BindIp, bReuse),
        m_Timer0(this, 0),
        m_Timer1(this, 1),
        m_Timer2(this, 2)
    {
        m_Timer0.Attach();
        m_Timer1.Attach();
        m_Timer2.Attach();
        for (int i = 0; i < 16; i++)
        {
            PostRecv();
        }
    }
    CMaaIOCPUdpServer2(CMaaIOCPSession* pSession, _Port Port, const _IP6& BindIp, bool bReuse = false)
    :   CMaaIOCPUdpServer(pSession, Port, BindIp, bReuse),
        m_Timer0(this, 0),
        m_Timer1(this, 1),
        m_Timer2(this, 2)
    {
        m_Timer0.Attach();
        m_Timer1.Attach();
        m_Timer2.Attach();
        for (int i = 0; i < 16; i++)
        {
            PostRecv();
        }
    }
    int Notify_RecvFromComplete(char* data, int len, _IP IpFrom, _Port PortFrom) override
    {
        PostRecv();
        CMaaString s(data, len, CMaaString::eMemString);
        __utf8_printf("Notify_RecvFromComplete(%I:%d: \"%S\", %d)\n", IpFrom, PortFrom, &s, len);
        PostSend(data, len, IPA(45, 150, 239, 37), 4000);
        return 0;
    }
    int Notify_RecvFromComplete6(char* data, int len, const _IP6& IpFrom, _Port PortFrom) override
    {
        PostRecv();
        CMaaString s(data, len, CMaaString::eMemString);
        __utf8_printf("Notify_RecvFromComplete([%J]:%d: \"%S\", %d)\n", IpFrom.const_ptr(), PortFrom, &s, len);
        _IP6 Ip;
        Ip.FromString("2a13:3d80:0:6::d");
        PostSend6(data, len, Ip, 4000);
        return 0;
    }
    int Notify_SendToComplete() override
    {
        __utf8_printf("Notify_SendToComplete()\n");
        return 0;
    }
    int Notify_SendToComplete6() override
    {
        __utf8_printf("Notify_SendToComplete6()\n");
        return 0;
    }
    void OnTimer(int f)
    {
        if (f == 2)
        {
            //__utf8_printf("SockCount-64/T=%d/%d, sess.R/T=%d/%d, e=%d/%d, sIOPool.R/T=%d/%d, gIOBufferPool.R/T=%d/%d\n", (int)gIOCPTcpSockCount - 64, (int)CMaaIOCPTcpSocket2::GetAllocator().GetTotalCount(), CMaaIOCPSession::GetAllocator().GetRef(), CMaaIOCPSession::GetAllocator().GetTotalCount(), (int)gErr1, (int)gErr2, (int)sIOPool.m_Ref, (int)sIOPool.m_TotalCount, (int)gIOBufferPool.m_Ref, (int)gIOBufferPool.m_TotalCount);
            //return;
            __utf8_printf("Closing %s server socket\n", GetDomainSock() == AF_INET6 ? "UDPv6" : "UDPv4");
        }
        //__utf8_printf("%p: CMaaIOCPTcpSocket2::OnTimer(%d)\n", this, f);
        CloseByException("Timer");
    }
};

DEF_ALLOCATOR(CMaaIOCPTcpSocket2)
//DEF_ALLOCATOR_(CMaaIOCPSockTimerT<CMaaIOCPTcpSocket2>)
//DEF_ALLOCATOR_(CMaaIOCPSockTimerT<CMaaUnivIOCPServer2>)

HANDLE hIOCP = INVALID_HANDLE_VALUE;

int IOCP_main2()
{
#ifdef TOOLSLIB_IOCP
    try
    {
        CMaaSockStartup st;
        gpSockStartup = &st;

        CMaaIOCPSockThread thr0(nullptr);
        thr0.Create();

        CMaaUnivIOCPServer2 * v4 = new CMaaUnivIOCPServer2(new CMaaIOCPSession, 8080), * v6 = new CMaaUnivIOCPServer2(new CMaaIOCPSession, 8080, AF_INET6);
        CMaaIOCPSession* pSession_u4 = new CMaaIOCPSession;
        CMaaIOCPSession* pSession_u6 = new CMaaIOCPSession;
        CMaaManualMutexLocker1 lk_u4(pSession_u4->lock);
        CMaaManualMutexLocker1 lk_u6(pSession_u6->lock);
        lk_u4.Lock();
        lk_u6.Lock();
        CMaaIOCPUdpServer2  * u4 = new CMaaIOCPUdpServer2(pSession_u4, 2000),  * u6 = new CMaaIOCPUdpServer2(pSession_u6, 2000, gIp6_0);
        lk_u6.UnLock();
        lk_u4.UnLock();
        /*
        CMaaIOCPTcpSocket2 v4(new CMaaIOCPSession, AF_INET), v6(new CMaaIOCPSession, AF_INET6);
        !v4.Bind(8080) && __utf8_printf("v4.Bind() - ok\n");
        !v6.Bind6(8080) && __utf8_printf("v6.Bind() - ok\n");
        !v4.Listen() && __utf8_printf("v4.Listen() - ok\n");
        !v6.Listen() && __utf8_printf("v6.Listen() - ok\n");
        v4.m_Timer1.Stop();
        v6.m_Timer1.Stop();
        */
        //v4->m_Timer2.StartExt(1000000);
        v4->m_Timer2.StartExt(120000000);
        v6->m_Timer2.StartExt(120000000);
        u4->m_Timer2.StartExt(120000000 + 10000000);
        u6->m_Timer2.StartExt(120000000 + 10000000);

/*
GET / HTTP/1.1
Host: starominskaya.su
m_pOtherSide
*/
        bool b = false;
        while (!b)
        {
            b = thr0.Wait(1000);
            __utf8_printf("SockCount-64/T=%d/%d, sess.R/T=%d/%d, e=%d/%d, sIOPool.R/T=%d/%d, gIOBufferPool.R/T=%d/%d\n", (int)gIOCPTcpSockCount - 64, (int)CMaaIOCPTcpSocket2::GetAllocator().GetTotalCount(), CMaaIOCPSession::GetAllocator().GetRef(), CMaaIOCPSession::GetAllocator().GetTotalCount(), (int)gErr1, (int)gErr2, (int)sIOPool.m_Ref, (int)sIOPool.m_TotalCount, (int)gIOBufferPool.m_Ref, (int)gIOBufferPool.m_TotalCount);
        }
        //thr0.Wait(INFINITE);
        //thr0.Wait(1 * 60000);
    }
    catch (XTOOIOCPSockErr err)
    {
        gpSockStartup = nullptr;
        __utf8_printf("catch %s\n", err.GetMsg());
        return 1;
    }
#endif
    return 0;

}
#endif



#endif
