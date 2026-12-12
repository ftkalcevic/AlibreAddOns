// SketchAccess.cpp : reads sketches from Alibre into SketchCore's terms, and writes a copy.

#include "stdafx.h"
#include "UtilitiesForAlibre.h"
#include "SketchAccess.h"
#include "Log.h"

#include <cmath>
#include <vector>

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

using sketchcore::Anchor;
using sketchcore::ConstraintType;
using sketchcore::DimensionTarget;
using sketchcore::Figure;
using sketchcore::FigureKind;
using sketchcore::FigureRef;
using sketchcore::Point2;

namespace
{
    unsigned Hr(const _com_error& error)
    {
        return static_cast<unsigned>(error.Error());
    }

    std::wstring Text(const _bstr_t& text)
    {
        const wchar_t* p = static_cast<const wchar_t*>(text);
        return p != nullptr ? p : L"";
    }

    // Model and display units of a design session.
    void ReadUnits(IADDesignSession* pDesign, SketchEntry& entry)
    {
        entry.modelMm = 10.0;
        entry.displayMm = 1.0;
        entry.displayUnit = L"mm";
        try
        {
            IADDesignPropertiesPtr properties = pDesign->GetDesignProperties();
            entry.modelMm = MillimetresPerUnit(properties->GetModelUnits());
            entry.displayMm = MillimetresPerUnit(properties->GetLengthDisplayUnits(), &entry.displayUnit);
        }
        catch (const _com_error& error)
        {
            Log(L"[copy sketch] units of '%s' couldn't be read, hr=0x%08X; assuming cm model units, mm display",
                entry.owner.c_str(), Hr(error));
        }
    }

    void AddSketches(IADDesignSession* pDesign, IADOccurrence* pOccurrence, const std::wstring& owner,
                     std::vector<SketchEntry>& result)
    {
        IADSketchesPtr sketches = pDesign != nullptr ? pDesign->GetSketches() : nullptr;
        const long count = sketches != nullptr ? sketches->GetCount() : 0;
        SketchEntry common;
        common.design = pDesign;
        common.occurrence = pOccurrence;
        common.owner = owner;
        if (count > 0)
            ReadUnits(pDesign, common);
        for (long i = 0; i < count; ++i)
        {
            try
            {
                IADSketchPtr sketch = sketches->GetItem(_variant_t(i));
                if (sketch == nullptr)
                    continue;
                SketchEntry entry = common;
                entry.sketch = sketch;
                entry.name = Text(sketch->GetName());
                entry.label = entry.name + L"  (" + owner + L")";
                result.push_back(entry);
            }
            catch (const _com_error& error)
            {
                Log(L"[copy sketch] sketch %ld of '%s' couldn't be read, hr=0x%08X", i, owner.c_str(), Hr(error));
            }
        }
    }

    // Every part's and subassembly's sketches below an occurrence, each file once.
    void AddOccurrences(IADOccurrence* pOccurrence, std::vector<std::wstring>& seen, std::vector<SketchEntry>& result)
    {
        IADOccurrencesPtr children = pOccurrence->GetOccurrences();
        const long count = children != nullptr ? children->GetCount() : 0;
        for (long i = 0; i < count; ++i)
        {
            try
            {
                IADOccurrencePtr child = children->GetItem(_variant_t(i));
                if (child == nullptr)
                    continue;
                IADDesignSessionPtr design = child->GetDesignSession();
                IADSessionPtr session(design);
                const std::wstring name = session != nullptr ? Text(session->GetName()) : L"";
                if (std::find(seen.begin(), seen.end(), name) == seen.end())
                {
                    seen.push_back(name);
                    AddSketches(design, child, name, result);
                }
                AddOccurrences(child, seen, result);
            }
            catch (const _com_error& error)
            {
                Log(L"[copy sketch] occurrence %ld couldn't be read, hr=0x%08X", i, Hr(error));
            }
        }
    }

    void AddPlanes(IADDesignSession* pDesign, IADOccurrence* pOccurrence, const std::wstring& owner,
                   std::vector<PlaneEntry>& result)
    {
        IADDesignPlanesPtr planes = pDesign != nullptr ? pDesign->GetDesignPlanes() : nullptr;
        const long count = planes != nullptr ? planes->GetCount() : 0;
        for (long i = 0; i < count; ++i)
        {
            try
            {
                IADDesignPlanePtr plane = planes->GetItem(_variant_t(i));
                if (plane == nullptr)
                    continue;
                PlaneEntry entry;
                entry.item.face = plane;
                entry.item.occurrence = pOccurrence;
                entry.item.faceName = Text(plane->GetName());
                entry.item.planar = true;
                entry.item.designPlane = true;
                entry.owner = owner;
                entry.label = L"New sketch on " + entry.item.faceName + L"  (" + owner + L")";
                result.push_back(entry);
            }
            catch (const _com_error& error)
            {
                Log(L"[copy sketch] design plane %ld of '%s' couldn't be read, hr=0x%08X", i, owner.c_str(), Hr(error));
            }
        }
    }

