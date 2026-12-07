// ColoursDialog.h : the Colours dialog, modeless.
//
// Shows a palette, the current colour, and every part, occurrence and feature
// of the design with its colour, in a list that allows several rows to be
// selected (Ctrl-click, Shift-click, Ctrl+A). A colour is set by dragging a
// swatch onto a row (onto a selected row: all the selected rows) or onto the
// model, or with Set Colour on the selected rows. Picking a face or feature in
// Alibre shows its colour and selects its row.
//
// A drop on the model: the dialog sets Alibre's selection filter to faces,
// clicks the drop point for the user (SendInput) so Alibre picks what's
// there, and colours it when the selection changes (or gives up after a
// moment). Only drops on Alibre's windows, not on this dialog, are clicked.

#pragma once

#include "ColourAccess.h"
#include "Colours.h"
#include "SwatchCtrl.h"

#include <vector>

class CColourCommand;

class CColoursDlg : public CDialog, public ISwatchOwner
{
public:
    CColoursDlg(CColourCommand* pCommand, IADSession* pSession);

    // The selection changed in Alibre.
    void OnSelectionChange();

    // ISwatchOwner
    void SwatchClicked(CSwatchCtrl* pSwatch, int index) override;
    void SwatchDoubleClicked(CSwatchCtrl* pSwatch, int index) override;
    void SwatchDropped(CSwatchCtrl* pSwatch, int index, CPoint screen) override;

protected:
    BOOL OnInitDialog() override;
    void OnOK() override;
    void OnCancel() override;
    void PostNcDestroy() override;

    afx_msg void OnHexChange();
    afx_msg void OnMore();
    afx_msg void OnApply();
    afx_msg void OnUsePart();
    afx_msg void OnTakeColour();
    afx_msg void OnRefresh();
    afx_msg void OnDropMode();
    afx_msg void OnHelpButton();
    afx_msg void OnListSelect(NMHDR* pNotify, LRESULT* pResult);
    afx_msg void OnListDoubleClick(NMHDR* pNotify, LRESULT* pResult);
    afx_msg void OnListKeyDown(NMHDR* pNotify, LRESULT* pResult);
    afx_msg void OnReset();
    afx_msg void OnTimer(UINT_PTR id);
    afx_msg void OnDestroy();
    afx_msg void OnSize(UINT type, int cx, int cy);
    afx_msg void OnGetMinMaxInfo(MINMAXINFO* pInfo);
    DECLARE_MESSAGE_MAP()

private:
    void SetCurrent(const sketchcore::Rgb& colour, bool updateHex = true);
    void SetInfo(const CString& text);
    void ShowFaceSwatch(bool show, const sketchcore::Rgb& colour = sketchcore::Rgb());

    void FillList();
    void UpdateRows();
    void UpdateButtons();
    int SelectedRow() const;                // the focused row, or else the first selected
    std::vector<int> SelectedRows() const;
    void SelectOnly(int row);               // selects just this row and scrolls to it
    int RowAt(CPoint screen) const;
    int FindRow(const ColourPick& pick, ColourKind kind) const;
    CString RowText(const ColourItem& item) const;
    sketchcore::Rgb ShownColour(size_t row) const;
    void MakeRowImage(size_t row, CBitmap& bitmap) const;

    // Sets a row's colour, wrapped in the command's StartChangingModel, and
    // reports it. Returns false if Alibre refused it.
    bool ApplyToRow(int row, const sketchcore::Rgb& colour, const CString& what = CString());
    bool ApplyToItem(ColourItem& item, const sketchcore::Rgb& colour, const CString& what);
    // Sets several rows' colours (part and occurrence changes in one
    // StartChangingModel) and reports them in one line.
    void ApplyToRows(const std::vector<int>& rows, const sketchcore::Rgb& colour);
    // Sets an item's colour without reporting it. A feature's part is
    // regenerated afterwards; a part or occurrence is wrapped in
    // StartChangingModel and redrawn only if wrapParts.
    bool SetItemColour(ColourItem& item, const sketchcore::Rgb& colour, std::wstring& problem, bool wrapParts);

    // Dropping on the model.
    bool IsOverView(CPoint screen) const;
    void BeginDrop(const sketchcore::Rgb& colour, CPoint screen);
    void EndDrop();
    void ApplyDrop(const ColourPick& pick);
    void ShowPick(const ColourPick& pick);

    // Puts the rows' features (UsePartColor) and assembly parts (their
    // occurrence colour set to the part's) back to their part colour, and
    // reports it.
    void PutBackToPartColour(const std::vector<int>& rows);
    bool CanPutBack(const ColourItem& item) const;

    void SavePalette() const;

    // Resizing: each control's designed place, and what it does when the
    // dialog grows. The designed size is the smallest.
    struct Anchor
    {
        HWND hWnd = nullptr;
        CRect rect;
        bool moveX = false;
        bool moveY = false;
        bool growX = false;
        bool growY = false;
    };
    void SetUpLayout();
    std::vector<Anchor> m_layout;
    CSize m_designClient;
    CSize m_minTrack;
    bool m_layoutReady = false;

    CColourCommand* m_pCommand;
    IADSessionPtr m_session;
    bool m_assembly;

    CSwatchCtrl m_palette;
    CSwatchCtrl m_current;
    CSwatchCtrl m_faceSwatch;
    CListCtrl m_list;               // row i (and image i) is m_items[i]
    CImageList m_images;
    std::vector<ColourItem> m_items;

    bool m_updatingHex;
    bool m_ignoreSelection;         // while the dialog changes the selection itself

    // A drop on the model waiting for Alibre's pick.
    bool m_dropPending;
    sketchcore::Rgb m_dropColour;
    bool m_filterSaved;
    mutable bool m_viewLogged = false; // the viewport has been logged once
    ADSelectionFilterOption m_oldSolid;
};
