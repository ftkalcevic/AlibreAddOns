// ColourAccess.cpp : colours of parts, occurrences and features. See ColourAccess.h.

#include "stdafx.h"
#include "UtilitiesForAlibre.h"
#include "ColourAccess.h"
#include "Log.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

using sketchcore::Rgb;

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

    const wchar_t* KindName(ColourKind kind)
    {
        switch (kind)
        {
        case ColourKind::Part:       return L"part";
        case ColourKind::Occurrence: return L"occurrence";
        case ColourKind::Feature:    return L"feature";
        }
        return L"?";
    }

    void AddFeatures(IADPartSession* pPart, IADOccurrence* pOccurrence, int depth, std::vector<ColourItem>& items)
    {
        IADPartFeaturesPtr features = pPart->GetFeatures();
        const long count = features != nullptr ? features->GetCount() : 0;
        for (long i = 0; i < count; ++i)
        {
            try
            {
                IADPartFeaturePtr feature = features->GetItem(_variant_t(i));
                if (feature == nullptr)
                    continue;
                ColourItem item;
                item.kind = ColourKind::Feature;
                item.name = Text(feature->GetName());
                item.depth = depth;
                item.part = pPart;
                item.occurrence = pOccurrence;
                item.feature = feature;
                ReadColour(item);
                items.push_back(item);
            }
            catch (const _com_error& error)
            {
                Log(L"[colours] feature %ld couldn't be read, hr=0x%08X", i, Hr(error));
            }
        }
    }

    void AddOccurrences(IADOccurrence* pParent, int depth, std::vector<ColourItem>& items)
    {
        IADOccurrencesPtr children = pParent->GetOccurrences();
        const long count = children != nullptr ? children->GetCount() : 0;
        for (long i = 0; i < count; ++i)
        {
            try
            {
                IADOccurrencePtr child = children->GetItem(_variant_t(i));
                if (child == nullptr)
                    continue;
                ColourItem item;
                item.kind = ColourKind::Occurrence;
                item.name = Text(child->GetName());
                item.depth = depth;
                item.occurrence = child;
                IADDesignSessionPtr design = child->GetDesignSession();
                IADPartSessionPtr part(design);
                item.part = part;
                ReadColour(item);
                items.push_back(item);
                if (part != nullptr)
                    AddFeatures(part, child, depth + 1, items);
                else
                    AddOccurrences(child, depth + 1, items);
            }
            catch (const _com_error& error)
            {
                Log(L"[colours] occurrence %ld couldn't be read, hr=0x%08X", i, Hr(error));
            }
        }
    }

    // Two SAFEARRAY keys hold the same bytes.
    bool SameKey(SAFEARRAY* pA, SAFEARRAY* pB)
    {
        if (pA == nullptr || pB == nullptr || SafeArrayGetDim(pA) != 1 || SafeArrayGetDim(pB) != 1)
            return false;
        LONG lowerA = 0, upperA = -1, lowerB = 0, upperB = -1;
        SafeArrayGetLBound(pA, 1, &lowerA);
        SafeArrayGetUBound(pA, 1, &upperA);
        SafeArrayGetLBound(pB, 1, &lowerB);
        SafeArrayGetUBound(pB, 1, &upperB);
        const UINT size = SafeArrayGetElemsize(pA);
        if (upperA - lowerA != upperB - lowerB || size != SafeArrayGetElemsize(pB))
            return false;
        void* pDataA = nullptr;
        void* pDataB = nullptr;
        bool same = false;
        if (SUCCEEDED(SafeArrayAccessData(pA, &pDataA)))
        {
            if (SUCCEEDED(SafeArrayAccessData(pB, &pDataB)))
            {
                same = memcmp(pDataA, pDataB, static_cast<size_t>(upperA - lowerA + 1) * size) == 0;
                SafeArrayUnaccessData(pB);
            }
            SafeArrayUnaccessData(pA);
        }
        return same;
    }
}

std::wstring SessionName(IUnknown* pSession)
{
    try
    {
        IADSessionPtr session(pSession);
        return session != nullptr ? Text(session->GetName()) : L"";
    }
    catch (const _com_error&)
    {
        return L"";
    }
}

