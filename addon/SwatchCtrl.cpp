// SwatchCtrl.cpp : a grid of colour swatches. See SwatchCtrl.h.

#include "stdafx.h"
#include "SwatchCtrl.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

using sketchcore::Rgb;

namespace
{
    const int kGap = 3;             // pixels between swatches

    COLORREF Ref(const Rgb& colour)
    {
        return RGB(colour.r, colour.g, colour.b);
    }
}

BEGIN_MESSAGE_MAP(CSwatchCtrl, CStatic)
    ON_WM_PAINT()
    ON_WM_ERASEBKGND()
    ON_WM_LBUTTONDOWN()
    ON_WM_LBUTTONUP()
    ON_WM_LBUTTONDBLCLK()
    ON_WM_MOUSEMOVE()
    ON_WM_CAPTURECHANGED()
    ON_WM_SETCURSOR()
END_MESSAGE_MAP()

CSwatchCtrl::CSwatchCtrl()
    : m_pOwner(nullptr)
    , m_columns(1)
    , m_selected(-1)
    , m_empty(false)
    , m_pressed(-1)
    , m_dragging(false)
    , m_dragCursor(nullptr)
{
}

CSwatchCtrl::~CSwatchCtrl()
{
    if (m_dragCursor != nullptr)
        ::DestroyCursor(m_dragCursor);
}

void CSwatchCtrl::SetColours(const std::vector<Rgb>& colours, int columns)
{
    m_colours = colours;
    m_columns = columns > 0 ? columns : 1;
    if (m_selected >= static_cast<int>(m_colours.size()))
        m_selected = -1;
    if (GetSafeHwnd() != nullptr)
        Invalidate();
}

void CSwatchCtrl::SetColour(int index, const Rgb& colour)
{
    if (index < 0 || index >= static_cast<int>(m_colours.size()))
        return;
    m_colours[index] = colour;
    if (GetSafeHwnd() != nullptr)
        Invalidate();
}

void CSwatchCtrl::SetEmpty(bool empty)
{
    m_empty = empty;
    if (GetSafeHwnd() != nullptr)
        Invalidate();
}

void CSwatchCtrl::SetSelected(int index)
{
    m_selected = index;
    if (GetSafeHwnd() != nullptr)
        Invalidate();
}

CRect CSwatchCtrl::CellRect(int index) const
{
    CRect client;
    GetClientRect(&client);
    const int count = static_cast<int>(m_colours.size());
    const int rows = count > 0 ? (count + m_columns - 1) / m_columns : 1;
    const int width = (client.Width() - kGap * (m_columns - 1)) / m_columns;
    const int height = (client.Height() - kGap * (rows - 1)) / rows;
    const int column = index % m_columns;
    const int row = index / m_columns;
    return CRect(CPoint(column * (width + kGap), row * (height + kGap)), CSize(width, height));
}

int CSwatchCtrl::HitTest(CPoint client) const
{
    for (int i = 0; i < static_cast<int>(m_colours.size()); ++i)
        if (CellRect(i).PtInRect(client))
            return i;
    return -1;
}

BOOL CSwatchCtrl::OnEraseBkgnd(CDC*)
{
    return TRUE;
}

void CSwatchCtrl::OnPaint()
{
    CPaintDC dc(this);
    CRect client;
    GetClientRect(&client);
    dc.FillSolidRect(client, ::GetSysColor(COLOR_BTNFACE));

    for (int i = 0; i < static_cast<int>(m_colours.size()); ++i)
    {
        CRect cell = CellRect(i);
        if (m_empty)
        {
            CBrush hatch(HS_BDIAGONAL, ::GetSysColor(COLOR_GRAYTEXT));
            dc.FillSolidRect(cell, ::GetSysColor(COLOR_WINDOW));
            dc.FillRect(cell, &hatch);
        }
        else
        {
            dc.FillSolidRect(cell, Ref(m_colours[i]));
        }
        dc.Draw3dRect(cell, RGB(96, 96, 96), RGB(96, 96, 96));
        if (i == m_selected)
        {
            CRect frame = cell;
            frame.InflateRect(2, 2);
            dc.Draw3dRect(frame, RGB(0, 0, 0), RGB(0, 0, 0));
            frame.DeflateRect(1, 1);
            dc.Draw3dRect(frame, RGB(255, 255, 255), RGB(255, 255, 255));
        }
    }
}

void CSwatchCtrl::OnLButtonDown(UINT, CPoint point)
{
    m_pressed = m_empty ? -1 : HitTest(point);
    m_pressPoint = point;
    m_dragging = false;
    if (m_pressed >= 0)
        SetCapture();
}

