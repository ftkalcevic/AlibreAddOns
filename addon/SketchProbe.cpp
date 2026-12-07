// SketchProbe.cpp : a temporary command that probes the sketch API. See SketchProbe.h.

#include "stdafx.h"
#include "UtilitiesForAlibre.h"
#include "SketchProbe.h"
#include "Log.h"

#include <vector>

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

namespace
{
    const wchar_t* const kTargetName = L"ProbeTarget";

    unsigned Hr(const _com_error& error)
    {
        return static_cast<unsigned>(error.Error());
    }

    const wchar_t* ConstraintName(ADSketchConstraintType type)
    {
        switch (type)
        {
        case ADSketchConstraintType_AD_CONSTRAINT_HORIZONTAL:    return L"horizontal";
        case ADSketchConstraintType_AD_CONSTRAINT_VERTICAL:      return L"vertical";
        case ADSketchConstraintType_AD_CONSTRAINT_COLLINEAR:     return L"collinear";
        case ADSketchConstraintType_AD_CONSTRAINT_CORADIAL:      return L"coradial";
        case ADSketchConstraintType_AD_CONSTRAINT_COINCIDENT:    return L"coincident";
        case ADSketchConstraintType_AD_CONSTRAINT_PERPENDICULAR: return L"perpendicular";
        case ADSketchConstraintType_AD_CONSTRAINT_PARALLEL:      return L"parallel";
        case ADSketchConstraintType_AD_CONSTRAINT_TANGENT:       return L"tangent";
        case ADSketchConstraintType_AD_CONSTRAINT_EQUAL:         return L"equal";
        case ADSketchConstraintType_AD_CONSTRAINT_MIDPOINT:      return L"midpoint";
        case ADSketchConstraintType_AD_CONSTRAINT_INTERSECTION:  return L"intersection";
        case ADSketchConstraintType_AD_CONSTRAINT_SYMMETRIC:     return L"symmetric";
        case ADSketchConstraintType_AD_CONSTRAINT_FIX:           return L"fix";
        case ADSketchConstraintType_AD_CONSTRAINT_NORMAL:        return L"normal";
        default:                                                 return L"unknown";
        }
    }

    // A figure's ID, or a note when it can't be read (Alibre's hidden reference figures).
    std::wstring FigureId(IDispatch* pObject)
    {
        try
        {
            IADSketchFigurePtr figure(pObject);
            if (figure == nullptr)
                return L"(not a figure)";
            return static_cast<const wchar_t*>(figure->GetID());
        }
        catch (const _com_error& error)
        {
            wchar_t text[40] = {};
            swprintf_s(text, L"(no ID, hr=0x%08X)", Hr(error));
            return text;
        }
    }

    // Everything one figure says about itself.
    void LogFigure(long index, IADSketchFigure* pFigure)
    {
        try
        {
            const std::wstring id = FigureId(pFigure);
            const int type = static_cast<int>(pFigure->GetFigureType());
            const bool reference = pFigure->GetIsReference() != VARIANT_FALSE;
            wchar_t shape[200] = L"";
            if (IADSketchLinePtr line = IADSketchLinePtr(pFigure))
                swprintf_s(shape, L"line (%.4f, %.4f) to (%.4f, %.4f), start ID %s, end ID %s",
                           line->GetStart()->GetX(), line->GetStart()->GetY(),
                           line->GetEnd()->GetX(), line->GetEnd()->GetY(),
                           FigureId(line->GetStart()).c_str(), FigureId(line->GetEnd()).c_str());
            else if (IADSketchCircularArcPtr arc = IADSketchCircularArcPtr(pFigure))
                swprintf_s(shape, L"arc centre (%.4f, %.4f) r %.4f, (%.4f, %.4f) to (%.4f, %.4f), angle %.4f, right hand %d",
                           arc->GetCenter()->GetX(), arc->GetCenter()->GetY(), arc->GetRadius(),
                           arc->GetStart()->GetX(), arc->GetStart()->GetY(),
                           arc->GetEnd()->GetX(), arc->GetEnd()->GetY(),
                           arc->GetIncludedAngle(), arc->GetIsRightHandRule() != VARIANT_FALSE);
            else if (IADSketchCirclePtr circle = IADSketchCirclePtr(pFigure))
                swprintf_s(shape, L"circle centre (%.4f, %.4f) r %.4f, centre ID %s",
                           circle->GetCenter()->GetX(), circle->GetCenter()->GetY(), circle->GetRadius(),
                           FigureId(circle->GetCenter()).c_str());
            else if (IADSketchPointPtr point = IADSketchPointPtr(pFigure))
                swprintf_s(shape, L"point (%.4f, %.4f), node %d", point->GetX(), point->GetY(),
                           point->GetIsSketchNode() != VARIANT_FALSE);
            else
                swprintf_s(shape, L"other");
            Log(L"[probe]     figure %ld: ID %s, type %d, reference %d, %s", index, id.c_str(), type,
                reference, shape);
        }
        catch (const _com_error& error)
        {
            Log(L"[probe]     figure %ld: unreadable, hr=0x%08X", index, Hr(error));
        }
    }