bool SameObject(IUnknown* pA, IUnknown* pB)
{
    if (pA == nullptr || pB == nullptr)
        return false;
    IUnknownPtr a(pA);
    IUnknownPtr b(pB);
    return a == b;
}

std::vector<ColourItem> ListColourItems(IADSession* pSession)
{
    std::vector<ColourItem> items;
    if (pSession == nullptr)
        return items;
    try
    {
        if (IADPartSessionPtr part = IADPartSessionPtr(pSession))
        {
            ColourItem item;
            item.kind = ColourKind::Part;
            item.name = Text(pSession->GetName());
            item.part = part;
            ReadColour(item);
            items.push_back(item);
            AddFeatures(part, nullptr, 1, items);
        }
        else if (IADAssemblySessionPtr assembly = IADAssemblySessionPtr(pSession))
        {
            IADOccurrencePtr root = assembly->GetRootOccurrence();
            if (root != nullptr)
                AddOccurrences(root, 0, items);
        }
    }
    catch (const _com_error& error)
    {
        Log(L"[colours] the colours couldn't be listed, hr=0x%08X", Hr(error));
    }
    Log(L"[colours] %zu items listed", items.size());
    for (const ColourItem& item : items)
    {
        if (!item.read)
            continue;
        Log(L"[colours] %*s%s '%s': colour 0x%08X%s%s", item.depth * 2, L"", KindName(item.kind), item.name.c_str(),
            static_cast<unsigned>(item.colour),
            item.kind == ColourKind::Feature && item.usesPartColour ? L", uses the part colour" : L"",
            item.kind != ColourKind::Feature && !item.showsFeatureColours ? L", doesn't show feature colours" : L"");
    }
    return items;
}

bool ReadColour(ColourItem& item)
{
    item.read = false;
    try
    {
        switch (item.kind)
        {
        case ColourKind::Part:
            item.colour = item.part->GetColor();
            item.showsFeatureColours = item.part->GetShowFeatureColor() != VARIANT_FALSE;
            break;
        case ColourKind::Occurrence:
            item.colour = item.occurrence->GetColor();
            item.showsFeatureColours = item.occurrence->GetShowFeatureColor() != VARIANT_FALSE;
            break;
        case ColourKind::Feature:
            item.colour = item.feature->GetFaceColor();
            item.usesPartColour = item.feature->GetUsePartColor() != VARIANT_FALSE;
            break;
        }
        item.read = true;
    }
    catch (const _com_error& error)
    {
        Log(L"[colours] the colour of %s '%s' couldn't be read, hr=0x%08X", KindName(item.kind), item.name.c_str(),
            Hr(error));
    }
    return item.read;
}

sketchcore::Rgb ItemRgb(const ColourItem& item)
{
    if (item.kind == ColourKind::Feature && !item.usesPartColour)
        return sketchcore::FromArgb(item.colour);
    return sketchcore::FromColorRef(item.colour);
}

sketchcore::Rgb FaceRgb(const ColourPick& pick)
{
    bool ownColour = false;
    try
    {
        ownColour = pick.feature != nullptr && pick.feature->GetUsePartColor() == VARIANT_FALSE;
    }
    catch (const _com_error& error)
    {
        Log(L"[colours] pick: UsePartColor couldn't be read, hr=0x%08X", Hr(error));
    }
    return ownColour ? sketchcore::FromArgb(pick.faceColour) : sketchcore::FromColorRef(pick.faceColour);
}

