// The LEAD DESK's picture: a Windows 95 PC showing a Frutiger Aero world.
//
// Owner, 2026-11-30: "make the window look like windows 95" -- then "i meant the little picture but thats good too add
// some frutiger aero type aesthetics", and his pick "Aero world in a 95 PC": the picture is a little Windows 95 screen
// (desktop icons, the taskbar) whose wallpaper is a glossy Frutiger Aero world. 177 x 203 pixels, drawn 2x with hard
// edges like the rest of Frost Chip's pictures: a beige monitor; its screen holds a blue sky with the sun's glow and its
// glint, clouds that drift, green hills, a lake, the glass ice castle, glossy bubbles that rise (more of them when
// the sound is loud) and a light ribbon across the sky whose edge is the sound's wave. CRAFT / PREV / NEXT / CHAOS sit
// on the monitor's plastic below the screen. The words on the screen (the icons' names, Start, the task, the clock)
// are not pixels: the view writes them as 13 pt text where wordAt() says, so the window's word checks weigh them.
// tools/picture_preview.mm draws frames of it without the plugin.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace aero {
enum { PW = 177, PH = 203 };
enum { SX = 8, SY = 8, SW = 161, SH = 128, TB = 12 };          // the screen (its taskbar is the bottom TB rows)
enum { DeskBottom = SY + SH - TB };                             // the first taskbar row
enum { LakeX = SX + 52, LakeY = SY + 104, LakeRX = 30, LakeRY = 7 };
enum { CastleX = SX + 106, CastleY = SY + 80 };                 // the castle's middle, where its walls meet the hill
enum { SunX = SX + SW - 22, SunY = SY + 16 };
enum { IconX = SX + 5, IconAY = SY + 5, IconBY = SY + 35 };     // the two desktop icons (16 x 16)
enum { StartX0 = SX + 2, StartX1 = SX + 37, TaskX0 = SX + 41, TaskX1 = SX + 106, TrayX0 = SX + SW - 40, TrayX1 = SX + SW - 3 };
enum { LedX = PW - 22, LedY = SY + SH + 7 };                     // the power light (5 x 2), in a socket one pixel round it
enum { BtnY0 = DeskBottom + 2, BtnY1 = SY + SH - 1 };           // the taskbar's buttons (inclusive rows)

static inline uint32_t px(int hex) { return 0xff000000u | ((hex >> 16) & 255) | (((hex >> 8) & 255) << 8) | ((hex & 255) << 16); }
static inline int unpx(uint32_t o) { return (int)((o & 255) << 16 | ((o >> 8) & 255) << 8 | ((o >> 16) & 255)); }
static inline int mixHex(int a, int b, double t) {
    t = std::max(0.0, std::min(1.0, t)); auto c = [&](int s) { return (int)std::lround(((a >> s) & 255) * (1 - t) + ((b >> s) & 255) * t) << s; };
    return c(16) | c(8) | c(0);
}
static inline double hsh(int a, int b = 0) { double x = std::sin(a * 12.9898 + b * 78.233 + 3.7) * 43758.547; return x - std::floor(x); }
static inline bool inScreen(int x, int y) { return x >= SX && x < SX + SW && y >= SY && y < SY + SH; }
static inline bool inDesk(int x, int y) { return x >= SX && x < SX + SW && y >= SY && y < DeskBottom; }