    // A VARIANT's content, briefly.
    std::wstring Describe(const _variant_t& value)
    {
        wchar_t text[300] = {};
        switch (value.vt)
        {
        case VT_EMPTY: return L"empty";
        case VT_NULL:  return L"null";
        case VT_BSTR:  swprintf_s(text, L"string '%s'", value.bstrVal != nullptr ? value.bstrVal : L""); return text;
        case VT_DISPATCH:
        {
            IDispatch* pDispatch = value.pdispVal;
            if (pDispatch == nullptr)
                return L"null object";
            IObjectCollectorPtr collector(pDispatch);
            if (collector != nullptr)
            {
                std::wstring list = L"collection of " + std::to_wstring(collector->GetCount()) + L":";
                for (long i = 0; i < collector->GetCount(); ++i)
                    list += L" " + FigureId(collector->GetItem(_variant_t(i)));
                return list;
            }
            return L"object, figure ID " + FigureId(pDispatch);
        }
        default:
            try
            {
                _variant_t copy(value);
                copy.ChangeType(VT_BSTR);
                swprintf_s(text, L"vt %d, %s", value.vt, copy.bstrVal);
            }
            catch (const _com_error&)
            {
                swprintf_s(text, L"vt %d", value.vt);
            }
            return text;
        }
    }

    // What an object offers beyond its documented interface: the members its
    // type information lists, the interfaces its class says it has, and the
    // result of asking for likely names through IDispatch.
    void LogDispatch(IDispatch* pObject, const wchar_t* what)
    {
        if (pObject == nullptr)
            return;

        // The class behind it, if it says.
        IProvideClassInfo* pClassInfo = nullptr;
        if (SUCCEEDED(pObject->QueryInterface(IID_IProvideClassInfo, reinterpret_cast<void**>(&pClassInfo))) &&
            pClassInfo != nullptr)
        {
            ITypeInfo* pClass = nullptr;
            if (SUCCEEDED(pClassInfo->GetClassInfo(&pClass)) && pClass != nullptr)
            {
                BSTR name = nullptr;
                pClass->GetDocumentation(MEMBERID_NIL, &name, nullptr, nullptr, nullptr);
                Log(L"[probe]       %s class %s", what, name != nullptr ? name : L"?");
                SysFreeString(name);
                TYPEATTR* pAttr = nullptr;
                if (SUCCEEDED(pClass->GetTypeAttr(&pAttr)))
                {
                    for (UINT i = 0; i < pAttr->cImplTypes; ++i)
                    {
                        HREFTYPE ref = 0;
                        ITypeInfo* pImpl = nullptr;
                        if (SUCCEEDED(pClass->GetRefTypeOfImplType(i, &ref)) &&
                            SUCCEEDED(pClass->GetRefTypeInfo(ref, &pImpl)) && pImpl != nullptr)
                        {
                            BSTR implName = nullptr;
                            pImpl->GetDocumentation(MEMBERID_NIL, &implName, nullptr, nullptr, nullptr);
                            Log(L"[probe]       %s implements %s", what, implName != nullptr ? implName : L"?");
                            SysFreeString(implName);
                            pImpl->Release();
                        }
                    }
                    pClass->ReleaseTypeAttr(pAttr);
                }
                pClass->Release();
            }
            pClassInfo->Release();
        }
        else
        {
            Log(L"[probe]       %s has no IProvideClassInfo", what);
        }

        // The members its IDispatch type information lists.
        ITypeInfo* pInfo = nullptr;
        if (SUCCEEDED(pObject->GetTypeInfo(0, LOCALE_USER_DEFAULT, &pInfo)) && pInfo != nullptr)
        {
            TYPEATTR* pAttr = nullptr;
            if (SUCCEEDED(pInfo->GetTypeAttr(&pAttr)))
            {
                BSTR typeName = nullptr;
                pInfo->GetDocumentation(MEMBERID_NIL, &typeName, nullptr, nullptr, nullptr);
                std::wstring members;
                for (UINT i = 0; i < pAttr->cFuncs; ++i)
                {
                    FUNCDESC* pFunc = nullptr;
                    if (FAILED(pInfo->GetFuncDesc(i, &pFunc)))
                        continue;
                    BSTR name = nullptr;
                    pInfo->GetDocumentation(pFunc->memid, &name, nullptr, nullptr, nullptr);
                    members += L" ";
                    members += name != nullptr ? name : L"?";
                    if (pFunc->wFuncFlags & FUNCFLAG_FHIDDEN)
                        members += L"(hidden)";
                    SysFreeString(name);
                    pInfo->ReleaseFuncDesc(pFunc);
                }
                Log(L"[probe]       %s type %s, %u members:%s", what, typeName != nullptr ? typeName : L"?",
                    pAttr->cFuncs, members.c_str());
                SysFreeString(typeName);
                pInfo->ReleaseTypeAttr(pAttr);
            }
            pInfo->Release();
        }

        // Likely names for what it is attached to.
        static const wchar_t* const names[] = {
            L"Figures", L"Targets", L"Participants", L"Entities", L"Members", L"Objects", L"Items",
            L"Arguments", L"SketchFigures", L"Figure", L"Figure1", L"Figure2", L"FirstFigure", L"SecondFigure",
            L"Points", L"Geometry", L"Geometries", L"References", L"ID", L"Name", L"Position", L"TextPosition",
            L"Value", L"Count", L"ToString",
        };
        for (const wchar_t* name : names)
        {
            DISPID id = 0;
            LPOLESTR text = const_cast<LPOLESTR>(name);
            if (FAILED(pObject->GetIDsOfNames(IID_NULL, &text, 1, LOCALE_USER_DEFAULT, &id)))
                continue;
            _variant_t result;
            DISPPARAMS none = {};
            EXCEPINFO exception = {};
            const HRESULT hr = pObject->Invoke(id, IID_NULL, LOCALE_USER_DEFAULT,
                                               DISPATCH_PROPERTYGET | DISPATCH_METHOD, &none, &result,
                                               &exception, nullptr);
            if (SUCCEEDED(hr))
                Log(L"[probe]       %s.%s (dispid %ld) = %s", what, name, id, Describe(result).c_str());
            else
                Log(L"[probe]       %s.%s (dispid %ld) failed, hr=0x%08X", what, name, id, static_cast<unsigned>(hr));
        }
    }

