// CopySketchCommand.cpp : the Copy Sketch command. See CopySketchCommand.h.

#include "stdafx.h"
#include "UtilitiesForAlibre.h"
#include "CopySketchCommand.h"
#include "CopySketchDialog.h"
#include "Log.h"
#include "SketchAccess.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

namespace
{
    // The command waiting for its dialog to open, and the one waiting to
    // finish, each with a reference held.
    CCopySketchCommand* g_pending = nullptr;
    UINT_PTR g_timer = 0;
    CCopySketchCommand* g_finishing = nullptr;
    UINT_PTR g_finishTimer = 0;

    // The preview's colours: the copy orange, construction figures paler.
    const long kFigureColour[4] = { 255, 120, 0, 255 };
    const long kConstructionColour[4] = { 255, 190, 120, 255 };
    const float kFigureLineWeight = 2.0f;
    const float kConstructionLineWeight = 1.0f;

    void DrawLines(IADAddOnCanvasDisplay* pCanvas, const wchar_t* name, const std::vector<std::vector<float>>& lines,
                   const long colour[4], float weight)
    {
        if (lines.empty())
            return;
        __int64 segment = 0;
        pCanvas->AddSubSegment(0, _bstr_t(name), &segment);
        pCanvas->SetSegmentColor(segment, colour[0], colour[1], colour[2], colour[3]);
        pCanvas->SetLineWeight(segment, weight);
        pCanvas->ToggleForegroundRendering(segment, VARIANT_TRUE);
        for (const std::vector<float>& line : lines)
        {
            if (line.size() < 6)
                continue;
            // The sample add-ons pass 1-based arrays.
            SAFEARRAY* pArray = SafeArrayCreateVector(VT_R4, 1, static_cast<ULONG>(line.size()));
            if (pArray == nullptr)
                continue;
            void* pData = nullptr;
            if (SUCCEEDED(SafeArrayAccessData(pArray, &pData)))
            {
                memcpy(pData, line.data(), line.size() * sizeof(float));
                SafeArrayUnaccessData(pArray);
                __int64 result = 0;
                const HRESULT hr = pCanvas->DrawPolyline(segment, &pArray, &result);
                if (FAILED(hr))
                    Log(L"[copy sketch] DrawPolyline failed hr=0x%08X", static_cast<unsigned>(hr));
            }
            SafeArrayDestroy(pArray);
        }
    }

    CString Summary(const CopyResult& result, const std::wstring& target)
    {
        CString text;
        if (result.changeFailed && result.figures == 0)
        {
            text.Format(L"%s couldn't be changed. The log has the details.", target.c_str());
            return text;
        }
        text.Format(L"Copied into %s:\n\n%d figures, %d constraints and %d dimensions added.", target.c_str(),
                    result.figures, result.constraints, result.dimensions);
        const int failed = result.figuresFailed + result.constraintsFailed + result.dimensionsFailed;
        const int skipped = result.constraintsSkipped + result.dimensionsSkipped;
        if (failed > 0 || skipped > 0 || result.changeFailed)
        {
            CString more;
            more.Format(L"\n\nAlibre refused %d figures, %d constraints and %d dimensions", result.figuresFailed,
                        result.constraintsFailed, result.dimensionsFailed);
            text += more;
            if (skipped > 0)
            {
                more.Format(L", and %d constraints or dimensions were left out because a figure was missing", skipped);
                text += more;
            }
            text += L".";
            if (result.changeFailed)
                text += L"\nFinishing the change (EndChange) failed.";
            text += L"\nThe log has the details: ";
            text += LogFolderPath().c_str();
            text += L"UtilitiesForAlibre.log";
        }
        return text;
    }
}

CCopySketchCommand::CCopySketchCommand(const std::wstring& sessionId)
    : CCommandBase(L"copy sketch")
    , m_sessionId(sessionId)
    , m_pDialog(nullptr)
    , m_dialogStarted(false)
    , m_finishing(false)
    , m_reportedRender(false)
{
}

CCopySketchCommand::~CCopySketchCommand()
{
}

void CCopySketchCommand::SetPreview(const PreviewLines& lines)
{
    m_preview = lines;
    if (m_site != nullptr)
        m_site->InvalidateCanvas();
}

void CCopySketchCommand::StartChangingModel()
{
    if (m_site == nullptr)
        return;
    const HRESULT hr = m_site->StartChangingModel();
    Log(L"[copy sketch] StartChangingModel hr=0x%08X", static_cast<unsigned>(hr));
}