bool SetColour(ColourItem& item, const Rgb& colour, std::wstring& problem)
{
    problem.clear();
    // A feature's is ARGB 0xAARRGGBB with 0xFF alpha; a part's or occurrence's COLORREF.
    const long value =
        item.kind == ColourKind::Feature ? sketchcore::ToArgb(colour, true) : sketchcore::ToColorRef(colour);
    HRESULT hr = S_OK;
    switch (item.kind)
    {
    case ColourKind::Part:
        hr = item.part->put_Color(value);
        break;
    case ColourKind::Occurrence:
        hr = item.occurrence->put_Color(value);
        break;
    case ColourKind::Feature:
        hr = item.feature->put_UsePartColor(VARIANT_FALSE);
        Log(L"[colours] feature '%s': UsePartColor off hr=0x%08X", item.name.c_str(), static_cast<unsigned>(hr));
    {
        // Feature colours are ARGB, 0xAARRGGBB, with 0xFF in the alpha byte.
        hr = item.feature->put_FaceColor(value);
        Log(L"[colours] feature '%s': FaceColor 0x%08X (ARGB) hr=0x%08X", item.name.c_str(),
            static_cast<unsigned>(value), static_cast<unsigned>(hr));
        break;
    }
    }
    Log(L"[colours] %s '%s': set colour 0x%08X (%s) hr=0x%08X", KindName(item.kind), item.name.c_str(),
        static_cast<unsigned>(value), sketchcore::HexText(colour).c_str(), static_cast<unsigned>(hr));
    ReadColour(item);
    if (FAILED(hr))
    {
        problem = L"Alibre refused the colour.";
        return false;
    }
    if (item.read && (item.colour & 0xFFFFFF) != (value & 0xFFFFFF))
        Log(L"[colours] %s '%s' reads back 0x%08X, not the colour set", KindName(item.kind), item.name.c_str(),
            static_cast<unsigned>(item.colour));
    return true;
}

bool ResetOccurrenceColour(ColourItem& item, bool& changed, std::wstring& problem)
{
    problem.clear();
    changed = false;
    if (item.kind != ColourKind::Occurrence || item.occurrence == nullptr || item.part == nullptr)
        return false;
    try
    {
        const long partColour = item.part->GetColor();
        const long before = item.occurrence->GetColor();
        Log(L"[colours] occurrence '%s': colour 0x%08X, its part's 0x%08X", item.name.c_str(),
            static_cast<unsigned>(before), static_cast<unsigned>(partColour));
        if ((static_cast<unsigned long>(before) & 0xFFFFFFul) == (static_cast<unsigned long>(partColour) & 0xFFFFFFul))
        {
            ReadColour(item);
            return true;
        }
        const HRESULT hr = item.occurrence->put_Color(partColour);
        Log(L"[colours] occurrence '%s': set to its part's colour hr=0x%08X", item.name.c_str(),
            static_cast<unsigned>(hr));
        ReadColour(item);
        if (FAILED(hr))
        {
            problem = L"Alibre refused it.";
            return false;
        }
        changed = true;
        return true;
    }
    catch (const _com_error& error)
    {
        Log(L"[colours] occurrence '%s' couldn't be reset, hr=0x%08X", item.name.c_str(), Hr(error));
        problem = L"Its colour couldn't be read.";
        return false;
    }
}

bool UsePartColour(ColourItem& item, std::wstring& problem)
{
    problem.clear();
    if (item.kind != ColourKind::Feature)
        return false;
    const HRESULT hr = item.feature->put_UsePartColor(VARIANT_TRUE);
    Log(L"[colours] feature '%s': UsePartColor on hr=0x%08X", item.name.c_str(), static_cast<unsigned>(hr));
    ReadColour(item);
    if (FAILED(hr))
    {
        problem = L"Alibre refused it.";
        return false;
    }
    return true;
}

