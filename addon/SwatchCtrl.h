// SwatchCtrl.h : a grid of colour swatches that can be clicked, double-clicked
// and dragged, made from a static control on a dialog (SS_NOTIFY).
//
// A drag starts once the mouse moves the system drag distance with the button
// down; the cursor shows the colour, and letting go anywhere on the screen
// tells the owner where. Losing the capture (Escape, another window) cancels it.

#pragma once

#include "Colours.h"

#include <vector>

class CSwatchCtrl;

class ISwatchOwner
{
public:
    virtual void SwatchClicked(CSwatchCtrl* pSwatch, int index) = 0;
    virtual void SwatchDoubleClicked(CSwatchCtrl* pSwatch, int index) = 0;
    // A swatch was dragged and let go at a screen point.
    virtual void SwatchDropped(CSwatchCtrl* pSwatch, int index, CPoint screen) = 0;
};

class CSwatchCtrl : public CStatic
{
public:
    CSwatchCtrl();
    virtual ~CSwatchCtrl();

    void SetOwner(ISwatchOwner* pOwner) { m_pOwner = pOwner; }
    void SetColours(const std::vector<sketchcore::Rgb>& colours, int columns);
    void SetColour(int index, const sketchcore::Rgb& colour);
    const std::vector<sketchcore::Rgb>& Colours() const { return m_colours; }

    // A swatch with no colour to show is drawn hatched and can't be dragged.
    void SetEmpty(bool empty);
    bool IsEmpty() const { return m_empty; }

    // The swatch drawn with a selection frame, or -1.
    void SetSelected(int index);
    int Selected() const { return m_selected; }

    // The swatch under a point in client coordinates, or -1.
    int HitTest(CPoint client) const;

protected:
    afx_msg void OnPaint();
    afx_msg BOOL OnEraseBkgnd(CDC* pDC);
    afx_msg void OnLButtonDown(UINT flags, CPoint point);
    afx_msg void OnLButtonUp(UINT flags, CPoint point);
    afx_msg void OnLButtonDblClk(UINT flags, CPoint point);
    afx_msg void OnMouseMove(UINT flags, CPoint point);
    afx_msg void OnCaptureChanged(CWnd* pWnd);
    afx_msg BOOL OnSetCursor(CWnd* pWnd, UINT hitTest, UINT message);
    DECLARE_MESSAGE_MAP()

private:
    CRect CellRect(int index) const;
    void EndDrag();
    HCURSOR MakeDragCursor(const sketchcore::Rgb& colour) const;

    ISwatchOwner* m_pOwner;
    std::vector<sketchcore::Rgb> m_colours;
    int m_columns;
    int m_selected;
    bool m_empty;

    int m_pressed;                  // the swatch the button went down on, or -1
    CPoint m_pressPoint;
    bool m_dragging;
    HCURSOR m_dragCursor;
};
