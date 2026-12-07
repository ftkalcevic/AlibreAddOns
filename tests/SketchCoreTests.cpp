// SketchCoreTests.cpp : tests for SketchCore. These run without Alibre.

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include "SketchConstraints.h"
#include "SketchCopy.h"
#include "SketchDimensions.h"
#include "SketchGeometry.h"

#include <cmath>

using namespace sketchcore;

namespace
{
    constexpr double kPi = 3.14159265358979323846;

    // Frank's 'Test Copy' part, Sketch<1>, as the sketch probe logged it (cm):
    // eight lines forming a C, dimensioned 0.5, 2, 1, 2, 1.2 and 2.
    Sketch TestCopySketch()
    {
        Sketch s;
        s.figures = {
            MakeLine({ 2.0, 0.0 }, { 0.0, 0.0 }),
            MakeLine({ 0.0, 0.0 }, { -0.0, 3.5 }),
            MakeLine({ -0.0, 3.5 }, { 2.0, 3.5 }),
            MakeLine({ 2.0, 3.5 }, { 2.0, 2.5 }),
            MakeLine({ 2.0, 2.5 }, { 1.2, 2.5 }),
            MakeLine({ 1.2, 2.5 }, { 1.2, 0.5 }),
            MakeLine({ 1.2, 0.5 }, { 2.0, 0.5 }),
            MakeLine({ 2.0, 0.5 }, { 2.0, 0.0 }),
        };
        return s;
    }

    std::vector<SourceDimension> TestCopyDimensions()
    {
        return { { kDimensionLinear, 0.5 }, { kDimensionLinear, 2.0 }, { kDimensionLinear, 1.0 },
                 { kDimensionLinear, 2.0 }, { kDimensionLinear, 1.2 }, { kDimensionLinear, 2.0 } };
    }

    int Count(const std::vector<Constraint>& constraints, ConstraintType type)
    {
        int n = 0;
        for (const Constraint& c : constraints)
            n += c.type == type ? 1 : 0;
        return n;
    }

    bool Near(const Point2& a, const Point2& b)
    {
        return Distance(a, b) < 1e-9;
    }
}

TEST_CASE("transform scales, then rotates, then moves")
{
    Transform t;
    t.scale = 2.0;
    t.angleDegrees = 90.0;
    t.dx = 1.0;
    t.dy = 0.0;
    CHECK(Near(t.Apply({ 1.0, 0.0 }), { 1.0, 2.0 }));
    CHECK(Near(t.Apply({ 0.0, 0.0 }), { 1.0, 0.0 }));
    CHECK(t.Length(3.0) == doctest::Approx(6.0));

    Transform units;
    units.unitFactor = 10.0;        // cm source into a mm target
    CHECK(Near(units.Apply({ 1.0, 0.5 }), { 10.0, 5.0 }));
    CHECK(units.Length(0.5) == doctest::Approx(5.0));
}

TEST_CASE("transformed arcs keep their direction and radius")
{
    const Figure arc = MakeArc({ 0.0, 0.0 }, { 1.0, 0.0 }, { 0.0, 1.0 }, false);
    Transform t;
    t.scale = 3.0;
    t.angleDegrees = 45.0;
    const Figure moved = TransformFigure(arc, t);
    CHECK(moved.radius == doctest::Approx(3.0));
    CHECK_FALSE(moved.anticlockwise);
    CHECK(Distance(moved.centre, moved.start) == doctest::Approx(3.0));
}

TEST_CASE("arc direction from Alibre's included angle")
{
    const Point2 c{ 0.0, 0.0 }, s{ 1.0, 0.0 }, e{ 0.0, 1.0 };
    CHECK(ArcIsAnticlockwise(c, s, e, kPi / 2.0, false));
    CHECK(ArcIsAnticlockwise(c, s, e, 90.0, false));
    CHECK_FALSE(ArcIsAnticlockwise(c, s, e, 3.0 * kPi / 2.0, true));
    CHECK_FALSE(ArcIsAnticlockwise(c, s, e, 270.0, true));
    // A half circle goes the same angle both ways: the right hand flag decides.
    CHECK(ArcIsAnticlockwise(c, s, { -1.0, 0.0 }, kPi, true));
    CHECK_FALSE(ArcIsAnticlockwise(c, s, { -1.0, 0.0 }, kPi, false));
}