    void AddOccurrencePlanes(IADOccurrence* pOccurrence, std::vector<std::wstring>& seen, std::vector<PlaneEntry>& result)
    {
        IADOccurrencesPtr children = pOccurrence->GetOccurrences();
        const long count = children != nullptr ? children->GetCount() : 0;
        for (long i = 0; i < count; ++i)
        {
            try
            {
                IADOccurrencePtr child = children->GetItem(_variant_t(i));
                if (child == nullptr)
                    continue;
                IADDesignSessionPtr design = child->GetDesignSession();
                IADSessionPtr session(design);
                const std::wstring name = session != nullptr ? Text(session->GetName()) : L"";
                if (std::find(seen.begin(), seen.end(), name) == seen.end())
                {
                    seen.push_back(name);
                    AddPlanes(design, child, name, result);
                }
                AddOccurrencePlanes(child, seen, result);
            }
            catch (const _com_error& error)
            {
                Log(L"[copy sketch] occurrence %ld's planes couldn't be read, hr=0x%08X", i, Hr(error));
            }
        }
    }

    // A SAFEARRAY of numbers as doubles.
    std::vector<double> Doubles(SAFEARRAY* pArray)
    {
        std::vector<double> values;
        if (pArray == nullptr || SafeArrayGetDim(pArray) != 1)
            return values;
        LONG lower = 0, upper = -1;
        SafeArrayGetLBound(pArray, 1, &lower);
        SafeArrayGetUBound(pArray, 1, &upper);
        VARTYPE type = VT_EMPTY;
        SafeArrayGetVartype(pArray, &type);
        for (LONG i = lower; i <= upper; ++i)
        {
            if (type == VT_R8)
            {
                double value = 0.0;
                SafeArrayGetElement(pArray, &i, &value);
                values.push_back(value);
            }
            else if (type == VT_R4)
            {
                float value = 0.0f;
                SafeArrayGetElement(pArray, &i, &value);
                values.push_back(value);
            }
            else if (type == VT_VARIANT)
            {
                _variant_t value;
                SafeArrayGetElement(pArray, &i, &value);
                try
                {
                    values.push_back(static_cast<double>(value));
                }
                catch (const _com_error&)
                {
                    values.push_back(0.0);
                }
            }
        }
        return values;
    }

    SAFEARRAY* MakeDoubles(const std::vector<double>& values)
    {
        SAFEARRAY* pArray = SafeArrayCreateVector(VT_R8, 0, static_cast<ULONG>(values.size()));
        if (pArray == nullptr)
            return nullptr;
        void* pData = nullptr;
        if (SUCCEEDED(SafeArrayAccessData(pArray, &pData)))
        {
            if (!values.empty())
                memcpy(pData, values.data(), values.size() * sizeof(double));
            SafeArrayUnaccessData(pArray);
        }
        return pArray;
    }

    // A B-spline's definition and data. Alibre wants the arrays allocated to size.
    bool ReadSpline(IADSketchBspline* pSpline, Figure& figure)
    {
        long order = 0, count = 0, knotCount = 0;
        VARIANT_BOOL rational = VARIANT_FALSE, closed = VARIANT_FALSE, periodic = VARIANT_FALSE;
        pSpline->GetDefinition(&order, &count, &knotCount, &rational, &closed, &periodic);
        if (order < 2 || count < 2 || knotCount < 2)
            return false;

        SAFEARRAY* pControl = MakeDoubles(std::vector<double>(2 * static_cast<size_t>(count), 0.0));
        SAFEARRAY* pKnots = MakeDoubles(std::vector<double>(static_cast<size_t>(knotCount), 0.0));
        SAFEARRAY* pWeights = MakeDoubles(std::vector<double>(static_cast<size_t>(count), 0.0));
        bool ok = false;
        try
        {
            pSpline->GetBsplineData(&pControl, &pKnots, &pWeights);
            const std::vector<double> control = Doubles(pControl);
            figure.kind = FigureKind::Spline;
            figure.order = order;
            figure.knots = Doubles(pKnots);
            figure.weights = rational != VARIANT_FALSE ? Doubles(pWeights) : std::vector<double>();
            figure.controlPoints.clear();
            for (size_t i = 0; i + 1 < control.size() && figure.controlPoints.size() < static_cast<size_t>(count); i += 2)
                figure.controlPoints.push_back({ control[i], control[i + 1] });
            ok = figure.controlPoints.size() == static_cast<size_t>(count);
            Log(L"[copy sketch]   spline: order %ld, %ld control points (%zu read), %ld knots (%zu read), rational %d, "
                L"closed %d, periodic %d",
                order, count, figure.controlPoints.size(), knotCount, figure.knots.size(), rational != VARIANT_FALSE,
                closed != VARIANT_FALSE, periodic != VARIANT_FALSE);
        }
        catch (const _com_error& error)
        {
            Log(L"[copy sketch]   spline data couldn't be read, hr=0x%08X", Hr(error));
        }
        for (SAFEARRAY* pArray : { pControl, pKnots, pWeights })
            if (pArray != nullptr)
                SafeArrayDestroy(pArray);
        return ok;
    }

