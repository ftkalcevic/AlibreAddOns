// SketchDimensions.h : matching a sketch's dimensions to its geometry.
//
// Alibre 27.0.1 gives a dimension's value and type but not what it measures,
// so Copy Sketch matches each value to the geometry: a linear dimension to a
// line of that length, or else to two points that far apart; a diametric one
// to a circle of that diameter; a radial one to an arc or circle of that
// radius. Where more figures fit than there are dimensions of that value, it
// can't tell which, and the dimension is left out.

#pragma once

#include "SketchConstraints.h"
#include "SketchGeometry.h"

#include <vector>

namespace sketchcore
{
    // Alibre's dimension types (ADDimensionType) as numbers. A diametric
    // dimension reads as 5 (smart) in 27.0.1.
    enum DimensionTypeNumber
    {
        kDimensionLinear = 1,
        kDimensionRadial = 2,
        kDimensionDiametric = 3,
        kDimensionCircular = 4,     // angular, it seems; not copied
        kDimensionSmart = 5
    };

    struct SourceDimension
    {
        int type = kDimensionLinear;
        double value = 0.0;         // in the source's length unit
    };

    enum class DimensionTarget
    {
        LineLength,     // PlaceLinearDimension on a line
        PointDistance,  // PlaceLinearDimension_2 between two points (aligned)
        Diameter,       // PlaceDiametricDimension on a circle
        Radius          // PlaceRadialDimension on an arc or circle
    };

    const char* DimensionTargetName(DimensionTarget target);

    struct PlacedDimension
    {
        int source = -1;            // index into the source dimensions
        DimensionTarget target = DimensionTarget::LineLength;
        FigureRef first;            // the line, circle or arc, or the first point
        FigureRef second;           // the second point
        double value = 0.0;         // the source's value
        int guessedAmong = 0;       // more than 0: placed on the first of this many parallel lines
    };

    enum class SkipReason
    {
        Ambiguous,      // more figures fit than there are dimensions of the value
        Unmatched,      // nothing in the geometry has the value
        Unsupported     // angular or unknown type
    };

    const char* SkipReasonName(SkipReason reason);

    struct SkippedDimension
    {
        int source = -1;
        double value = 0.0;
        int type = 0;
        SkipReason reason = SkipReason::Unmatched;
        int candidates = 0;         // for Ambiguous, how many figures fit
    };

    struct DimensionPlan
    {
        std::vector<PlacedDimension> placed;
        std::vector<SkippedDimension> skipped;
    };

    // Matches each dimension in order. Lengths within tolerance are equal. A
    // dimension is placed on the first unused figure (or point pair) with its
    // value only when no more of them are unused than there are dimensions with
    // that value still to place; then equal lines with equal dimensions all get
    // one. When more lines fit but they're all parallel to each other (opposite
    // sides of a rectangle, which the copied constraints keep equal), it's
    // placed on the first and marked guessed (Frank's choice C). Point pairs are tried only when no unused line has the value, and are
    // between distinct places (one point of each coincident group), leaving out
    // the two ends of a line.
    DimensionPlan MatchDimensions(const Sketch& sketch, const std::vector<SourceDimension>& dimensions,
                                  double tolerance);
}