void CCopySketchCommand::StopChangingModel()
{
    if (m_site == nullptr)
        return;
    const HRESULT hr = m_site->StopChangingModel();
    Log(L"[copy sketch] StopChangingModel hr=0x%08X", static_cast<unsigned>(hr));
}

STDMETHODIMP CCopySketchCommand::putref_CommandSite(struct IADAddOnCommandSite* pSite)
{
    AFX_MANAGE_STATE(AfxGetStaticModuleState());
    CCommandBase::putref_CommandSite(pSite);
    Log(L"[copy sketch] command site %s", pSite != nullptr ? L"set" : L"cleared");

    // Open the dialog once Alibre's call has returned.
    if (pSite != nullptr && !m_dialogStarted && g_pending == nullptr)
    {
        m_dialogStarted = true;
        AddRef();
        g_pending = this;
        g_timer = ::SetTimer(nullptr, 0, 0, &CCopySketchCommand::OpenDialogTimer);
        if (g_timer == 0)
        {
            Log(L"[copy sketch] SetTimer failed, error %lu", GetLastError());
            g_pending = nullptr;
            Release();
        }
    }
    return S_OK;
}

void CALLBACK CCopySketchCommand::OpenDialogTimer(HWND, UINT, UINT_PTR id, DWORD)
{
    AFX_MANAGE_STATE(AfxGetStaticModuleState());
    ::KillTimer(nullptr, id);
    if (id != g_timer || g_pending == nullptr)
        return;
    CCopySketchCommand* pCommand = g_pending;
    g_pending = nullptr;
    g_timer = 0;
    try
    {
        pCommand->OpenDialog();
    }
    catch (const _com_error& error)
    {
        Log(L"[copy sketch] the dialog couldn't open, hr=0x%08X", static_cast<unsigned>(error.Error()));
    }
    pCommand->Release();
}

void CCopySketchCommand::OpenDialog()
{
    if (m_site == nullptr || theApp.m_pRoot == nullptr)
    {
        Log(L"[copy sketch] the command ended before its dialog opened");
        return;
    }

    try
    {
        m_session = theApp.m_pRoot->GetSessions()->GetItem(_variant_t(m_sessionId.c_str()));
    }
    catch (const _com_error& error)
    {
        Log(L"[copy sketch] session '%s' not found, hr=0x%08X", m_sessionId.c_str(), static_cast<unsigned>(error.Error()));
    }

    const std::vector<SketchEntry> sketches = m_session != nullptr ? ListSketches(m_session) : std::vector<SketchEntry>();
    if (sketches.empty())
    {
        m_site->Terminate();
        ::MessageBoxW(theApp.m_hAlibreWnd, L"There are no sketches here to copy.", L"Copy Sketch",
                      MB_OK | MB_ICONINFORMATION);
        return;
    }

    // Selection changes reach the dialog, so let sketch figures be picked.
    const HRESULT hr = m_site->EnableSketchFigureSelection(VARIANT_TRUE);
    Log(L"[copy sketch] EnableSketchFigureSelection hr=0x%08X", static_cast<unsigned>(hr));

    CWnd* pParent = theApp.m_hAlibreWnd != nullptr ? CWnd::FromHandle(theApp.m_hAlibreWnd) : nullptr;
    CCopySketchDlg* pDialog = new CCopySketchDlg(this, sketches, m_session);
    if (!pDialog->Create(IDD_COPY_SKETCH, pParent))
    {
        Log(L"[copy sketch] the dialog couldn't be created");
        delete pDialog;
        m_site->Terminate();
        return;
    }
    m_pDialog = pDialog;
    pDialog->ShowWindow(SW_SHOW);
}

STDMETHODIMP CCopySketchCommand::OnSelectionChange()
{
    AFX_MANAGE_STATE(AfxGetStaticModuleState());
    if (m_pDialog != nullptr)
        m_pDialog->OnPick();
    return S_OK;
}

void CCopySketchCommand::DialogClosed(const CopyRequest& request)
{
    m_pDialog = nullptr;
    m_request = request;
    m_preview = PreviewLines();
    if (m_finishing)
        return;
    m_finishing = true;

    // Finish once the dialog's own calls have returned.
    AddRef();
    g_finishing = this;
    g_finishTimer = ::SetTimer(nullptr, 0, 0, &CCopySketchCommand::FinishTimer);
    if (g_finishTimer == 0)
    {
        Log(L"[copy sketch] SetTimer failed, error %lu; finishing now", GetLastError());
        g_finishing = nullptr;
        Finish();
        Release();
    }
}