    Point2 At(IADSketchPoint* pPoint)
    {
        return { pPoint->GetX(), pPoint->GetY() };
    }

    ADSketchConstraintType AlibreType(ConstraintType type)
    {
        switch (type)
        {
        case ConstraintType::Coincident:    return ADSketchConstraintType_AD_CONSTRAINT_COINCIDENT;
        case ConstraintType::Horizontal:    return ADSketchConstraintType_AD_CONSTRAINT_HORIZONTAL;
        case ConstraintType::Vertical:      return ADSketchConstraintType_AD_CONSTRAINT_VERTICAL;
        case ConstraintType::Parallel:      return ADSketchConstraintType_AD_CONSTRAINT_PARALLEL;
        case ConstraintType::Perpendicular: return ADSketchConstraintType_AD_CONSTRAINT_PERPENDICULAR;
        case ConstraintType::Tangent:       return ADSketchConstraintType_AD_CONSTRAINT_TANGENT;
        }
        return ADSketchConstraintType_AD_CONSTRAINT_UNKNOWN;
    }

    // A figure added to the target, and its points as Alibre made them.
    struct Added
    {
        IADSketchFigurePtr figure;
        IADSketchPointPtr start;
        IADSketchPointPtr end;
        IADSketchPointPtr centre;
    };

    // Puts a figure's two end points the way the plan has them: whichever is
    // nearer the planned start is the start.
    void MatchEnds(Added& added, const Figure& planned)
    {
        if (added.start == nullptr || added.end == nullptr)
            return;
        const Point2 s = At(added.start);
        if (sketchcore::Distance(s, planned.start) > sketchcore::Distance(s, planned.end))
            std::swap(added.start, added.end);
    }

    // Adds an arc going the way the plan says. Alibre's direction for
    // AddCircularArcByCenterStartEnd isn't documented, so the arc is read back,
    // and made again the other way round if it went the wrong way.
    IADSketchCircularArcPtr AddArc(IADSketchFigures* pFigures, const Figure& f)
    {
        // Anticlockwise from p to q is the arc wanted.
        const Point2 p = f.anticlockwise ? f.start : f.end;
        const Point2 q = f.anticlockwise ? f.end : f.start;
        const auto add = [&](const Point2& a, const Point2& b) {
            return pFigures->AddCircularArcByCenterStartEnd(f.centre.x, f.centre.y, a.x, a.y, b.x, b.y);
        };
        const auto right = [&](IADSketchCircularArc* pArc, bool log) {
            const Point2 c = At(pArc->GetCenter()), s = At(pArc->GetStart()), e = At(pArc->GetEnd());
            const bool anticlockwise = sketchcore::ArcIsAnticlockwise(c, s, e, pArc->GetIncludedAngle(),
                                                                      pArc->GetIsRightHandRule() != VARIANT_FALSE);
            const Point2 from = anticlockwise ? s : e;
            if (log)
                Log(L"[copy sketch]   arc added from (%.4f, %.4f) to (%.4f, %.4f): reads back start (%.4f, %.4f), "
                    L"end (%.4f, %.4f), included angle %.6f, right hand %d, so %s",
                    p.x, p.y, q.x, q.y, s.x, s.y, e.x, e.y, pArc->GetIncludedAngle(),
                    pArc->GetIsRightHandRule() != VARIANT_FALSE, anticlockwise ? L"anticlockwise" : L"clockwise");
            return sketchcore::Distance(from, p) <= sketchcore::Distance(from, q);
        };

        static bool logged = false;
        IADSketchCircularArcPtr arc = add(p, q);
        if (arc == nullptr)
            return nullptr;
        if (right(arc, !logged))
        {
            logged = true;
            return arc;
        }
        Log(L"[copy sketch]   the arc went the wrong way; adding it the other way round");
        logged = false;
        IADSketchFigurePtr(arc)->Delete();
        arc = add(q, p);
        if (arc != nullptr && !right(arc, true))
            Log(L"[copy sketch]   the arc still goes the wrong way");
        return arc;
    }

