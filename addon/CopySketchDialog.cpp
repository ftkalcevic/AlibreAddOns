// CopySketchDialog.cpp : the Copy Sketch dialog. See CopySketchDialog.h.

#include "stdafx.h"
#include "UtilitiesForAlibre.h"
#include "CopySketchDialog.h"
#include "Help.h"
#include "Log.h"

#include <cmath>
#include <cwchar>

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

using sketchcore::ConstraintType;
using sketchcore::FigureKind;

namespace
{
    // What the dialog had last time it was used, while Alibre runs.
    struct Remembered
    {
        std::wstring source;
        std::wstring target;
        CString scale = L"1";
        CString moveX = L"0";
        CString moveY = L"0";
        CString rotate = L"0";
        bool construction = true;
    };
    Remembered g_last;

    // A number without trailing zeros, to four decimals.
    CString Number(double value)
    {
        CString text;
        text.Format(L"%.4f", value);
        text.TrimRight(L'0');
        text.TrimRight(L'.');
        if (text == L"-0")
            text = L"0";
        return text;
    }

    // "3 lines" or "1 line".
    void AddCount(CString& text, int count, const wchar_t* one, const wchar_t* many)
    {
        if (count == 0)
            return;
        CString part;
        part.Format(L"%d %s", count, count == 1 ? one : many);
        if (!text.IsEmpty())
            text += L", ";
        text += part;
    }

    CString FigureCounts(const sketchcore::Sketch& sketch, bool construction)
    {
        CString text;
        AddCount(text, sketchcore::CountFigures(sketch, FigureKind::Line, construction), L"line", L"lines");
        AddCount(text, sketchcore::CountFigures(sketch, FigureKind::Arc, construction), L"arc", L"arcs");
        AddCount(text, sketchcore::CountFigures(sketch, FigureKind::Circle, construction), L"circle", L"circles");
        AddCount(text, sketchcore::CountFigures(sketch, FigureKind::Point, construction), L"point", L"points");
        AddCount(text, sketchcore::CountFigures(sketch, FigureKind::Spline, construction), L"spline", L"splines");
        return text;
    }

    void AddPoint(std::vector<float>& out, const CanvasFrame& frame, const sketchcore::Point2& p)
    {
        for (int k = 0; k < 3; ++k)
            out.push_back(static_cast<float>(frame.origin[k] + p.x * frame.uAxis[k] + p.y * frame.vAxis[k]));
    }
}

namespace
{
    // A modeless dialog inside Alibre gets no IsDialogMessage from Alibre's
    // message loop, so Tab, Enter and Escape are passed to it from a hook.
    HHOOK g_keyHook = nullptr;
    HWND g_keyDialog = nullptr;

    LRESULT CALLBACK KeyHook(int code, WPARAM wParam, LPARAM lParam)
    {
        if (code >= 0 && wParam == PM_REMOVE && g_keyDialog != nullptr)
        {
            MSG* pMessage = reinterpret_cast<MSG*>(lParam);
            if (pMessage->message >= WM_KEYFIRST && pMessage->message <= WM_KEYLAST &&
                (pMessage->hwnd == g_keyDialog || ::IsChild(g_keyDialog, pMessage->hwnd)) &&
                ::IsDialogMessageW(g_keyDialog, pMessage))
            {
                pMessage->message = WM_NULL;
                pMessage->wParam = 0;
                pMessage->lParam = 0;
            }
        }
        return ::CallNextHookEx(g_keyHook, code, wParam, lParam);
    }
}

