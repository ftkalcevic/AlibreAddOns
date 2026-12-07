// ColoursDialog.cpp : the Colours dialog. See ColoursDialog.h.

#include "stdafx.h"
#include "UtilitiesForAlibre.h"
#include "ColoursDialog.h"
#include "ColourCommand.h"
#include "Help.h"
#include "Log.h"

#include <algorithm>
#include <fstream>
#include <sstream>

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

using sketchcore::Rgb;

namespace
{
    const UINT_PTR kDropTimer = 1;
    const UINT kDropWaitMs = 1500;  // how long a drop waits for Alibre's pick
    const int kImageSize = 16;
    const int kPaletteColumns = 8;

    // The current colour, while Alibre runs, and the palette, kept in palette.txt.
    Rgb g_current = { 30, 90, 210 };
    bool g_dropOnPart = false;
    // Where the dialog was last, while Alibre runs.
    CRect g_placement;
    bool g_placed = false;
    COLORREF g_customColours[16] = {};

    std::wstring PalettePath()
    {
        return LogFolderPath() + L"palette.txt";
    }

    std::vector<Rgb> LoadSavedPalette()
    {
        std::ifstream file(PalettePath(), std::ios::binary);
        if (!file)
            return sketchcore::DefaultPalette();
        std::stringstream text;
        text << file.rdbuf();
        const std::string narrow = text.str();
        return sketchcore::LoadPalette(std::wstring(narrow.begin(), narrow.end()));
    }

    COLORREF Ref(const Rgb& colour)
    {
        return RGB(colour.r, colour.g, colour.b);
    }

    Rgb FromRef(COLORREF colour)
    {
        return Rgb{ GetRValue(colour), GetGValue(colour), GetBValue(colour) };
    }

    CString Hex(const Rgb& colour)
    {
        return sketchcore::HexText(colour).c_str();
    }
}