    // A figure for the target, or null if it couldn't be added.
    Added AddFigure(IADSketchFigures* pFigures, const Figure& f)
    {
        Added added;
        switch (f.kind)
        {
        case FigureKind::Line:
        {
            IADSketchLinePtr line = pFigures->AddLine(f.start.x, f.start.y, f.end.x, f.end.y);
            if (line == nullptr)
                break;
            added.figure = line;
            added.start = line->GetStart();
            added.end = line->GetEnd();
            MatchEnds(added, f);
            break;
        }
        case FigureKind::Arc:
        {
            IADSketchCircularArcPtr arc = AddArc(pFigures, f);
            if (arc == nullptr)
                break;
            added.figure = arc;
            added.start = arc->GetStart();
            added.end = arc->GetEnd();
            added.centre = arc->GetCenter();
            MatchEnds(added, f);
            break;
        }
        case FigureKind::Circle:
        {
            IADSketchCirclePtr circle = pFigures->AddCircle(f.centre.x, f.centre.y, _variant_t(f.radius));
            if (circle == nullptr)
                break;
            added.figure = circle;
            added.centre = circle->GetCenter();
            break;
        }
        case FigureKind::Point:
        {
            IADSketchPointPtr point = pFigures->AddSketchPoint(f.start.x, f.start.y);
            if (point == nullptr)
                break;
            added.figure = point;
            added.start = point;
            break;
        }
        case FigureKind::Spline:
        {
            std::vector<double> control;
            for (const Point2& p : f.controlPoints)
            {
                control.push_back(p.x);
                control.push_back(p.y);
            }
            const std::vector<double> weights =
                f.weights.size() == f.controlPoints.size() ? f.weights : std::vector<double>(f.controlPoints.size(), 1.0);
            SAFEARRAY* pControl = MakeDoubles(control);
            SAFEARRAY* pKnots = MakeDoubles(f.knots);
            SAFEARRAY* pWeights = MakeDoubles(weights);
            try
            {
                IADSketchBsplinePtr spline = pFigures->AddBspline(f.order, static_cast<long>(f.controlPoints.size()),
                                                                  &pControl, &pKnots, &pWeights);
                added.figure = spline;
            }
            catch (...)
            {
                for (SAFEARRAY* pArray : { pControl, pKnots, pWeights })
                    if (pArray != nullptr)
                        SafeArrayDestroy(pArray);
                throw;
            }
            for (SAFEARRAY* pArray : { pControl, pKnots, pWeights })
                if (pArray != nullptr)
                    SafeArrayDestroy(pArray);
            break;
        }
        }
        if (added.figure != nullptr && f.construction)
            added.figure->PutIsReference(VARIANT_TRUE);
        return added;
    }

    IDispatchPtr Resolve(const std::vector<Added>& added, const FigureRef& ref)
    {
        if (ref.figure < 0 || ref.figure >= static_cast<int>(added.size()))
            return nullptr;
        const Added& a = added[ref.figure];
        switch (ref.anchor)
        {
        case Anchor::Whole:  return a.figure;
        case Anchor::Start:  return a.start;
        case Anchor::End:    return a.end;
        case Anchor::Centre: return a.centre;
        }
        return nullptr;
    }

    const wchar_t* KindName(FigureKind kind)
    {
        switch (kind)
        {
        case FigureKind::Line:   return L"line";
        case FigureKind::Arc:    return L"arc";
        case FigureKind::Circle: return L"circle";
        case FigureKind::Point:  return L"point";
        case FigureKind::Spline: return L"spline";
        }
        return L"figure";
    }
}

double MillimetresPerUnit(ADUnits units, std::wstring* name)
{
    double mm = 10.0;
    std::wstring text = L"cm";
    switch (units)
    {
    case ADUnits_AD_MILLIMETERS: mm = 1.0;    text = L"mm"; break;
    case ADUnits_AD_CENTIMETERS: mm = 10.0;   text = L"cm"; break;
    case ADUnits_AD_METERS:      mm = 1000.0; text = L"m";  break;
    case ADUnits_AD_INCHES:
    case ADUnits_AD_FEET_INCHES: mm = 25.4;   text = L"in"; break;
    case ADUnits_AD_FEET:        mm = 304.8;  text = L"ft"; break;
    default:                     break;
    }
    if (name != nullptr)
        *name = text;
    return mm;
}