IADPartFeaturePtr FeatureOfFace(IADPartSession* pPart, IADFace* pFace, std::wstring* name)
{
    if (pPart == nullptr || pFace == nullptr)
        return nullptr;
    IADPartFeaturePtr found;
    try
    {
        _variant_t faceKey;
        faceKey.vt = VT_ARRAY | VT_UI1;
        faceKey.parray = pFace->GetKey();
        IADPartFeaturesPtr features = pPart->GetFeatures();
        const long count = features != nullptr ? features->GetCount() : 0;
        // A later feature that changes a face takes it over, so the last one wins.
        for (long i = 0; i < count; ++i)
        {
            try
            {
                IADPartFeaturePtr feature = features->GetItem(_variant_t(i));
                IADFacesPtr faces = feature != nullptr ? feature->GetFaces() : nullptr;
                const long faceCount = faces != nullptr ? faces->GetCount() : 0;
                for (long j = 0; j < faceCount; ++j)
                {
                    IADFacePtr face = faces->GetItem(_variant_t(j));
                    if (face == nullptr)
                        continue;
                    bool same = SameObject(face, pFace);
                    if (!same && faceKey.parray != nullptr)
                    {
                        _variant_t key;
                        key.vt = VT_ARRAY | VT_UI1;
                        key.parray = face->GetKey();
                        same = SameKey(key.parray, faceKey.parray);
                    }
                    if (same)
                    {
                        found = feature;
                        break;
                    }
                }
            }
            catch (const _com_error& error)
            {
                Log(L"[colours] faces of feature %ld couldn't be read, hr=0x%08X", i, Hr(error));
            }
        }
    }
    catch (const _com_error& error)
    {
        Log(L"[colours] the face's feature couldn't be found, hr=0x%08X", Hr(error));
    }
    if (name != nullptr)
        *name = found != nullptr ? Text(found->GetName()) : L"";
    return found;
}

bool ReadColourPick(IADSession* pSession, ColourPick& pick)
{
    pick = ColourPick();
    try
    {
        IADPointPtr clicked;
        IObjectCollectorPtr selected = pSession->SelectedObjectsEx(&clicked);
        const long count = selected != nullptr ? selected->GetCount() : 0;
        if (count == 0)
        {
            Log(L"[colours] pick: nothing selected");
            return false;
        }

        // The newest pick is last.
        IDispatchPtr item = selected->GetItem(_variant_t(count - 1));
        IADTargetProxyPtr proxy(item);
        IDispatchPtr target = proxy != nullptr ? proxy->GetTarget() : item;
        pick.occurrence = proxy != nullptr ? proxy->GetOccurrence() : nullptr;
        std::wstring kinds = proxy != nullptr ? L" proxy" : L"";

        if (IADOccurrencePtr occurrence = IADOccurrencePtr(target))
        {
            kinds += L" occurrence";
            pick.occurrence = occurrence;
        }
        if (IADFacePtr face = IADFacePtr(target))
        {
            kinds += L" face";
            pick.face = face;
            pick.faceName = proxy != nullptr ? Text(proxy->GetDisplayName()) : L"";
            try
            {
                pick.faceColour = face->GetColor();
                pick.faceColourRead = true;
            }
            catch (const _com_error& error)
            {
                Log(L"[colours] pick: the face's colour couldn't be read, hr=0x%08X", Hr(error));
            }
            try
            {
                pick.part = face->GetPart();
            }
            catch (const _com_error& error)
            {
                Log(L"[colours] pick: the face's part couldn't be read, hr=0x%08X", Hr(error));
            }
        }
        if (IADPartFeaturePtr feature = IADPartFeaturePtr(target))
        {
            kinds += L" feature";
            pick.feature = feature;
            if (pick.part == nullptr)
                pick.part = IADPartSessionPtr(feature->GetSession());
        }
        if (pick.part == nullptr && pick.occurrence != nullptr)
            pick.part = IADPartSessionPtr(pick.occurrence->GetDesignSession());
        if (pick.part == nullptr && pick.face == nullptr && pick.feature == nullptr && pick.occurrence == nullptr)
        {
            if (IADPartSessionPtr part = IADPartSessionPtr(target))
            {
                kinds += L" part";
                pick.part = part;
            }
        }
        // In a part session, everything is in the session's part.
        if (pick.part == nullptr && (pick.face != nullptr || pick.feature != nullptr))
            pick.part = IADPartSessionPtr(pSession);

        if (pick.face != nullptr && pick.feature == nullptr && pick.part != nullptr)
            pick.feature = FeatureOfFace(pick.part, pick.face, &pick.featureName);
        else if (pick.feature != nullptr)
            pick.featureName = Text(pick.feature->GetName());
        pick.partName = SessionName(pick.part);
        pick.occurrenceName = pick.occurrence != nullptr ? Text(pick.occurrence->GetName()) : L"";
        if (pick.face != nullptr && pick.faceName.empty())
            pick.faceName = L"the face";

        Log(L"[colours] pick: %ld selected, the last is%s; part '%s', occurrence '%s', feature '%s'%s", count,
            kinds.empty() ? L" nothing known" : kinds.c_str(), pick.partName.c_str(), pick.occurrenceName.c_str(),
            pick.featureName.c_str(), pick.faceColourRead ? L", face colour read" : L"");
        if (pick.faceColourRead)
            Log(L"[colours] pick: face colour 0x%08X", static_cast<unsigned>(pick.faceColour));
        return pick.face != nullptr || pick.feature != nullptr || pick.occurrence != nullptr || pick.part != nullptr;
    }
    catch (const _com_error& error)
    {
        Log(L"[colours] pick: the selection couldn't be read, hr=0x%08X", Hr(error));
        pick = ColourPick();
        return false;
    }
}

