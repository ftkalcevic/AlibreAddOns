// SketchGeometry.h : 2D sketch figures and the copy's transform.
//
// SketchCore has no Alibre or MFC code. Coordinates are in a sketch's own
// (u, v) coordinates, in whatever length unit the caller uses (Alibre's model
// units).

#pragma once

#include <vector>

namespace sketchcore
{
    struct Point2
    {
        double x = 0.0;
        double y = 0.0;
    };

    Point2 operator+(const Point2& a, const Point2& b);
    Point2 operator-(const Point2& a, const Point2& b);
    Point2 operator*(const Point2& a, double s);
    double Dot(const Point2& a, const Point2& b);
    double Cross(const Point2& a, const Point2& b);
    double Length(const Point2& a);
    double Distance(const Point2& a, const Point2& b);

    enum class FigureKind
    {
        Line,       // start to end
        Arc,        // centre, radius, start, end and direction
        Circle,     // centre and radius
        Point,      // start
        Spline      // B-spline: order, control points, knots, weights
    };

    struct Figure
    {
        FigureKind kind = FigureKind::Line;
        bool construction = false;      // Alibre's reference figures

        Point2 start;
        Point2 end;
        Point2 centre;
        double radius = 0.0;
        bool anticlockwise = true;      // an arc goes anticlockwise from start to end

        int order = 0;
        std::vector<Point2> controlPoints;
        std::vector<double> knots;
        std::vector<double> weights;

        int sourceIndex = -1;           // the figure's place in the source sketch, for logs
    };

    struct Sketch
    {
        std::vector<Figure> figures;
    };

    // Makes an arc from its centre and ends; the radius is the start's distance.
    Figure MakeArc(const Point2& centre, const Point2& start, const Point2& end, bool anticlockwise);
    Figure MakeLine(const Point2& start, const Point2& end);
    Figure MakeCircle(const Point2& centre, double radius);
    Figure MakePoint(const Point2& at);

    // Which way an arc read from Alibre goes. Alibre gives the included angle (in
    // radians or degrees) and a right hand flag: the arc is anticlockwise when
    // its anticlockwise sweep from start to end is the included angle. A half
    // circle sweeps the same both ways, so the right hand flag decides it.
    bool ArcIsAnticlockwise(const Point2& centre, const Point2& start, const Point2& end, double includedAngle,
                            bool rightHand);

    // The anticlockwise sweep from start to end about centre, in (0, 2 pi].
    double AnticlockwiseSweep(const Point2& centre, const Point2& start, const Point2& end);

    // Scale about the sketch origin, then rotate about it, then move, all in the
    // target sketch's coordinates. unitFactor turns source lengths into target
    // lengths (different model units); scale is applied on top of it.
    struct Transform
    {
        double scale = 1.0;
        double angleDegrees = 0.0;
        double dx = 0.0;
        double dy = 0.0;
        double unitFactor = 1.0;

        Point2 Apply(const Point2& p) const;
        double Length(double length) const;     // a length's size after the transform
    };

    Figure TransformFigure(const Figure& figure, const Transform& transform);
    Sketch TransformSketch(const Sketch& sketch, const Transform& transform);

    // The box around a sketch's figures (arcs and circles by their full circles,
    // splines by their control points). False if it has no figures.
    bool Extents(const Sketch& sketch, Point2& lower, Point2& upper);

    // The distance under which two points are the same: a millionth of the
    // sketch's size, and never below 1e-9.
    double SketchTolerance(const Sketch& sketch);

    // A figure as a polyline, for the preview: lines as two points, arcs and
    // circles in steps of at most 5 degrees, splines evaluated (or their control
    // polygon if the knots don't fit), and points as nothing (see PointMarker).
    std::vector<Point2> Polyline(const Figure& figure);

    // A small cross for a point, size wide, as two two-point polylines.
    std::vector<std::vector<Point2>> PointMarker(const Point2& at, double size);

    // A B-spline's point at parameter t (de Boor, with weights if there are any).
    Point2 EvaluateSpline(const Figure& spline, double t);
}