bool ReadPick(IADSession* pSession, PickedItem& picked)
{
    picked = PickedItem();
    try
    {
        IADPointPtr clicked;
        IObjectCollectorPtr selected = pSession->SelectedObjectsEx(&clicked);
        const long count = selected != nullptr ? selected->GetCount() : 0;
        if (count == 0)
        {
            Log(L"[copy sketch] pick: nothing selected");
            return false;
        }

        // The newest pick is last.
        IDispatchPtr item = selected->GetItem(_variant_t(count - 1));
        IADTargetProxyPtr proxy(item);
        IDispatchPtr target = proxy != nullptr ? proxy->GetTarget() : item;
        picked.occurrence = proxy != nullptr ? proxy->GetOccurrence() : nullptr;
        std::wstring kinds;
        if (proxy != nullptr)
            kinds += L" proxy";
        if (picked.occurrence != nullptr)
            kinds += L" (occurrence '" + Text(picked.occurrence->GetName()) + L"')";

        IADSketchPtr sketch(target);
        if (sketch != nullptr)
            kinds += L" sketch";
        if (IADSketchFigurePtr figure = IADSketchFigurePtr(target))
        {
            kinds += L" sketch figure";
            if (sketch == nullptr)
                sketch = figure->GetSketch();
        }
        if (IADFacePtr face = IADFacePtr(target))
        {
            kinds += L" face";
            picked.face = face;
            try
            {
                picked.planar = face->GetGeometry()->GetSurfaceType() == ADGeometryType_AD_PLANE;
            }
            catch (const _com_error& error)
            {
                Log(L"[copy sketch] pick: the face's surface couldn't be read, hr=0x%08X", Hr(error));
            }
            picked.faceName = proxy != nullptr ? Text(proxy->GetDisplayName()) : L"";
            if (picked.faceName.empty())
                picked.faceName = L"the picked face";
        }
        if (IADEdgePtr(target) != nullptr)
            kinds += L" edge";
        if (IADDesignPlanePtr plane = IADDesignPlanePtr(target))
        {
            kinds += L" design plane";
            picked.face = plane;
            picked.planar = true;
            picked.designPlane = true;
            try
            {
                picked.faceName = Text(plane->GetName());
            }
            catch (const _com_error& error)
            {
                Log(L"[copy sketch] pick: the plane's name couldn't be read, hr=0x%08X", Hr(error));
            }
            if (picked.faceName.empty())
                picked.faceName = L"the picked plane";
            kinds += L" '" + picked.faceName + L"'";
        }

        if (sketch != nullptr)
        {
            picked.sketch = sketch;
            picked.sketchName = Text(sketch->GetName());
            IADSessionPtr owner = picked.occurrence != nullptr ? IADSessionPtr(picked.occurrence->GetDesignSession())
                                                               : IADSessionPtr(sketch->GetSession());
            picked.sketchOwner = owner != nullptr ? Text(owner->GetName()) : L"";
            kinds += L": '" + picked.sketchName + L"' in '" + picked.sketchOwner + L"'";
        }
        if (picked.face != nullptr && !picked.designPlane)
            kinds += picked.planar ? L": planar" : L": not planar";
        Log(L"[copy sketch] pick: %ld selected, the last is%s", count, kinds.empty() ? L" nothing known" : kinds.c_str());
        return picked.sketch != nullptr || picked.face != nullptr;
    }
    catch (const _com_error& error)
    {
        Log(L"[copy sketch] pick: the selection couldn't be read, hr=0x%08X", Hr(error));
        picked = PickedItem();
        return false;
    }
}

bool CreateSketchOnFace(IADSession* pSession, const PickedItem& picked, const std::wstring& name, SketchEntry& entry,
                        std::wstring& problem)
{
    entry = SketchEntry();
    try
    {
        IADDesignSessionPtr design = picked.occurrence != nullptr ? picked.occurrence->GetDesignSession()
                                                                  : IADDesignSessionPtr(pSession);
        IADSessionPtr session(design);
        entry.owner = session != nullptr ? Text(session->GetName()) : L"";
        IADSketchPtr sketch = design->GetSketches()->AddSketch(nullptr, picked.face, _bstr_t(name.c_str()));
        if (sketch == nullptr)
        {
            Log(L"[copy sketch] AddSketch on %s returned nothing", picked.faceName.c_str());
            problem = picked.designPlane ? L"Alibre didn't make a sketch on that plane."
                                         : L"Alibre didn't make a sketch on that face.";
            return false;
        }
        entry.sketch = sketch;
        entry.design = design;
        entry.occurrence = picked.occurrence;
        entry.name = Text(sketch->GetName());
        entry.label = L"New sketch " + entry.name + L" on " + picked.faceName + L"  (" + entry.owner + L")";
        ReadUnits(design, entry);
        Log(L"[copy sketch] made '%s' on %s in '%s'", entry.name.c_str(), picked.faceName.c_str(), entry.owner.c_str());
        return true;
    }
    catch (const _com_error& error)
    {
        Log(L"[copy sketch] AddSketch on %s failed, hr=0x%08X", picked.faceName.c_str(), Hr(error));
        problem = picked.designPlane ? L"Alibre refused to make a sketch on that plane."
                                     : L"Alibre refused to make a sketch on that face.";
        return false;
    }
}

