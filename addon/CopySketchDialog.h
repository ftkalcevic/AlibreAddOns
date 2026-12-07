// CopySketchDialog.h : the Copy Sketch dialog, modeless.
//
// Chooses the source and target sketches (from the lists, or picked in the
// view or the Design Explorer), the scale, move and rotation, and whether
// construction figures are copied. A face picked for the target gets a new
// sketch, made at once so the preview is drawn in its plane, and deleted if
// the copy doesn't go into it. Every change works the copy out again, shows
// what will be copied in the report, and redraws the preview.

#pragma once

#include "CopySketchCommand.h"
#include "SketchAccess.h"
#include "SketchCopy.h"

#include <vector>

class CCopySketchDlg : public CDialog
{
public:
    CCopySketchDlg(CCopySketchCommand* pCommand, const std::vector<SketchEntry>& sketches, IADSession* pSession);

    // The selection changed in Alibre.
    void OnPick();

protected:
    BOOL OnInitDialog() override;
    void OnOK() override;
    void OnCancel() override;
    void PostNcDestroy() override;

    afx_msg void OnChange();
    afx_msg void OnPickSource();
    afx_msg void OnPickTarget();
    afx_msg void OnHelpButton();
    afx_msg void OnSpin(NMHDR* pNotify, LRESULT* pResult);
    afx_msg void OnDestroy();
    DECLARE_MESSAGE_MAP()

private:
    enum class PickMode
    {
        None,
        Source,
        Target
    };

    void SetPickMode(PickMode mode);
    void SetHint(const CString& text);
    bool UseNewSketch(const PickedItem& picked);
    int FindSketch(const PickedItem& picked) const;
    void Update();
    bool ReadNumber(int id, double& value);
    void ShowPreview();
    CString Report(const SketchEntry& source, const SketchEntry& target) const;
    CString Length(double sourceValue, const SketchEntry& target) const;

    CCopySketchCommand* m_pCommand;
    std::vector<SketchEntry> m_sketches;
    size_t m_listedSketches;        // the sketches listed at the start; a new one comes after
    IADSessionPtr m_session;
    CopyRequest m_request;

    int m_sourceIndex;              // the sketch m_source was read from
    SourceSketch m_source;
    bool m_sourceRead;
    std::wstring m_sourceProblem;

    int m_targetIndex;              // the sketch m_frame was read for
    CanvasFrame m_frame;

    sketchcore::CopyPlan m_plan;
    bool m_planned;
    bool m_initialised;

    // Picking, and Alibre's selection filter as it was before.
    PickMode m_pickMode;
    bool m_filterSaved;
    VARIANT_BOOL m_oldSketches2D;
    ADSelectionFilterOption m_oldSolid;
};