TEST_CASE("horizontal and vertical mapping by rotation")
{
    CHECK(MapHV(0.0) == HVMapping::Keep);
    CHECK(MapHV(180.0) == HVMapping::Keep);
    CHECK(MapHV(-360.0) == HVMapping::Keep);
    CHECK(MapHV(90.0) == HVMapping::Swap);
    CHECK(MapHV(270.0) == HVMapping::Swap);
    CHECK(MapHV(-90.0) == HVMapping::Swap);
    CHECK(MapHV(45.0) == HVMapping::Drop);
    CHECK(MapHV(90.5) == HVMapping::Drop);
}

TEST_CASE("Test Copy constraints at 0 degrees: coincident corners, H and V lines")
{
    const Sketch s = TestCopySketch();
    const std::vector<Constraint> c = InferConstraints(s, SketchTolerance(s), HVMapping::Keep);
    CHECK(Count(c, ConstraintType::Coincident) == 8);
    CHECK(Count(c, ConstraintType::Horizontal) == 4);
    CHECK(Count(c, ConstraintType::Vertical) == 4);
    CHECK(Count(c, ConstraintType::Perpendicular) == 0);
    CHECK(Count(c, ConstraintType::Parallel) == 0);
    CHECK(Count(c, ConstraintType::Tangent) == 0);

    // The first line (2,0)-(0,0) is horizontal.
    for (const Constraint& k : c)
        if (k.type == ConstraintType::Horizontal)
        {
            CHECK(k.refs.size() == 1);
            CHECK(k.refs[0].figure == 0);
            break;
        }
}

TEST_CASE("Test Copy constraints at 90 degrees swap H and V")
{
    const Sketch s = TestCopySketch();
    const std::vector<Constraint> c = InferConstraints(s, SketchTolerance(s), MapHV(90.0));
    CHECK(Count(c, ConstraintType::Horizontal) == 4);
    CHECK(Count(c, ConstraintType::Vertical) == 4);
    for (const Constraint& k : c)
        if (k.type == ConstraintType::Vertical)
        {
            CHECK(k.refs[0].figure == 0);       // the first line was horizontal
            break;
        }
}

TEST_CASE("Test Copy constraints at 45 degrees hold directions without H or V")
{
    const Sketch s = TestCopySketch();
    const std::vector<Constraint> c = InferConstraints(s, SketchTolerance(s), MapHV(45.0));
    CHECK(Count(c, ConstraintType::Horizontal) == 0);
    CHECK(Count(c, ConstraintType::Vertical) == 0);
    CHECK(Count(c, ConstraintType::Coincident) == 8);
    // Eight lines need seven direction constraints between them, no more.
    CHECK(Count(c, ConstraintType::Perpendicular) + Count(c, ConstraintType::Parallel) == 7);
}

TEST_CASE("coincident points are chained to the first, not every pair")
{
    Sketch s;
    s.figures = { MakeLine({ 0.0, 0.0 }, { 1.0, 0.3 }), MakeLine({ 0.0, 0.0 }, { -1.0, 0.7 }),
                  MakeLine({ 0.0, 0.0 }, { 0.2, -1.0 }), MakePoint({ 0.0, 0.0 }) };
    const std::vector<Constraint> c = InferConstraints(s, SketchTolerance(s), HVMapping::Keep);
    REQUIRE(Count(c, ConstraintType::Coincident) == 3);
    for (const Constraint& k : c)
    {
        if (k.type != ConstraintType::Coincident)
            continue;
        CHECK(k.refs[0].figure == 0);
        CHECK(k.refs[0].anchor == Anchor::Start);
    }
}

TEST_CASE("concentric circles get a coincident centre")
{
    Sketch s;
    s.figures = { MakeCircle({ 1.0, 1.0 }, 0.5), MakeCircle({ 1.0, 1.0 }, 0.8) };
    const std::vector<Constraint> c = InferConstraints(s, SketchTolerance(s), HVMapping::Keep);
    REQUIRE(c.size() == 1);
    CHECK(c[0].type == ConstraintType::Coincident);
    CHECK(c[0].refs[0].anchor == Anchor::Centre);
    CHECK(c[0].refs[1].anchor == Anchor::Centre);
}