std::vector<PlaneEntry> ListPlanes(IADSession* pSession)
{
    std::vector<PlaneEntry> result;
    if (pSession == nullptr)
        return result;
    try
    {
        const std::wstring name = Text(pSession->GetName());
        AddPlanes(IADDesignSessionPtr(pSession), nullptr, name, result);
        if (IADAssemblySessionPtr assembly = IADAssemblySessionPtr(pSession))
        {
            std::vector<std::wstring> seen{ name };
            AddOccurrencePlanes(assembly->GetRootOccurrence(), seen, result);
        }
    }
    catch (const _com_error& error)
    {
        Log(L"[copy sketch] the design planes couldn't be listed, hr=0x%08X", Hr(error));
    }
    std::wstring names;
    for (const PlaneEntry& plane : result)
        names += L" '" + plane.item.faceName + L"'";
    Log(L"[copy sketch] %zu design planes:%s", result.size(), names.c_str());
    return result;
}

std::vector<SketchEntry> ListSketches(IADSession* pSession)
{
    std::vector<SketchEntry> result;
    if (pSession == nullptr)
        return result;
    try
    {
        const std::wstring name = Text(pSession->GetName());
        AddSketches(IADDesignSessionPtr(pSession), nullptr, name, result);
        if (IADAssemblySessionPtr assembly = IADAssemblySessionPtr(pSession))
        {
            std::vector<std::wstring> seen{ name };
            AddOccurrences(assembly->GetRootOccurrence(), seen, result);
        }
    }
    catch (const _com_error& error)
    {
        Log(L"[copy sketch] the sketches couldn't be listed, hr=0x%08X", Hr(error));
    }
    Log(L"[copy sketch] %zu sketches", result.size());
    return result;
}

bool ReadSourceSketch(const SketchEntry& entry, SourceSketch& source, std::wstring& problem)
{
    source = SourceSketch();
    IADSketchFiguresPtr figures;
    try
    {
        figures = entry.sketch->GetFigures();
    }
    catch (const _com_error& error)
    {
        Log(L"[copy sketch] figures of '%s' couldn't be read, hr=0x%08X", entry.label.c_str(), Hr(error));
        problem = L"The sketch's figures can't be read.";
        return false;
    }

    const long count = figures != nullptr ? figures->GetCount() : 0;
    for (long i = 0; i < count; ++i)
    {
        try
        {
            IADSketchFigurePtr figure = figures->GetItem(_variant_t(i));
            if (figure == nullptr)
                continue;

            // Alibre's hidden reference figures (design axes and the origin brought
            // into the sketch) fail every call, GetID first.
            try
            {
                figure->GetID();
            }
            catch (const _com_error&)
            {
                ++source.hiddenReferences;
                continue;
            }

            Figure f;
            f.construction = figure->GetIsReference() != VARIANT_FALSE;
            f.sourceIndex = i;
            const ADGeometryType type = figure->GetFigureType();
            bool ok = true;
            switch (type)
            {
            case ADGeometryType_AD_LINE:
            {
                IADSketchLinePtr line(figure);
                f.kind = FigureKind::Line;
                f.start = At(line->GetStart());
                f.end = At(line->GetEnd());
                break;
            }
            case ADGeometryType_AD_CIRCULAR_ARC:
            {
                IADSketchCircularArcPtr arc(figure);
                const Point2 c = At(arc->GetCenter()), s = At(arc->GetStart()), e = At(arc->GetEnd());
                const bool anticlockwise = sketchcore::ArcIsAnticlockwise(
                    c, s, e, arc->GetIncludedAngle(), arc->GetIsRightHandRule() != VARIANT_FALSE);
                const bool construction = f.construction;
                f = sketchcore::MakeArc(c, s, e, anticlockwise);
                f.radius = arc->GetRadius();
                f.construction = construction;
                f.sourceIndex = i;
                break;
            }
            case ADGeometryType_AD_CIRCLE:
            {
                IADSketchCirclePtr circle(figure);
                f.kind = FigureKind::Circle;
                f.centre = At(circle->GetCenter());
                f.radius = circle->GetRadius();
                break;
            }
            case ADGeometryType_AD_POINT:
            {
                IADSketchPointPtr point(figure);
                f.kind = FigureKind::Point;
                f.start = At(point);
                break;
            }
            case ADGeometryType_AD_BSPLINE:
            {
                IADSketchBsplinePtr spline(figure);
                ok = spline != nullptr && ReadSpline(spline, f);
                if (!ok)
                    ++source.unreadableFigures;
                break;
            }
            case ADGeometryType_AD_ELLIPSE:
            case ADGeometryType_AD_ELLIPTICAL_ARC:
                ++source.ellipses;
                ok = false;
                break;
            default:
                Log(L"[copy sketch]   figure %ld is type %d, not copied", i, static_cast<int>(type));
                ++source.otherFigures;
                ok = false;
                break;
            }
            if (ok)
                source.sketch.figures.push_back(f);
        }
        catch (const _com_error& error)
        {
            Log(L"[copy sketch]   figure %ld couldn't be read, hr=0x%08X", i, Hr(error));
            ++source.unreadableFigures;
        }
    }

    try
    {
        IADDimensionsPtr dimensions = entry.sketch->GetDimensions();
        const long dimensionCount = dimensions != nullptr ? dimensions->GetCount() : 0;
        for (long i = 0; i < dimensionCount; ++i)
        {
            try
            {
                IADDimensionPtr dimension = dimensions->GetItem(i);
                sketchcore::SourceDimension d;
                d.type = static_cast<int>(dimension->GetDimensionType());
                d.value = dimension->GetParameter()->GetValue();
                source.dimensions.push_back(d);
            }
            catch (const _com_error& error)
            {
                Log(L"[copy sketch]   dimension %ld couldn't be read, hr=0x%08X", i, Hr(error));
                ++source.unreadableDimensions;
            }
        }
    }
    catch (const _com_error& error)
    {
        Log(L"[copy sketch]   dimensions couldn't be read, hr=0x%08X", Hr(error));
    }

    Log(L"[copy sketch] read '%s': %zu figures, %zu dimensions; left out %d hidden references, %d ellipses, "
        L"%d other, %d unreadable figures, %d unreadable dimensions",
        entry.label.c_str(), source.sketch.figures.size(), source.dimensions.size(), source.hiddenReferences,
        source.ellipses, source.otherFigures, source.unreadableFigures, source.unreadableDimensions);
    return true;
}

