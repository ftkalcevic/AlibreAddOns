// SketchCopy.cpp : everything Copy Sketch will add to the target sketch.

#include "SketchCopy.h"

#include <algorithm>

namespace sketchcore
{
    CopyPlan PlanCopy(const Sketch& source, const std::vector<SourceDimension>& dimensions,
                      const CopyOptions& options)
    {
        CopyPlan plan;
        Sketch kept;
        for (const Figure& f : source.figures)
        {
            if (f.construction && !options.construction)
                ++plan.constructionLeftOut;
            else
                kept.figures.push_back(f);
        }

        const double tolerance = SketchTolerance(kept);
        plan.hv = MapHV(options.transform.angleDegrees);
        plan.constraints = InferConstraints(kept, tolerance, plan.hv);
        plan.dimensions = MatchDimensions(kept, dimensions, tolerance);
        plan.transformScale = options.transform.Length(1.0);
        plan.sketch = TransformSketch(kept, options.transform);
        return plan;
    }

    int CountFigures(const Sketch& sketch, FigureKind kind, bool construction)
    {
        return static_cast<int>(std::count_if(sketch.figures.begin(), sketch.figures.end(), [&](const Figure& f) {
            return f.kind == kind && f.construction == construction;
        }));
    }

    int CountConstraints(const CopyPlan& plan, ConstraintType type)
    {
        return static_cast<int>(std::count_if(plan.constraints.begin(), plan.constraints.end(),
                                              [&](const Constraint& c) { return c.type == type; }));
    }
}