void CALLBACK CCopySketchCommand::FinishTimer(HWND, UINT, UINT_PTR id, DWORD)
{
    AFX_MANAGE_STATE(AfxGetStaticModuleState());
    ::KillTimer(nullptr, id);
    if (id != g_finishTimer || g_finishing == nullptr)
        return;
    CCopySketchCommand* pCommand = g_finishing;
    g_finishing = nullptr;
    g_finishTimer = 0;
    pCommand->Finish();
    pCommand->Release();
}

void CCopySketchCommand::Finish()
{
    // End the command first, so the copy is written as the probe wrote, with no
    // add-on command running, and the preview goes.
    CopyRequest request = m_request;
    m_request = CopyRequest();
    if (m_site != nullptr)
        m_site->Terminate();

    try
    {
        // A sketch made on a picked face that the copy isn't going into.
        if (request.created != nullptr && (!request.copy || request.target.sketch != request.created))
        {
            Log(L"[copy sketch] deleting the unused new sketch");
            request.created->Delete();
        }
    }
    catch (const _com_error& error)
    {
        Log(L"[copy sketch] the unused new sketch couldn't be deleted, hr=0x%08X", static_cast<unsigned>(error.Error()));
    }

    if (!request.copy)
        return;
    try
    {
        if (request.created != nullptr && request.target.sketch == request.created && !request.targetName.empty())
        {
            request.created->PutName(_bstr_t(request.targetName.c_str()));
            request.target.name = request.targetName;
            request.target.label = request.targetName + L"  (" + request.target.owner + L")";
        }
    }
    catch (const _com_error& error)
    {
        Log(L"[copy sketch] the new sketch couldn't be renamed, hr=0x%08X", static_cast<unsigned>(error.Error()));
    }

    const CopyResult result = WriteCopy(request.target, request.plan);
    const int failed = result.figuresFailed + result.constraintsFailed + result.dimensionsFailed +
                       result.constraintsSkipped + result.dimensionsSkipped;
    ::MessageBoxW(theApp.m_hAlibreWnd, Summary(result, request.target.label), L"Copy Sketch",
                  MB_OK | (failed > 0 || result.changeFailed ? MB_ICONWARNING : MB_ICONINFORMATION));
}

STDMETHODIMP CCopySketchCommand::OnTerminate()
{
    AFX_MANAGE_STATE(AfxGetStaticModuleState());
    Log(L"[copy sketch] OnTerminate%s", m_pDialog != nullptr ? L": closing the dialog" : L"");
    m_preview = PreviewLines();
    m_site = nullptr;

    // Alibre ended the command (a native command, or the session closing):
    // close the dialog as Cancel.
    if (m_pDialog != nullptr)
        m_pDialog->DestroyWindow();
    return S_OK;
}

STDMETHODIMP CCopySketchCommand::On3DRender()
{
    AFX_MANAGE_STATE(AfxGetStaticModuleState());
    if (m_site == nullptr)
        return S_OK;

    // Alibre loses the graphics on pan, zoom and hover unless they're rebuilt
    // on every render.
    IUnknown* pContext = nullptr;
    const HRESULT hr = m_site->Begin3DDisplay(VARIANT_TRUE, &pContext);
    if (!m_reportedRender)
    {
        Log(L"[copy sketch] first On3DRender: Begin3DDisplay hr=0x%08X", static_cast<unsigned>(hr));
        m_reportedRender = true;
    }
    if (FAILED(hr))
        return S_OK;

    if (pContext != nullptr)
    {
        IADAddOnCanvasDisplayPtr canvas;
        pContext->QueryInterface(__uuidof(IADAddOnCanvasDisplay), reinterpret_cast<void**>(&canvas));
        pContext->Release();
        if (canvas != nullptr)
        {
            DrawLines(canvas, L"Copy Sketch construction", m_preview.construction, kConstructionColour,
                      kConstructionLineWeight);
            DrawLines(canvas, L"Copy Sketch", m_preview.figures, kFigureColour, kFigureLineWeight);
        }
    }
    m_site->End3DDisplay();
    return S_OK;
}
