// SketchConstraints.cpp : constraints worked out from a sketch's geometry.

#include "SketchConstraints.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <utility>

namespace sketchcore
{
    namespace
    {
        // Unit vectors this close (sine or cosine of the angle between them) are
        // parallel or perpendicular.
        constexpr double kAngleTolerance = 1e-6;

        class UnionFind
        {
        public:
            explicit UnionFind(size_t count) : m_parent(count)
            {
                std::iota(m_parent.begin(), m_parent.end(), size_t{ 0 });
            }

            size_t Find(size_t i)
            {
                while (m_parent[i] != i)
                {
                    m_parent[i] = m_parent[m_parent[i]];
                    i = m_parent[i];
                }
                return i;
            }

            // Joins the two sets; false if they were already one.
            bool Join(size_t a, size_t b)
            {
                a = Find(a);
                b = Find(b);
                if (a == b)
                    return false;
                // The lower index stays the root, so groups keep figure order.
                if (b < a)
                    std::swap(a, b);
                m_parent[b] = a;
                return true;
            }

        private:
            std::vector<size_t> m_parent;
        };

        bool Unit(const Point2& v, Point2& unit)
        {
            const double length = Length(v);
            if (length <= 0.0)
                return false;
            unit = v * (1.0 / length);
            return true;
        }
    }

    const char* ConstraintName(ConstraintType type)
    {
        switch (type)
        {
        case ConstraintType::Coincident:    return "coincident";
        case ConstraintType::Horizontal:    return "horizontal";
        case ConstraintType::Vertical:      return "vertical";
        case ConstraintType::Parallel:      return "parallel";
        case ConstraintType::Perpendicular: return "perpendicular";
        case ConstraintType::Tangent:       return "tangent";
        }
        return "unknown";
    }

    bool operator==(const FigureRef& a, const FigureRef& b)
    {
        return a.figure == b.figure && a.anchor == b.anchor;
    }

    HVMapping MapHV(double angleDegrees)
    {
        double a = std::fmod(angleDegrees, 360.0);
        if (a < 0.0)
            a += 360.0;
        const double quarter = a / 90.0;
        const double nearest = std::round(quarter);
        if (std::fabs(quarter - nearest) * 90.0 > 1e-6)
            return HVMapping::Drop;
        const int turns = static_cast<int>(nearest) % 4;
        return (turns % 2 == 0) ? HVMapping::Keep : HVMapping::Swap;
    }

    std::vector<SketchPointRef> ConstraintPoints(const Sketch& sketch)
    {
        std::vector<SketchPointRef> points;
        for (int i = 0; i < static_cast<int>(sketch.figures.size()); ++i)
        {
            const Figure& f = sketch.figures[i];
            switch (f.kind)
            {
            case FigureKind::Line:
                points.push_back({ { i, Anchor::Start }, f.start });
                points.push_back({ { i, Anchor::End }, f.end });
                break;
            case FigureKind::Arc:
                points.push_back({ { i, Anchor::Start }, f.start });
                points.push_back({ { i, Anchor::End }, f.end });
                points.push_back({ { i, Anchor::Centre }, f.centre });
                break;
            case FigureKind::Circle:
                points.push_back({ { i, Anchor::Centre }, f.centre });
                break;
            case FigureKind::Point:
                points.push_back({ { i, Anchor::Start }, f.start });
                break;
            case FigureKind::Spline:
                break;
            }
        }
        return points;
    }

    std::vector<std::vector<SketchPointRef>> CoincidentGroups(const Sketch& sketch, double tolerance)
    {
        const std::vector<SketchPointRef> points = ConstraintPoints(sketch);
        UnionFind sets(points.size());
        for (size_t i = 0; i < points.size(); ++i)
            for (size_t j = i + 1; j < points.size(); ++j)
                if (Distance(points[i].at, points[j].at) <= tolerance)
                    sets.Join(i, j);

        std::vector<std::vector<SketchPointRef>> groups;
        std::vector<int> groupOf(points.size(), -1);
        for (size_t i = 0; i < points.size(); ++i)
        {
            const size_t root = sets.Find(i);
            if (groupOf[root] < 0)
            {
                groupOf[root] = static_cast<int>(groups.size());
                groups.emplace_back();
            }
            groups[groupOf[root]].push_back(points[i]);
        }
        return groups;
    }

