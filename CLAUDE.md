# UtilitiesForAlibre

UtilitiesForAlibre is an add-on of helpful utilities for Alibre Design, written in C++/MFC for x64, with its own **Utilities** ribbon tab. It is named like CAMForAlibre so it doesn't sound like an Alibre product. The commands are Copy Sketch and Colours.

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
2. Sketch probe (the temporary Sketch Probe button, removed by Frank's request 2026-12-08): logged every sketch in the session (figures with IDs, constraints with their raw type numbers, dimensions with their parameters, and what the constraint and dimension objects offer), then wrote test figures, constraints and dimensions into a sketch named `ProbeTarget`. Run by Frank on 2026-12-07; findings below. Its code is in git history (commit 3b95361 and before).
3. Copy Sketch. First (modal) version tested by Frank 2026-12-07: copies wrote with nothing refused. Now modeless with picking (below), built and installed, untested.
4. Help page: `help\UtilitiesForAlibre.html`, in CAMForAlibre's style, opened by `ShowHelp` (`addon\Help`, copied from CAMForAlibre) in the default browser at an anchor. `deploy\install.ps1` copies `help\` to the add-on's `help\` folder. ? buttons on the Copy Sketch dialog (`#copy-sketch`) and the About box (`#top`), and a Help button on the ribbon (`MENU_ID_HELP` 102, `res\Help.ico`, enabled everywhere like About, opens `#top`). Built and installed, untested.
5. Colours (Frank's request, 2026-12-07): working in a part (Frank, 2026-12-07). The multi-select list, part colours as COLORREF, the resizable dialog and Reset are built, untested; assemblies untested. See below.

## Copy Sketch: Frank's decisions

- Any sketch: part, sheet metal or assembly sessions, including a part's sketches inside an assembly (listed through the occurrences, each part once). The target can be in a different part. Only the session the command runs in and its parts are listed, not other open windows.
- A modeless dialog with the options (source sketch, target sketch, scale, move X and Y in the target's display units, rotation in degrees, copy construction figures) and a report of what will be copied, with a preview of the copy drawn on the model while it is open.
- Sketches can be picked with the mouse (Frank, 2026-12-07): a Pick button beside each list; picking a sketch figure in the view, or the sketch in the Design Explorer, selects it in the list. Picking starts on Source, and moves to Target after a source pick.
- A planar face picked for the target gets a new sketch, and the copy goes into it (Frank, 2026-12-07). The sketch is made when the face is picked, in the face's part, so the preview is drawn in its plane as Alibre lays it out; it's deleted if the copy doesn't go into it (Cancel, another target, another face), and renamed "Copy of <source>" on Copy.
- Design planes as targets too (Frank, 2026-12-08: "copy to a geometry, or build in plane"): a design plane picked in the view or the Design Explorer (the selection filter's `PutPlanes` is on while picking the target), or chosen from the target list, gets a new sketch the same way as a face. The target list has "New sketch on <plane>  (<owner>)" after the sketches, for `IADDesignSession::GetDesignPlanes` of the session and, in an assembly, of each part once (`ListPlanes`). Combo order: listed sketches, then the one new sketch (inserted at `m_listedSketches`), then the planes. Built, untested.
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
- Whether `GetDesignPlanes` includes Alibre's default XY, YZ and ZX planes (logged as `[copy sketch] N design planes: ...`), whether design planes can be picked (and arrive as proxies in an assembly), and `AddSketch` on a design plane.
- `IADSketches::AddSketch(nullptr, face, name)` on the face's part session, wrapped in the site's `StartChangingModel`/`StopChangingModel`, and `IADSketch::Delete`/`PutName`.

## Colours: Frank's decisions

- A modeless dialog (`addon\ColoursDialog`, `IDD_COLOURS` 13030, IDs 13031-13043) from the Colours ribbon button (`MENU_ID_COLOURS` 111, `res\Colours.ico`), in part, sheet metal and assembly sessions. It shows the colours of the part (or each occurrence in an assembly) and its features in a list (indented like the Design Explorer), and the colour of a picked face; colours are set by dragging swatches onto the model or the list, or Set Colour on the selected rows.
- The list allows several rows to be selected (Frank, 2026-12-07): Ctrl-click, Shift-click, Ctrl+A. Set Colour and Use Part Colour act on every selected row; a swatch dropped on a selected row colours all the selected rows, and dropped on another row colours just that row and selects it. A pick in Alibre selects only its row. It's a report-view list (`SysListView32`, `CListCtrl`), since the tree view can't multi-select.
- The dialog is resizable (Frank, 2026-12-07): the list grows; the controls above it stay put; the buttons, face swatch, info line, ? and Close move with the bottom edge (Reset, Refresh and Close stay at the right). The designed size is the smallest. Its size and place are kept while Alibre runs.
- Reset... (`IDC_COL_RESET` 13044, Frank 2026-12-07) asks first, then puts every feature back to its part colour and, in an assembly, every occurrence back to its part file's colour. Use Part Colour does the same to the selected rows, assembly parts included. No call clears an occurrence's own colour, so it's set to its part session's `Color` (logged before and after).
- Alibre 27.0.1 can't set a face's colour, so a colour dropped on a face colours the feature that made it (Frank's choice, 2026-12-07), or the whole part when the dialog's radio says so (in an assembly, the occurrence's colour). A face no feature made colours the part.
- The palette (24 colours, `core\Colours`) is kept in `%LOCALAPPDATA%\UtilitiesForAlibre\palette.txt`.

## Proven colour API (27.0.1 headers, 2026-12-07)

- Read and set: `IADPartSession` `Color`, `Transparency`, `Reflectivity`, `EdgeColor`, read-only `ShowFeatureColor`; `IADOccurrence` `Color`, `Transparency`, `Reflectivity`, read-only `ShowFeatureColor`; `IADPartFeature` `FaceColor`, `EdgeColor`, `Opacity`, `Reflectivity`, `UsePartColor`.
- Read only: `IADFace` `Color`, `GetColorForConfiguration`, `AppearanceID`. No setter anywhere.
- Proven 2026-12-07 (Frank): `IADPartSession::put_Color` takes effect and redraws. Colour numbers come in two layouts (Frank, 2026-12-07, both seen wrong and then right): a feature's `FaceColor` is ARGB 0xAARRGGBB with 0xFF alpha (`sketchcore::FromArgb`/`ToArgb`); a part's `Color` is a COLORREF 0x00BBGGRR (`FromColorRef`/`ToColorRef`). Treating parts as 0x00RRGGBB, inferred because a feature using its part's colour reads the part's number with 0xFF on top (part 0x00C080FF, feature 0xFFC080FF), was wrong: that feature number is the part's COLORREF, not ARGB, so a feature using its part's colour is decoded as COLORREF. A face's `Color` is its feature's number, so it's ARGB when the feature has a colour of its own and COLORREF otherwise. An occurrence's `Color` is taken to be COLORREF like a part's (unproven). A feature's `put_UsePartColor` and `put_FaceColor` return S_OK and persist, but the view doesn't show them until a Regenerate All. `IADPartSession::RegenerateAll` inside `StartChangingModel`, and `RegenerateDesign(VARIANT_TRUE)` plus the site's `InvalidateCanvas`/`UpdateCanvas` after `StopChangingModel` from the dialog's call, all returned S_OK and didn't redraw. What works (proven, Frank 2026-12-07): feature changes aren't wrapped in `StartChangingModel`, and `RegenerateAll` on the part runs from a zero-delay thread timer (one per batch, each part once), then `InvalidateCanvas`/`UpdateCanvas`; logged as `[colours] RegenerateAll on '...' hr=..., N ms`. Part changes are wrapped in `StartChangingModel`/`StopChangingModel` and redraw.
- `GetViewportHwnd` returns S_OK with -1 for this command (no viewport), and `theApp.m_hAlibreWnd` was null. Over the model view the window under the cursor is a WinForms child (`WindowsForms10.Window.28...` under several `.8...`). So a drop counts when the window under it is this process's and not the Colours dialog (and in Alibre's top-level window when that handle is known); every drop logs the chain of windows up to the root.
- No pick-at-a-point call. A drop on the model sets the selection filter to faces, clears the selection (`IADSession::Select` with an empty collector, proven), clicks the drop point with `SendInput`, and colours what `OnSelectionChange` brings (1.5 s timeout). Proven by Frank 2026-12-07: a drop on a face picks the face (and its feature is coloured), a drop on a feature in the Design Explorer picks the feature, and a drop on empty background picks nothing. A drop on the ribbon would click it.

**Unproven, used by Colours** (check the log's `[colours]` lines)
- Occurrence colours in an assembly (COLORREF assumed), drops in an assembly, and putting an occurrence back by setting its `Color` to its part session's.
- Finding a face's feature by comparing `IADFace::GetKey` with each feature's `GetFaces` (the last feature wins).
- The first face dropped on logs `[colours] face probe:` lines: what the face's IDispatch offers, looking for a hidden colour setter. Nothing is called.