    void LogSketch(IADSketch* pSketch, const std::wstring& owner)
    {
        try
        {
            IADSketchFiguresPtr figures = pSketch->GetFigures();
            IADSketchConstraintsPtr constraints = pSketch->GetSketchConstraints();
            IADDimensionsPtr dimensions = pSketch->GetDimensions();
            const long figureCount = figures != nullptr ? figures->GetCount() : 0;
            const long constraintCount = constraints != nullptr ? constraints->GetCount() : 0;
            const long dimensionCount = dimensions != nullptr ? dimensions->GetCount() : 0;
            Log(L"[probe]   sketch '%s' in %s: %ld figures, %ld constraints, %ld dimensions, active %d",
                static_cast<const wchar_t*>(pSketch->GetName()), owner.c_str(), figureCount, constraintCount,
                dimensionCount, pSketch->GetIsActive() != VARIANT_FALSE);

            for (long i = 0; i < figureCount; ++i)
            {
                try
                {
                    LogFigure(i, figures->GetItem(_variant_t(i)));
                }
                catch (const _com_error& error)
                {
                    Log(L"[probe]     figure %ld: GetItem failed, hr=0x%08X", i, Hr(error));
                }
            }

            for (long i = 0; i < constraintCount; ++i)
            {
                try
                {
                    IADSketchConstraintPtr constraint = constraints->GetItem(i);
                    const ADSketchConstraintType type = constraint->GetSketchConstraintType();
                    Log(L"[probe]     constraint %ld: type %d (%s)", i, static_cast<int>(type), ConstraintName(type));
                    if (i < 3)
                        LogDispatch(constraint, L"constraint");
                }
                catch (const _com_error& error)
                {
                    Log(L"[probe]     constraint %ld: hr=0x%08X", i, Hr(error));
                }
            }

            for (long i = 0; i < dimensionCount; ++i)
            {
                try
                {
                    IADDimensionPtr dimension = dimensions->GetItem(i);
                    IADParameterPtr parameter = dimension->GetParameter();
                    Log(L"[probe]     dimension %ld: type %d, parameter '%s' = %.4f, equation '%s'", i,
                        static_cast<int>(dimension->GetDimensionType()),
                        parameter != nullptr ? static_cast<const wchar_t*>(parameter->GetName()) : L"",
                        parameter != nullptr ? parameter->GetValue() : 0.0,
                        parameter != nullptr ? static_cast<const wchar_t*>(parameter->GetEquation()) : L"");
                    if (i < 3)
                        LogDispatch(dimension, L"dimension");
                }
                catch (const _com_error& error)
                {
                    Log(L"[probe]     dimension %ld: hr=0x%08X", i, Hr(error));
                }
            }
        }
        catch (const _com_error& error)
        {
            Log(L"[probe]   sketch couldn't be read, hr=0x%08X", Hr(error));
        }
    }

