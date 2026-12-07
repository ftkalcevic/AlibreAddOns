// ColourTests.cpp : tests for Colours. These run without Alibre.

#include <doctest/doctest.h>

#include "Colours.h"

using namespace sketchcore;

TEST_CASE("feature colours are read and written as 0xAARRGGBB")
{
    const Rgb colour = FromArgb(static_cast<long>(0xFF9632D2u));
    CHECK(colour.r == 0x96);
    CHECK(colour.g == 0x32);
    CHECK(colour.b == 0xD2);
    CHECK(FromArgb(0x00336699) == Rgb{ 0x33, 0x66, 0x99 });
    CHECK(static_cast<unsigned long>(ToArgb(Rgb{ 0xD2, 0x32, 0x96 }, true)) == 0xFFD23296ul);
    CHECK(ToArgb(Rgb{ 0xD2, 0x32, 0x96 }, false) == 0x00D23296);
    CHECK(FromArgb(ToArgb(Rgb{ 1, 2, 3 }, true)) == Rgb{ 1, 2, 3 });
    CHECK(FromArgb(ToArgb(Rgb{ 255, 0, 0 }, false)) == Rgb{ 255, 0, 0 });
}

TEST_CASE("part colours are read and written as 0x00BBGGRR")
{
    const Rgb colour = FromColorRef(0x00336699);
    CHECK(colour == Rgb{ 0x99, 0x66, 0x33 });
    CHECK(ToColorRef(colour) == 0x00336699);
    CHECK(ToColorRef(Rgb{ 255, 0, 0 }) == 0x000000FF);
    CHECK(FromColorRef(static_cast<long>(0xFF0000FFu)) == Rgb{ 255, 0, 0 });
}

TEST_CASE("hex text goes both ways")
{
    CHECK(HexText(Rgb{ 255, 128, 0 }) == L"#FF8000");
    Rgb colour;
    REQUIRE(ParseHex(L"  #ff8000 ", colour));
    CHECK(colour == Rgb{ 255, 128, 0 });
    REQUIRE(ParseHex(L"0A0b0C", colour));
    CHECK(colour == Rgb{ 10, 11, 12 });
    CHECK_FALSE(ParseHex(L"#FF80", colour));
    CHECK_FALSE(ParseHex(L"#GG8000", colour));
    CHECK_FALSE(ParseHex(L"", colour));
}

TEST_CASE("text on a swatch is black on pale colours and white on dark ones")
{
    CHECK(TextColourOn(Rgb{ 255, 255, 255 }) == Rgb{ 0, 0, 0 });
    CHECK(TextColourOn(Rgb{ 250, 210, 0 }) == Rgb{ 0, 0, 0 });
    CHECK(TextColourOn(Rgb{ 0, 0, 0 }) == Rgb{ 255, 255, 255 });
    CHECK(TextColourOn(Rgb{ 30, 90, 210 }) == Rgb{ 255, 255, 255 });
}

TEST_CASE("the palette saves and loads")
{
    REQUIRE(DefaultPalette().size() == kPaletteSize);

    std::vector<Rgb> palette = DefaultPalette();
    palette[3] = Rgb{ 1, 2, 3 };
    CHECK(LoadPalette(SavePalette(palette)) == palette);

    // Bad lines are skipped, and a short file is filled from the default.
    const std::vector<Rgb> loaded = LoadPalette(L"#010203\nnot a colour\n\n#040506");
    REQUIRE(loaded.size() == kPaletteSize);
    CHECK(loaded[0] == Rgb{ 1, 2, 3 });
    CHECK(loaded[1] == Rgb{ 4, 5, 6 });
    CHECK(loaded[2] == DefaultPalette()[2]);
    CHECK(LoadPalette(L"") == DefaultPalette());
}
