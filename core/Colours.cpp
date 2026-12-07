// Colours.cpp : colours for the Colours command. See Colours.h.

#include "Colours.h"

#include <cwctype>

namespace sketchcore
{
    namespace
    {
        int HexDigit(wchar_t c)
        {
            if (c >= L'0' && c <= L'9')
                return c - L'0';
            if (c >= L'a' && c <= L'f')
                return c - L'a' + 10;
            if (c >= L'A' && c <= L'F')
                return c - L'A' + 10;
            return -1;
        }

        std::wstring Trim(const std::wstring& text)
        {
            size_t first = 0;
            size_t last = text.size();
            while (first < last && std::iswspace(text[first]))
                ++first;
            while (last > first && std::iswspace(text[last - 1]))
                --last;
            return text.substr(first, last - first);
        }
    }

    Rgb FromArgb(long colour)
    {
        const unsigned long value = static_cast<unsigned long>(colour);
        Rgb rgb;
        rgb.r = static_cast<std::uint8_t>((value >> 16) & 0xFF);
        rgb.g = static_cast<std::uint8_t>((value >> 8) & 0xFF);
        rgb.b = static_cast<std::uint8_t>(value & 0xFF);
        return rgb;
    }

    long ToArgb(const Rgb& colour, bool withAlpha)
    {
        const unsigned long value = (withAlpha ? 0xFF000000ul : 0ul) | (static_cast<unsigned long>(colour.r) << 16) |
            (static_cast<unsigned long>(colour.g) << 8) | static_cast<unsigned long>(colour.b);
        return static_cast<long>(value);
    }

    Rgb FromColorRef(long colour)
    {
        const unsigned long value = static_cast<unsigned long>(colour);
        Rgb rgb;
        rgb.r = static_cast<std::uint8_t>(value & 0xFF);
        rgb.g = static_cast<std::uint8_t>((value >> 8) & 0xFF);
        rgb.b = static_cast<std::uint8_t>((value >> 16) & 0xFF);
        return rgb;
    }

    long ToColorRef(const Rgb& colour)
    {
        return static_cast<long>(colour.r) | (static_cast<long>(colour.g) << 8) | (static_cast<long>(colour.b) << 16);
    }

    std::wstring HexText(const Rgb& colour)
    {
        const wchar_t* digits = L"0123456789ABCDEF";
        std::wstring text = L"#";
        for (std::uint8_t part : { colour.r, colour.g, colour.b })
        {
            text += digits[part >> 4];
            text += digits[part & 0xF];
        }
        return text;
    }

    bool ParseHex(const std::wstring& text, Rgb& colour)
    {
        std::wstring t = Trim(text);
        if (!t.empty() && t[0] == L'#')
            t.erase(0, 1);
        if (t.size() != 6)
            return false;
        int values[6];
        for (size_t i = 0; i < 6; ++i)
        {
            values[i] = HexDigit(t[i]);
            if (values[i] < 0)
                return false;
        }
        colour.r = static_cast<std::uint8_t>(values[0] * 16 + values[1]);
        colour.g = static_cast<std::uint8_t>(values[2] * 16 + values[3]);
        colour.b = static_cast<std::uint8_t>(values[4] * 16 + values[5]);
        return true;
    }

    Rgb TextColourOn(const Rgb& colour)
    {
        // Rec. 601 luma; the middle goes to black.
        const int luma = (299 * colour.r + 587 * colour.g + 114 * colour.b) / 1000;
        return luma >= 128 ? Rgb{ 0, 0, 0 } : Rgb{ 255, 255, 255 };
    }

    std::vector<Rgb> DefaultPalette()
    {
        // Three rows of eight: greys and metals, strong colours, pale colours.
        return {
            { 255, 255, 255 }, { 192, 192, 192 }, { 128, 128, 128 }, { 64, 64, 64 },
            { 0, 0, 0 },       { 176, 141, 87 },  { 184, 115, 51 },  { 212, 175, 55 },
            { 220, 30, 30 },   { 240, 120, 0 },   { 250, 210, 0 },   { 40, 160, 40 },
            { 0, 150, 150 },   { 30, 90, 210 },   { 110, 50, 170 },  { 210, 50, 150 },
            { 250, 170, 170 }, { 255, 205, 150 }, { 255, 240, 160 }, { 180, 230, 170 },
            { 170, 230, 230 }, { 170, 200, 245 }, { 210, 185, 240 }, { 245, 190, 220 },
        };
    }

    std::wstring SavePalette(const std::vector<Rgb>& palette)
    {
        std::wstring text;
        for (const Rgb& colour : palette)
        {
            text += HexText(colour);
            text += L"\r\n";
        }
        return text;
    }

    std::vector<Rgb> LoadPalette(const std::wstring& text)
    {
        std::vector<Rgb> palette;
        size_t start = 0;
        while (start <= text.size() && palette.size() < kPaletteSize)
        {
            size_t end = text.find_first_of(L"\r\n", start);
            if (end == std::wstring::npos)
                end = text.size();
            Rgb colour;
            if (ParseHex(text.substr(start, end - start), colour))
                palette.push_back(colour);
            start = end + 1;
        }
        const std::vector<Rgb> defaults = DefaultPalette();
        while (palette.size() < kPaletteSize)
            palette.push_back(defaults[palette.size()]);
        return palette;
    }
}
