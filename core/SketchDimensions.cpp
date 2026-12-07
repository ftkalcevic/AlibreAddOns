// SketchDimensions.cpp : matching a sketch's dimensions to its geometry.

#include "SketchDimensions.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

namespace sketchcore
{
    namespace
    {
        enum class Category
        {
            Linear,
            Diametric,
            Radial,
            Other
        };

        Category CategoryOf(int type)
        {
            switch (type)
            {
            case kDimensionLinear:    return Category::Linear;
            case kDimensionDiametric:
            case kDimensionSmart:     return Category::Diametric;
            case kDimensionRadial:    return Category::Radial;
            default:                  return Category::Other;
            }
        }

        struct Candidate
        {
            DimensionTarget target;
            FigureRef first;
            FigureRef second;
            size_t pair = 0;        // for point distances, the pair's index
        };
    }

    const char* DimensionTargetName(DimensionTarget target)
    {
        switch (target)
        {
        case DimensionTarget::LineLength:    return "line length";
        case DimensionTarget::PointDistance: return "distance between points";
        case DimensionTarget::Diameter:      return "diameter";
        case DimensionTarget::Radius:        return "radius";
        }
        return "unknown";
    }

    const char* SkipReasonName(SkipReason reason)
    {
        switch (reason)
        {
        case SkipReason::Ambiguous:   return "ambiguous";
        case SkipReason::Unmatched:   return "no match";
        case SkipReason::Unsupported: return "type not copied";
        }
        return "unknown";
    }

    DimensionPlan MatchDimensions(const Sketch& sketch, const std::vector<SourceDimension>& dimensions,
                                  double tolerance)
    {
        DimensionPlan plan;
        const std::vector<Figure>& figures = sketch.figures;
        const auto same = [&](double a, double b) { return std::fabs(a - b) <= tolerance; };

        // Distinct places, one point for each coincident group, and the pairs
        // of them that aren't a line's two ends.
        const std::vector<std::vector<SketchPointRef>> groups = CoincidentGroups(sketch, tolerance);
        std::vector<std::pair<size_t, size_t>> pairs;
        for (size_t i = 0; i < groups.size(); ++i)
        {
            for (size_t j = i + 1; j < groups.size(); ++j)
            {
                bool lineEnds = false;
                for (const SketchPointRef& a : groups[i])
                    for (const SketchPointRef& b : groups[j])
                        if (a.ref.figure == b.ref.figure && figures[a.ref.figure].kind == FigureKind::Line)
                            lineEnds = true;
                if (!lineEnds)
                    pairs.emplace_back(i, j);
            }
        }

        std::set<int> usedFigures;
        std::set<size_t> usedPairs;

        const auto figureCandidates = [&](Category category, double value, bool radius) {
            std::vector<Candidate> found;
            for (int i = 0; i < static_cast<int>(figures.size()); ++i)
            {
                if (usedFigures.count(i) != 0)
                    continue;
                const Figure& f = figures[i];
                if (category == Category::Linear && f.kind == FigureKind::Line &&
                    same(Distance(f.start, f.end), value))
                    found.push_back({ DimensionTarget::LineLength, { i, Anchor::Whole }, {} });
                else if (!radius && category == Category::Diametric && f.kind == FigureKind::Circle &&
                         same(2.0 * f.radius, value))
                    found.push_back({ DimensionTarget::Diameter, { i, Anchor::Whole }, {} });
                else if (radius && (f.kind == FigureKind::Circle || f.kind == FigureKind::Arc) &&
                         same(f.radius, value))
                    found.push_back({ DimensionTarget::Radius, { i, Anchor::Whole }, {} });
            }
            return found;
        };

        // Line lengths whose lines all run the same way.
        const auto AllParallelLines = [&](const std::vector<Candidate>& found) {
            Point2 first;
            for (size_t k = 0; k < found.size(); ++k)
            {
                if (found[k].target != DimensionTarget::LineLength)
                    return false;
                const Figure& f = figures[found[k].first.figure];
                const Point2 d = f.end - f.start;
                const double length = Length(d);
                if (length <= 0.0)
                    return false;
                const Point2 u = d * (1.0 / length);
                if (k == 0)
                    first = u;
                else if (std::fabs(Cross(first, u)) > 1e-6)
                    return false;
            }
            return true;
        };

        const auto pairCandidates = [&](double value) {
            std::vector<Candidate> found;
            for (size_t k = 0; k < pairs.size(); ++k)
            {
                if (usedPairs.count(k) != 0)
                    continue;
                const SketchPointRef& a = groups[pairs[k].first].front();
                const SketchPointRef& b = groups[pairs[k].second].front();
                if (same(Distance(a.at, b.at), value))
                    found.push_back({ DimensionTarget::PointDistance, a.ref, b.ref, k });
            }
            return found;
        };

        for (int i = 0; i < static_cast<int>(dimensions.size()); ++i)
        {
            const SourceDimension& d = dimensions[i];
            const Category category = CategoryOf(d.type);
            if (category == Category::Other)
            {
                plan.skipped.push_back({ i, d.value, d.type, SkipReason::Unsupported, 0 });
                continue;
            }

            // Dimensions of this kind and value still to place, this one included.
            int remaining = 0;
            for (size_t j = i; j < dimensions.size(); ++j)
                if (CategoryOf(dimensions[j].type) == category && same(dimensions[j].value, d.value))
                    ++remaining;

            std::vector<Candidate> found;
            switch (category)
            {
            case Category::Linear:
                found = figureCandidates(category, d.value, false);
                if (found.empty())
                    found = pairCandidates(d.value);
                break;
            case Category::Diametric:
                found = figureCandidates(category, d.value, false);
                if (found.empty() && d.type == kDimensionSmart)
                    found = figureCandidates(category, d.value, true);
                break;
            case Category::Radial:
                found = figureCandidates(category, d.value, true);
                break;
            case Category::Other:
                break;
            }

            if (found.empty())
            {
                plan.skipped.push_back({ i, d.value, d.type, SkipReason::Unmatched, 0 });
                continue;
            }
            int guessedAmong = 0;
            if (static_cast<int>(found.size()) > remaining)
            {
                if (!AllParallelLines(found))
                {
                    plan.skipped.push_back(
                        { i, d.value, d.type, SkipReason::Ambiguous, static_cast<int>(found.size()) });
                    continue;
                }
                guessedAmong = static_cast<int>(found.size());
            }

            const Candidate& c = found.front();
            if (c.target == DimensionTarget::PointDistance)
                usedPairs.insert(c.pair);
            else
                usedFigures.insert(c.first.figure);
            plan.placed.push_back({ i, c.target, c.first, c.second, d.value, guessedAmong });
        }
        return plan;
    }
}