void CSwatchCtrl::OnMouseMove(UINT flags, CPoint point)
{
    if (m_pressed < 0 || GetCapture() != this || (flags & MK_LBUTTON) == 0)
        return;
    if (!m_dragging && (abs(point.x - m_pressPoint.x) > ::GetSystemMetrics(SM_CXDRAG) ||
                        abs(point.y - m_pressPoint.y) > ::GetSystemMetrics(SM_CYDRAG)))
    {
        m_dragging = true;
        if (m_dragCursor != nullptr)
            ::DestroyCursor(m_dragCursor);
        m_dragCursor = MakeDragCursor(m_colours[m_pressed]);
    }
    if (m_dragging)
        ::SetCursor(m_dragCursor != nullptr ? m_dragCursor : ::LoadCursor(nullptr, IDC_HAND));
}

void CSwatchCtrl::OnLButtonUp(UINT, CPoint point)
{
    const int index = m_pressed;
    const bool dragged = m_dragging;
    m_pressed = -1;
    m_dragging = false;
    if (GetCapture() == this)
        ReleaseCapture();
    if (index < 0 || m_pOwner == nullptr)
        return;
    if (dragged)
    {
        CPoint screen = point;
        ClientToScreen(&screen);
        m_pOwner->SwatchDropped(this, index, screen);
    }
    else if (HitTest(point) == index)
    {
        m_pOwner->SwatchClicked(this, index);
    }
}

void CSwatchCtrl::OnLButtonDblClk(UINT, CPoint point)
{
    const int index = HitTest(point);
    if (index >= 0 && !m_empty && m_pOwner != nullptr)
        m_pOwner->SwatchDoubleClicked(this, index);
}

void CSwatchCtrl::OnCaptureChanged(CWnd* pWnd)
{
    // Losing the capture some other way cancels a drag.
    if (pWnd != this)
        EndDrag();
    CStatic::OnCaptureChanged(pWnd);
}

void CSwatchCtrl::EndDrag()
{
    m_pressed = -1;
    m_dragging = false;
}

BOOL CSwatchCtrl::OnSetCursor(CWnd* pWnd, UINT hitTest, UINT message)
{
    if (m_dragging)
    {
        ::SetCursor(m_dragCursor != nullptr ? m_dragCursor : ::LoadCursor(nullptr, IDC_HAND));
        return TRUE;
    }
    return CStatic::OnSetCursor(pWnd, hitTest, message);
}

// A cursor showing the colour: an arrow at the hot spot with a swatch below
// and right of it.
HCURSOR CSwatchCtrl::MakeDragCursor(const Rgb& colour) const
{
    const int size = 32;
    BITMAPV5HEADER header = {};
    header.bV5Size = sizeof(header);
    header.bV5Width = size;
    header.bV5Height = -size;       // top down
    header.bV5Planes = 1;
    header.bV5BitCount = 32;
    header.bV5Compression = BI_BITFIELDS;
    header.bV5RedMask = 0x00FF0000;
    header.bV5GreenMask = 0x0000FF00;
    header.bV5BlueMask = 0x000000FF;
    header.bV5AlphaMask = 0xFF000000;

    void* pBits = nullptr;
    HDC screen = ::GetDC(nullptr);
    HBITMAP colourBitmap = ::CreateDIBSection(screen, reinterpret_cast<BITMAPINFO*>(&header), DIB_RGB_COLORS, &pBits,
                                              nullptr, 0);
    ::ReleaseDC(nullptr, screen);
    if (colourBitmap == nullptr || pBits == nullptr)
        return nullptr;

    DWORD* pixels = static_cast<DWORD*>(pBits);
    const DWORD black = 0xFF000000;
    const DWORD white = 0xFFFFFFFF;
    const DWORD fill = 0xFF000000 | (static_cast<DWORD>(colour.r) << 16) | (static_cast<DWORD>(colour.g) << 8) | colour.b;
    for (int i = 0; i < size * size; ++i)
        pixels[i] = 0;

    // A small arrow: rows of growing width from the hot spot, outlined.
    for (int y = 0; y < 12; ++y)
        for (int x = 0; x <= y && x < 8; ++x)
            pixels[y * size + x] = (x == 0 || x == y || y == 11 || x == 7) ? black : white;

    // The swatch.
    for (int y = 12; y < 30; ++y)
        for (int x = 10; x < 30; ++x)
            pixels[y * size + x] = (y == 12 || y == 29 || x == 10 || x == 29) ? black : fill;

    // An all-zero mask: the colour bitmap's alpha decides what shows.
    std::vector<BYTE> maskBits(size * size / 8, 0);
    HBITMAP mask = ::CreateBitmap(size, size, 1, 1, maskBits.data());
    ICONINFO icon = {};
    icon.fIcon = FALSE;
    icon.xHotspot = 0;
    icon.yHotspot = 0;
    icon.hbmMask = mask;
    icon.hbmColor = colourBitmap;
    HCURSOR cursor = reinterpret_cast<HCURSOR>(::CreateIconIndirect(&icon));
    ::DeleteObject(mask);
    ::DeleteObject(colourBitmap);
    return cursor;
}
