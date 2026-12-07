// SketchCopy.h : everything Copy Sketch will add to the target sketch.

#pragma once

#include "SketchConstraints.h"
#include "SketchDimensions.h"
#include "SketchGeometry.h"

#include <vector>

namespace sketchcore
{
    struct CopyOptions
    {
        Transform transform;
        bool construction = true;       // copy construction (reference) figures
    };

    struct CopyPlan
    {
        // The figures to add, already transformed into the target's coordinates.
        // Constraints and dimensions refer to these by index.
        Sketch sketch;
        std::vector<Constraint> constraints;
        DimensionPlan dimensions;       // values are the source's; see TargetValue
        HVMapping hv = HVMapping::Keep;
        int constructionLeftOut = 0;

        // A dimension's value in the target.
        double TargetValue(double sourceValue) const { return transformScale * sourceValue; }
        double transformScale = 1.0;
    };

    // Works out the copy: leaves out construction figures if asked, infers the
    // constraints and matches the dimensions on the source geometry, and
    // transforms the figures.
    CopyPlan PlanCopy(const Sketch& source, const std::vector<SourceDimension>& dimensions,
                      const CopyOptions& options);

    // How many figures of a kind the plan adds.
    int CountFigures(const Sketch& sketch, FigureKind kind, bool construction);

    // How many constraints of a type the plan adds.
    int CountConstraints(const CopyPlan& plan, ConstraintType type);
}