TEST_CASE("a line meeting an arc square to its radius is tangent")
{
    Sketch s;
    s.figures = { MakeLine({ -2.0, 1.0 }, { 0.0, 1.0 }), MakeArc({ 0.0, 0.0 }, { 0.0, 1.0 }, { 1.0, 0.0 }, false),
                  MakeLine({ 1.0, 0.0 }, { 1.0, -2.0 }) };
    const std::vector<Constraint> c = InferConstraints(s, SketchTolerance(s), HVMapping::Keep);
    CHECK(Count(c, ConstraintType::Tangent) == 2);
    CHECK(Count(c, ConstraintType::Coincident) == 2);
    CHECK(Count(c, ConstraintType::Horizontal) == 1);
    CHECK(Count(c, ConstraintType::Vertical) == 1);
}

TEST_CASE("Test Copy dimensions: equal lines all get one, 1.2 has no match")
{
    const Sketch s = TestCopySketch();
    const DimensionPlan plan = MatchDimensions(s, TestCopyDimensions(), SketchTolerance(s));
    REQUIRE(plan.placed.size() == 5);
    REQUIRE(plan.skipped.size() == 1);
    CHECK(plan.skipped[0].source == 4);
    CHECK(plan.skipped[0].value == doctest::Approx(1.2));
    CHECK(plan.skipped[0].reason == SkipReason::Unmatched);

    // 0.5 on the last line, 2 on the three lines of 2 in order, 1 on the fourth line.
    const int expected[] = { 7, 0, 3, 2, -1, 5 };
    for (const PlacedDimension& p : plan.placed)
    {
        CHECK(p.target == DimensionTarget::LineLength);
        CHECK(p.first.figure == expected[p.source]);
    }
}

TEST_CASE("one dimension for two equal parallel lines is placed on the first, guessed")
{
    Sketch s;
    s.figures = { MakeLine({ 0.0, 0.0 }, { 1.0, 0.0 }), MakeLine({ 1.0, 2.0 }, { 0.0, 2.0 }) };
    const DimensionPlan plan = MatchDimensions(s, { { kDimensionLinear, 1.0 } }, SketchTolerance(s));
    REQUIRE(plan.placed.size() == 1);
    CHECK(plan.placed[0].first.figure == 0);
    CHECK(plan.placed[0].guessedAmong == 2);
    CHECK(plan.skipped.empty());
}

TEST_CASE("one dimension for two equal lines that aren't parallel is ambiguous")
{
    Sketch s;
    s.figures = { MakeLine({ 0.0, 0.0 }, { 1.0, 0.0 }), MakeLine({ 3.0, 0.0 }, { 3.5, std::sqrt(0.75) }) };
    const DimensionPlan plan = MatchDimensions(s, { { kDimensionLinear, 1.0 } }, SketchTolerance(s));
    CHECK(plan.placed.empty());
    REQUIRE(plan.skipped.size() == 1);
    CHECK(plan.skipped[0].reason == SkipReason::Ambiguous);
    CHECK(plan.skipped[0].candidates == 2);
}

TEST_CASE("Test Copy Sketch<2>: the rectangle's sides and the circle's diameter are placed")
{
    // A 0.5 diameter circle and a 2 x 0.4 rectangle, as the probe logged them (cm).
    Sketch s;
    s.figures = { MakeCircle({ 0.0, 0.0 }, 0.25), MakeLine({ -1.0, 1.2 }, { -1.0, 0.8 }),
                  MakeLine({ -1.0, 0.8 }, { 1.0, 0.8 }), MakeLine({ 1.0, 0.8 }, { 1.0, 1.2 }),
                  MakeLine({ 1.0, 1.2 }, { -1.0, 1.2 }) };
    const DimensionPlan plan = MatchDimensions(
        s,
        { { kDimensionSmart, 0.5 }, { kDimensionLinear, 2.0 }, { kDimensionLinear, 0.4 }, { kDimensionLinear, 0.8 },
          { kDimensionLinear, 0.2 }, { kDimensionLinear, 0.8 } },
        SketchTolerance(s));
    REQUIRE(plan.placed.size() == 3);
    CHECK(plan.placed[0].target == DimensionTarget::Diameter);
    CHECK(plan.placed[0].guessedAmong == 0);
    CHECK(plan.placed[1].first.figure == 2);
    CHECK(plan.placed[1].guessedAmong == 2);
    CHECK(plan.placed[2].first.figure == 1);
    CHECK(plan.placed[2].guessedAmong == 2);
    CHECK(plan.skipped.size() == 3);
}