CanvasFrame ReadCanvasFrame(const SketchEntry& target, IADSession* pSession)
{
    CanvasFrame frame;
    try
    {
        double points[3][3] = {};
        const double uv[3][2] = { { 0.0, 0.0 }, { 1.0, 0.0 }, { 0.0, 1.0 } };
        for (int k = 0; k < 3; ++k)
        {
            IADPointPtr world;
            target.sketch->MapFromSketchToWorld(uv[k][0], uv[k][1], &world);
            if (world == nullptr)
                return frame;
            points[k][0] = world->GetX();
            points[k][1] = world->GetY();
            points[k][2] = world->GetZ();
        }

        // A part's sketch in an assembly: into the assembly's units, then placed
        // by the occurrence (row-major, translation in row 4).
        if (target.occurrence != nullptr)
        {
            double assemblyMm = 10.0;
            try
            {
                assemblyMm = MillimetresPerUnit(IADDesignSessionPtr(pSession)->GetDesignProperties()->GetModelUnits());
            }
            catch (const _com_error&)
            {
            }
            const double ratio = target.modelMm / assemblyMm;
            SAFEARRAY* pArray = target.occurrence->GetWorldTransform()->Array();
            const std::vector<double> m = Doubles(pArray);
            if (pArray != nullptr)
                SafeArrayDestroy(pArray);
            if (m.size() < 16)
            {
                Log(L"[copy sketch] the occurrence's transform has %zu numbers, not 16", m.size());
                return frame;
            }
            for (double* p : { points[0], points[1], points[2] })
            {
                const double x = p[0] * ratio, y = p[1] * ratio, z = p[2] * ratio;
                p[0] = x * m[0] + y * m[4] + z * m[8] + m[12];
                p[1] = x * m[1] + y * m[5] + z * m[9] + m[13];
                p[2] = x * m[2] + y * m[6] + z * m[10] + m[14];
            }
        }

        for (int i = 0; i < 3; ++i)
        {
            frame.origin[i] = points[0][i];
            frame.uAxis[i] = points[1][i] - points[0][i];
            frame.vAxis[i] = points[2][i] - points[0][i];
        }
        frame.valid = true;
    }
    catch (const _com_error& error)
    {
        Log(L"[copy sketch] the target sketch's place couldn't be read, hr=0x%08X", Hr(error));
    }
    return frame;
}

