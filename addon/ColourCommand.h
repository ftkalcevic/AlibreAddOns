// ColourCommand.h : the Colours command.
//
// The ribbon button hands Alibre this command, so selection changes reach the
// add-on while the modeless Colours dialog is open. Once Alibre has given it
// its command site, it opens the dialog (from a timer, outside Alibre's call),
// and passes every selection change to it. The dialog closing, or Alibre
// ending the command (OnTerminate), ends both.

#pragma once

#include "CommandBase.h"

#include <string>
#include <vector>

class CColoursDlg;

class CColourCommand : public CCommandBase
{
public:
    explicit CColourCommand(const std::wstring& sessionId);
    virtual ~CColourCommand();

    // Called by the dialog.
    void DialogClosed();
    void StartChangingModel();
    void StopChangingModel();
    HWND ViewportHwnd() const;          // the model view, or null (Alibre gives -1 here)
    void Redraw();                      // InvalidateCanvas and UpdateCanvas
    // After a feature's colour changes: RegenerateAll on its part, then Redraw,
    // from a zero-delay timer, outside the change and the dialog's call.
    void ScheduleRegenerate(IADPartSession* pPart);

    // IAlibreAddOnCommand
    STDMETHOD(putref_CommandSite)(struct IADAddOnCommandSite* pSite) override;
    STDMETHOD(OnSelectionChange)() override;
    STDMETHOD(OnTerminate)() override;

private:
    static void CALLBACK OpenDialogTimer(HWND hWnd, UINT message, UINT_PTR id, DWORD time);
    static void CALLBACK FinishTimer(HWND hWnd, UINT message, UINT_PTR id, DWORD time);
    static void CALLBACK RegenerateTimer(HWND hWnd, UINT message, UINT_PTR id, DWORD time);
    void RegeneratePending();
    void OpenDialog();

    std::wstring m_sessionId;
    IADSessionPtr m_session;
    CColoursDlg* m_pDialog;         // deletes itself when its window goes
    bool m_dialogStarted;
    bool m_finishing;
    std::vector<IADPartSessionPtr> m_regenerate;   // parts waiting for RegenerateAll
};