BEGIN_MESSAGE_MAP(CCopySketchDlg, CDialog)
    ON_CBN_SELCHANGE(IDC_CS_SOURCE, &CCopySketchDlg::OnChange)
    ON_CBN_SELCHANGE(IDC_CS_TARGET, &CCopySketchDlg::OnTargetChange)
    ON_EN_CHANGE(IDC_CS_SCALE, &CCopySketchDlg::OnChange)
    ON_EN_CHANGE(IDC_CS_MOVE_X, &CCopySketchDlg::OnChange)
    ON_EN_CHANGE(IDC_CS_MOVE_Y, &CCopySketchDlg::OnChange)
    ON_EN_CHANGE(IDC_CS_ROTATE, &CCopySketchDlg::OnChange)
    ON_BN_CLICKED(IDC_CS_CONSTRUCTION, &CCopySketchDlg::OnChange)
    ON_BN_CLICKED(IDC_CS_PICK_SOURCE, &CCopySketchDlg::OnPickSource)
    ON_BN_CLICKED(IDC_CS_PICK_TARGET, &CCopySketchDlg::OnPickTarget)
    ON_BN_CLICKED(IDC_HELP_BUTTON, &CCopySketchDlg::OnHelpButton)
    ON_NOTIFY(UDN_DELTAPOS, IDC_CS_ROTATE_SPIN, &CCopySketchDlg::OnSpin)
    ON_NOTIFY(UDN_DELTAPOS, IDC_CS_SCALE_SPIN, &CCopySketchDlg::OnSpin)
    ON_NOTIFY(UDN_DELTAPOS, IDC_CS_MOVE_X_SPIN, &CCopySketchDlg::OnSpin)
    ON_NOTIFY(UDN_DELTAPOS, IDC_CS_MOVE_Y_SPIN, &CCopySketchDlg::OnSpin)
    ON_WM_DESTROY()
END_MESSAGE_MAP()

CCopySketchDlg::CCopySketchDlg(CCopySketchCommand* pCommand, const std::vector<SketchEntry>& sketches,
                               IADSession* pSession)
    : CDialog(IDD_COPY_SKETCH, nullptr)
    , m_pCommand(pCommand)
    , m_sketches(sketches)
    , m_listedSketches(sketches.size())
    , m_createdPlane(-1)
    , m_session(pSession)
    , m_sourceIndex(-1)
    , m_sourceRead(false)
    , m_targetIndex(-1)
    , m_planned(false)
    , m_initialised(false)
    , m_pickMode(PickMode::None)
    , m_filterSaved(false)
    , m_oldSketches2D(VARIANT_FALSE)
    , m_oldPlanes(VARIANT_FALSE)
    , m_oldSolid(ADSelectionFilterOption_AD_NONE)
{
}

BOOL CCopySketchDlg::OnInitDialog()
{
    CDialog::OnInitDialog();

    g_keyDialog = GetSafeHwnd();
    if (g_keyHook == nullptr)
        g_keyHook = ::SetWindowsHookExW(WH_GETMESSAGE, &KeyHook, nullptr, ::GetCurrentThreadId());

    CComboBox* pSource = static_cast<CComboBox*>(GetDlgItem(IDC_CS_SOURCE));
    CComboBox* pTarget = static_cast<CComboBox*>(GetDlgItem(IDC_CS_TARGET));
    int source = 0, target = -1;
    for (int i = 0; i < static_cast<int>(m_sketches.size()); ++i)
    {
        pSource->AddString(m_sketches[i].label.c_str());
        pTarget->AddString(m_sketches[i].label.c_str());
        if (m_sketches[i].label == g_last.source)
            source = i;
        if (m_sketches[i].label == g_last.target)
            target = i;
    }
    // After the sketches, the design planes a new target sketch can be made on.
    m_planes = ListPlanes(m_session);
    for (const PlaneEntry& plane : m_planes)
        pTarget->AddString(plane.label.c_str());

    // The target defaults to the first sketch that isn't the source.
    if (target < 0)
        target = (m_sketches.size() > 1) ? (source == 0 ? 1 : 0) : 0;
    pSource->SetCurSel(source);
    pTarget->SetCurSel(target);

    SetDlgItemText(IDC_CS_SCALE, g_last.scale);
    SetDlgItemText(IDC_CS_MOVE_X, g_last.moveX);
    SetDlgItemText(IDC_CS_MOVE_Y, g_last.moveY);
    SetDlgItemText(IDC_CS_ROTATE, g_last.rotate);
    CheckDlgButton(IDC_CS_CONSTRUCTION, g_last.construction ? BST_CHECKED : BST_UNCHECKED);

    for (int id : { IDC_CS_SCALE_SPIN, IDC_CS_MOVE_X_SPIN, IDC_CS_MOVE_Y_SPIN, IDC_CS_ROTATE_SPIN })
    {
        CSpinButtonCtrl* pSpin = static_cast<CSpinButtonCtrl*>(GetDlgItem(id));
        pSpin->SetRange32(0, 100);
        pSpin->SetPos32(50);
    }
    // Holding a move arrow speeds up: iDelta grows with how long it's held.
    static UDACCEL moveAccel[] = { { 0, 1 }, { 1, 2 }, { 2, 5 }, { 3, 10 }, { 4, 25 } };
    for (int id : { IDC_CS_MOVE_X_SPIN, IDC_CS_MOVE_Y_SPIN })
        static_cast<CSpinButtonCtrl*>(GetDlgItem(id))->SetAccel(_countof(moveAccel), moveAccel);

    m_initialised = true;
    Update();
    SetPickMode(PickMode::Source);
    return TRUE;
}