    std::vector<Constraint> InferConstraints(const Sketch& sketch, double tolerance, HVMapping hv)
    {
        std::vector<Constraint> result;
        const std::vector<Figure>& figures = sketch.figures;

        // Coincident: chain each group to its first point, never every pair.
        const std::vector<std::vector<SketchPointRef>> groups = CoincidentGroups(sketch, tolerance);
        for (const std::vector<SketchPointRef>& group : groups)
            for (size_t k = 1; k < group.size(); ++k)
                result.push_back({ ConstraintType::Coincident, { group.front().ref, group[k].ref } });

        // The lines and their directions.
        struct LineInfo
        {
            int figure;
            Point2 direction;
            bool horizontal;
            bool vertical;
        };
        std::vector<LineInfo> lines;
        for (int i = 0; i < static_cast<int>(figures.size()); ++i)
        {
            const Figure& f = figures[i];
            Point2 u;
            if (f.kind != FigureKind::Line || Distance(f.start, f.end) <= tolerance || !Unit(f.end - f.start, u))
                continue;
            const bool horizontal = std::fabs(f.end.y - f.start.y) <= tolerance;
            const bool vertical = !horizontal && std::fabs(f.end.x - f.start.x) <= tolerance;
            lines.push_back({ i, u, horizontal, vertical });
        }

        // Each line's direction is held once: by H/V (ground), or by a
        // perpendicular or parallel to a line not yet tied to it.
        const size_t ground = lines.size();
        UnionFind directions(lines.size() + 1);
        if (hv != HVMapping::Drop)
        {
            for (size_t i = 0; i < lines.size(); ++i)
            {
                if (!lines[i].horizontal && !lines[i].vertical)
                    continue;
                const bool horizontal = lines[i].horizontal != (hv == HVMapping::Swap);
                result.push_back({ horizontal ? ConstraintType::Horizontal : ConstraintType::Vertical,
                                   { { lines[i].figure, Anchor::Whole } } });
                directions.Join(i, ground);
            }
        }

        const auto shareAnEnd = [&](const Figure& a, const Figure& b) {
            for (const Point2& p : { a.start, a.end })
                for (const Point2& q : { b.start, b.end })
                    if (Distance(p, q) <= tolerance)
                        return true;
            return false;
        };
        for (size_t i = 0; i < lines.size(); ++i)
        {
            for (size_t j = i + 1; j < lines.size(); ++j)
            {
                if (std::fabs(Dot(lines[i].direction, lines[j].direction)) > kAngleTolerance ||
                    !shareAnEnd(figures[lines[i].figure], figures[lines[j].figure]))
                    continue;
                if (directions.Join(i, j))
                    result.push_back({ ConstraintType::Perpendicular,
                                       { { lines[i].figure, Anchor::Whole }, { lines[j].figure, Anchor::Whole } } });
            }
        }
        for (size_t i = 0; i < lines.size(); ++i)
        {
            for (size_t j = i + 1; j < lines.size(); ++j)
            {
                if (std::fabs(Cross(lines[i].direction, lines[j].direction)) > kAngleTolerance)
                    continue;
                if (directions.Join(i, j))
                    result.push_back({ ConstraintType::Parallel,
                                       { { lines[i].figure, Anchor::Whole }, { lines[j].figure, Anchor::Whole } } });
            }
        }

        // Tangent: a line and an arc, or two arcs, meeting at an end.
        std::vector<std::pair<int, int>> tangentPairs;
        for (const std::vector<SketchPointRef>& group : groups)
        {
            for (size_t i = 0; i < group.size(); ++i)
            {
                for (size_t j = i + 1; j < group.size(); ++j)
                {
                    const FigureRef& a = group[i].ref;
                    const FigureRef& b = group[j].ref;
                    if (a.figure == b.figure || a.anchor == Anchor::Centre || b.anchor == Anchor::Centre)
                        continue;
                    const Figure& fa = figures[a.figure];
                    const Figure& fb = figures[b.figure];
                    const Point2 at = group[i].at;
                    bool tangent = false;
                    if ((fa.kind == FigureKind::Line && fb.kind == FigureKind::Arc) ||
                        (fa.kind == FigureKind::Arc && fb.kind == FigureKind::Line))
                    {
                        const Figure& line = fa.kind == FigureKind::Line ? fa : fb;
                        const Figure& arc = fa.kind == FigureKind::Arc ? fa : fb;
                        Point2 u, r;
                        tangent = Unit(line.end - line.start, u) && Unit(at - arc.centre, r) &&
                                  std::fabs(Dot(u, r)) <= kAngleTolerance;
                    }
                    else if (fa.kind == FigureKind::Arc && fb.kind == FigureKind::Arc)
                    {
                        Point2 ra, rb;
                        tangent = Distance(fa.centre, fb.centre) > tolerance && Unit(at - fa.centre, ra) &&
                                  Unit(at - fb.centre, rb) && std::fabs(Cross(ra, rb)) <= kAngleTolerance;
                    }
                    if (!tangent)
                        continue;
                    const std::pair<int, int> pair{ (std::min)(a.figure, b.figure), (std::max)(a.figure, b.figure) };
                    if (std::find(tangentPairs.begin(), tangentPairs.end(), pair) != tangentPairs.end())
                        continue;
                    tangentPairs.push_back(pair);
                    result.push_back({ ConstraintType::Tangent,
                                       { { pair.first, Anchor::Whole }, { pair.second, Anchor::Whole } } });
                }
            }
        }
        return result;
    }
}