void ClearSelection(IADSession* pSession)
{
    if (pSession == nullptr || theApp.m_pRoot == nullptr)
        return;
    try
    {
        IObjectCollectorPtr none = theApp.m_pRoot->NewObjectCollector();
        const HRESULT hr = pSession->raw_Select(none);
        Log(L"[colours] selection cleared hr=0x%08X", static_cast<unsigned>(hr));
    }
    catch (const _com_error& error)
    {
        Log(L"[colours] the selection couldn't be cleared, hr=0x%08X", Hr(error));
    }
}

void ProbeFaceColourSetter(IADFace* pFace)
{
    static bool s_probed = false;
    if (s_probed || pFace == nullptr)
        return;
    s_probed = true;

    IDispatchPtr dispatch(pFace);
    if (dispatch == nullptr)
        return;

    // Names a face colour setter might have.
    const wchar_t* names[] = { L"Color", L"SetColor", L"PutColor", L"FaceColor", L"Colour", L"SetAppearance",
                               L"AppearanceID", L"SetFaceColor" };
    for (const wchar_t* name : names)
    {
        LPOLESTR olename = const_cast<LPOLESTR>(name);
        DISPID id = DISPID_UNKNOWN;
        const HRESULT hr = dispatch->GetIDsOfNames(IID_NULL, &olename, 1, LOCALE_USER_DEFAULT, &id);
        Log(L"[colours] face probe: GetIDsOfNames(%s) hr=0x%08X id=%ld", name, static_cast<unsigned>(hr), id);
    }

    // Every member the face's type information lists, with how it's called.
    ITypeInfoPtr info;
    if (FAILED(dispatch->GetTypeInfo(0, LOCALE_USER_DEFAULT, &info)) || info == nullptr)
    {
        Log(L"[colours] face probe: no type information");
        return;
    }
    TYPEATTR* pAttr = nullptr;
    if (FAILED(info->GetTypeAttr(&pAttr)) || pAttr == nullptr)
        return;
    const WORD functions = pAttr->cFuncs;
    info->ReleaseTypeAttr(pAttr);
    std::wstring line;
    for (WORD i = 0; i < functions; ++i)
    {
        FUNCDESC* pFunc = nullptr;
        if (FAILED(info->GetFuncDesc(i, &pFunc)) || pFunc == nullptr)
            continue;
        BSTR name = nullptr;
        info->GetDocumentation(pFunc->memid, &name, nullptr, nullptr, nullptr);
        const wchar_t* kind = pFunc->invkind == INVOKE_PROPERTYGET      ? L"get"
                              : pFunc->invkind == INVOKE_PROPERTYPUT    ? L"put"
                              : pFunc->invkind == INVOKE_PROPERTYPUTREF ? L"putref"
                                                                        : L"call";
        CString entry;
        entry.Format(L"%s %s(%d); ", kind, name != nullptr ? name : L"?", pFunc->memid);
        line += static_cast<LPCWSTR>(entry);
        SysFreeString(name);
        info->ReleaseFuncDesc(pFunc);
    }
    Log(L"[colours] face probe: %u members: %s", functions, line.c_str());
}
