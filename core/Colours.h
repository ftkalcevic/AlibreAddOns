// Colours.h : colours for the Colours command: Alibre's colour numbers, hex
// text, and the saved palette. No Alibre or MFC code.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace sketchcore
{
    struct Rgb
    {
        std::uint8_t r = 0;
        std::uint8_t g = 0;
        std::uint8_t b = 0;

        bool operator==(const Rgb& other) const { return r == other.r && g == other.g && b == other.b; }
        bool operator!=(const Rgb& other) const { return !(*this == other); }
    };

    // Alibre lays its colour numbers out two ways (Frank, 2026-12-07):
    // - a feature's FaceColor and a face's Color are .NET ARGB, 0xAARRGGBB,
    //   with 0xFF alpha. FromArgb ignores the alpha byte.
    // - a part's Color is a Windows COLORREF, 0x00BBGGRR, and an occurrence's
    //   is taken to be the same. FromColorRef ignores the top byte.
    // A feature that uses its part's colour reads back the part's COLORREF
    // with 0xFF in the top byte, so that number isn't ARGB.
    Rgb FromArgb(long colour);
    long ToArgb(const Rgb& colour, bool withAlpha);
    Rgb FromColorRef(long colour);
    long ToColorRef(const Rgb& colour);

    // "#RRGGBB", upper case.
    std::wstring HexText(const Rgb& colour);

    // Reads "#RRGGBB" or "RRGGBB", any case, with spaces round it. False if it isn't one.
    bool ParseHex(const std::wstring& text, Rgb& colour);

    // Black or white, whichever reads better on the colour.
    Rgb TextColourOn(const Rgb& colour);

    // The palette a first run starts with: kPaletteSize colours.
    constexpr size_t kPaletteSize = 24;
    std::vector<Rgb> DefaultPalette();

    // The palette as saved in palette.txt: one "#RRGGBB" a line. Loading keeps
    // the first kPaletteSize readable lines and fills any gap from the default.
    std::wstring SavePalette(const std::vector<Rgb>& palette);
    std::vector<Rgb> LoadPalette(const std::wstring& text);
}