void CCopySketchDlg::OnPickSource()
{
    SetPickMode(IsDlgButtonChecked(IDC_CS_PICK_SOURCE) == BST_CHECKED ? PickMode::Source : PickMode::None);
}

void CCopySketchDlg::OnHelpButton()
{
    ShowHelp(L"copy-sketch");
}

void CCopySketchDlg::OnPickTarget()
{
    SetPickMode(IsDlgButtonChecked(IDC_CS_PICK_TARGET) == BST_CHECKED ? PickMode::Target : PickMode::None);
}

void CCopySketchDlg::SetHint(const CString& text)
{
    SetDlgItemText(IDC_CS_PICK_HINT, text);
}

// While picking, Alibre's selection filter takes 2D sketches, and faces for the
// target; it's put back when picking stops.
void CCopySketchDlg::SetPickMode(PickMode mode)
{
    m_pickMode = mode;
    CheckDlgButton(IDC_CS_PICK_SOURCE, mode == PickMode::Source ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(IDC_CS_PICK_TARGET, mode == PickMode::Target ? BST_CHECKED : BST_UNCHECKED);
    switch (mode)
    {
    case PickMode::None:
        SetHint(L"Press Pick to choose a sketch in the model or the Design Explorer.");
        break;
    case PickMode::Source:
        SetHint(L"Click a figure of the sketch to copy, or the sketch in the Design Explorer.");
        break;
    case PickMode::Target:
        SetHint(L"Click a figure of the target sketch, or the sketch in the Design Explorer, "
                L"or a flat face or a plane for a new sketch.");
        break;
    }

    try
    {
        IADDesignSessionPtr design(m_session);
        IADDesignSelectionFilterPtr filter = design != nullptr ? design->GetSelectionFilter() : nullptr;
        if (filter == nullptr)
            return;
        if (!m_filterSaved && mode != PickMode::None)
        {
            m_oldSketches2D = filter->GetSketches2D();
            m_oldPlanes = filter->GetPlanes();
            m_oldSolid = filter->GetSolid();
            m_filterSaved = true;
        }
        if (mode == PickMode::None)
        {
            if (m_filterSaved)
            {
                filter->PutSketches2D(m_oldSketches2D);
                filter->PutPlanes(m_oldPlanes);
                filter->PutSolid(m_oldSolid);
                m_filterSaved = false;
                Log(L"[copy sketch] selection filter put back");
            }
            return;
        }
        filter->PutSketches2D(VARIANT_TRUE);
        filter->PutPlanes(mode == PickMode::Target ? VARIANT_TRUE : m_oldPlanes);
        if (mode == PickMode::Target && m_oldSolid != ADSelectionFilterOption_AD_FACES &&
            m_oldSolid != ADSelectionFilterOption_AD_FACES_EDGES &&
            m_oldSolid != ADSelectionFilterOption_AD_FACES_EDGES_VERTICES)
            filter->PutSolid(ADSelectionFilterOption_AD_FACES);
        else
            filter->PutSolid(m_oldSolid);
        Log(L"[copy sketch] picking the %s: selection filter 2D sketches on, planes %d, solid %d "
            L"(was planes %d, solid %d, sketches %d)",
            mode == PickMode::Source ? L"source" : L"target", filter->GetPlanes() != VARIANT_FALSE,
            static_cast<int>(filter->GetSolid()), m_oldPlanes != VARIANT_FALSE, static_cast<int>(m_oldSolid),
            m_oldSketches2D != VARIANT_FALSE);
    }
    catch (const _com_error& error)
    {
        Log(L"[copy sketch] the selection filter couldn't be set, hr=0x%08X", static_cast<unsigned>(error.Error()));
    }
}

int CCopySketchDlg::FindSketch(const PickedItem& picked) const
{
    for (size_t i = 0; i < m_sketches.size(); ++i)
        if (m_sketches[i].name == picked.sketchName && m_sketches[i].owner == picked.sketchOwner)
            return static_cast<int>(i);
    return -1;
}

void CCopySketchDlg::OnPick()
{
    if (m_pickMode == PickMode::None || m_session == nullptr)
        return;
    PickedItem picked;
    if (!ReadPick(m_session, picked))
        return;

    if (picked.sketch != nullptr)
    {
        const int index = FindSketch(picked);
        if (index < 0)
        {
            SetHint(CString(L"The sketch ") + picked.sketchName.c_str() + L" isn't in the list.");
            return;
        }
        if (m_pickMode == PickMode::Source)
        {
            if (index >= static_cast<int>(m_listedSketches))
                return;
            static_cast<CComboBox*>(GetDlgItem(IDC_CS_SOURCE))->SetCurSel(index);
            Update();
            SetPickMode(PickMode::Target);
        }
        else
        {
            static_cast<CComboBox*>(GetDlgItem(IDC_CS_TARGET))->SetCurSel(index);
            Update();
            SetPickMode(PickMode::None);
        }
        return;
    }

    if (picked.face != nullptr)
    {
        if (m_pickMode != PickMode::Target)
            SetHint(picked.designPlane ? L"That's a plane. Pick a sketch to copy from; planes are for the target."
                                       : L"That's a face. Pick a sketch to copy from; faces are for the target.");
        else if (!picked.planar)
            SetHint(L"That face isn't flat, so a sketch can't go on it.");
        else if (UseNewSketch(picked))
        {
            m_createdPlane = -1;
            SetPickMode(PickMode::None);
        }
    }
}

// Makes a sketch on the picked face or plane now, so the preview is in its
// plane as Alibre lays it out, and makes it the target. A sketch made on an
// earlier face or plane is deleted first.
bool CCopySketchDlg::UseNewSketch(const PickedItem& picked)
{
    if (m_pCommand == nullptr || !m_pCommand->CanChangeModel())
        return false;
    CComboBox* pTarget = static_cast<CComboBox*>(GetDlgItem(IDC_CS_TARGET));

    m_pCommand->StartChangingModel();
    if (m_request.created != nullptr)
    {
        try
        {
            Log(L"[copy sketch] deleting the sketch made on the last face or plane");
            m_request.created->Delete();
        }
        catch (const _com_error& error)
        {
            Log(L"[copy sketch] it couldn't be deleted, hr=0x%08X", static_cast<unsigned>(error.Error()));
        }
        m_request.created = nullptr;
        m_createdPlane = -1;
        m_sketches.resize(m_listedSketches);
        pTarget->DeleteString(static_cast<UINT>(m_listedSketches));
        m_targetIndex = -1;
    }

    const int source = static_cast<CComboBox*>(GetDlgItem(IDC_CS_SOURCE))->GetCurSel();
    const std::wstring name = L"Copy of " + (source >= 0 ? m_sketches[source].name : std::wstring(L"sketch"));
    SketchEntry entry;
    std::wstring problem;
    const bool made = CreateSketchOnFace(m_session, picked, name, entry, problem);
    m_pCommand->StopChangingModel();
    if (!made)
    {
        SetHint(problem.c_str());
        Update();
        return false;
    }

    m_request.created = entry.sketch;
    m_sketches.push_back(entry);
    pTarget->InsertString(static_cast<int>(m_listedSketches), entry.label.c_str());
    pTarget->SetCurSel(static_cast<int>(m_listedSketches));
    Update();
    return true;
}

void CCopySketchDlg::OnChange()
{
    if (m_initialised)
        Update();
}

// A design plane chosen in the target list gets a new sketch on it, as a picked
// one does. The list holds the sketches, then a new sketch if one was made, then
// the planes.
void CCopySketchDlg::OnTargetChange()
{
    if (!m_initialised)
        return;
    CComboBox* pTarget = static_cast<CComboBox*>(GetDlgItem(IDC_CS_TARGET));
    const int selected = pTarget->GetCurSel();
    const int plane = selected - static_cast<int>(m_sketches.size());
    if (selected < 0 || plane < 0 || plane >= static_cast<int>(m_planes.size()))
    {
        Update();
        return;
    }
    if (plane == m_createdPlane && m_request.created != nullptr)
    {
        // Already made on this plane: choose it again.
        pTarget->SetCurSel(static_cast<int>(m_listedSketches));
        Update();
        return;
    }
    if (UseNewSketch(m_planes[plane].item))
    {
        m_createdPlane = plane;
        return;
    }
    pTarget->SetCurSel(m_targetIndex);
    Update();
}

// The spinners step the number in the box beside them: scale by 0.1 (Ctrl: 1),
// move by 1 display unit (Ctrl: 10), rotate by 1 degree (Ctrl: 90).
void CCopySketchDlg::OnSpin(NMHDR* pNotify, LRESULT* pResult)
{
    const NMUPDOWN* pUpDown = reinterpret_cast<const NMUPDOWN*>(pNotify);
    *pResult = 1;       // the spinner keeps its own position; the number is in the edit box
    const bool control = GetKeyState(VK_CONTROL) < 0;
    int edit = 0;
    double step = 0.0;
    switch (pNotify->idFrom)
    {
    case IDC_CS_SCALE_SPIN:  edit = IDC_CS_SCALE;  step = control ? 1.0 : 0.1;   break;
    case IDC_CS_MOVE_X_SPIN: edit = IDC_CS_MOVE_X; step = control ? 10.0 : 1.0;  break;
    case IDC_CS_MOVE_Y_SPIN: edit = IDC_CS_MOVE_Y; step = control ? 10.0 : 1.0;  break;
    case IDC_CS_ROTATE_SPIN: edit = IDC_CS_ROTATE; step = control ? 90.0 : 1.0;  break;
    default:                 return;
    }
    double value = 0.0;
    if (!ReadNumber(edit, value))
        value = (edit == IDC_CS_SCALE) ? 1.0 : 0.0;
    // The move spinners accelerate: their step is multiplied by the size of iDelta.
    if (edit == IDC_CS_MOVE_X || edit == IDC_CS_MOVE_Y)
        step *= std::abs(pUpDown->iDelta);
    double next = value + (pUpDown->iDelta > 0 ? step : -step);
    if (edit == IDC_CS_ROTATE)
        next = std::fmod(next, 360.0);
    // A scale stays above 0: below the first step it steps by a tenth of itself.
    if (edit == IDC_CS_SCALE && next <= 1e-9)
        next = value * (pUpDown->iDelta > 0 ? 1.1 : 0.9);
    SetDlgItemText(edit, Number(next));
}

bool CCopySketchDlg::ReadNumber(int id, double& value)
{
    CString text;
    GetDlgItemText(id, text);
    text.Trim();
    if (text.IsEmpty())
        return false;
    wchar_t* end = nullptr;
    value = std::wcstod(text, &end);
    return end != nullptr && *end == L'\0' && std::isfinite(value);
}

CString CCopySketchDlg::Length(double sourceValue, const SketchEntry& target) const
{
    const double display = m_plan.TargetValue(sourceValue) * target.modelMm / target.displayMm;
    return Number(display) + L" " + target.displayUnit.c_str();
}

void CCopySketchDlg::Update()
{
    const int source = static_cast<CComboBox*>(GetDlgItem(IDC_CS_SOURCE))->GetCurSel();
    int target = static_cast<CComboBox*>(GetDlgItem(IDC_CS_TARGET))->GetCurSel();
    if (target >= static_cast<int>(m_sketches.size()))
        target = -1;        // a plane entry, until its sketch is made
    m_planned = false;
    CString report;

    if (source >= 0 && source != m_sourceIndex)
    {
        CWaitCursor wait;
        m_sourceIndex = source;
        m_sourceProblem.clear();
        m_sourceRead = ReadSourceSketch(m_sketches[source], m_source, m_sourceProblem);
    }
    if (target >= 0 && target != m_targetIndex)
    {
        m_targetIndex = target;
        m_frame = ReadCanvasFrame(m_sketches[target], m_session);
        const CString units = m_sketches[target].displayUnit.c_str();
        SetDlgItemText(IDC_CS_UNITS_X, units);
        SetDlgItemText(IDC_CS_UNITS_Y, units);
    }

    double scale = 1.0, moveX = 0.0, moveY = 0.0, rotate = 0.0;
    if (source < 0 || target < 0)
        report = L"Choose the source and target sketches.";
    else if (!m_sourceRead)
        report = (L"The source sketch can't be read. " + m_sourceProblem).c_str();
    else if (!ReadNumber(IDC_CS_SCALE, scale) || scale <= 0.0)
        report = L"Scale must be a number above 0.";
    else if (!ReadNumber(IDC_CS_MOVE_X, moveX) || !ReadNumber(IDC_CS_MOVE_Y, moveY))
        report = L"Move X and Y must be numbers.";
    else if (!ReadNumber(IDC_CS_ROTATE, rotate))
        report = L"Rotate must be a number of degrees.";
    else
    {
        const SketchEntry& from = m_sketches[source];
        const SketchEntry& to = m_sketches[target];
        sketchcore::CopyOptions options;
        options.construction = IsDlgButtonChecked(IDC_CS_CONSTRUCTION) == BST_CHECKED;
        options.transform.scale = scale;
        options.transform.angleDegrees = rotate;
        options.transform.dx = moveX * to.displayMm / to.modelMm;
        options.transform.dy = moveY * to.displayMm / to.modelMm;
        options.transform.unitFactor = from.modelMm / to.modelMm;
        m_plan = sketchcore::PlanCopy(m_source.sketch, m_source.dimensions, options);
        m_planned = true;
        report = Report(from, to);
    }

    SetDlgItemText(IDC_CS_REPORT, report);
    GetDlgItem(IDOK)->EnableWindow(m_planned && !m_plan.sketch.figures.empty());
    ShowPreview();
}

CString CCopySketchDlg::Report(const SketchEntry& source, const SketchEntry& target) const
{
    const wchar_t* const newline = L"\r\n";
    CString text;

    // Figures.
    const CString figures = FigureCounts(m_plan.sketch, false);
    const CString construction = FigureCounts(m_plan.sketch, true);
    text = L"Figures: " + (figures.IsEmpty() ? CString(L"none") : figures);
    if (!construction.IsEmpty())
        text += L"; construction: " + construction;
    text += newline;
    if (m_plan.constructionLeftOut > 0)
    {
        CString line;
        line.Format(L"Construction figures left out: %d%s", m_plan.constructionLeftOut, newline);
        text += line;
    }
    CString notCopied;
    AddCount(notCopied, m_source.ellipses, L"ellipse or elliptical arc", L"ellipses and elliptical arcs");
    AddCount(notCopied, m_source.otherFigures, L"other figure (text?)", L"other figures (text?)");
    AddCount(notCopied, m_source.unreadableFigures, L"figure that couldn't be read",
             L"figures that couldn't be read");
    if (!notCopied.IsEmpty())
        text += L"Not copied: " + notCopied + newline;
    if (m_source.hiddenReferences > 0)
    {
        CString line;
        line.Format(L"Left out: %d of Alibre's own reference figures (axes or origin brought into the sketch)%s",
                    m_source.hiddenReferences, newline);
        text += line;
    }
    if (std::fabs(source.modelMm - target.modelMm) > 1e-9)
    {
        CString line;
        line.Format(L"Units: the source's model units are %s mm, the target's %s mm; lengths are converted.%s",
                    static_cast<const wchar_t*>(Number(source.modelMm)),
                    static_cast<const wchar_t*>(Number(target.modelMm)), newline);
        text += line;
    }

    // Constraints.
    CString constraints;
    AddCount(constraints, sketchcore::CountConstraints(m_plan, ConstraintType::Coincident), L"coincident", L"coincident");
    AddCount(constraints, sketchcore::CountConstraints(m_plan, ConstraintType::Horizontal), L"horizontal", L"horizontal");
    AddCount(constraints, sketchcore::CountConstraints(m_plan, ConstraintType::Vertical), L"vertical", L"vertical");
    AddCount(constraints, sketchcore::CountConstraints(m_plan, ConstraintType::Parallel), L"parallel", L"parallel");
    AddCount(constraints, sketchcore::CountConstraints(m_plan, ConstraintType::Perpendicular), L"perpendicular",
             L"perpendicular");
    AddCount(constraints, sketchcore::CountConstraints(m_plan, ConstraintType::Tangent), L"tangent", L"tangent");
    text += newline;
    text += L"Constraints: " + (constraints.IsEmpty() ? CString(L"none") : constraints) + newline;
    if (m_plan.hv == sketchcore::HVMapping::Swap)
        text += CString(L"Horizontal and vertical are swapped for the rotation.") + newline;
    else if (m_plan.hv == sketchcore::HVMapping::Drop)
        text += CString(L"Horizontal and vertical are left out: the rotation isn't a multiple of 90\u00B0; "
                        L"parallel and perpendicular hold the lines' directions instead.") + newline;

    // Dimensions.
    const size_t total = m_source.dimensions.size();
    CString line;
    line.Format(L"%sDimensions: %zu of %zu placed%s", newline, m_plan.dimensions.placed.size(),
                total + static_cast<size_t>(m_source.unreadableDimensions), newline);
    text += line;
    for (const sketchcore::PlacedDimension& d : m_plan.dimensions.placed)
    {
        CString guessed;
        if (d.guessedAmong > 0)
            guessed.Format(L" (guessed: the first of %d parallel lines this long)", d.guessedAmong);
        line.Format(L"  %s on a %S%s%s", static_cast<const wchar_t*>(Length(d.value, target)),
                    sketchcore::DimensionTargetName(d.target), static_cast<const wchar_t*>(guessed), newline);
        text += line;
    }
    for (const sketchcore::SkippedDimension& s : m_plan.dimensions.skipped)
    {
        CString value;
        if (s.reason == sketchcore::SkipReason::Unsupported)
            value.Format(L"type %d, value %s", s.type, static_cast<const wchar_t*>(Number(s.value)));
        else
            value = Length(s.value, target);
        CString why;
        switch (s.reason)
        {
        case sketchcore::SkipReason::Ambiguous:
            why.Format(L"skipped, %d figures or point pairs fit and it can't tell which", s.candidates);
            break;
        case sketchcore::SkipReason::Unmatched:
            why = L"skipped, nothing in the sketch measures this (it may be a horizontal or vertical distance)";
            break;
        case sketchcore::SkipReason::Unsupported:
            why = L"skipped, an angle or another kind that isn't copied";
            break;
        }
        line.Format(L"  %s: %s%s", static_cast<const wchar_t*>(value), static_cast<const wchar_t*>(why), newline);
        text += line;
    }
    if (m_source.unreadableDimensions > 0)
    {
        line.Format(L"  %d couldn't be read%s", m_source.unreadableDimensions, newline);
        text += line;
    }
    if (!m_frame.valid)
        text += CString(newline) + L"The target sketch's place couldn't be read, so there's no preview.";
    return text;
}

void CCopySketchDlg::ShowPreview()
{
    if (m_pCommand == nullptr)
        return;
    PreviewLines lines;
    if (m_planned && m_frame.valid)
    {
        // Point markers a fiftieth of the copy's size.
        sketchcore::Point2 lower, upper;
        double marker = 0.1;
        if (sketchcore::Extents(m_plan.sketch, lower, upper))
            marker = (std::max)(sketchcore::Distance(lower, upper) / 50.0, 1e-3);

        for (const sketchcore::Figure& f : m_plan.sketch.figures)
        {
            std::vector<std::vector<float>>& out = f.construction ? lines.construction : lines.figures;
            std::vector<std::vector<sketchcore::Point2>> pieces;
            if (f.kind == FigureKind::Point)
                pieces = sketchcore::PointMarker(f.start, marker);
            else
                pieces.push_back(sketchcore::Polyline(f));
            for (const std::vector<sketchcore::Point2>& piece : pieces)
            {
                std::vector<float> points;
                points.reserve(piece.size() * 3);
                for (const sketchcore::Point2& p : piece)
                    AddPoint(points, m_frame, p);
                out.push_back(std::move(points));
            }
        }
    }
    m_pCommand->SetPreview(lines);
}

void CCopySketchDlg::OnOK()
{
    if (!m_planned || m_plan.sketch.figures.empty() || m_targetIndex < 0)
        return;
    const int source = static_cast<CComboBox*>(GetDlgItem(IDC_CS_SOURCE))->GetCurSel();
    g_last.source = source >= 0 ? m_sketches[source].label : L"";
    g_last.target = m_targetIndex < static_cast<int>(m_listedSketches) ? m_sketches[m_targetIndex].label : L"";
    GetDlgItemText(IDC_CS_SCALE, g_last.scale);
    GetDlgItemText(IDC_CS_MOVE_X, g_last.moveX);
    GetDlgItemText(IDC_CS_MOVE_Y, g_last.moveY);
    GetDlgItemText(IDC_CS_ROTATE, g_last.rotate);
    g_last.construction = IsDlgButtonChecked(IDC_CS_CONSTRUCTION) == BST_CHECKED;

    m_request.copy = true;
    m_request.plan = m_plan;
    m_request.target = m_sketches[m_targetIndex];
    if (m_request.created != nullptr && m_request.target.sketch == m_request.created && source >= 0)
        m_request.targetName = L"Copy of " + m_sketches[source].name;
    DestroyWindow();
}

void CCopySketchDlg::OnCancel()
{
    m_request.copy = false;
    DestroyWindow();
}

void CCopySketchDlg::OnDestroy()
{
    SetPickMode(PickMode::None);
    if (g_keyHook != nullptr)
    {
        ::UnhookWindowsHookEx(g_keyHook);
        g_keyHook = nullptr;
    }
    g_keyDialog = nullptr;
    CDialog::OnDestroy();
}

void CCopySketchDlg::PostNcDestroy()
{
    if (m_pCommand != nullptr)
        m_pCommand->DialogClosed(m_request);
    delete this;
}
