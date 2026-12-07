// ColourAccess.h : reads and sets the colours of parts, assembly occurrences
// and part features, and works out what a pick or a drop landed on.
//
// What Alibre 27.0.1 allows: a part's colour (IADPartSession Color), an
// occurrence's colour in an assembly (IADOccurrence Color), and a feature's
// face colour (IADPartFeature FaceColor with UsePartColor off) can be read and
// set. A face's colour (IADFace Color) can only be read, so a colour dropped
// on a face goes on the feature that made it (Frank's choice, 2026-12-07).

#pragma once

#include "Colours.h"

#include <string>
#include <vector>

enum class ColourKind
{
    Part,           // the part session itself, or a part in an assembly (its file's colour)
    Occurrence,     // an occurrence in an assembly (the assembly's colour for it)
    Feature         // a part feature's face colour
};

// A row of the dialog's list.
struct ColourItem
{
    ColourKind kind = ColourKind::Part;
    std::wstring name;              // the feature's, occurrence's or part's name
    int depth = 0;                  // indent in the list
    IADPartSessionPtr part;         // Part rows, and the part a feature is in
    IADOccurrencePtr occurrence;    // Occurrence rows, and the occurrence a part's features were listed under
    IADPartFeaturePtr feature;      // Feature rows

    // Read by ReadColour.
    bool read = false;
    long colour = 0;                // Alibre's number
    bool usesPartColour = false;    // a feature drawn in its part's colour
    bool showsFeatureColours = true;// a part (or occurrence) that draws feature colours
};

// Every part, occurrence and feature in the session, in Design Explorer order:
// a part session lists the part and its features; an assembly lists each
// occurrence, and under a part's occurrence its features.
std::vector<ColourItem> ListColourItems(IADSession* pSession);

// Reads the item's colour again. False (and read false) if it can't be read.
bool ReadColour(ColourItem& item);

// Sets the item's colour (a feature's UsePartColor goes off). Returns false
// and sets problem if Alibre refused it. Every call is logged with its hr.
bool SetColour(ColourItem& item, const sketchcore::Rgb& colour, std::wstring& problem);

// Puts a feature back to its part's colour (UsePartColor on).
bool UsePartColour(ColourItem& item, std::wstring& problem);

// Puts an assembly occurrence back to its part's own colour. No call clears
// an occurrence's colour, so it's set to its part session's Color. changed
// is false when it already had that colour. False if Alibre refused it, or
// the occurrence isn't a part.
bool ResetOccurrenceColour(ColourItem& item, bool& changed, std::wstring& problem);

// A row's colour: a feature with a colour of its own is ARGB; parts,
// occurrences, and features using their part's colour are COLORREF.
sketchcore::Rgb ItemRgb(const ColourItem& item);

// A picked face's colour: ARGB if its feature has a colour of its own, else
// its part's COLORREF.
sketchcore::Rgb FaceRgb(const struct ColourPick& pick);

// The face, feature, occurrence or part that was picked or dropped on.
struct ColourPick
{
    IADFacePtr face;
    std::wstring faceName;
    bool faceColourRead = false;
    long faceColour = 0;

    IADPartFeaturePtr feature;      // picked, or the feature that made the face
    std::wstring featureName;
    IADPartSessionPtr part;         // the part it's in
    std::wstring partName;
    IADOccurrencePtr occurrence;    // the part's occurrence, in an assembly
    std::wstring occurrenceName;
};

// Reads the newest selected item. False if nothing is selected, or it's none
// of the above. Every pick is logged as [colours] pick.
bool ReadColourPick(IADSession* pSession, ColourPick& pick);

// The last feature of the part whose faces include this face, or null.
IADPartFeaturePtr FeatureOfFace(IADPartSession* pPart, IADFace* pFace, std::wstring* name = nullptr);

// Clears Alibre's selection (selects an empty collector). Logged.
void ClearSelection(IADSession* pSession);

// Logs, once a run, what a face's IDispatch offers beyond the type library's
// read-only Color, to look for a hidden way to set a face's colour. Nothing is
// called; names and invoke kinds are logged as [colours] face probe.
void ProbeFaceColourSetter(IADFace* pFace);

// A session's name ("Bracket"), or empty.
std::wstring SessionName(IUnknown* pSession);

// The same COM object (compared as IUnknown).
bool SameObject(IUnknown* pA, IUnknown* pB);