    struct FoundSketch
    {
        IADSketchPtr sketch;
        std::wstring owner;
    };

    void CollectSketches(IADDesignSession* pDesign, const std::wstring& owner, std::vector<FoundSketch>& found)
    {
        IADSketchesPtr sketches = pDesign != nullptr ? pDesign->GetSketches() : nullptr;
        const long count = sketches != nullptr ? sketches->GetCount() : 0;
        for (long i = 0; i < count; ++i)
        {
            try
            {
                IADSketchPtr sketch = sketches->GetItem(_variant_t(i));
                if (sketch != nullptr)
                    found.push_back({ sketch, owner });
            }
            catch (const _com_error& error)
            {
                Log(L"[probe] sketch %ld of %s: hr=0x%08X", i, owner.c_str(), Hr(error));
            }
        }
    }

    // Every part's sketches below an occurrence, each part once.
    void CollectOccurrences(IADOccurrence* pOccurrence, std::vector<std::wstring>& seen, std::vector<FoundSketch>& found)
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
                const std::wstring name = session != nullptr ? static_cast<const wchar_t*>(session->GetName()) : L"";
                if (std::find(seen.begin(), seen.end(), name) == seen.end())
                {
                    seen.push_back(name);
                    CollectSketches(design, L"occurrence '" + std::wstring(static_cast<const wchar_t*>(child->GetName())) +
                                                L"' (" + name + L")", found);
                }
                CollectOccurrences(child, seen, found);
            }
            catch (const _com_error& error)
            {
                Log(L"[probe] occurrence %ld: hr=0x%08X", i, Hr(error));
            }
        }
    }

    // One write step, logged with its result and the sketch's counts after it.
    template <typename Step>
    void Try(IADSketch* pSketch, const wchar_t* what, Step step)
    {
        try
        {
            const std::wstring result = step();
            IADSketchConstraintsPtr constraints = pSketch->GetSketchConstraints();
            IADDimensionsPtr dimensions = pSketch->GetDimensions();
            Log(L"[probe]   %s: %s (now %ld figures, %ld constraints, %ld dimensions)", what, result.c_str(),
                pSketch->GetFigures()->GetCount(), constraints != nullptr ? constraints->GetCount() : -1,
                dimensions != nullptr ? dimensions->GetCount() : -1);
        }
        catch (const _com_error& error)
        {
            Log(L"[probe]   %s failed, hr=0x%08X %s", what, Hr(error),
                error.Description().length() > 0 ? static_cast<const wchar_t*>(error.Description()) : L"");
        }
    }

    std::wstring Bool(VARIANT_BOOL value)
    {
        return value != VARIANT_FALSE ? L"returned true" : L"returned false";
    }

    std::wstring Added(IDispatch* pObject)
    {
        return pObject != nullptr ? L"added, ID " + FigureId(pObject) : L"returned nothing";
    }

    // Figures, constraints and dimensions written into the target sketch, in
    // model units (cm in new files): two lines meeting at a corner and a circle.
    void WriteTest(IADSketch* pSketch)
    {
        Log(L"[probe] writing to '%s'", kTargetName);
        IADSketchFiguresPtr figures = pSketch->GetFigures();
        IADDimensionsPtr dimensions = pSketch->GetDimensions();
        IADSketchConstraintsPtr constraints = pSketch->GetSketchConstraints();
        IADSketchLinePtr first, second;
        IADSketchCirclePtr circle;

        Try(pSketch, L"BeginChange", [&] { pSketch->BeginChange(); return std::wstring(L"ok"); });
        Try(pSketch, L"AddLine (0,0)-(2,0.3)", [&] { first = figures->AddLine(0.0, 0.0, 2.0, 0.3); return Added(first); });
        Try(pSketch, L"AddLine (2,0.3)-(2.2,2)", [&] { second = figures->AddLine(2.0, 0.3, 2.2, 2.0); return Added(second); });
        Try(pSketch, L"AddCircle (4,1) r 0.5", [&] { circle = figures->AddCircle(4.0, 1.0, _variant_t(0.5)); return Added(circle); });

        const auto constrain = [&](const wchar_t* what, ADSketchConstraintType type, std::vector<IDispatch*> targets) {
            Try(pSketch, what, [&] {
                IObjectCollectorPtr collector = theApp.m_pRoot->NewObjectCollector();
                for (IDispatch* pTarget : targets)
                {
                    if (pTarget == nullptr)
                        return std::wstring(L"skipped, a figure is missing");
                    collector->Add(pTarget);
                }
                return Bool(constraints->AddConstraint(collector, type));
            });
        };
        if (first != nullptr && second != nullptr)
        {
            constrain(L"coincident first.end, second.start", ADSketchConstraintType_AD_CONSTRAINT_COINCIDENT,
                      { first->GetEnd(), second->GetStart() });
            constrain(L"horizontal first", ADSketchConstraintType_AD_CONSTRAINT_HORIZONTAL, { first });
            constrain(L"vertical second", ADSketchConstraintType_AD_CONSTRAINT_VERTICAL, { second });
        }
        if (first != nullptr)
            Try(pSketch, L"PlaceLinearDimension first 3", [&] {
                IADDimensionPtr d = dimensions->PlaceLinearDimension(first, _variant_t(3.0));
                return std::wstring(d != nullptr ? L"placed" : L"returned nothing");
            });
        if (circle != nullptr)
            Try(pSketch, L"PlaceDiametricDimension circle 1.5", [&] {
                IADDimensionPtr d = dimensions->PlaceDiametricDimension(circle, _variant_t(1.5));
                return std::wstring(d != nullptr ? L"placed" : L"returned nothing");
            });
        if (first != nullptr && circle != nullptr)
            Try(pSketch, L"PlaceLinearDimension_2 first.start, circle.centre 4", [&] {
                IADDimensionPtr d = dimensions->PlaceLinearDimension_2(first->GetStart(), circle->GetCenter(), _variant_t(4.0));
                return std::wstring(d != nullptr ? L"placed" : L"returned nothing");
            });
        Try(pSketch, L"EndChange", [&] { pSketch->EndChange(); return std::wstring(L"ok"); });

        Log(L"[probe] '%s' after writing:", kTargetName);
        LogSketch(pSketch, L"the target");
    }
}

