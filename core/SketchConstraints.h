// SketchConstraints.h : constraints worked out from a sketch's geometry.
//
// Alibre 27.0.1 doesn't say which figures a sketch constraint is attached to,
// so Copy Sketch rebuilds them from the source's geometry: coincident ends and
// centres (which also makes circles and arcs concentric), horizontal and
// vertical lines, parallel and perpendicular lines, and tangent lines and arcs
// at shared ends. Splines get none.

#pragma once

#include "SketchGeometry.h"

#include <vector>

namespace sketchcore
{
    enum class ConstraintType
    {
        Coincident,
        Horizontal,
        Vertical,
        Parallel,
        Perpendicular,
        Tangent
    };

    const char* ConstraintName(ConstraintType type);

    // Which part of a figure a constraint holds.
    enum class Anchor
    {
        Whole,      // the figure itself (a line, arc or circle)
        Start,      // a line's or arc's start, or a point figure
        End,        // a line's or arc's end
        Centre      // an arc's or circle's centre
    };

    struct FigureRef
    {
        int figure = -1;    // index into the sketch's figures
        Anchor anchor = Anchor::Whole;
    };

    bool operator==(const FigureRef& a, const FigureRef& b);

    struct Constraint
    {
        ConstraintType type = ConstraintType::Coincident;
        std::vector<FigureRef> refs;
    };

    // What happens to horizontal and vertical constraints when the copy is rotated.
    enum class HVMapping
    {
        Keep,       // rotated by a multiple of 180 degrees
        Swap,       // rotated by 90 or 270: horizontal becomes vertical and back
        Drop        // any other angle
    };

    // Within a millionth of a degree of a multiple of 90.
    HVMapping MapHV(double angleDegrees);

    // Every point a constraint or dimension can hold, with where it is: line and
    // arc ends, arc and circle centres, and point figures.
    struct SketchPointRef
    {
        FigureRef ref;
        Point2 at;
    };
    std::vector<SketchPointRef> ConstraintPoints(const Sketch& sketch);

    // The points grouped where they coincide (within tolerance), each group in
    // figure order. Single points are groups of one.
    std::vector<std::vector<SketchPointRef>> CoincidentGroups(const Sketch& sketch, double tolerance);

    // The constraints for a copy of the sketch rotated as hv says, worked out
    // from the source geometry:
    // - coincident: each group of coinciding points chained to its first point;
    // - horizontal and vertical lines, swapped or left out as hv says;
    // - lines' directions held by perpendicular (between lines that share an end)
    //   and parallel constraints, only where nothing holds them yet, so a
    //   rectangle gets no redundant ones (with H/V kept it needs none);
    // - tangent between a line and an arc, or two arcs, that share an end.
    std::vector<Constraint> InferConstraints(const Sketch& sketch, double tolerance, HVMapping hv);
}
