// Draws the LEAD DESK's picture (au/desk_picture.h) to PNGs at the size the window shows it (2x), with its words, for
// looking at it without the plugin. Frames: quiet (no sound), playing (a FROST LEAD sound's level, -21 dB), loud (-10 dB).
// Build: clang++ -std=c++17 -O1 -fobjc-arc -arch arm64 -x objective-c++ tools/picture_preview.mm -framework Cocoa -o build/picture_preview
// Run:   ./build/picture_preview <out-prefix>        or   ./build/picture_preview video <sound.f32> <frames-dir>
#import <Cocoa/Cocoa.h>
#include <cmath>
#include <string>
#include <vector>
#include "../au/desk_picture.h"

static NSFont *font(bool bold) { return [NSFont fontWithName:bold ? @"Tahoma-Bold" : @"MicrosoftSansSerif" size:13] ?: [NSFont systemFontOfSize:13]; }

static void drawFrame(const char *path, double level, double t, const float *wave, bool quietLog = true);
static void draw(const char *path, double level, double t, bool sine) {
    float wave[80]; for (int i = 0; i < 80; i++) wave[i] = sine ? (float)(std::sin(i * 0.31) * 0.8 + std::sin(i * 0.9) * 0.2) : 0.f;
    drawFrame(path, level, t, wave, false);
}
static void drawFrame(const char *path, double level, double t, const float *wave, bool quietLog) {
    static uint32_t buf[aero::PW * aero::PH]; aero::frame(buf, wave, level, t);
    const int W = aero::PW * 2, H = aero::PH * 2;
    NSBitmapImageRep *rep = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nullptr pixelsWide:W * 2 pixelsHigh:H * 2 bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:0 bitsPerPixel:0];
    rep.size = NSMakeSize(W, H);
    [NSGraphicsContext saveGraphicsState]; NSGraphicsContext *gc = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep]; [NSGraphicsContext setCurrentContext:gc];
    CGContextRef g = gc.CGContext;
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGDataProviderRef dp = CGDataProviderCreateWithData(nullptr, buf, sizeof buf, nullptr);
    CGImageRef img = CGImageCreate(aero::PW, aero::PH, 8, 32, aero::PW * 4, cs, (CGBitmapInfo)kCGImageAlphaNoneSkipLast, dp, nullptr, false, kCGRenderingIntentDefault);
    CGContextSetInterpolationQuality(g, kCGInterpolationNone); CGContextDrawImage(g, CGRectMake(0, 0, W, H), img);
    CGImageRelease(img); CGDataProviderRelease(dp); CGColorSpaceRelease(cs);
    // the words, flipped to the picture's top-down rows
    for (int k = 0; k < aero::kWords; k++) {
        aero::Word w = aero::wordAt(k); NSString *s = k == aero::kWords - 1 ? @"6:42 PM" : @(w.text);
        NSDictionary *at = @{NSFontAttributeName: font(w.bold), NSForegroundColorAttributeName: w.box ? NSColor.whiteColor : NSColor.blackColor};
        const NSSize sz = [s sizeWithAttributes:at]; const double x0 = w.x0 * 2, x1 = w.x1 * 2, cy = H - w.y * 2;
        const double x = w.align < 0 ? x0 : (x0 + x1 - sz.width) / 2;
        if (w.box) { [[NSColor colorWithSRGBRed:0 green:0.5 blue:0.5 alpha:1] setFill]; NSRectFill(NSMakeRect(x - 2, cy - sz.height / 2, sz.width + 4, sz.height)); }
        [s drawAtPoint:NSMakePoint(x, cy - sz.height / 2) withAttributes:at];
        if (sz.width > x1 - x0 + 0.5) printf("  CUT: %s (%.0f > %.0f)\n", s.UTF8String, sz.width, x1 - x0);
    }
    [NSGraphicsContext restoreGraphicsState];
    [[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:@(path) atomically:YES];
    if (!quietLog) printf("wrote %s\n", path);
}

// video <sound.f32 (mono, 48 kHz)> <frames-dir>: one PNG per tick of the window (12 a second), the picture fed the way
// ChipDesk feeds it: level = RMS of the last 2048 samples, wave = 80 points 8 apart over the last 640, scaled to peak 1
static int video(const char *f32, const std::string &dir) {
    FILE *f = fopen(f32, "rb"); if (!f) return 1; std::vector<float> a; float b[4096]; size_t n;
    while ((n = fread(b, 4, 4096, f)) > 0) a.insert(a.end(), b, b + n); fclose(f);
    const double fs = 48000; const int frames = (int)(a.size() / fs * 12);
    for (int k = 0; k < frames; k++) {
        const long end = (long)((k + 1) * fs / 12); double s = 0; for (long i = end - 2048; i < end; i++) { const double x = i >= 0 && i < (long)a.size() ? a[i] : 0; s += x * x; }
        float wave[80]; double pk = 1e-4; for (int i = 0; i < 80; i++) { const long j = end - 640 + i * 8; wave[i] = j >= 0 && j < (long)a.size() ? a[j] : 0; pk = std::max(pk, (double)std::fabs(wave[i])); }
        for (float &w : wave) w = (float)(w / pk);
        char p[1024]; snprintf(p, sizeof p, "%s/f%04d.png", dir.c_str(), k);
        drawFrame(p, std::sqrt(s / 2048), k / 12.0, wave);
    }
    printf("%d frames\n", frames); return 0;
}

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc > 3 && std::string(argv[1]) == "video") return video(argv[2], argv[3]);
        std::string pre = argc > 1 ? argv[1] : "picture";
        draw((pre + "-quiet.png").c_str(), 0, 3, false);
        draw((pre + "-playing.png").c_str(), 0.09, 3, true);     // a FROST LEAD sound's level, -21 dB
        draw((pre + "-loud.png").c_str(), 0.3, 4, true);
    }
}