void RunSketchProbe(BSTR sessionIdentifier)
{
    Log(L"[probe] ==== Sketch Probe ====");
    if (theApp.m_pRoot == nullptr || sessionIdentifier == nullptr)
        return;

    std::vector<FoundSketch> found;
    try
    {
        IADSessionPtr session = theApp.m_pRoot->GetSessions()->GetItem(_variant_t(sessionIdentifier));
        const std::wstring name = static_cast<const wchar_t*>(session->GetName());
        Log(L"[probe] session '%s', type %d", name.c_str(), static_cast<int>(session->GetSessionType()));
        CollectSketches(IADDesignSessionPtr(session), L"session '" + name + L"'", found);
        if (IADAssemblySessionPtr assembly = IADAssemblySessionPtr(session))
        {
            std::vector<std::wstring> seen;
            CollectOccurrences(assembly->GetRootOccurrence(), seen, found);
        }
    }
    catch (const _com_error& error)
    {
        Log(L"[probe] the session couldn't be read, hr=0x%08X", Hr(error));
    }

    IADSketchPtr target;
    for (const FoundSketch& sketch : found)
    {
        LogSketch(sketch.sketch, sketch.owner);
        try
        {
            if (target == nullptr && std::wstring(static_cast<const wchar_t*>(sketch.sketch->GetName())) == kTargetName)
                target = sketch.sketch;
        }
        catch (const _com_error&)
        {
        }
    }

    if (target != nullptr)
        WriteTest(target);
    else
        Log(L"[probe] no sketch named '%s', so nothing was written", kTargetName);

    CString text;
    text.Format(L"Sketch Probe read %zu sketches%s.\n\nThe results are in %sUtilitiesForAlibre.log.",
                found.size(), target != nullptr ? L" and wrote to ProbeTarget" : L" (no ProbeTarget sketch to write to)",
                LogFolderPath().c_str());
    ::MessageBoxW(theApp.m_hAlibreWnd, text, L"Sketch Probe", MB_OK | MB_ICONINFORMATION);
}