struct Base { uint32_t px[PW * PH]; bool sky[PW * PH]; bool open[PW * PH]; int win[12][2]; int nWin = 0; };
static inline void put(Base &B, int x, int y, int hex) { if (x >= 0 && x < PW && y >= 0 && y < PH) { B.px[y * PW + x] = px(hex); B.sky[y * PW + x] = false; } }
static inline void blendB(Base &B, int x, int y, int hex, double a) { if (x >= 0 && x < PW && y >= 0 && y < PH) B.px[y * PW + x] = px(mixHex(unpx(B.px[y * PW + x]), hex, a)); }
static void rect(Base &B, int x0, int y0, int x1, int y1, int hex) { for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) put(B, x, y, hex); }
static void tri(Base &B, int ax, int ay, int by, int halfW, int hex, int shadeHex) {   // apex (ax, ay), base row by
    for (int y = ay; y <= by; y++) { const int w = (int)std::lround(halfW * (double)(y - ay) / std::max(1, by - ay));
        for (int x = ax - w; x <= ax + w; x++) put(B, x, y, x > ax ? shadeHex : (x == ax - w ? 0xffffff : hex)); }
}
// a glossy ball, the Aero orb: light at the top, deep at the bottom, a white shine over its upper part
static void orb(Base &B, int cx, int cy, int r, int top, int bottom, int rim) {
    for (int y = cy - r; y <= cy + r; y++) for (int x = cx - r; x <= cx + r; x++) {
        const double d = std::hypot(x - cx, y - cy); if (d > r + 0.3) continue;
        int c = mixHex(top, bottom, (double)(y - cy + r) / (2 * r));
        if (d > r - 0.8) c = rim;
        else if (std::hypot((x - cx) / 1.0, (y - cy + r * 0.45) / 0.55) < r * 0.62) c = mixHex(c, 0xffffff, 0.55);   // the shine
        put(B, x, y, c); }
}
static void snowflake(Base &B, int cx, int cy, int r, int hex) {
    for (int k = -r; k <= r; k++) { put(B, cx + k, cy, hex); put(B, cx, cy + k, hex); }
    for (int k = -r + 1; k <= r - 1; k++) { put(B, cx + k, cy + k, hex); put(B, cx + k, cy - k, hex); }
}
// a raised 95 button (one pixel each side: white top-left, black bottom-right, grey inside that)
static void button95(Base &B, int x0, int y0, int x1, int y1, bool pressed) {
    rect(B, x0, y0, x1 + 1, y1 + 1, 0xc0c0c0);
    const int tl = pressed ? 0x000000 : 0xffffff, br = pressed ? 0xffffff : 0x000000;
    for (int x = x0; x <= x1; x++) { put(B, x, y0, tl); put(B, x, y1, br); }
    for (int y = y0; y <= y1; y++) { put(B, x0, y, tl); put(B, x1, y, br); }
    if (pressed) for (int y = y0 + 2; y < y1; y++) for (int x = x0 + 2; x < x1; x++) if ((x + y) % 2) put(B, x, y, 0xdfdfdf);   // the 95 task button held down
}
// a castle window: 4 x 5, a dark glass frame round a 2 x 3 inside that lights with the sound (frame() paints it)
static void window(Base &B, int x, int y) { rect(B, x - 1, y - 1, x + 3, y + 4, 0x1d4f8a); if (B.nWin < 12) { B.win[B.nWin][0] = x; B.win[B.nWin][1] = y; B.nWin++; } }

