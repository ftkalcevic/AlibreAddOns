// ColourCommand.cpp : the Colours command. See ColourCommand.h.

#include "stdafx.h"
#include "UtilitiesForAlibre.h"
#include "ColourCommand.h"
#include "ColoursDialog.h"
#include "ColourAccess.h"
#include "Log.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

namespace
{
    // The command waiting for its dialog to open, and the one waiting to
    // end, each with a reference held.
    CColourCommand* g_pending = nullptr;
    UINT_PTR g_timer = 0;
    CColourCommand* g_finishing = nullptr;
    UINT_PTR g_finishTimer = 0;
    // The command with parts waiting for RegenerateAll, with a reference held.
    CColourCommand* g_regenerating = nullptr;
    UINT_PTR g_regenerateTimer = 0;
}

CColourCommand::CColourCommand(const std::wstring& sessionId)
    : CCommandBase(L"colours")
    , m_sessionId(sessionId)
    , m_pDialog(nullptr)
    , m_dialogStarted(false)
    , m_finishing(false)
{
}

CColourCommand::~CColourCommand()
{
}

void CColourCommand::StartChangingModel()
{
    if (m_site == nullptr)
        return;
    const HRESULT hr = m_site->StartChangingModel();
    Log(L"[colours] StartChangingModel hr=0x%08X", static_cast<unsigned>(hr));
}

void CColourCommand::StopChangingModel()
{
    if (m_site == nullptr)
        return;
    const HRESULT hr = m_site->StopChangingModel();
    Log(L"[colours] StopChangingModel hr=0x%08X", static_cast<unsigned>(hr));
}

void CColourCommand::Redraw()
{
    if (m_site == nullptr)
        return;
    HRESULT hr = m_site->InvalidateCanvas();
    Log(L"[colours] InvalidateCanvas hr=0x%08X", static_cast<unsigned>(hr));
    hr = m_site->UpdateCanvas();
    Log(L"[colours] UpdateCanvas hr=0x%08X", static_cast<unsigned>(hr));
}

void CColourCommand::ScheduleRegenerate(IADPartSession* pPart)
{
    if (pPart == nullptr || m_site == nullptr)
        return;
    bool listed = false;
    for (const IADPartSessionPtr& part : m_regenerate)
        listed = listed || SameObject(part, pPart);
    if (!listed)
        m_regenerate.push_back(pPart);
    if (g_regenerating != nullptr)
        return;             // one timer covers every part waiting
    AddRef();
    g_regenerating = this;
    g_regenerateTimer = ::SetTimer(nullptr, 0, 0, &CColourCommand::RegenerateTimer);
    if (g_regenerateTimer == 0)
    {
        Log(L"[colours] SetTimer failed, error %lu; regenerating now", GetLastError());
        g_regenerating = nullptr;
        RegeneratePending();
        Release();
    }
}

void CALLBACK CColourCommand::RegenerateTimer(HWND, UINT, UINT_PTR id, DWORD)
{
    AFX_MANAGE_STATE(AfxGetStaticModuleState());
    ::KillTimer(nullptr, id);
    if (id != g_regenerateTimer || g_regenerating == nullptr)
        return;
    CColourCommand* pCommand = g_regenerating;
    g_regenerating = nullptr;
    g_regenerateTimer = 0;
    pCommand->RegeneratePending();
    pCommand->Release();
}

void CColourCommand::RegeneratePending()
{
    std::vector<IADPartSessionPtr> parts;
    parts.swap(m_regenerate);
    if (m_site == nullptr)
        return;
    for (const IADPartSessionPtr& part : parts)
    {
        const ULONGLONG start = ::GetTickCount64();
        const HRESULT hr = part->raw_RegenerateAll();
        Log(L"[colours] RegenerateAll on '%s' hr=0x%08X, %llu ms", SessionName(part).c_str(),
            static_cast<unsigned>(hr), ::GetTickCount64() - start);
    }
    if (!parts.empty())
        Redraw();
}

HWND CColourCommand::ViewportHwnd() const
{
    if (m_site == nullptr)
        return nullptr;
    long handle = 0;
    const HRESULT hr = m_site->GetViewportHwnd(&handle);
    if (FAILED(hr))
    {
        Log(L"[colours] GetViewportHwnd hr=0x%08X", static_cast<unsigned>(hr));
        return nullptr;
    }
    // Window handles fit in 32 bits; sign-extend as Windows does.
    return reinterpret_cast<HWND>(static_cast<LONG_PTR>(handle));
}

