// CopySketchCommand.h : the Copy Sketch command.
//
// Alibre only draws add-on graphics while one of its commands is active, so
// the ribbon button hands Alibre this command. Once Alibre has given it its
// command site, it opens the modeless Copy Sketch dialog (from a timer,
// outside Alibre's call). While the dialog is open it draws the preview in
// every On3DRender and passes selection changes to the dialog, so sketches
// and faces can be picked in the view or the Design Explorer.
//
// The dialog closing (Copy, Cancel, Escape, its close box) or Alibre ending
// the command (OnTerminate) both end up in Finish, run from a timer once the
// dialog has gone: it ends the command, then writes the copy for Copy, and
// deletes a sketch made on a picked face if the copy didn't go into it.

#pragma once

#include "CommandBase.h"
#include "SketchAccess.h"
#include "SketchCopy.h"

#include <string>
#include <vector>

class CCopySketchDlg;

// The copy as polylines, three floats to a point, in the canvas's coordinates
// (the session's model units).
struct PreviewLines
{
    std::vector<std::vector<float>> figures;
    std::vector<std::vector<float>> construction;
};

// What the dialog hands back as it closes.
struct CopyRequest
{
    bool copy = false;
    sketchcore::CopyPlan plan;
    SketchEntry target;
    std::wstring targetName;        // for a new sketch, the name it gets
    IADSketchPtr created;           // a sketch made on a picked face, if any
};

class CCopySketchCommand : public CCommandBase
{
public:
    explicit CCopySketchCommand(const std::wstring& sessionId);
    virtual ~CCopySketchCommand();

    // Called by the dialog.
    void SetPreview(const PreviewLines& lines);
    void DialogClosed(const CopyRequest& request);
    bool CanChangeModel() const { return m_site != nullptr; }
    void StartChangingModel();
    void StopChangingModel();

    // IAlibreAddOnCommand
    STDMETHOD(putref_CommandSite)(struct IADAddOnCommandSite* pSite) override;
    STDMETHOD(OnSelectionChange)() override;
    STDMETHOD(OnTerminate)() override;
    STDMETHOD(On3DRender)() override;

private:
    static void CALLBACK OpenDialogTimer(HWND hWnd, UINT message, UINT_PTR id, DWORD time);
    static void CALLBACK FinishTimer(HWND hWnd, UINT message, UINT_PTR id, DWORD time);
    void OpenDialog();
    void Finish();

    std::wstring m_sessionId;
    IADSessionPtr m_session;
    CCopySketchDlg* m_pDialog;      // deletes itself when its window goes
    CopyRequest m_request;
    PreviewLines m_preview;
    bool m_dialogStarted;
    bool m_finishing;
    bool m_reportedRender;
};