static const Base &base() {
    static Base B; static bool made = false; if (made) return B; made = true;
    // the monitor: beige plastic, lit from the top left
    for (int y = 0; y < PH; y++) for (int x = 0; x < PW; x++) { B.px[y * PW + x] = px(((x * 5 + y * 3) % 17) == 0 ? 0xd0c8b0 : 0xd8d1bb); B.sky[y * PW + x] = false; B.open[y * PW + x] = false; }
    for (int k = 0; k < 2; k++) { for (int x = k; x < PW - k; x++) { put(B, x, k, 0xf3efe2); put(B, x, PH - 1 - k, k ? 0xa49b85 : 0x7d765f); }
                                  for (int y = k; y < PH - k; y++) { put(B, k, y, 0xf3efe2); put(B, PW - 1 - k, y, k ? 0xa49b85 : 0x7d765f); } }
    // the screen sits in a recess: shadowed above and left, lit below and right, then the black glass edge
    for (int k = 3; k >= 1; k--) for (int y = SY - k; y < SY + SH + k; y++) for (int x = SX - k; x < SX + SW + k; x++) {
        const bool edge = x == SX - k || y == SY - k || x == SX + SW + k - 1 || y == SY + SH + k - 1; if (!edge) continue;
        if (k == 3) put(B, x, y, (x == SX - k || y == SY - k) ? 0x8f8770 : 0xf3efe2); else put(B, x, y, 0x161616); }
    // the wallpaper: the sky
    const int horizon = SY + 84;
    for (int y = SY; y < DeskBottom; y++) for (int x = SX; x < SX + SW; x++) {
        const double t = (double)(y - SY) / (horizon - SY);
        put(B, x, y, t < 0.55 ? mixHex(0x0a5fd0, 0x3fa6f2, t / 0.55) : mixHex(0x3fa6f2, 0xd2f3ff, (t - 0.55) / 0.45));
        B.sky[y * PW + x] = true; B.open[y * PW + x] = true; }
    // the sun's glow at the top right, with a four-point glint
    const int sunX = SunX, sunY = SunY;
    for (int y = SY; y < horizon; y++) for (int x = SX; x < SX + SW; x++) { const double d = std::hypot(x - sunX, y - sunY);
        const double a = d < 4.5 ? 1.0 : std::pow(std::max(0.0, 1 - d / 40), 2) * 0.8; if (a > 0) blendB(B, x, y, d < 7 ? 0xffffff : 0xfffbe2, a); }
    for (int k = 5; k < 20; k++) { const double a = 0.75 * (1 - (k - 5) / 15.0);
        blendB(B, sunX + k, sunY, 0xffffff, a); blendB(B, sunX - k, sunY, 0xffffff, a); blendB(B, sunX, sunY - k, 0xffffff, a); blendB(B, sunX, sunY + k, 0xffffff, a); }
    // the far hills, glossy green, lit along their tops
    for (int x = SX; x < SX + SW; x++) { const int top = SY + 70 + (int)std::lround(6 * std::sin(x * 0.05 + 1) + 3 * std::sin(x * 0.13));
        for (int y = top; y < DeskBottom; y++) { const double t = (double)(y - top) / 30;
            put(B, x, y, y - top == 0 ? 0xe2ffb8 : y - top < 3 ? mixHex(0xb8f57e, 0x8ce05c, (y - top) / 3.0) : mixHex(0x8ce05c, 0x46b83a, t)); B.open[y * PW + x] = true; } }
    // the glass ice castle on the far hill: keep, two towers, the middle tower, roofs, flag, gate
    const int cx = CastleX, gy = CastleY, ice = 0xc4ebff, lit = 0xf6feff, shade = 0x82c6ee, roof = 0xf0fbff, roofShade = 0xa7d6f2;
    auto block = [&](int x0, int y0, int x1, int y1) {
        for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) {
            int c = x < x0 + 2 ? lit : x >= x1 - 2 ? shade : ice;
            if (x >= x0 + 2 && x < x1 - 2 && ((x - y) % 9 + 9) % 9 < 2) c = mixHex(c, 0xffffff, 0.6);   // the glass's shine
            put(B, x, y, c); } };
    block(cx - 13, gy - 34, cx + 13, gy + 4); for (int x = cx - 13; x < cx + 13; x += 4) rect(B, x, gy - 37, x + 2, gy - 34, ice);
    block(cx - 22, gy - 46, cx - 14, gy + 4); block(cx + 14, gy - 46, cx + 22, gy + 4); block(cx - 6, gy - 52, cx + 6, gy - 34);
    tri(B, cx - 18, gy - 59, gy - 46, 6, roof, roofShade); tri(B, cx + 18, gy - 59, gy - 46, 6, roof, roofShade); tri(B, cx, gy - 68, gy - 52, 8, roof, roofShade);
    rect(B, cx, gy - 76, cx + 1, gy - 68, 0x2c4a70); rect(B, cx + 1, gy - 76, cx + 7, gy - 72, 0xffffff); rect(B, cx + 1, gy - 73, cx + 7, gy - 72, 0xd0ecff);
    rect(B, cx - 4, gy - 8, cx + 4, gy + 4, 0x1d4f8a); rect(B, cx - 3, gy - 10, cx + 3, gy - 8, 0x1d4f8a);
    for (int wx : {cx - 9, cx - 1, cx + 7}) window(B, wx, gy - 26);
    window(B, cx - 19, gy - 38); window(B, cx + 17, gy - 38); window(B, cx - 19, gy - 22); window(B, cx + 17, gy - 22); window(B, cx - 1, gy - 46);
    window(B, cx - 5, gy - 14); window(B, cx + 3, gy - 14);
    // the near hill, greener and glossier, with the lake cut into it
    for (int x = SX; x < SX + SW; x++) { const int top = SY + 90 + (int)std::lround(5 * std::sin(x * 0.045) + 2 * std::sin(x * 0.17 + 2));
        for (int y = top; y < DeskBottom; y++) { const double t = (double)(y - top) / 24;
            int c = mixHex(0x63d244, 0x249632, t); if (y - top == 0) c = 0xd8ffa8; else if (y - top < 4) c = mixHex(c, 0xffffff, 0.28 * (4 - (y - top)) / 3);
            put(B, x, y, c); B.open[y * PW + x] = true; } }
    for (int y = LakeY - LakeRY; y <= LakeY + LakeRY; y++) for (int x = LakeX - LakeRX; x <= LakeX + LakeRX; x++) {
        const double e = std::pow((x - LakeX) / (double)LakeRX, 2) + std::pow((y - LakeY) / (double)LakeRY, 2); if (e > 1) continue;
        put(B, x, y, e > 0.82 && y > LakeY ? 0xe6f8ff : mixHex(0x7fd6ff, 0x1a7fd2, (double)(y - LakeY + LakeRY) / (2 * LakeRY))); B.open[y * PW + x] = true; }
    // the desktop icons: MY PC (a little beige PC) and FROST (an Aero orb with a snowflake); their names are text
    { const int x = IconX, y = IconAY;
      rect(B, x + 1, y, x + 15, y + 11, 0x404040); rect(B, x + 2, y + 1, x + 14, y + 10, 0xd8d1bb); rect(B, x + 3, y + 2, x + 13, y + 9, 0x101010);
      rect(B, x + 4, y + 3, x + 12, y + 8, 0x008080); rect(B, x + 4, y + 3, x + 8, y + 4, 0x6fd0d0);
      rect(B, x + 5, y + 11, x + 11, y + 13, 0x404040); rect(B, x + 6, y + 11, x + 10, y + 12, 0xd8d1bb);
      rect(B, x + 1, y + 13, x + 15, y + 16, 0x404040); rect(B, x + 2, y + 13, x + 14, y + 15, 0xd8d1bb); }
    orb(B, IconX + 8, IconBY + 8, 7, 0x9fe6ff, 0x1678d8, 0x0b4f9a); snowflake(B, IconX + 8, IconBY + 9, 4, 0xffffff);
    // the taskbar: grey, a white line along its top, Start (an orb), the held-down FROST CHIP task, the clock's tray
    rect(B, SX, DeskBottom, SX + SW, SY + SH, 0xc0c0c0); for (int x = SX; x < SX + SW; x++) put(B, x, DeskBottom, 0xdfdfdf), put(B, x, DeskBottom + 1, 0xffffff);
    button95(B, StartX0, BtnY0, StartX1, BtnY1, false); orb(B, StartX0 + 6, (BtnY0 + BtnY1) / 2, 3, 0x9fe6ff, 0x1678d8, 0x0b4f9a);
    button95(B, TaskX0, BtnY0, TaskX1, BtnY1, true);
    { const int x = TaskX0 + 3, y = (BtnY0 + BtnY1) / 2 - 3; rect(B, x + 1, y + 1, x + 6, y + 6, 0x202020); for (int k : {2, 4}) { put(B, x, y + k, 0x808080); put(B, x + 6, y + k, 0x808080); } put(B, x + 2, y + 2, 0xffffff); }
    for (int x = TrayX0; x <= TrayX1; x++) { put(B, x, BtnY0, 0x808080); put(B, x, BtnY1, 0xffffff); }
    for (int y = BtnY0; y <= BtnY1; y++) { put(B, TrayX0, y, 0x808080); put(B, TrayX1, y, 0xffffff); }
    // below the screen: a little glossy badge with the snowflake (CRAFT and the rest stand under it)
    orb(B, PW / 2, SY + SH + 8, 3, 0x9fe6ff, 0x1678d8, 0x0b4f9a);
    rect(B, LedX - 1, LedY - 1, LedX + 6, LedY + 3, 0x3a3528);              // the power light's dark socket
    for (int x = LedX - 1; x < LedX + 6; x++) put(B, x, LedY + 3, 0xf3efe2);
    for (int x = SX; x < SX + SW; x++) for (int y = SY; y < SY + SH; y++) if (!inDesk(x, y)) B.open[y * PW + x] = false;
    for (int y = IconAY; y < IconBY + 16; y++) for (int x = IconX; x < IconX + 16; x++) { B.open[y * PW + x] = false; B.sky[y * PW + x] = false; }
    return B;
}

