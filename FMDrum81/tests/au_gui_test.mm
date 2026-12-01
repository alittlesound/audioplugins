// Hosts the installed FMDrum81 Audio Unit like a DAW: instantiate, initialize, render, then ask for
// its Cocoa editor, show it in a window and save a picture of it. Fails when the editor does not
// open, has no size, or draws nothing. Usage: au_gui_test out.png
// SPDX-License-Identifier: GPL-3.0-only
#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#import <AudioUnit/AUCocoaUIView.h>
#include <cstdio>

static void pump(double sec) { [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:sec]]; }

int main(int argc, char** argv)
{
  @autoreleasepool {
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
    AudioComponentDescription d = { kAudioUnitType_MusicDevice, 'Fm81', 'Alts', 0, 0 };
    AudioComponent c = AudioComponentFindNext(nullptr, &d);
    if (!c) { printf("FAIL: FMDrum81 AU not found\n"); return 1; }
    AudioUnit au = nullptr;
    OSStatus e = AudioComponentInstanceNew(c, &au);
    printf("instance: %d\n", (int)e); if (e) return 1;
    UInt32 sz = 0;
    UInt32 maxFrames = 512; AudioUnitSetProperty(au, kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global, 0, &maxFrames, sizeof maxFrames);
    e = AudioUnitInitialize(au); printf("initialize: %d\n", (int)e); if (e) return 1;

    // render one second from every output bus, the way a host pulls a multi-output instrument
    UInt32 nBuses = 1; sz = sizeof nBuses;
    AudioUnitGetProperty(au, kAudioUnitProperty_ElementCount, kAudioUnitScope_Output, 0, &nBuses, &sz);
    printf("output buses: %u\n", (unsigned)nBuses);
    for (UInt32 bus = 0; bus < nBuses; bus++) {
      AudioStreamBasicDescription f = {}; UInt32 fsz = sizeof f;
      AudioUnitGetProperty(au, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, bus, &f, &fsz);
      printf("  bus %u: %u channels\n", (unsigned)bus, (unsigned)f.mChannelsPerFrame);
    }
    static float L[512], R[512];
    struct { AudioBufferList list; AudioBuffer second; } abl;
    AudioTimeStamp ts = {}; ts.mFlags = kAudioTimeStampSampleTimeValid;
    for (int i = 0; i < 94; i++) {
      for (UInt32 bus = 0; bus < nBuses; bus++) {
        abl.list.mNumberBuffers = 2;
        abl.list.mBuffers[0] = { 1, sizeof L, L }; abl.second = { 1, sizeof R, R };
        AudioUnitRenderActionFlags fl = 0;
        e = AudioUnitRender(au, &fl, &ts, bus, 512, &abl.list);
        if (e) { printf("FAIL: render bus %u: %d\n", (unsigned)bus, (int)e); return 1; }
      }
      ts.mSampleTime += 512;
    }
    printf("render: ok\n");

    // the editor, as Logic gets it
    AudioUnitCocoaViewInfo vi; sz = sizeof vi;
    e = AudioUnitGetProperty(au, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0, &vi, &sz);
    if (e) { printf("FAIL: no CocoaUI property (%d)\n", (int)e); return 1; }
    NSURL* url = (__bridge NSURL*)vi.mCocoaAUViewBundleLocation;
    NSString* cls = (__bridge NSString*)vi.mCocoaAUViewClass[0];
    printf("view bundle %s class %s\n", url.path.UTF8String, cls.UTF8String);
    NSBundle* b = [NSBundle bundleWithURL:url];
    Class factoryClass = [b classNamed:cls];
    if (!factoryClass) { printf("FAIL: view factory class not found\n"); return 1; }
    id<AUCocoaUIBase> factory = [[factoryClass alloc] init];
    NSView* v = [factory uiViewForAudioUnit:au withSize:NSMakeSize(0, 0)];
    if (!v) { printf("FAIL: the AU returned no editor view\n"); return 1; }
    printf("view: %.0f x %.0f\n", v.frame.size.width, v.frame.size.height);
    if (v.frame.size.width < 100 || v.frame.size.height < 100) { printf("FAIL: editor view has no size\n"); return 1; }
    if (argc > 2) {   // expected size, e.g. 1200x750 for "100%"
      int ew = 0, eh = 0; sscanf(argv[2], "%dx%d", &ew, &eh);
      if ((int)v.frame.size.width != ew || (int)v.frame.size.height != eh) { printf("FAIL: editor is not %dx%d\n", ew, eh); return 1; }
    }

    NSWindow* w = [[NSWindow alloc] initWithContentRect:v.frame styleMask:NSWindowStyleMaskTitled backing:NSBackingStoreBuffered defer:NO];
    [w setContentView:v];
    [w makeKeyAndOrderFront:nil];
    [NSApp activateIgnoringOtherApps:YES];
    pump(3.0);

    // picture of the window; count pixels that are clearly not the panel background
    NSBitmapImageRep* rep = nil;
    {
      char cmd[512];
      snprintf(cmd, sizeof cmd, "screencapture -x -o -l %ld /tmp/fmd_editor_cap.png", (long)[w windowNumber]);
      const int rc = system(cmd);
      NSData* data = rc == 0 ? [NSData dataWithContentsOfFile:@"/tmp/fmd_editor_cap.png"] : nil;
      if (data) rep = [NSBitmapImageRep imageRepWithData:data];
    }
    if (!rep) {
      // no screen capture available: draw the view hierarchy instead
      rep = [v bitmapImageRepForCachingDisplayInRect:v.bounds];
      [v cacheDisplayInRect:v.bounds toBitmapImageRep:rep];
      printf("capture: cacheDisplayInRect\n");
    } else printf("capture: window image\n");
    long bright = 0, total = 0;
    for (NSInteger y = 0; y < rep.pixelsHigh; y += 4)
      for (NSInteger x = 0; x < rep.pixelsWide; x += 4) {
        NSColor* col = [[rep colorAtX:x y:y] colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
        if (col && (col.redComponent + col.greenComponent + col.blueComponent) > 1.2) bright++;
        total++;
      }
    printf("bright pixels: %ld of %ld sampled\n", bright, total);
    if (argc > 1) {
      NSData* png = [rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
      [png writeToFile:[NSString stringWithUTF8String:argv[1]] atomically:YES];
      printf("saved %s\n", argv[1]);
    }
    [w orderOut:nil];
    AudioUnitUninitialize(au);
    AudioComponentInstanceDispose(au);
    if (bright < 50) { printf("FAIL: the editor drew (almost) nothing\n"); return 1; }
    printf("editor OK\n");
  }
  return 0;
}
