# UtilitiesForAlibre

UtilitiesForAlibre is an add-on of helpful utilities for Alibre Design, written in C++/MFC for x64, with its own **Utilities** ribbon tab. It is named like CAMForAlibre so it doesn't sound like an Alibre product. The first command is Copy Sketch.

`README.md` covers building, installing and what each file does.

The Alibre knowledge comes from CAMForAlibre, in `D:\Projects\alibre\AlibreCAM`. Read its `CLAUDE.md`, especially "Proven Alibre API behaviour (27.0.1)", before calling Alibre. This add-on was started from its `addon\` code (entry points, `AddOnInterface`, `CommandBase`, `Log`, `CrashCatcher`, About box, `Alibre.props`, install scripts).

## Working with Frank

- Frank commits and pushes himself. Don't commit unless he asks.
- Frank tests in Alibre by hand. End a change with a short numbered list of what to test, and say plainly what hasn't been built or run.
- Before calling something in Alibre, check it against the 27.0.1 headers. Check the log before asking Frank what happened.
- Ask before making a product decision that isn't recorded here. Propose options when you do.
- Keep the help page, `help\UtilitiesForAlibre.html`, up to date in the same change as the code. When a command, dialog, field or button is added, removed, renamed or behaves differently, update its section. A new dialog gets its own section and a ? button (`IDC_HELP_BUTTON`, 14x14 at the bottom left) that calls `ShowHelp(section)`. Say in the test list that the help changed, and reinstall so the installed copy matches.

## Locations

| What | Where |
|---|---|
| This project | `D:\Projects\alibre\AlibreAddons` |
| CAMForAlibre (Alibre knowledge, patterns) | `D:\Projects\alibre\AlibreCAM` |
| Alibre API docs and samples (read-only, never modify) | `C:\AlibreToolBox\MyAddon - Claude Reference\MyAddon - Claude Reference\Reference\` |
| Generated 27.0.1 headers | `obj\x64\<cfg>\UtilitiesForAlibre\AlibreX_64.tlh`, `.tli`, `AlibreAddOn_64.tlh` |
| Log | `%LOCALAPPDATA%\UtilitiesForAlibre\UtilitiesForAlibre.log` |
| Installed add-on | `C:\ProgramData\Alibre AddOns\UtilitiesForAlibre\` |

Target Alibre 27.0.1.27039. The API docs describe v29, so a documented call may not exist. The generated headers are the authority.

## Building and testing

- Build `UtilitiesForAlibre.sln`, x64 only, with Visual Studio 2022 (v143) and MFC. Output goes to `bin\x64\<cfg>\`.
- Run `bin\x64\<cfg>\SketchCoreTests.exe` after any change to `core\`. It doesn't need Alibre.
- Install with `powershell -ExecutionPolicy Bypass -File deploy\install.ps1 [-Configuration Debug]`. Close Alibre first and restart it afterwards.
- Warnings C4278 (`SendMessage`) and C4192 (`IStream`) from the type library imports are expected.

## Architecture

- `addon\` builds `UtilitiesForAlibre.dll`. It's the only code that calls Alibre or MFC.
- `core\` builds the `SketchCore` static library: sketch figures, the copy's transform, constraints worked out from geometry, and dimension matching. No Alibre or MFC code; lengths in whatever unit the caller uses. Put logic here wherever possible so it can be tested.
- `tests\` builds `SketchCoreTests.exe` with doctest.
- `third_party\` holds doctest 2.5.3 (tests only), copied from CAMForAlibre.

## Conventions

The same as CAMForAlibre:

- Source files use CRLF line endings and no byte-order mark. Write non-ASCII characters in string literals as escapes, such as `L"\u00B0"`.
- New add-on files go in both `addon\UtilitiesForAlibre.vcxproj` and its `.filters` file. New core files go in `core\SketchCore.vcxproj`.
- In `addon\resource.h`, resources and dialog controls use 13xxx IDs.
- Entry points called from Alibre start with `AFX_MANAGE_STATE(AfxGetStaticModuleState())`, as do functions that open dialogs.
- A new ribbon command gets the next menu id from 110 up in `AddOnInterface.h`, and an entry in `SubMenuItems`, `MenuItemText`, `MenuItemState`, `MenuItemToolTip`, `MenuIcon` and `InvokeCommand`. Its icon goes in `addon\res\`, the vcxproj's `CopyAddOnFiles` and `deploy\install.ps1`.

## Plan

1. Add-on with the Utilities ribbon tab, Copy Sketch (placeholder) and About. Done.
2. Sketch probe (`addon\SketchProbe.*`, the temporary Sketch Probe button): logs every sketch in the session (figures with IDs, constraints with their raw type numbers, dimensions with their parameters, and what the constraint and dimension objects offer), then writes test figures, constraints and dimensions into a sketch named `ProbeTarget`. Run by Frank on 2026-12-07; findings below. Remove it once Copy Sketch is proven.
3. Copy Sketch. First (modal) version tested by Frank 2026-12-07: copies wrote with nothing refused. Now modeless with picking (below), built and installed, untested.
4. Help page: `help\UtilitiesForAlibre.html`, in CAMForAlibre's style, opened by `ShowHelp` (`addon\Help`, copied from CAMForAlibre) in the default browser at an anchor. `deploy\install.ps1` copies `help\` to the add-on's `help\` folder. ? buttons on the Copy Sketch dialog (`#copy-sketch`) and the About box (`#top`), and a Help button on the ribbon (`MENU_ID_HELP` 102, `res\Help.ico`, enabled everywhere like About, opens `#top`). Built and installed, untested.

## Copy Sketch: Frank's decisions

