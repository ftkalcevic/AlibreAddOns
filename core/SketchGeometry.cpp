// SketchGeometry.cpp : 2D sketch figures and the copy's transform.

#include "SketchGeometry.h"

#include <algorithm>
#include <cmath>

namespace sketchcore
{
    namespace
    {
        constexpr double kPi = 3.14159265358979323846;
        constexpr double kTwoPi = 2.0 * kPi;
    }

    Point2 operator+(const Point2& a, const Point2& b) { return { a.x + b.x, a.y + b.y }; }
    Point2 operator-(const Point2& a, const Point2& b) { return { a.x - b.x, a.y - b.y }; }
    Point2 operator*(const Point2& a, double s) { return { a.x * s, a.y * s }; }
    double Dot(const Point2& a, const Point2& b) { return a.x * b.x + a.y * b.y; }
    double Cross(const Point2& a, const Point2& b) { return a.x * b.y - a.y * b.x; }
    double Length(const Point2& a) { return std::sqrt(Dot(a, a)); }
    double Distance(const Point2& a, const Point2& b) { return Length(a - b); }

    Figure MakeLine(const Point2& start, const Point2& end)
    {
        Figure f;
        f.kind = FigureKind::Line;
        f.start = start;
        f.end = end;
        return f;
    }

    Figure MakeArc(const Point2& centre, const Point2& start, const Point2& end, bool anticlockwise)
    {
        Figure f;
        f.kind = FigureKind::Arc;
        f.centre = centre;
        f.start = start;
        f.end = end;
        f.radius = Distance(centre, start);
        f.anticlockwise = anticlockwise;
        return f;
    }

    Figure MakeCircle(const Point2& centre, double radius)
    {
        Figure f;
        f.kind = FigureKind::Circle;
        f.centre = centre;
        f.radius = radius;
        return f;
    }

    Figure MakePoint(const Point2& at)
    {
        Figure f;
        f.kind = FigureKind::Point;
        f.start = at;
        return f;
    }

    double AnticlockwiseSweep(const Point2& centre, const Point2& start, const Point2& end)
    {
        double sweep = std::atan2(end.y - centre.y, end.x - centre.x) - std::atan2(start.y - centre.y, start.x - centre.x);
        while (sweep <= 1e-12)
            sweep += kTwoPi;
        while (sweep > kTwoPi)
            sweep -= kTwoPi;
        return sweep;
    }

    bool ArcIsAnticlockwise(const Point2& centre, const Point2& start, const Point2& end, double includedAngle,
                            bool rightHand)
    {
        const double sweep = AnticlockwiseSweep(centre, start, end);
        if (std::fabs(sweep - kPi) < 1e-6)
            return rightHand;
        const double included = std::fabs(includedAngle);
        return std::fabs(included - sweep) < 1e-3 || std::fabs(included * kPi / 180.0 - sweep) < 1e-3;
    }

    Point2 Transform::Apply(const Point2& p) const
    {
        const double s = scale * unitFactor;
        const double a = angleDegrees * kPi / 180.0;
        const double c = std::cos(a), n = std::sin(a);
        const Point2 q = p * s;
        return { q.x * c - q.y * n + dx, q.x * n + q.y * c + dy };
    }

    double Transform::Length(double length) const
    {
        return length * scale * unitFactor;
    }

    Figure TransformFigure(const Figure& figure, const Transform& transform)
    {
        Figure f = figure;
        f.start = transform.Apply(figure.start);
        f.end = transform.Apply(figure.end);
        f.centre = transform.Apply(figure.centre);
        f.radius = transform.Length(figure.radius);
        for (Point2& p : f.controlPoints)
            p = transform.Apply(p);
        return f;
    }

    Sketch TransformSketch(const Sketch& sketch, const Transform& transform)
    {
        Sketch result;
        result.figures.reserve(sketch.figures.size());
        for (const Figure& f : sketch.figures)
            result.figures.push_back(TransformFigure(f, transform));
        return result;
    }

    bool Extents(const Sketch& sketch, Point2& lower, Point2& upper)
    {
        bool any = false;
        const auto add = [&](const Point2& p) {
            if (!any)
            {
                lower = upper = p;
                any = true;
                return;
            }
            lower = { (std::min)(lower.x, p.x), (std::min)(lower.y, p.y) };
            upper = { (std::max)(upper.x, p.x), (std::max)(upper.y, p.y) };
        };
        for (const Figure& f : sketch.figures)
        {
            switch (f.kind)
            {
            case FigureKind::Line:
                add(f.start);
                add(f.end);
                break;
            case FigureKind::Arc:
            case FigureKind::Circle:
                add(f.centre - Point2{ f.radius, f.radius });
                add(f.centre + Point2{ f.radius, f.radius });
                break;
            case FigureKind::Point:
                add(f.start);
                break;
            case FigureKind::Spline:
                for (const Point2& p : f.controlPoints)
                    add(p);
                break;
            }
        }
        return any;
    }