CopyResult WriteCopy(const SketchEntry& target, const sketchcore::CopyPlan& plan)
{
    CopyResult result;
    Log(L"[copy sketch] writing to '%s': %zu figures, %zu constraints, %zu dimensions", target.label.c_str(),
        plan.sketch.figures.size(), plan.constraints.size(), plan.dimensions.placed.size());

    IADSketchFiguresPtr figures;
    IADSketchConstraintsPtr constraints;
    IADDimensionsPtr dimensions;
    try
    {
        target.sketch->BeginChange();
        figures = target.sketch->GetFigures();
        constraints = target.sketch->GetSketchConstraints();
        dimensions = target.sketch->GetDimensions();
    }
    catch (const _com_error& error)
    {
        Log(L"[copy sketch] BeginChange failed, hr=0x%08X", Hr(error));
        result.changeFailed = true;
        return result;
    }

    // Figures.
    std::vector<Added> added(plan.sketch.figures.size());
    for (size_t i = 0; i < plan.sketch.figures.size(); ++i)
    {
        const Figure& f = plan.sketch.figures[i];
        try
        {
            added[i] = AddFigure(figures, f);
            if (added[i].figure != nullptr)
            {
                ++result.figures;
                continue;
            }
            Log(L"[copy sketch]   %s %zu (source figure %d) returned nothing", KindName(f.kind), i, f.sourceIndex);
        }
        catch (const _com_error& error)
        {
            Log(L"[copy sketch]   %s %zu (source figure %d) failed, hr=0x%08X %s", KindName(f.kind), i, f.sourceIndex,
                Hr(error), static_cast<const wchar_t*>(error.Description()) != nullptr
                               ? static_cast<const wchar_t*>(error.Description()) : L"");
        }
        added[i] = Added();
        ++result.figuresFailed;
    }

    // Constraints.
    for (size_t i = 0; i < plan.constraints.size(); ++i)
    {
        const sketchcore::Constraint& c = plan.constraints[i];
        const wchar_t* name = c.type == ConstraintType::Coincident      ? L"coincident"
                              : c.type == ConstraintType::Horizontal    ? L"horizontal"
                              : c.type == ConstraintType::Vertical      ? L"vertical"
                              : c.type == ConstraintType::Parallel      ? L"parallel"
                              : c.type == ConstraintType::Perpendicular ? L"perpendicular"
                                                                        : L"tangent";
        std::vector<IDispatchPtr> targets;
        for (const FigureRef& ref : c.refs)
            targets.push_back(Resolve(added, ref));
        if (std::any_of(targets.begin(), targets.end(), [](const IDispatchPtr& t) { return t == nullptr; }))
        {
            Log(L"[copy sketch]   %s constraint %zu skipped: a figure it needs wasn't added", name, i);
            ++result.constraintsSkipped;
            continue;
        }
        try
        {
            IObjectCollectorPtr collector = theApp.m_pRoot->NewObjectCollector();
            for (IDispatchPtr& t : targets)
                collector->Add(t);
            if (constraints->AddConstraint(collector, AlibreType(c.type)) != VARIANT_FALSE)
            {
                ++result.constraints;
                continue;
            }
            Log(L"[copy sketch]   %s constraint %zu (figures %d, %d) returned false", name, i, c.refs[0].figure,
                c.refs.size() > 1 ? c.refs[1].figure : -1);
        }
        catch (const _com_error& error)
        {
            Log(L"[copy sketch]   %s constraint %zu (figures %d, %d) failed, hr=0x%08X", name, i, c.refs[0].figure,
                c.refs.size() > 1 ? c.refs[1].figure : -1, Hr(error));
        }
        ++result.constraintsFailed;
    }

    // Dimensions.
    for (const sketchcore::PlacedDimension& d : plan.dimensions.placed)
    {
        const double value = plan.TargetValue(d.value);
        const _variant_t v(value);
        try
        {
            IADDimensionPtr placed;
            IDispatchPtr first = Resolve(added, d.first);
            IDispatchPtr second = d.target == DimensionTarget::PointDistance ? Resolve(added, d.second) : nullptr;
            if (first == nullptr || (d.target == DimensionTarget::PointDistance && second == nullptr))
            {
                Log(L"[copy sketch]   dimension %d (%.4f) skipped: a figure it needs wasn't added", d.source, value);
                ++result.dimensionsSkipped;
                continue;
            }
            switch (d.target)
            {
            case DimensionTarget::LineLength:
                placed = dimensions->PlaceLinearDimension(IADSketchLinePtr(first), v);
                break;
            case DimensionTarget::Diameter:
                placed = dimensions->PlaceDiametricDimension(IADSketchCirclePtr(first), v);
                break;
            case DimensionTarget::Radius:
                placed = dimensions->PlaceRadialDimension(IADSketchFigurePtr(first), v);
                break;
            case DimensionTarget::PointDistance:
                placed = dimensions->PlaceLinearDimension_2(IADSketchPointPtr(first), IADSketchPointPtr(second), v);
                break;
            }
            if (placed != nullptr)
            {
                ++result.dimensions;
                continue;
            }
            Log(L"[copy sketch]   dimension %d (%.4f, %S) returned nothing", d.source, value,
                sketchcore::DimensionTargetName(d.target));
        }
        catch (const _com_error& error)
        {
            Log(L"[copy sketch]   dimension %d (%.4f, %S) failed, hr=0x%08X", d.source, value,
                sketchcore::DimensionTargetName(d.target), Hr(error));
        }
        ++result.dimensionsFailed;
    }

    try
    {
        target.sketch->EndChange();
    }
    catch (const _com_error& error)
    {
        Log(L"[copy sketch] EndChange failed, hr=0x%08X", Hr(error));
        result.changeFailed = true;
    }

    Log(L"[copy sketch] added %d figures (%d failed), %d constraints (%d failed, %d skipped), %d dimensions "
        L"(%d failed, %d skipped)",
        result.figures, result.figuresFailed, result.constraints, result.constraintsFailed, result.constraintsSkipped,
        result.dimensions, result.dimensionsFailed, result.dimensionsSkipped);
    return result;
}