- Any sketch: part, sheet metal or assembly sessions, including a part's sketches inside an assembly (listed through the occurrences, each part once). The target can be in a different part. Only the session the command runs in and its parts are listed, not other open windows.
- A modeless dialog with the options (source sketch, target sketch, scale, move X and Y in the target's display units, rotation in degrees, copy construction figures) and a report of what will be copied, with a preview of the copy drawn on the model while it is open.
- Sketches can be picked with the mouse (Frank, 2026-12-07): a Pick button beside each list; picking a sketch figure in the view, or the sketch in the Design Explorer, selects it in the list. Picking starts on Source, and moves to Target after a source pick.
- A planar face picked for the target gets a new sketch, and the copy goes into it (Frank, 2026-12-07). The sketch is made when the face is picked, in the face's part, so the preview is drawn in its plane as Alibre lays it out; it's deleted if the copy doesn't go into it (Cancel, another target, another face), and renamed "Copy of <source>" on Copy.
- The transform, in the target sketch's coordinates: scale about the sketch origin, then rotate about it, then move. Lengths are converted when the two files' model units differ.
- Constraints are rebuilt from the source geometry: coincident ends and centres (each group chained to its first point; coincident centres make circles concentric), horizontal and vertical lines, perpendicular lines that share an end, parallel lines, and tangent lines and arcs at shared ends. A line's direction is held only once (by H/V, or a perpendicular or parallel to a line not yet tied to it), so there are no redundant ones. Horizontal and vertical are kept at 0 and 180 degrees, swapped at 90 and 270, and dropped at other angles, where perpendicular and parallel hold the directions instead.
- Dimensions: each source dimension's value is matched to the geometry and placed there: linear to a line of that length, or else to two distinct points that far apart (aligned); diametric (type 5 too) to a circle's diameter, or for type 5 an arc's or circle's radius; radial to a radius. It is placed only when no more unused figures have the value than there are dimensions of that value still to place; otherwise it's ambiguous and skipped. Exception (Frank's choice C, 2026-12-07): when more lines fit but they are all parallel to each other, it goes on the first and the report marks it guessed, since the copied constraints keep such lines (opposite sides of a rectangle) equal. Diameters and radii aren't guessed: equal circles aren't tied together by any copied constraint. Unmatched, angular and unknown ones are skipped. All skipped ones are listed in the dialog.
- Splines are copied as data (order, control points, knots, weights) with no constraints. Ellipses aren't copied. Alibre's hidden reference figures (no ID) are left out.

## Proven sketch API behaviour (27.0.1, sketch probe, 2026-12-07)

**Writing works**
- `BeginChange`, `AddLine`, `AddCircle`, `IADSketchConstraints::AddConstraint` with a collector from `IADRoot::NewObjectCollector`, then `EndChange`. Coincident takes two `IADSketchPoint`s from a line's `GetStart`/`GetEnd`; horizontal and vertical take one line.
- `PlaceLinearDimension` (a line), `PlaceDiametricDimension` (a circle) and `PlaceLinearDimension_2` (two points: an aligned, straight-line distance) all place. The solver then moves the geometry to satisfy constraints and dimensions.
- Each `AddLine` adds 2 constraints of its own, `AddCircle` 1, and each dimension 1.
- Dimension values are in model units (cm in new files), as the parameter's `GetValue` gives them.

**Reading is limited**
- `IADSketchConstraint` offers only `Type`, `SketchConstraintType`, `Root` and `Session` (class `AlibreSketchConstraint`, also `_Object`). `IADDimension` offers only `Parameter`, `Type`, `DimensionType`, `Root` and `Session`. Nothing says which figures either is attached to, so Copy Sketch works constraints out from the geometry and matches dimension values.
- Most constraint types read as values outside the enum's names; the probe now logs the raw number.
- Dimension types seen: 1 for linear, 5 (smart) for a diametric dimension.
- Some dimensions fail with hr=0x800402FF.
- `GetID` works for normal figures. Alibre's hidden axis reference figures fail every call with 0x8004032F. Points owned by other figures (line ends, centres) have no ID (0x80040330).
- Figure types (`ADGeometryType`): 0 line, 1 circle, 2 ellipse, 3 B-spline, 5 arc, 6 elliptical arc, 12 point.

**Unproven, used by Copy Sketch** (check the log's `[copy sketch]` lines)
- `AddCircularArcByCenterStartEnd`'s direction isn't documented: Copy Sketch reads the arc back and makes it again the other way if it went the wrong way, logging the first arc.
- `GetBsplineData` needs its arrays allocated to size by the caller (the v29 docs say so); control points are x, y pairs.
- `AddSketchPoint`, `AddBspline`, `PutIsReference`, `PlaceRadialDimension`, and coincident, parallel, perpendicular and tangent constraints, and coincident on arc and circle centres.
- Writing to a part's sketch through an occurrence's design session, from an assembly.
- Proven 2026-12-07: a command returned by `InvokeCommand` gets `On3DRender` calls while a modal dialog it opened (from a zero-delay thread timer after `putref_CommandSite`) is up, and writing the copy after `Terminate` works.
- The dialog is now modeless, owned by the command; a `WH_GETMESSAGE` hook gives it Tab, Enter and Escape. Picking relies on `EnableSketchFigureSelection`, the selection filter's `PutSketches2D` (and `PutSolid` faces for the target), and `OnSelectionChange` with `SelectedObjectsEx`; every pick is logged as `[copy sketch] pick: ...` with what came back. CAMForAlibre found sketch figures couldn't be picked in an assembly with Select Features.
- `IADSketches::AddSketch(nullptr, face, name)` on the face's part session, wrapped in the site's `StartChangingModel`/`StopChangingModel`, and `IADSketch::Delete`/`PutName`.