static inline void blend(uint32_t *out, int x, int y, int hex, double a) { if (x >= 0 && x < PW && y >= 0 && y < PH && a > 0) out[y * PW + x] = px(mixHex(unpx(out[y * PW + x]), hex, a)); }

// light ADDED to what is there (a screen blend): it brightens the sky instead of tinting it grey
static inline void glow(uint32_t *out, int x, int y, int hex, double a) {
    if (x < 0 || x >= PW || y < 0 || y >= PH || a <= 0) return; const int c = unpx(out[y * PW + x]);
    auto ch = [&](int s) { const int a0 = (c >> s) & 255, b0 = (hex >> s) & 255; return 255 - (255 - a0) * (255 - b0) / 255; };
    out[y * PW + x] = px(mixHex(c, ch(16) << 16 | ch(8) << 8 | ch(0), std::min(1.0, a))); }
// how loud, 0..1, from the scope's RMS in dB: -45 dB is nothing, -15 dB is all (a FROST LEAD sound sits at -21 dB, ~0.8)
static inline double loudness(double level) { return std::max(0.0, std::min(1.0, (20 * std::log10(std::max(level, 1e-6)) + 45) / 30)); }

// one frame: `wave` = the newest sound, -1..1 (80 values), `level` = its RMS, `t` seconds
static void frame(uint32_t *out, const float *wave, double level, double t) {
    const Base &B = base(); std::copy(B.px, B.px + PW * PH, out);
    const double loud = loudness(level);
    // the light ribbon (first, so the clouds and the castle stand in front of it): a white line of light whose shape is
    // the sound's wave, smoothed, with a soft aqua glow on both sides and a sheet of light hanging under it; a fainter
    // ribbon follows it. Brighter, and its wave taller, the louder the sound.
    float sm[80]; for (int i = 0; i < 80; i++) { double sum = 0, wt = 0; for (int j = i - 5; j <= i + 5; j++) if (j >= 0 && j < 80) { const double k = 6 - std::abs(j - i); sum += wave[j] * k; wt += k; } sm[i] = (float)(sum / wt); }
    for (int pass = 0; pass < 2; pass++) {
        const double a = (pass ? 0.6 : 1) * (0.3 + 0.7 * loud);
        for (int x = SX; x < SX + SW; x++) {
            const double f = (x - SX) * 79.0 / (SW - 1); const int i0 = (int)f, i1 = std::min(79, i0 + 1);
            const double w = sm[i0] + (sm[i1] - sm[i0]) * (f - i0);
            const double c = SY + 22 + pass * 6 + 5 * std::sin(x * 0.04 + t * 0.6 - pass * 1.1) + 11 * w * (0.25 + 0.75 * loud);
            const double width = pass ? 5 : 8;                                                        // the band's body below its edge
            for (int y = (int)c - 4; y <= (int)(c + width + 8); y++) { if (!inDesk(x, y) || !B.sky[y * PW + x]) continue;
                const double d = y - c;
                if (d >= -0.5 && d < 1.5) glow(out, x, y, 0xffffff, (pass ? 0.6 : 0.95) * a);               // the bright edge, 2 px
                else if (d < 0) glow(out, x, y, 0xb8fbff, a * 0.5 * std::exp(-d * d / 2.5));                // a glow above it
                else if (d < width) glow(out, x, y, mixHex(0xc8fcff, 0xd8ffc0, d / width), a * (0.5 - 0.15 * d / width));   // the translucent body
                else glow(out, x, y, 0xd8ffc0, a * 0.3 * std::exp(-(d - width) / 3.0)); } }                 // fading out below
    }
    // clouds drift slowly to the right behind the castle
    for (int k = 0; k < 6; k++) {
        const double w = SW + 50, cxk = SX - 25 + std::fmod(hsh(k, 21) * w + t * (0.8 + 0.5 * k), w), cyk = SY + 46 + hsh(k, 22) * 12;
        for (int b = 0; b < 4; b++) { const double bx = cxk + (b - 1.5) * 5, by = cyk - (b == 1 || b == 2 ? 3 : 0), r = b == 1 || b == 2 ? 5 : 3.5;
            for (int y = (int)(by - r); y <= (int)(by + r); y++) for (int x = (int)(bx - r); x <= (int)(bx + r); x++) {
                if (!inDesk(x, y) || !B.sky[y * PW + x] || std::hypot(x - bx, y - by) > r) continue;
                out[y * PW + x] = px(y > cyk + 1 ? 0xdcefff : 0xffffff); } } }
    // the lake glitters
    for (int k = 0; k < 9; k++) { const int y = LakeY - LakeRY + 2 + (int)(hsh(k, 31) * (2 * LakeRY - 4));
        const int x = LakeX - LakeRX + (int)std::fmod(hsh(k, 32) * 2 * LakeRX + t * (2 + k % 3), 2.0 * LakeRX);
        for (int d = 0; d < 3; d++) { const double e = std::pow((x + d - LakeX) / (double)LakeRX, 2) + std::pow((y - LakeY) / (double)LakeRY, 2); if (e < 0.8) blend(out, x + d, y, 0xffffff, 0.7); } }
    // the castle's windows: dark glass when it is quiet; with the sound their insides light white inside the dark frame
    // (a lit window is a bright core in a dark ring, so it shows on the white walls)
    for (int i = 0; i < B.nWin; i++) { const int g = mixHex(0x1d4f8a, 0xffffff, std::min(1.0, 0.05 + 1.1 * loud + 0.06 * std::sin(t * 3 + i)));
        for (int y = 0; y < 3; y++) for (int x = 0; x < 2; x++) out[(B.win[i][1] + y) * PW + B.win[i][0] + x] = px(g); }
    // glossy bubbles rise from the hills; the louder the sound, the more of them
    // (bubble k shows from loudness (k - 5) / 11 and fades in and out over a step, so none blinks out in mid-air)
    for (int k = 0; k < 16; k++) { const double vis = std::max(0.0, std::min(1.0, 5 + 11 * loud - k)); if (vis <= 0) continue;
        const int r = 2 + (int)(hsh(k, 11) * 5); const double sp = 5 + 7 * hsh(k, 13), span = DeskBottom - SY + 2.0 * r;
        const double bx = SX + 6 + hsh(k, 12) * (SW - 12) + 2.5 * std::sin(t * 1.1 + k), by = DeskBottom + r - std::fmod(hsh(k, 14) * span + t * sp, span);
        for (int y = (int)(by - r - 1); y <= (int)(by + r + 1); y++) for (int x = (int)(bx - r - 1); x <= (int)(bx + r + 1); x++) {
            if (!inDesk(x, y) || !B.open[y * PW + x]) continue;
            const double d = std::hypot(x - bx, y - by); if (d > r + 0.4) continue;
            if (d > r - 0.7) blend(out, x, y, 0xffffff, 0.8 * vis);
            else blend(out, x, y, 0xe8fbff, 0.18 * vis);
            if (std::hypot(x - (bx - r * 0.4), y - (by - r * 0.4)) < std::max(0.8, r * 0.33)) blend(out, x, y, 0xffffff, 0.95 * vis);
            else if (r > 3 && std::hypot(x - (bx + r * 0.45), y - (by + r * 0.45)) < 0.9) blend(out, x, y, 0x9ff0ff, 0.5 * vis); } }
    // the 95 arrow pointer, wandering slowly about the hills
    { static const char *arrow[12] = {"X", "XX", "XWX", "XWWX", "XWWWX", "XWWWWX", "XWWWWWX", "XWWWWWWX", "XWWWXXXX", "XWXWX", "XX XWX", "X  XWX"};
      const int ax = (int)std::lround(SX + 118 + 20 * std::sin(t * 0.37)), ay = (int)std::lround(SY + 92 + 8 * std::sin(t * 0.23 + 1));
      for (int r = 0; r < 12; r++) for (int c = 0; arrow[r][c]; c++) if (arrow[r][c] != ' ' && inDesk(ax + c, ay + r)) out[(ay + r) * PW + ax + c] = px(arrow[r][c] == 'X' ? 0x000000 : 0xffffff); }
    // the glass of the screen: a soft sheen from the top left, and the tube's rounded corners
    for (int y = SY; y < SY + SH; y++) for (int x = SX; x < SX + SW; x++) { const double d = (x - SX) + (y - SY) * 1.4; if (d < 80) blend(out, x, y, 0xffffff, 0.12 * (1 - d / 80)); }
    const int rc = 4;
    for (int cy = 0; cy < 2; cy++) for (int cxx = 0; cxx < 2; cxx++) for (int dy = 0; dy < rc; dy++) for (int dx = 0; dx < rc; dx++) {
        if (std::hypot(rc - 0.5 - dx, rc - 0.5 - dy) <= rc) continue;
        const int x = cxx ? SX + SW - 1 - dx : SX + dx, y = cy ? SY + SH - 1 - dy : SY + dy; out[y * PW + x] = px(0x161616); }
    // the power light in its dark socket under the screen: dark green when quiet, white-hot while the sound plays
    for (int y = LedY; y < LedY + 2; y++) for (int x = LedX; x < LedX + 5; x++) out[y * PW + x] = px(mixHex(0x1f3a1f, 0xf4fff0, 0.1 + 0.9 * loud));
}

// where the view writes the screen's words, in picture pixels: the middle of each word's row and its x span
struct Word { const char *text; double x0, x1, y; int align; bool bold; bool box; };
static inline Word wordAt(int k) {
    switch (k) {
    case 0: return {"MY PC", IconX - 6.0, IconX + 22.0, IconAY + 21.5, 0, false, true};
    case 1: return {"FROST", IconX - 6.0, IconX + 22.0, IconBY + 21.5, 0, false, true};
    case 2: return {"Start", StartX0 + 11.0, StartX1 - 1.0, (BtnY0 + BtnY1) / 2.0 + 0.5, -1, true, false};
    case 3: return {"FROST CHIP", TaskX0 + 11.0, TaskX1 - 2.0, (BtnY0 + BtnY1) / 2.0 + 0.5, -1, true, false};
    default: return {"", TrayX0 + 1.0, TrayX1 - 1.0, (BtnY0 + BtnY1) / 2.0 + 0.5, 0, false, false};   // the clock: the view fills the time in
    }
}
enum { kWords = 5 };
}   // namespace aero
