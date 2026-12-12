// SketchAccess.h : reads sketches from Alibre into SketchCore's terms, and writes a copy.
//
// Sketch coordinates are in the owning file's model units (cm in new files).

#pragma once

#include "SketchCopy.h"

#include <string>
#include <vector>

// A sketch Copy Sketch can read or write: the session's own, or a part's in an
// assembly (each part once, through its first occurrence).
struct SketchEntry
{
    IADSketchPtr sketch;
    IADDesignSessionPtr design;     // the session that owns the sketch
    IADOccurrencePtr occurrence;    // null for the session's own sketches
    std::wstring name;              // the sketch's name
    std::wstring owner;             // the part's or assembly's name
    std::wstring label;             // "Sketch<1>  (Bracket)"
    double modelMm = 10.0;          // millimetres per model unit
    double displayMm = 1.0;         // millimetres per display length unit
    std::wstring displayUnit;       // "mm", "cm", "m", "in" or "ft"
};

std::vector<SketchEntry> ListSketches(IADSession* pSession);

// A source sketch as SketchCore takes it, and what couldn't be read.
struct SourceSketch
{
    sketchcore::Sketch sketch;
    std::vector<sketchcore::SourceDimension> dimensions;
    int hiddenReferences = 0;       // Alibre's own reference figures (no ID): left out
    int ellipses = 0;               // ellipses and elliptical arcs: not copied
    int otherFigures = 0;           // other kinds (text): not copied
    int unreadableFigures = 0;
    int unreadableDimensions = 0;
};

// Returns false and sets problem if the sketch can't be read at all.
bool ReadSourceSketch(const SketchEntry& entry, SourceSketch& source, std::wstring& problem);

// Where a sketch's (u, v) is on the canvas of the session Copy Sketch runs in
// (that session's model units): origin + u * uAxis + v * vAxis.
struct CanvasFrame
{
    double origin[3] = { 0.0, 0.0, 0.0 };
    double uAxis[3] = { 1.0, 0.0, 0.0 };
    double vAxis[3] = { 0.0, 1.0, 0.0 };
    bool valid = false;
};

CanvasFrame ReadCanvasFrame(const SketchEntry& target, IADSession* pSession);

// What writing the copy did.
struct CopyResult
{
    int figures = 0;
    int figuresFailed = 0;
    int constraints = 0;
    int constraintsFailed = 0;
    int constraintsSkipped = 0;     // a figure they need wasn't added
    int dimensions = 0;
    int dimensionsFailed = 0;
    int dimensionsSkipped = 0;
    bool changeFailed = false;      // BeginChange or EndChange failed
};

// Adds the plan's figures, then its constraints, then its dimensions to the
// target sketch, between BeginChange and EndChange. Each add is tried on its
// own; failures are logged with their hr and counted, and the rest go on.
CopyResult WriteCopy(const SketchEntry& target, const sketchcore::CopyPlan& plan);

// What the user picked in the view or the Design Explorer: a sketch (a sketch
// figure's too), a face or a design plane. Every pick is logged as [copy sketch] pick.
struct PickedItem
{
    IADSketchPtr sketch;
    std::wstring sketchName;
    std::wstring sketchOwner;       // the part's or assembly's name, as SketchEntry::owner
    IDispatchPtr face;              // the face or design plane itself, in its part
    IADOccurrencePtr occurrence;    // the part's occurrence, in an assembly
    std::wstring faceName;          // "the face <name>" or "XY-Plane"
    bool planar = false;            // true for a flat face or a design plane
    bool designPlane = false;
};

// A design plane a new target sketch can be made on: the session's own planes
// (Alibre's XY, YZ and ZX planes among them), and in an assembly each part's,
// each part once. The label reads "New sketch on XY-Plane  (Bracket)".
struct PlaneEntry
{
    PickedItem item;
    std::wstring owner;
    std::wstring label;
};

std::vector<PlaneEntry> ListPlanes(IADSession* pSession);

// Reads the newest selected item. False if nothing is selected or it can't be read.
bool ReadPick(IADSession* pSession, PickedItem& picked);

// Adds a sketch on a planar face or a design plane, in its part (the session
// itself, or the occurrence's part in an assembly). Returns false and sets
// problem if Alibre refuses it.
bool CreateSketchOnFace(IADSession* pSession, const PickedItem& picked, const std::wstring& name, SketchEntry& entry,
                        std::wstring& problem);

// The mm per unit for an ADUnits length unit, and its short name.
double MillimetresPerUnit(ADUnits units, std::wstring* name = nullptr);