STDMETHODIMP CColourCommand::putref_CommandSite(struct IADAddOnCommandSite* pSite)
{
    AFX_MANAGE_STATE(AfxGetStaticModuleState());
    CCommandBase::putref_CommandSite(pSite);
    Log(L"[colours] command site %s", pSite != nullptr ? L"set" : L"cleared");

    // Open the dialog once Alibre's call has returned.
    if (pSite != nullptr && !m_dialogStarted && g_pending == nullptr)
    {
        m_dialogStarted = true;
        AddRef();
        g_pending = this;
        g_timer = ::SetTimer(nullptr, 0, 0, &CColourCommand::OpenDialogTimer);
        if (g_timer == 0)
        {
            Log(L"[colours] SetTimer failed, error %lu", GetLastError());
            g_pending = nullptr;
            Release();
        }
    }
    return S_OK;
}

void CALLBACK CColourCommand::OpenDialogTimer(HWND, UINT, UINT_PTR id, DWORD)
{
    AFX_MANAGE_STATE(AfxGetStaticModuleState());
    ::KillTimer(nullptr, id);
    if (id != g_timer || g_pending == nullptr)
        return;
    CColourCommand* pCommand = g_pending;
    g_pending = nullptr;
    g_timer = 0;
    try
    {
        pCommand->OpenDialog();
    }
    catch (const _com_error& error)
    {
        Log(L"[colours] the dialog couldn't open, hr=0x%08X", static_cast<unsigned>(error.Error()));
    }
    pCommand->Release();
}

void CColourCommand::OpenDialog()
{
    if (m_site == nullptr || theApp.m_pRoot == nullptr)
    {
        Log(L"[colours] the command ended before its dialog opened");
        return;
    }
    try
    {
        m_session = theApp.m_pRoot->GetSessions()->GetItem(_variant_t(m_sessionId.c_str()));
    }
    catch (const _com_error& error)
    {
        Log(L"[colours] session '%s' not found, hr=0x%08X", m_sessionId.c_str(), static_cast<unsigned>(error.Error()));
    }
    if (m_session == nullptr)
    {
        m_site->Terminate();
        return;
    }

    CWnd* pParent = theApp.m_hAlibreWnd != nullptr ? CWnd::FromHandle(theApp.m_hAlibreWnd) : nullptr;
    CColoursDlg* pDialog = new CColoursDlg(this, m_session);
    if (!pDialog->Create(IDD_COLOURS, pParent))
    {
        Log(L"[colours] the dialog couldn't be created");
        delete pDialog;
        m_site->Terminate();
        return;
    }
    m_pDialog = pDialog;
    pDialog->ShowWindow(SW_SHOW);
}

STDMETHODIMP CColourCommand::OnSelectionChange()
{
    AFX_MANAGE_STATE(AfxGetStaticModuleState());
    if (m_pDialog != nullptr)
        m_pDialog->OnSelectionChange();
    return S_OK;
}

void CColourCommand::DialogClosed()
{
    m_pDialog = nullptr;
    if (m_finishing || m_site == nullptr)
        return;
    m_finishing = true;

    // End the command once the dialog's own calls have returned.
    AddRef();
    g_finishing = this;
    g_finishTimer = ::SetTimer(nullptr, 0, 0, &CColourCommand::FinishTimer);
    if (g_finishTimer == 0)
    {
        Log(L"[colours] SetTimer failed, error %lu; ending now", GetLastError());
        g_finishing = nullptr;
        if (m_site != nullptr)
            m_site->Terminate();
        Release();
    }
}

void CALLBACK CColourCommand::FinishTimer(HWND, UINT, UINT_PTR id, DWORD)
{
    AFX_MANAGE_STATE(AfxGetStaticModuleState());
    ::KillTimer(nullptr, id);
    if (id != g_finishTimer || g_finishing == nullptr)
        return;
    CColourCommand* pCommand = g_finishing;
    g_finishing = nullptr;
    g_finishTimer = 0;
    if (pCommand->m_site != nullptr)
        pCommand->m_site->Terminate();
    pCommand->Release();
}

STDMETHODIMP CColourCommand::OnTerminate()
{
    AFX_MANAGE_STATE(AfxGetStaticModuleState());
    Log(L"[colours] OnTerminate%s", m_pDialog != nullptr ? L": closing the dialog" : L"");
    m_site = nullptr;

    // Alibre ended the command (a native command, or the session closing).
    if (m_pDialog != nullptr)
        m_pDialog->DestroyWindow();
    return S_OK;
}