    double SketchTolerance(const Sketch& sketch)
    {
        Point2 lower, upper;
        if (!Extents(sketch, lower, upper))
            return 1e-9;
        return (std::max)(Distance(lower, upper) * 1e-6, 1e-9);
    }

    Point2 EvaluateSpline(const Figure& spline, double t)
    {
        const int n = static_cast<int>(spline.controlPoints.size());
        const int k = spline.order;
        const int p = k - 1;
        if (n == 0)
            return {};
        if (k < 2 || static_cast<int>(spline.knots.size()) != n + k || n < k)
            return spline.controlPoints.front();
        const bool weighted = static_cast<int>(spline.weights.size()) == n;

        // The knot span holding t.
        const std::vector<double>& u = spline.knots;
        t = (std::max)(u[p], (std::min)(u[n], t));
        int span = p;
        while (span < n - 1 && t >= u[span + 1])
            ++span;

        // de Boor in homogeneous coordinates.
        struct H { double x, y, w; };
        std::vector<H> d(p + 1);
        for (int j = 0; j <= p; ++j)
        {
            const int i = span - p + j;
            const double w = weighted ? spline.weights[i] : 1.0;
            d[j] = { spline.controlPoints[i].x * w, spline.controlPoints[i].y * w, w };
        }
        for (int r = 1; r <= p; ++r)
        {
            for (int j = p; j >= r; --j)
            {
                const int i = span - p + j;
                const double denominator = u[i + p - r + 1] - u[i];
                const double a = denominator > 0.0 ? (t - u[i]) / denominator : 0.0;
                d[j] = { (1.0 - a) * d[j - 1].x + a * d[j].x, (1.0 - a) * d[j - 1].y + a * d[j].y,
                         (1.0 - a) * d[j - 1].w + a * d[j].w };
            }
        }
        const H& r = d[p];
        if (std::fabs(r.w) < 1e-300)
            return spline.controlPoints.front();
        return { r.x / r.w, r.y / r.w };
    }

    std::vector<Point2> Polyline(const Figure& figure)
    {
        std::vector<Point2> points;
        const auto arc = [&](const Point2& centre, double radius, double from, double sweep) {
            const int steps = (std::max)(2, static_cast<int>(std::ceil(std::fabs(sweep) / (kPi / 36.0))));
            for (int i = 0; i <= steps; ++i)
            {
                const double a = from + sweep * i / steps;
                points.push_back({ centre.x + radius * std::cos(a), centre.y + radius * std::sin(a) });
            }
        };

        switch (figure.kind)
        {
        case FigureKind::Line:
            points = { figure.start, figure.end };
            break;
        case FigureKind::Arc:
        {
            const double from = std::atan2(figure.start.y - figure.centre.y, figure.start.x - figure.centre.x);
            const double ccw = AnticlockwiseSweep(figure.centre, figure.start, figure.end);
            arc(figure.centre, figure.radius, from, figure.anticlockwise ? ccw : ccw - kTwoPi);
            break;
        }
        case FigureKind::Circle:
            arc(figure.centre, figure.radius, 0.0, kTwoPi);
            break;
        case FigureKind::Point:
            break;
        case FigureKind::Spline:
        {
            const int n = static_cast<int>(figure.controlPoints.size());
            const int k = figure.order;
            if (k >= 2 && n >= k && static_cast<int>(figure.knots.size()) == n + k)
            {
                const double t0 = figure.knots[k - 1], t1 = figure.knots[n];
                const int steps = 16 * n;
                for (int i = 0; i <= steps; ++i)
                    points.push_back(EvaluateSpline(figure, t0 + (t1 - t0) * i / steps));
            }
            else
            {
                points = figure.controlPoints;
            }
            break;
        }
        }
        return points;
    }

    std::vector<std::vector<Point2>> PointMarker(const Point2& at, double size)
    {
        const double h = size / 2.0;
        return { { at - Point2{ h, h }, at + Point2{ h, h } }, { at - Point2{ h, -h }, at + Point2{ h, -h } } };
    }
}
