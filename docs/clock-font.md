# Clock font

firmware/main/energy_clock_112.c contains native-size Montserrat Medium glyphs
for 0123456789:-, rendered at 112 px with 4-bit grayscale antialiasing. The
clock uses this font directly, without an LVGL scale transform.

The source font is Montserrat Medium, bundled with pinned LVGL 9.6.0~1. Its
SHA-256 is 421f26b23e2be6b98373d32acd3cb2897b154d4bf0a77d26534ce476e4cbed53.
firmware/main/Montserrat-OFL.txt retains the copyright and SIL Open Font
License notice. No font file is fetched at runtime.

The generated C source is included, so ordinary builds do not need Node.js.
The glyph subset's visible line height is about 81 px; 112 px is the font's em
size. All 1,440 HH:MM strings fit inside the clock ring.