TEST_CASE("a linear dimension with no line falls back to two points")
{
    Sketch s;
    s.figures = { MakePoint({ 0.0, 0.0 }), MakeCircle({ 3.0, 4.0 }, 1.0) };
    const DimensionPlan plan = MatchDimensions(s, { { kDimensionLinear, 5.0 } }, SketchTolerance(s));
    REQUIRE(plan.placed.size() == 1);
    CHECK(plan.placed[0].target == DimensionTarget::PointDistance);
    CHECK(plan.placed[0].first.figure == 0);
    CHECK(plan.placed[0].second.figure == 1);
    CHECK(plan.placed[0].second.anchor == Anchor::Centre);
}

TEST_CASE("diameters, radii and unsupported types")
{
    Sketch s;
    s.figures = { MakeCircle({ 0.0, 0.0 }, 0.25), MakeArc({ 5.0, 0.0 }, { 6.0, 0.0 }, { 5.0, 1.0 }, true) };
    const DimensionPlan plan = MatchDimensions(
        s, { { kDimensionSmart, 0.5 }, { kDimensionRadial, 1.0 }, { kDimensionCircular, 90.0 } }, SketchTolerance(s));
    REQUIRE(plan.placed.size() == 2);
    CHECK(plan.placed[0].target == DimensionTarget::Diameter);
    CHECK(plan.placed[0].first.figure == 0);
    CHECK(plan.placed[1].target == DimensionTarget::Radius);
    CHECK(plan.placed[1].first.figure == 1);
    REQUIRE(plan.skipped.size() == 1);
    CHECK(plan.skipped[0].reason == SkipReason::Unsupported);
}

TEST_CASE("the copy plan leaves out construction figures when asked")
{
    Sketch s = TestCopySketch();
    Figure axis = MakeLine({ 0.0, -1.0 }, { 0.0, 5.0 });
    axis.construction = true;
    s.figures.push_back(axis);

    CopyOptions options;
    options.construction = false;
    options.transform.dx = 10.0;
    const CopyPlan plan = PlanCopy(s, TestCopyDimensions(), options);
    CHECK(plan.constructionLeftOut == 1);
    CHECK(plan.sketch.figures.size() == 8);
    CHECK(Near(plan.sketch.figures[0].start, { 12.0, 0.0 }));
    CHECK(plan.dimensions.placed.size() == 5);

    options.construction = true;
    const CopyPlan all = PlanCopy(s, TestCopyDimensions(), options);
    CHECK(all.sketch.figures.size() == 9);
    CHECK(CountFigures(all.sketch, FigureKind::Line, true) == 1);
}

TEST_CASE("splines are evaluated with de Boor")
{
    Figure line;
    line.kind = FigureKind::Spline;
    line.order = 2;
    line.controlPoints = { { 0.0, 0.0 }, { 2.0, 0.0 } };
    line.knots = { 0.0, 0.0, 1.0, 1.0 };
    CHECK(Near(EvaluateSpline(line, 0.5), { 1.0, 0.0 }));

    Figure bezier;
    bezier.kind = FigureKind::Spline;
    bezier.order = 3;
    bezier.controlPoints = { { 0.0, 0.0 }, { 1.0, 2.0 }, { 2.0, 0.0 } };
    bezier.knots = { 0.0, 0.0, 0.0, 1.0, 1.0, 1.0 };
    CHECK(Near(EvaluateSpline(bezier, 0.5), { 1.0, 1.0 }));
    CHECK(Near(EvaluateSpline(bezier, 1.0), { 2.0, 0.0 }));

    const std::vector<Point2> points = Polyline(bezier);
    CHECK(Near(points.front(), { 0.0, 0.0 }));
    CHECK(Near(points.back(), { 2.0, 0.0 }));
}

TEST_CASE("arcs are drawn the way they go")
{
    const Figure ccw = MakeArc({ 0.0, 0.0 }, { 1.0, 0.0 }, { 0.0, 1.0 }, true);
    const Figure cw = MakeArc({ 0.0, 0.0 }, { 1.0, 0.0 }, { 0.0, 1.0 }, false);
    const std::vector<Point2> a = Polyline(ccw);
    const std::vector<Point2> b = Polyline(cw);
    CHECK(Near(a.back(), { 0.0, 1.0 }));
    CHECK(Near(b.back(), { 0.0, 1.0 }));
    CHECK(a[a.size() / 2].x > 0.0);     // through the first quadrant
    CHECK(b[b.size() / 2].x < 0.0);     // the long way round
}
