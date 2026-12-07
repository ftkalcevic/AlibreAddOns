![Made by AI / LLM, human reviewed](docs/made-by-ai.png)

# UtilitiesForAlibre

Helpful utilities for Alibre Design 27.0.1, as a C++/MFC x64 add-on with its own **Utilities** ribbon tab.  It was
**ALL** generated using Claude Code, with requirements and testing provided by humans.

| Command | What it does |
|---|---|
| Copy Sketch | Copies a sketch into another sketch, with its constraints and dimensions, scaled, moved and rotated, with a preview on the model. Sketches can be picked in the model or the Design Explorer, and a flat face picked for the target gets a new sketch. Constraints are worked out from the geometry, and dimensions matched to it by value (Alibre doesn't say what either is attached to); the dialog lists any dimension it can't place. |
| Colours | Shows the colours of parts, assembly occurrences and features, and sets them by dragging swatches from a palette onto the model or the dialog's list. A colour dropped on a face goes on the feature that made it, or on the whole part (Alibre doesn't let add-ons colour a single face). Picking a face shows its colour. |
| Sketch Probe | Temporary. Logs what the sketch API allows, for building Copy Sketch. |
| Help | Opens the help page in the default browser. |
| About | Shows the add-on and Alibre versions. |

## Building

- Visual Studio 2022 (v143) with the C++ MFC components, x64 only.
- Alibre Design 27.0.1 installed. `addon\Alibre.props` finds its `Program` folder (for `AlibreX_64.tlb` and `AlibreAddOn_64.tlb`); set `AlibreProgramDir` there if it can't.
- Open `UtilitiesForAlibre.sln` and build Debug or Release. Output goes to `bin\x64\<cfg>\`.
- Run `bin\x64\<cfg>\SketchCoreTests.exe` to test the sketch logic. It doesn't need Alibre.

## Installing

1. Close Alibre Design.
2. Run `powershell -ExecutionPolicy Bypass -File deploy\install.ps1 [-Configuration Debug]`. It asks for administrator rights, copies the add-on to `C:\ProgramData\Alibre AddOns\UtilitiesForAlibre\` and registers it under `HKLM\SOFTWARE\Alibre Design Add-Ons`.
3. Start Alibre Design and look for the **Utilities** ribbon tab.

`deploy\uninstall.ps1` removes it.

## Help

`help\UtilitiesForAlibre.html` is the help page. The installer copies it to a `help` folder beside the add-on, the ribbon's Help button opens it, and the ? buttons on the dialogs open it in the default browser at their section.

## Files

| File | Purpose |
|---|---|
| `addon\UtilitiesForAlibre.cpp` | DLL entry points Alibre calls (`AddOnLoad`, `AddOnUnload`, `GetAddOnInterface`) |
| `addon\AddOnInterface.*` | The ribbon menu: command ids, text, tooltips, icons, enabled state, and what each command does |
| `addon\CommandBase.*` | Default `IAlibreAddOnCommand`, for commands that draw in the view or take mouse input |
| `addon\Log.*` | Log file at `%LOCALAPPDATA%\UtilitiesForAlibre\UtilitiesForAlibre.log` |
| `addon\CrashCatcher.*` | Logs a crash inside the add-on and writes `crash.dmp` beside the log |
| `addon\CopySketchCommand.*` | The Copy Sketch command: opens the modeless dialog, draws its preview on the model, passes picks to it, and writes the copy |
| `addon\CopySketchDialog.*` | The Copy Sketch dialog: lists, picking, options and the report |
| `addon\ColourCommand.*` | The Colours command: opens the modeless dialog and passes selection changes to it |
| `addon\ColoursDialog.*` | The Colours dialog: palette, list, drops on the model and picks |
| `addon\ColourAccess.*` | Reads and sets part, occurrence and feature colours, and works out what a pick or drop landed on |
| `addon\SwatchCtrl.*` | Colour swatches that can be clicked and dragged |
| `addon\SketchAccess.*` | Lists, reads and writes Alibre sketches in SketchCore's terms |
| `addon\SketchProbe.*` | The temporary Sketch Probe command |
| `addon\AboutDlg.*` | The About box |
| `addon\Help.*` | Opens the help page in the default browser at a section |
| `help\UtilitiesForAlibre.html` | The help page |
| `addon\UtilitiesForAlibre.adc` | Add-on description Alibre reads (name, DLL, GUID) |
| `addon\res\*.ico` | Ribbon icons |
| `core\SketchGeometry.*` | Sketch figures, the copy's transform, polylines for the preview |
| `core\SketchConstraints.*` | Constraints worked out from a sketch's geometry, and what rotation does to them |
| `core\SketchDimensions.*` | Matching dimension values to the geometry |
| `core\Colours.*` | Alibre colour numbers, hex codes and the saved palette |
| `core\SketchCopy.*` | Puts it together: everything the copy will add |
| `tests\SketchCoreTests.cpp`, `tests\ColourTests.cpp` | doctest tests for SketchCore |
| `third_party\doctest` | doctest 2.5.3 (tests only) |
