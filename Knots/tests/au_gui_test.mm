// Hosts the installed Knots Audio Unit like a DAW: instantiate, initialize, play a note and check it sounds,
// then open its Cocoa editor in a window, click the LFO drawer button and check the editor grows to the
// open height, and save pictures of both. Fails when the editor does not open, has no size, draws nothing,
// or does not grow. Usage: au_gui_test closed.png open.png
// SPDX-License-Identifier: MIT
#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#import <AudioUnit/AUCocoaUIView.h>
#include <cmath>
#include <cstdio>
#include <initializer_list>

static void pump(double sec) { [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:sec]]; }

// Picture of the window (or of the view, where screen capture is not allowed); counts dark pixels
// (knobs, selected buttons, text) and light ones (the panel).
static bool Capture(NSWindow* w, NSView* v, const char* path, long* dark, long* light) {
  NSBitmapImageRep* rep = nil;
  char cmd[512];
  snprintf(cmd, sizeof cmd, "screencapture -x -o -l %ld /tmp/knots_editor_cap.png", (long)[w windowNumber]);
  NSData* data = system(cmd) == 0 ? [NSData dataWithContentsOfFile:@"/tmp/knots_editor_cap.png"] : nil;
  if (data) rep = [NSBitmapImageRep imageRepWithData:data];
  if (!rep) {
    rep = [v bitmapImageRepForCachingDisplayInRect:v.bounds];
    [v cacheDisplayInRect:v.bounds toBitmapImageRep:rep];
    printf("capture: cacheDisplayInRect\n");
  }
  *dark = *light = 0;
  for (NSInteger y = 0; y < rep.pixelsHigh; y += 4)
    for (NSInteger x = 0; x < rep.pixelsWide; x += 4) {
      NSColor* c = [[rep colorAtX:x y:y] colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
      if (!c) continue;
      const double s = c.redComponent + c.greenComponent + c.blueComponent;
      if (s < 0.6) (*dark)++;
      if (s > 2.4) (*light)++;
    }
  if (path) {
    NSData* png = [rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
    [png writeToFile:[NSString stringWithUTF8String:path] atomically:YES];
    printf("saved %s (%ld x %ld)\n", path, (long)rep.pixelsWide, (long)rep.pixelsHigh);
  }
  return true;
}

int main(int argc, char** argv)
{
  @autoreleasepool {
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
    AudioComponentDescription d = { kAudioUnitType_MusicDevice, 'KnTs', 'Alts', 0, 0 };
    AudioComponent c = AudioComponentFindNext(nullptr, &d);
    if (!c) { printf("FAIL: Knots AU not found\n"); return 1; }
    AudioUnit au = nullptr;
    OSStatus e = AudioComponentInstanceNew(c, &au);
    printf("instance: %d\n", (int)e); if (e) return 1;
    UInt32 maxFrames = 512; AudioUnitSetProperty(au, kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global, 0, &maxFrames, sizeof maxFrames);
    e = AudioUnitInitialize(au); printf("initialize: %d\n", (int)e); if (e) return 1;

    // play middle C for one second; it must sound
    static float L[512], R[512];
    struct { AudioBufferList list; AudioBuffer second; } abl;
    AudioTimeStamp ts = {}; ts.mFlags = kAudioTimeStampSampleTimeValid;
    MusicDeviceMIDIEvent(au, 0x90, 60, 110, 0);
    double peak = 0;
    for (int i = 0; i < 94; i++) {
      abl.list.mNumberBuffers = 2;
      abl.list.mBuffers[0] = { 1, sizeof L, L }; abl.second = { 1, sizeof R, R };
      AudioUnitRenderActionFlags fl = 0;
      e = AudioUnitRender(au, &fl, &ts, 0, 512, &abl.list);
      if (e) { printf("FAIL: render %d\n", (int)e); return 1; }
      for (int k = 0; k < 512; k++) { if (!std::isfinite(L[k])) { printf("FAIL: not finite\n"); return 1; } peak = std::fmax(peak, std::fabs(L[k])); }
      ts.mSampleTime += 512;
    }
    printf("render: peak %.3f\n", peak);
    if (peak < 0.01) { printf("FAIL: a note gave no sound\n"); return 1; }

    // the editor, as Logic gets it
    AudioUnitCocoaViewInfo vi; UInt32 sz = sizeof vi;
    e = AudioUnitGetProperty(au, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0, &vi, &sz);
    if (e) { printf("FAIL: no CocoaUI property (%d)\n", (int)e); return 1; }
    NSURL* url = (__bridge NSURL*)vi.mCocoaAUViewBundleLocation;
    NSString* cls = (__bridge NSString*)vi.mCocoaAUViewClass[0];
    NSBundle* b = [NSBundle bundleWithURL:url];
    Class factoryClass = [b classNamed:cls];
    if (!factoryClass) { printf("FAIL: view factory class not found\n"); return 1; }
    id<AUCocoaUIBase> factory = [[factoryClass alloc] init];
    NSView* v = [factory uiViewForAudioUnit:au withSize:NSMakeSize(0, 0)];
    if (!v) { printf("FAIL: the AU returned no editor view\n"); return 1; }
    printf("view: %.0f x %.0f\n", v.frame.size.width, v.frame.size.height);
    if (std::fabs(v.frame.size.width - 1200) > 1 || std::fabs(v.frame.size.height - 816) > 1) { printf("FAIL: expected 1200 x 816 (100%%)\n"); return 1; }

    NSWindow* w = [[NSWindow alloc] initWithContentRect:v.frame styleMask:NSWindowStyleMaskTitled backing:NSBackingStoreBuffered defer:NO];
    [w setContentView:v];
    [w makeKeyAndOrderFront:nil];
    [NSApp activateIgnoringOtherApps:YES];
    pump(3.0);
    long dark = 0, light = 0;
    Capture(w, v, argc > 1 ? argv[1] : nullptr, &dark, &light);
    printf("closed: dark %ld, light %ld\n", dark, light);
    if (dark < 100 || light < 1000) { printf("FAIL: the editor drew (almost) nothing\n"); return 1; }

    // click "LFOs" (layout 85, 1041 from the top-left, at 100% = 0.75; the view may be flipped or not)
    NSView* target = v;
    while (target.subviews.count) target = target.subviews[0];
    const NSPoint inView = NSMakePoint(85 * 0.75, target.isFlipped ? 1041 * 0.75 : target.bounds.size.height - 1041 * 0.75);
    const NSPoint inWin = [target convertPoint:inView toView:nil];
    for (NSEventType t : { NSEventTypeLeftMouseDown, NSEventTypeLeftMouseUp }) {
      NSEvent* ev = [NSEvent mouseEventWithType:t location:inWin modifierFlags:0 timestamp:[[NSProcessInfo processInfo] systemUptime]
                                   windowNumber:w.windowNumber context:nil eventNumber:0 clickCount:1 pressure:1];
      [w sendEvent:ev];
      pump(0.2);
    }
    pump(2.0);
    printf("after the drawer button: view %.0f x %.0f\n", v.frame.size.width, v.frame.size.height);
    if (std::fabs(v.frame.size.height - 1128) > 1) { printf("FAIL: the LFO drawer did not open the window to 1128\n"); return 1; }
    [w setContentSize:v.frame.size];
    pump(1.0);
    Capture(w, v, argc > 2 ? argv[2] : nullptr, &dark, &light);
    printf("open: dark %ld, light %ld\n", dark, light);
    if (dark < 200) { printf("FAIL: the open drawer drew (almost) nothing\n"); return 1; }

    [w orderOut:nil];
    AudioUnitUninitialize(au);
    AudioComponentInstanceDispose(au);
    printf("editor OK\n");
  }
  return 0;
}