namespace
{
    // A modeless dialog inside Alibre gets no IsDialogMessage from Alibre's
    // message loop, so Tab, Enter and Escape are passed to it from a hook (as
    // Copy Sketch does).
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

BEGIN_MESSAGE_MAP(CColoursDlg, CDialog)
    ON_EN_CHANGE(IDC_COL_HEX, &CColoursDlg::OnHexChange)
    ON_BN_CLICKED(IDC_COL_MORE, &CColoursDlg::OnMore)
    ON_BN_CLICKED(IDC_COL_APPLY, &CColoursDlg::OnApply)
    ON_BN_CLICKED(IDC_COL_USE_PART, &CColoursDlg::OnUsePart)
    ON_BN_CLICKED(IDC_COL_TAKE, &CColoursDlg::OnTakeColour)
    ON_BN_CLICKED(IDC_COL_REFRESH, &CColoursDlg::OnRefresh)
    ON_BN_CLICKED(IDC_COL_RESET, &CColoursDlg::OnReset)
    ON_BN_CLICKED(IDC_COL_DROP_FEATURE, &CColoursDlg::OnDropMode)
    ON_BN_CLICKED(IDC_COL_DROP_PART, &CColoursDlg::OnDropMode)
    ON_BN_CLICKED(IDC_HELP_BUTTON, &CColoursDlg::OnHelpButton)
    ON_NOTIFY(LVN_ITEMCHANGED, IDC_COL_LIST, &CColoursDlg::OnListSelect)
    ON_NOTIFY(NM_DBLCLK, IDC_COL_LIST, &CColoursDlg::OnListDoubleClick)
    ON_NOTIFY(LVN_KEYDOWN, IDC_COL_LIST, &CColoursDlg::OnListKeyDown)
    ON_WM_TIMER()
    ON_WM_DESTROY()
    ON_WM_SIZE()
    ON_WM_GETMINMAXINFO()
END_MESSAGE_MAP()

CColoursDlg::CColoursDlg(CColourCommand* pCommand, IADSession* pSession)
    : CDialog(IDD_COLOURS, nullptr)
    , m_pCommand(pCommand)
    , m_session(pSession)
    , m_assembly(IADAssemblySessionPtr(pSession) != nullptr)
    , m_updatingHex(false)
    , m_ignoreSelection(false)
    , m_dropPending(false)
    , m_filterSaved(false)
    , m_oldSolid(ADSelectionFilterOption_AD_NONE)
{
}

BOOL CColoursDlg::OnInitDialog()
{
    CDialog::OnInitDialog();

    g_keyDialog = GetSafeHwnd();
    if (g_keyHook == nullptr)
        g_keyHook = ::SetWindowsHookExW(WH_GETMESSAGE, &KeyHook, nullptr, ::GetCurrentThreadId());

    m_palette.SubclassDlgItem(IDC_COL_PALETTE, this);
    m_palette.SetOwner(this);
    m_palette.SetColours(LoadSavedPalette(), kPaletteColumns);
    m_current.SubclassDlgItem(IDC_COL_CURRENT, this);
    m_current.SetOwner(this);
    m_current.SetColours({ g_current }, 1);
    m_faceSwatch.SubclassDlgItem(IDC_COL_FACE_SWATCH, this);
    m_faceSwatch.SetOwner(this);
    m_faceSwatch.SetColours({ Rgb() }, 1);
    ShowFaceSwatch(false);

    m_list.SubclassDlgItem(IDC_COL_LIST, this);
    m_images.Create(kImageSize, kImageSize, ILC_COLOR32, 0, 16);
    m_list.SetExtendedStyle(LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
    m_list.SetImageList(&m_images, LVSIL_SMALL);
    CRect listRect;
    m_list.GetClientRect(&listRect);
    m_list.InsertColumn(0, L"", LVCFMT_LEFT, listRect.Width() - ::GetSystemMetrics(SM_CXVSCROLL));

    // Resizable: remember where every control was designed, then put the
    // dialog back where it was last time (while Alibre runs).
    SetUpLayout();
    if (g_placed)
    {
        CRect placed = g_placement;
        placed.right = placed.left + max(placed.Width(), m_minTrack.cx);
        placed.bottom = placed.top + max(placed.Height(), m_minTrack.cy);
        if (::MonitorFromRect(&placed, MONITOR_DEFAULTTONULL) != nullptr)
            SetWindowPos(nullptr, placed.left, placed.top, placed.Width(), placed.Height(),
                SWP_NOZORDER | SWP_NOACTIVATE);
    }

    CheckRadioButton(IDC_COL_DROP_FEATURE, IDC_COL_DROP_PART, g_dropOnPart ? IDC_COL_DROP_PART : IDC_COL_DROP_FEATURE);
    if (m_assembly)
        SetDlgItemText(IDC_COL_DROP_PART, L"the &part (its colour in this assembly)");

    SetCurrent(g_current);
    FillList();
    SetInfo(L"Drag a colour onto the model or onto a row of the list. Pick a face to see its colour.");
    return TRUE;
}

void CColoursDlg::OnHelpButton()
{
    ShowHelp(L"colours");
}

void CColoursDlg::SetInfo(const CString& text)
{
    SetDlgItemText(IDC_COL_INFO, text);
}

void CColoursDlg::ShowFaceSwatch(bool show, const Rgb& colour)
{
    if (show)
        m_faceSwatch.SetColour(0, colour);
    m_faceSwatch.SetEmpty(!show);
}

void CColoursDlg::SetCurrent(const Rgb& colour, bool updateHex)
{
    g_current = colour;
    m_current.SetColour(0, colour);
    if (updateHex)
    {
        m_updatingHex = true;
        SetDlgItemText(IDC_COL_HEX, Hex(colour));
        m_updatingHex = false;
    }
    // Frame the palette swatch that matches, if one does.
    int match = -1;
    const std::vector<Rgb>& palette = m_palette.Colours();
    for (size_t i = 0; i < palette.size(); ++i)
        if (palette[i] == colour)
        {
            match = static_cast<int>(i);
            break;
        }
    m_palette.SetSelected(match);
}

void CColoursDlg::OnHexChange()
{
    if (m_updatingHex)
        return;
    CString text;
    GetDlgItemText(IDC_COL_HEX, text);
    Rgb colour;
    if (sketchcore::ParseHex(static_cast<LPCWSTR>(text), colour))
        SetCurrent(colour, false);
}

void CColoursDlg::OnMore()
{
    CColorDialog dialog(Ref(g_current), CC_FULLOPEN | CC_ANYCOLOR, this);
    dialog.m_cc.lpCustColors = g_customColours;
    if (dialog.DoModal() == IDOK)
        SetCurrent(FromRef(dialog.GetColor()));
}

void CColoursDlg::SavePalette() const
{
    const std::wstring text = sketchcore::SavePalette(m_palette.Colours());
    std::ofstream file(PalettePath(), std::ios::binary | std::ios::trunc);
    if (!file)
    {
        Log(L"[colours] the palette couldn't be saved to %s", PalettePath().c_str());
        return;
    }
    std::string narrow;
    narrow.reserve(text.size());
    for (wchar_t c : text)
        narrow += static_cast<char>(c); // the palette text is ASCII
    file << narrow;
}

/////////////////////////////////////////////////////////////////////////////
// Swatches

void CColoursDlg::SwatchClicked(CSwatchCtrl* pSwatch, int index)
{
    if (pSwatch == &m_palette || pSwatch == &m_faceSwatch)
        SetCurrent(pSwatch->Colours()[index]);
}

void CColoursDlg::SwatchDoubleClicked(CSwatchCtrl* pSwatch, int index)
{
    if (pSwatch != &m_palette && pSwatch != &m_current)
        return;
    // Change the palette swatch, or the current colour.
    CColorDialog dialog(Ref(pSwatch->Colours()[index]), CC_FULLOPEN | CC_ANYCOLOR, this);
    dialog.m_cc.lpCustColors = g_customColours;
    if (dialog.DoModal() != IDOK)
        return;
    const Rgb colour = FromRef(dialog.GetColor());
    if (pSwatch == &m_palette)
    {
        m_palette.SetColour(index, colour);
        SavePalette();
    }
    SetCurrent(colour);
}

void CColoursDlg::SwatchDropped(CSwatchCtrl* pSwatch, int index, CPoint screen)
{
    const Rgb colour = pSwatch->Colours()[index];

    // On the palette: keep the colour there.
    CPoint client = screen;
    m_palette.ScreenToClient(&client);
    CRect paletteRect;
    m_palette.GetClientRect(&paletteRect);
    if (paletteRect.PtInRect(client))
    {
        const int slot = m_palette.HitTest(client);
        if (slot >= 0 && pSwatch != &m_palette)
        {
            m_palette.SetColour(slot, colour);
            SavePalette();
            SetCurrent(colour);
        }
        return;
    }

    // On the current colour swatch: make it current.
    client = screen;
    m_current.ScreenToClient(&client);
    CRect currentRect;
    m_current.GetClientRect(&currentRect);
    if (currentRect.PtInRect(client))
    {
        SetCurrent(colour);
        return;
    }

    // On a row of the list: on a selected row, all the selected rows.
    const int row = RowAt(screen);
    if (row >= 0)
    {
        const std::vector<int> selected = SelectedRows();
        if (std::find(selected.begin(), selected.end(), row) != selected.end())
        {
            ApplyToRows(selected, colour);
        }
        else
        {
            SelectOnly(row);
            ApplyToRow(row, colour);
        }
        return;
    }

    // Anywhere else on the dialog: nothing.
    CRect dialogRect;
    GetWindowRect(&dialogRect);
    if (dialogRect.PtInRect(screen))
        return;

    if (IsOverView(screen))
    {
        BeginDrop(colour, screen);
        return;
    }
    HWND hWnd = ::WindowFromPoint(screen);
    wchar_t className[128] = L"";
    if (hWnd != nullptr)
        ::GetClassNameW(hWnd, className, _countof(className));
    RECT viewRect = {};
    HWND hView = m_pCommand != nullptr ? m_pCommand->ViewportHwnd() : nullptr;
    if (hView != nullptr)
        ::GetWindowRect(hView, &viewRect);
    Log(L"[colours] drop outside the model view at (%ld,%ld), on a '%s' window; viewport %p rect (%ld,%ld,%ld,%ld)",
        screen.x, screen.y, className, hView, viewRect.left, viewRect.top, viewRect.right, viewRect.bottom);
    SetInfo(L"Drop colours on the model, or on a row of the list.");
}

/////////////////////////////////////////////////////////////////////////////
// The list

CString CColoursDlg::RowText(const ColourItem& item) const
{
    CString text = item.name.c_str();
    if (!item.read)
        return text + L"   (colour can't be read)";
    if (item.kind == ColourKind::Feature && item.usesPartColour)
        return text + L"   part colour";
    text += L"   ";
    text += Hex(ItemRgb(item));
    if (item.kind != ColourKind::Feature && item.part != nullptr && !item.showsFeatureColours)
        text += L"   (feature colours not shown)";
    return text;
}

// A feature using its part's colour is shown in the part's colour.
Rgb CColoursDlg::ShownColour(size_t row) const
{
    const ColourItem& item = m_items[row];
    if (item.kind == ColourKind::Feature && item.usesPartColour)
    {
        for (size_t i = row; i-- > 0;)
            if (m_items[i].kind != ColourKind::Feature)
                return m_items[i].read ? ItemRgb(m_items[i]) : Rgb{ 255, 255, 255 };
    }
    return item.read ? ItemRgb(item) : Rgb{ 255, 255, 255 };
}

void CColoursDlg::MakeRowImage(size_t row, CBitmap& bitmap) const
{
    const ColourItem& item = m_items[row];
    CClientDC screen(nullptr);
    CDC dc;
    dc.CreateCompatibleDC(&screen);
    bitmap.CreateCompatibleBitmap(&screen, kImageSize, kImageSize);
    CBitmap* pOld = dc.SelectObject(&bitmap);
    const CRect all(0, 0, kImageSize, kImageSize);
    dc.FillSolidRect(all, ::GetSysColor(COLOR_WINDOW));
    CRect swatch(1, 2, kImageSize - 1, kImageSize - 2);
    dc.FillSolidRect(swatch, Ref(ShownColour(row)));
    dc.Draw3dRect(swatch, RGB(96, 96, 96), RGB(96, 96, 96));
    if (!item.read)
    {
        // A cross for a colour that can't be read.
        CPen pen(PS_SOLID, 1, RGB(200, 0, 0));
        CPen* pOldPen = dc.SelectObject(&pen);
        dc.MoveTo(swatch.left, swatch.top);
        dc.LineTo(swatch.right, swatch.bottom);
        dc.MoveTo(swatch.right - 1, swatch.top);
        dc.LineTo(swatch.left - 1, swatch.bottom);
        dc.SelectObject(pOldPen);
    }
    else if (item.kind == ColourKind::Feature && item.usesPartColour)
    {
        // A pale inner square: inherited from the part.
        CRect inner = swatch;
        inner.DeflateRect(4, 3);
        dc.FillSolidRect(inner, ::GetSysColor(COLOR_WINDOW));
    }
    dc.SelectObject(pOld);
}

void CColoursDlg::FillList()
{
    m_items = ListColourItems(m_session);
    m_list.DeleteAllItems();
    while (m_images.GetImageCount() > 0)
        m_images.Remove(0);

    // In the Design Explorer's order, indented by depth.
    for (size_t i = 0; i < m_items.size(); ++i)
    {
        const ColourItem& item = m_items[i];
        CBitmap bitmap;
        MakeRowImage(i, bitmap);
        const int image = m_images.Add(&bitmap, static_cast<CBitmap*>(nullptr));
        CString text = RowText(item);
        LVITEM row = {};
        row.mask = LVIF_TEXT | LVIF_IMAGE | LVIF_INDENT | LVIF_PARAM;
        row.iItem = static_cast<int>(i);
        row.pszText = text.GetBuffer();
        row.iImage = image;
        row.iIndent = item.depth;
        row.lParam = static_cast<LPARAM>(i);
        m_list.InsertItem(&row);
        text.ReleaseBuffer();
    }
    if (m_items.empty())
        SetInfo(L"There's nothing here to colour.");
    UpdateButtons();
}

// Reads every row's colour again and redraws the rows.
void CColoursDlg::UpdateRows()
{
    for (ColourItem& item : m_items)
        ReadColour(item);
    for (size_t i = 0; i < m_items.size(); ++i)
    {
        CBitmap bitmap;
        MakeRowImage(i, bitmap);
        m_images.Replace(static_cast<int>(i), &bitmap, static_cast<CBitmap*>(nullptr));
        m_list.SetItemText(static_cast<int>(i), 0, RowText(m_items[i]));
    }
    m_list.Invalidate();
    UpdateButtons();
}

int CColoursDlg::SelectedRow() const
{
    int row = m_list.GetNextItem(-1, LVNI_FOCUSED);
    if (row < 0 || m_list.GetItemState(row, LVIS_SELECTED) == 0)
        row = m_list.GetNextItem(-1, LVNI_SELECTED);
    return row >= 0 && static_cast<size_t>(row) < m_items.size() ? row : -1;
}

std::vector<int> CColoursDlg::SelectedRows() const
{
    std::vector<int> rows;
    for (int row = m_list.GetNextItem(-1, LVNI_SELECTED); row >= 0; row = m_list.GetNextItem(row, LVNI_SELECTED))
        if (static_cast<size_t>(row) < m_items.size())
            rows.push_back(row);
    return rows;
}

void CColoursDlg::SelectOnly(int row)
{
    m_list.SetItemState(-1, 0, LVIS_SELECTED);
    m_list.SetItemState(row, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    m_list.SetSelectionMark(row);
    m_list.EnsureVisible(row, FALSE);
}

int CColoursDlg::RowAt(CPoint screen) const
{
    CPoint client = screen;
    m_list.ScreenToClient(&client);
    CRect rect;
    m_list.GetClientRect(&rect);
    if (!rect.PtInRect(client))
        return -1;
    UINT flags = 0;
    const int hit = m_list.HitTest(client, &flags);
    if (hit < 0 || (flags & LVHT_ONITEM) == 0)
        return -1;
    return static_cast<size_t>(hit) < m_items.size() ? hit : -1;
}

void CColoursDlg::UpdateButtons()
{
    const int row = SelectedRow();
    const std::vector<int> rows = SelectedRows();
    bool canReset = false;      // a selected feature with a colour of its own, or an assembly's part
    for (int selected : rows)
        canReset = canReset || CanPutBack(m_items[selected]);
    GetDlgItem(IDC_COL_APPLY)->EnableWindow(!rows.empty());
    GetDlgItem(IDC_COL_TAKE)->EnableWindow(row >= 0 && m_items[row].read);
    GetDlgItem(IDC_COL_USE_PART)->EnableWindow(canReset);
    GetDlgItem(IDC_COL_RESET)->EnableWindow(!m_items.empty());
}

bool CColoursDlg::CanPutBack(const ColourItem& item) const
{
    if (item.kind == ColourKind::Feature)
        return item.read && !item.usesPartColour;
    return item.kind == ColourKind::Occurrence && item.part != nullptr;
}

void CColoursDlg::OnListSelect(NMHDR* pNotify, LRESULT* pResult)
{
    *pResult = 0;
    const NMLISTVIEW* pChange = reinterpret_cast<const NMLISTVIEW*>(pNotify);
    if ((pChange->uChanged & LVIF_STATE) != 0)
        UpdateButtons();
}

void CColoursDlg::OnListKeyDown(NMHDR* pNotify, LRESULT* pResult)
{
    *pResult = 0;
    const NMLVKEYDOWN* pKey = reinterpret_cast<const NMLVKEYDOWN*>(pNotify);
    if (pKey->wVKey == 'A' && ::GetKeyState(VK_CONTROL) < 0)
        m_list.SetItemState(-1, LVIS_SELECTED, LVIS_SELECTED);
}

void CColoursDlg::OnListDoubleClick(NMHDR*, LRESULT* pResult)
{
    *pResult = 0;
    OnTakeColour();
}

void CColoursDlg::OnApply()
{
    ApplyToRows(SelectedRows(), g_current);
}

void CColoursDlg::OnTakeColour()
{
    const int row = SelectedRow();
    if (row >= 0 && m_items[row].read)
        SetCurrent(ShownColour(row));
}

void CColoursDlg::OnUsePart()
{
    PutBackToPartColour(SelectedRows());
}

void CColoursDlg::OnReset()
{
    if (m_items.empty())
        return;
    const wchar_t* question = m_assembly
        ? L"Put every feature, and every part in this assembly, back to its part colour?"
        : L"Put every feature back to its part colour?";
    if (MessageBox(question, L"Colours", MB_YESNO | MB_ICONQUESTION) != IDYES)
        return;
    std::vector<int> rows;
    for (size_t i = 0; i < m_items.size(); ++i)
        rows.push_back(static_cast<int>(i));
    PutBackToPartColour(rows);
}

void CColoursDlg::PutBackToPartColour(const std::vector<int>& rows)
{
    if (m_pCommand == nullptr)
        return;
    // Features: UsePartColor on, not wrapped in StartChangingModel; the part is
    // regenerated afterwards, from a timer, which is what shows them.
    // Occurrences: their colour set to their part's, wrapped once.
    int features = 0;
    int parts = 0;
    CString failed;
    std::wstring problem;
    bool started = false;
    for (int row : rows)
    {
        ColourItem& item = m_items[row];
        if (!CanPutBack(item))
            continue;
        bool done = false;
        if (item.kind == ColourKind::Feature)
        {
            done = UsePartColour(item, problem);
            if (done)
            {
                m_pCommand->ScheduleRegenerate(item.part);
                ++features;
            }
        }
        else
        {
            if (!started)
            {
                m_pCommand->StartChangingModel();
                started = true;
            }
            bool changed = false;
            done = ResetOccurrenceColour(item, changed, problem);
            if (done && changed)
                ++parts;
        }
        if (!done)
        {
            failed += failed.IsEmpty() ? L"" : L", ";
            failed += item.name.c_str();
        }
    }
    if (started)
    {
        m_pCommand->StopChangingModel();
        if (parts > 0)
            m_pCommand->Redraw();
    }
    UpdateRows();

    CString text;
    if (features == 0 && parts == 0)
        text = L"Nothing needed putting back to its part colour.";
    else if (parts == 0)
        text.Format(L"%d %s put back to %s part colour.", features, features == 1 ? L"feature" : L"features",
            features == 1 ? L"its" : L"their");
    else if (features == 0)
        text.Format(L"%d %s put back to %s part colour.", parts, parts == 1 ? L"part" : L"parts",
            parts == 1 ? L"its" : L"their");
    else
        text.Format(L"%d %s and %d %s put back to their part colour.", features,
            features == 1 ? L"feature" : L"features", parts, parts == 1 ? L"part" : L"parts");
    if (!failed.IsEmpty())
    {
        CString more;
        more.Format(L" Not changed: %s. The log has the details.", static_cast<LPCWSTR>(failed));
        text += more;
    }
    SetInfo(text);
}

void CColoursDlg::OnRefresh()
{
    FillList();
}

void CColoursDlg::OnDropMode()
{
    g_dropOnPart = IsDlgButtonChecked(IDC_COL_DROP_PART) == BST_CHECKED;
}

bool CColoursDlg::ApplyToRow(int row, const Rgb& colour, const CString& what)
{
    return ApplyToItem(m_items[row], colour, what);
}

bool CColoursDlg::SetItemColour(ColourItem& item, const Rgb& colour, std::wstring& problem, bool wrapParts)
{
    if (item.kind == ColourKind::Feature)
    {
        // Not wrapped in StartChangingModel: the part is regenerated
        // afterwards, from a timer, which is what shows a feature's colour.
        const bool done = SetColour(item, colour, problem);
        if (done)
            m_pCommand->ScheduleRegenerate(item.part);
        return done;
    }
    if (!wrapParts)
        return SetColour(item, colour, problem);
    m_pCommand->StartChangingModel();
    const bool done = SetColour(item, colour, problem);
    m_pCommand->StopChangingModel();
    if (done)
        m_pCommand->Redraw();
    return done;
}

void CColoursDlg::ApplyToRows(const std::vector<int>& rows, const Rgb& colour)
{
    if (rows.empty() || m_pCommand == nullptr)
        return;
    if (rows.size() == 1)
    {
        ApplyToRow(rows.front(), colour);
        return;
    }

    bool anyPart = false;
    bool allFeatures = true;
    for (int row : rows)
    {
        const bool feature = m_items[row].kind == ColourKind::Feature;
        anyPart = anyPart || !feature;
        allFeatures = allFeatures && feature;
    }
    if (anyPart)
        m_pCommand->StartChangingModel();
    int doneCount = 0;
    bool partDone = false;
    CString failed;
    std::wstring problem;
    for (int row : rows)
    {
        ColourItem& item = m_items[row];
        if (SetItemColour(item, colour, problem, false))
        {
            ++doneCount;
            partDone = partDone || item.kind != ColourKind::Feature;
        }
        else
        {
            failed += failed.IsEmpty() ? L"" : L", ";
            failed += item.name.c_str();
        }
    }
    if (anyPart)
    {
        m_pCommand->StopChangingModel();
        if (partDone)
            m_pCommand->Redraw();
    }
    UpdateRows();

    CString text;
    if (doneCount > 0)
        text.Format(L"%d %s now %s.", doneCount,
            allFeatures ? (doneCount == 1 ? L"feature is" : L"features are") : (doneCount == 1 ? L"row is" : L"rows are"),
            static_cast<LPCWSTR>(Hex(colour)));
    if (!failed.IsEmpty())
    {
        CString more;
        more.Format(L"%sNot coloured: %s. The log has the details.", text.IsEmpty() ? L"" : L" ",
            static_cast<LPCWSTR>(failed));
        text += more;
    }
    SetInfo(text);
}

bool CColoursDlg::ApplyToItem(ColourItem& item, const Rgb& colour, const CString& what)
{
    if (m_pCommand == nullptr)
        return false;
    std::wstring problem;
    const bool done = SetItemColour(item, colour, problem, true);
    UpdateRows();

    CString name = what.IsEmpty() ? CString(item.name.c_str()) : what;
    CString text;
    if (!done)
    {
        text.Format(L"%s couldn't be coloured: %s The log has the details.", static_cast<LPCWSTR>(name), problem.c_str());
    }
    else
    {
        text.Format(L"%s is now %s.", static_cast<LPCWSTR>(name), static_cast<LPCWSTR>(Hex(colour)));
        // A feature's colour only shows if its part shows feature colours.
        if (item.kind == ColourKind::Feature && item.part != nullptr)
        {
            for (const ColourItem& other : m_items)
                if (other.kind != ColourKind::Feature && SameObject(other.part, item.part) && other.read &&
                    !other.showsFeatureColours)
                {
                    text += L" Its part is set not to show feature colours, so it won't show.";
                    break;
                }
        }
    }
    SetInfo(text);
    return done;
}

/////////////////////////////////////////////////////////////////////////////
// Picks and drops on the model

bool CColoursDlg::IsOverView(CPoint screen) const
{
    // GetViewportHwnd gives -1 for this command, so a drop counts when it's on
    // a window of Alibre's (this process), in Alibre's main window, and not on
    // this dialog. The chain of windows is logged to learn which is the view.
    HWND hWnd = ::WindowFromPoint(screen);
    if (hWnd == nullptr)
        return false;

    if (!m_viewLogged)
    {
        m_viewLogged = true;
        HWND hView = m_pCommand != nullptr ? m_pCommand->ViewportHwnd() : nullptr;
        Log(L"[colours] GetViewportHwnd gives %p; Alibre's window %p", hView, theApp.m_hAlibreWnd);
    }
    CString chain;
    for (HWND h = hWnd; h != nullptr; h = ::GetParent(h))
    {
        wchar_t className[128] = L"";
        ::GetClassNameW(h, className, _countof(className));
        CString link;
        link.Format(L"%s%p '%s'", chain.IsEmpty() ? L"" : L" < ", h, className);
        chain += link;
    }
    Log(L"[colours] drop at (%ld,%ld) on windows: %s", screen.x, screen.y, static_cast<LPCWSTR>(chain));

    DWORD processId = 0;
    ::GetWindowThreadProcessId(hWnd, &processId);
    if (processId != ::GetCurrentProcessId())
        return false;
    if (hWnd == m_hWnd || ::IsChild(m_hWnd, hWnd))
        return false;
    if (theApp.m_hAlibreWnd == nullptr)
        return true;
    return ::GetAncestor(hWnd, GA_ROOT) == ::GetAncestor(theApp.m_hAlibreWnd, GA_ROOT);
}

int CColoursDlg::FindRow(const ColourPick& pick, ColourKind kind) const
{
    for (size_t i = 0; i < m_items.size(); ++i)
    {
        const ColourItem& item = m_items[i];
        if (item.kind != kind)
            continue;
        switch (kind)
        {
        case ColourKind::Feature:
            if (item.name == pick.featureName && SessionName(item.part) == pick.partName &&
                (pick.occurrence == nullptr || SameObject(item.occurrence, pick.occurrence)))
                return static_cast<int>(i);
            break;
        case ColourKind::Occurrence:
            if (SameObject(item.occurrence, pick.occurrence))
                return static_cast<int>(i);
            break;
        case ColourKind::Part:
            if (SessionName(item.part) == pick.partName)
                return static_cast<int>(i);
            break;
        }
    }
    // An occurrence's object can differ between reads: fall back to names.
    if (kind == ColourKind::Feature || kind == ColourKind::Occurrence)
        for (size_t i = 0; i < m_items.size(); ++i)
        {
            const ColourItem& item = m_items[i];
            if (item.kind != kind || item.occurrence == nullptr || pick.occurrence == nullptr)
                continue;
            const bool sameOccurrence = item.occurrence->GetName() == pick.occurrence->GetName();
            if (kind == ColourKind::Occurrence && sameOccurrence)
                return static_cast<int>(i);
            if (kind == ColourKind::Feature && sameOccurrence && item.name == pick.featureName)
                return static_cast<int>(i);
        }
    return -1;
}

void CColoursDlg::BeginDrop(const Rgb& colour, CPoint screen)
{
    if (m_dropPending)
        EndDrop();

    // Let Alibre pick faces, and clear its selection so the drop's pick is the only one.
    try
    {
        IADDesignSessionPtr design(m_session);
        IADDesignSelectionFilterPtr filter = design != nullptr ? design->GetSelectionFilter() : nullptr;
        if (filter != nullptr)
        {
            m_oldSolid = filter->GetSolid();
            m_filterSaved = true;
            if (m_oldSolid != ADSelectionFilterOption_AD_FACES && m_oldSolid != ADSelectionFilterOption_AD_FACES_EDGES &&
                m_oldSolid != ADSelectionFilterOption_AD_FACES_EDGES_VERTICES)
                filter->PutSolid(ADSelectionFilterOption_AD_FACES);
        }
    }
    catch (const _com_error& error)
    {
        Log(L"[colours] the selection filter couldn't be set, hr=0x%08X", static_cast<unsigned>(error.Error()));
    }
    m_ignoreSelection = true;
    ClearSelection(m_session);
    m_ignoreSelection = false;

    m_dropPending = true;
    m_dropColour = colour;
    SetTimer(kDropTimer, kDropWaitMs, nullptr);

    // Click the drop point for the user, so Alibre picks what's there.
    INPUT inputs[2] = {};
    inputs[0].type = INPUT_MOUSE;
    inputs[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
    inputs[1].type = INPUT_MOUSE;
    inputs[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
    ::SetCursorPos(screen.x, screen.y);
    const UINT sent = ::SendInput(2, inputs, sizeof(INPUT));
    Log(L"[colours] drop %s at (%ld, %ld): clicked for Alibre's pick, %u of 2 inputs sent",
        static_cast<LPCWSTR>(Hex(colour)), screen.x, screen.y, sent);
}

void CColoursDlg::EndDrop()
{
    KillTimer(kDropTimer);
    m_dropPending = false;
    if (m_filterSaved)
    {
        try
        {
            IADDesignSessionPtr design(m_session);
            IADDesignSelectionFilterPtr filter = design != nullptr ? design->GetSelectionFilter() : nullptr;
            if (filter != nullptr)
                filter->PutSolid(m_oldSolid);
        }
        catch (const _com_error& error)
        {
            Log(L"[colours] the selection filter couldn't be put back, hr=0x%08X", static_cast<unsigned>(error.Error()));
        }
        m_filterSaved = false;
    }
}

void CColoursDlg::OnTimer(UINT_PTR id)
{
    if (id == kDropTimer && m_dropPending)
    {
        EndDrop();
        Log(L"[colours] drop: Alibre picked nothing");
        SetInfo(L"There was nothing under the drop point to colour.");
        return;
    }
    CDialog::OnTimer(id);
}

void CColoursDlg::OnSelectionChange()
{
    if (m_ignoreSelection || m_session == nullptr)
        return;
    try
    {
        ColourPick pick;
        if (!ReadColourPick(m_session, pick))
            return;
        if (m_dropPending)
        {
            EndDrop();
            ApplyDrop(pick);
            // Leave nothing selected, so the new colour isn't hidden by the highlight.
            m_ignoreSelection = true;
            ClearSelection(m_session);
            m_ignoreSelection = false;
            return;
        }
        ShowPick(pick);
    }
    catch (const _com_error& error)
    {
        m_ignoreSelection = false;
        Log(L"[colours] the pick couldn't be handled, hr=0x%08X", static_cast<unsigned>(error.Error()));
    }
}

void CColoursDlg::ApplyDrop(const ColourPick& pick)
{
    if (pick.face != nullptr)
        ProbeFaceColourSetter(pick.face);

    const bool onPart = IsDlgButtonChecked(IDC_COL_DROP_PART) == BST_CHECKED;
    ColourItem item;
    CString what;
    if (!onPart && pick.feature != nullptr)
    {
        item.kind = ColourKind::Feature;
        item.feature = pick.feature;
        item.part = pick.part;
        item.occurrence = pick.occurrence;
        item.name = pick.featureName;
        if (pick.face != nullptr)
            what.Format(L"%s (which made %s)", pick.featureName.c_str(), pick.faceName.c_str());
    }
    else if (m_assembly && pick.occurrence != nullptr)
    {
        item.kind = ColourKind::Occurrence;
        item.occurrence = pick.occurrence;
        item.part = pick.part;
        item.name = pick.occurrenceName;
    }
    else if (pick.part != nullptr)
    {
        item.kind = ColourKind::Part;
        item.part = pick.part;
        item.name = pick.partName;
    }
    else
    {
        SetInfo(L"What's under the drop point can't be coloured.");
        return;
    }
    if (!onPart && pick.face != nullptr && pick.feature == nullptr)
        Log(L"[colours] drop: no feature made the face, so its %s is coloured",
            item.kind == ColourKind::Occurrence ? L"occurrence" : L"part");

    const int row = FindRow(pick, item.kind);
    if (row >= 0)
    {
        SelectOnly(row);
        ApplyToRow(row, m_dropColour, what);
    }
    else
    {
        ApplyToItem(item, m_dropColour, what);
    }
}

void CColoursDlg::ShowPick(const ColourPick& pick)
{
    CString text;
    if (pick.face != nullptr)
    {
        if (pick.faceColourRead)
        {
            const Rgb colour = FaceRgb(pick);
            ShowFaceSwatch(true, colour);
            text.Format(L"%s is %s", pick.faceName.c_str(), static_cast<LPCWSTR>(Hex(colour)));
        }
        else
        {
            ShowFaceSwatch(false);
            text.Format(L"%s's colour can't be read", pick.faceName.c_str());
        }
        if (!pick.featureName.empty())
        {
            CString more;
            more.Format(L", made by %s", pick.featureName.c_str());
            text += more;
        }
        if (!pick.partName.empty())
        {
            CString more;
            more.Format(L" in %s", pick.partName.c_str());
            text += more;
        }
        text += L". Click the swatch to use its colour.";
    }
    else
    {
        ShowFaceSwatch(false);
        if (pick.feature != nullptr)
            text.Format(L"%s in %s.", pick.featureName.c_str(), pick.partName.c_str());
        else if (pick.occurrence != nullptr)
            text.Format(L"%s.", pick.occurrenceName.c_str());
        else
            text.Format(L"%s.", pick.partName.c_str());
    }
    SetInfo(text);

    int row = pick.feature != nullptr ? FindRow(pick, ColourKind::Feature) : -1;
    if (row < 0 && pick.occurrence != nullptr)
        row = FindRow(pick, ColourKind::Occurrence);
    if (row < 0 && pick.part != nullptr)
        row = FindRow(pick, ColourKind::Part);
    if (row >= 0)
        SelectOnly(row);
}

/////////////////////////////////////////////////////////////////////////////
// Closing

void CColoursDlg::OnOK()
{
    // Enter in the hex box shouldn't close the dialog.
}

void CColoursDlg::OnCancel()
{
    DestroyWindow();
}

void CColoursDlg::SetUpLayout()
{
    CRect client;
    GetClientRect(&client);
    m_designClient = client.Size();
    CRect window;
    GetWindowRect(&window);
    m_minTrack = window.Size();

    CRect listRect;
    m_list.GetWindowRect(&listRect);
    ScreenToClient(&listRect);
    m_layout.clear();
    for (CWnd* pChild = GetWindow(GW_CHILD); pChild != nullptr; pChild = pChild->GetNextWindow())
    {
        Anchor anchor;
        anchor.hWnd = pChild->GetSafeHwnd();
        pChild->GetWindowRect(&anchor.rect);
        ScreenToClient(&anchor.rect);
        const int id = pChild->GetDlgCtrlID();
        if (anchor.hWnd == m_list.GetSafeHwnd())
        {
            anchor.growX = true;
            anchor.growY = true;
        }
        else if (anchor.rect.top >= listRect.bottom)
        {
            // Below the list: moves with the bottom edge. Reset, Refresh and
            // Close stay at the right; the info line stretches.
            anchor.moveY = true;
            anchor.moveX = id == IDC_COL_RESET || id == IDC_COL_REFRESH || id == IDCANCEL;
            anchor.growX = id == IDC_COL_INFO;
        }
        m_layout.push_back(anchor);
    }
    m_layoutReady = true;
}

void CColoursDlg::OnSize(UINT type, int cx, int cy)
{
    CDialog::OnSize(type, cx, cy);
    if (!m_layoutReady || type == SIZE_MINIMIZED)
        return;
    const int dx = max(0, cx - m_designClient.cx);
    const int dy = max(0, cy - m_designClient.cy);
    HDWP hDefer = ::BeginDeferWindowPos(static_cast<int>(m_layout.size()));
    for (const Anchor& anchor : m_layout)
    {
        CRect rect = anchor.rect;
        if (anchor.moveX)
            rect.OffsetRect(dx, 0);
        if (anchor.moveY)
            rect.OffsetRect(0, dy);
        if (anchor.growX)
            rect.right += dx;
        if (anchor.growY)
            rect.bottom += dy;
        if (hDefer != nullptr)
            hDefer = ::DeferWindowPos(hDefer, anchor.hWnd, nullptr, rect.left, rect.top, rect.Width(), rect.Height(),
                SWP_NOZORDER | SWP_NOACTIVATE);
    }
    if (hDefer != nullptr)
        ::EndDeferWindowPos(hDefer);

    // The list's one column fills it.
    CRect listClient;
    m_list.GetClientRect(&listClient);
    const bool scrollBar = (m_list.GetStyle() & WS_VSCROLL) != 0;
    m_list.SetColumnWidth(0, listClient.Width() - (scrollBar ? 0 : ::GetSystemMetrics(SM_CXVSCROLL)));
    Invalidate();
}

void CColoursDlg::OnGetMinMaxInfo(MINMAXINFO* pInfo)
{
    CDialog::OnGetMinMaxInfo(pInfo);
    if (m_minTrack.cx > 0)
    {
        pInfo->ptMinTrackSize.x = m_minTrack.cx;
        pInfo->ptMinTrackSize.y = m_minTrack.cy;
    }
}

void CColoursDlg::OnDestroy()
{
    if (!IsIconic() && !IsZoomed())
    {
        GetWindowRect(&g_placement);
        g_placed = true;
    }
    if (m_dropPending)
        EndDrop();
    if (g_keyHook != nullptr)
    {
        ::UnhookWindowsHookEx(g_keyHook);
        g_keyHook = nullptr;
    }
    g_keyDialog = nullptr;
    CDialog::OnDestroy();
}

void CColoursDlg::PostNcDestroy()
{
    if (m_pCommand != nullptr)
        m_pCommand->DialogClosed();
    delete this;
}
