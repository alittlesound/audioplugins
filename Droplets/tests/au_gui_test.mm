// Hosts the installed Droplets Audio Unit (a MIDI-controlled effect) like a DAW: instantiate, initialize, feed it a
// tone, send it MIDI notes and check the output is there and finite,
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

// The audio Droplets gets: a 220 Hz tone, the same in both channels.
static double gPhase = 0;
static OSStatus Input(void*, AudioUnitRenderActionFlags*, const AudioTimeStamp*, UInt32, UInt32 frames, AudioBufferList* io) {
  for (UInt32 k = 0; k < frames; k++) {
    const float x = 0.5f * (float)std::sin(gPhase);
    gPhase += 2 * M_PI * 220.0 / 44100.0;
    for (UInt32 b = 0; b < io->mNumberBuffers; b++) ((float*)io->mBuffers[b].mData)[k] = x;
  }
  return noErr;
}

static void pump(double sec) { [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:sec]]; }

// Picture of the window (or of the view, where screen capture is not allowed); counts dark pixels
// (knobs, selected buttons, text) and light ones (the panel).
static bool Capture(NSWindow* w, NSView* v, const char* path, long* dark, long* light) {
  NSBitmapImageRep* rep = nil;
  char cmd[512];
  snprintf(cmd, sizeof cmd, "screencapture -x -o -l %ld /tmp/droplets_editor_cap.png", (long)[w windowNumber]);
  NSData* data = system(cmd) == 0 ? [NSData dataWithContentsOfFile:@"/tmp/droplets_editor_cap.png"] : nil;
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
    AudioComponentDescription d = { kAudioUnitType_MusicEffect, 'DrPl', 'Alts', 0, 0 };
    AudioComponent c = AudioComponentFindNext(nullptr, &d);
    if (!c) { printf("FAIL: Droplets AU not found\n"); return 1; }
    AudioUnit au = nullptr;
    OSStatus e = AudioComponentInstanceNew(c, &au);
    printf("instance: %d\n", (int)e); if (e) return 1;
    UInt32 maxFrames = 512; AudioUnitSetProperty(au, kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global, 0, &maxFrames, sizeof maxFrames);
    AudioStreamBasicDescription f = {};
    f.mSampleRate = 44100; f.mFormatID = kAudioFormatLinearPCM;
    f.mFormatFlags = kAudioFormatFlagsNativeFloatPacked | kAudioFormatFlagIsNonInterleaved;
    f.mBytesPerPacket = f.mBytesPerFrame = 4; f.mFramesPerPacket = 1; f.mChannelsPerFrame = 2; f.mBitsPerChannel = 32;
    e = AudioUnitSetProperty(au, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &f, sizeof f);
    printf("input format: %d\n", (int)e); if (e) return 1;
    e = AudioUnitSetProperty(au, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &f, sizeof f);
    printf("output format: %d\n", (int)e); if (e) return 1;
    AURenderCallbackStruct cb = { Input, nullptr };
    e = AudioUnitSetProperty(au, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &cb, sizeof cb);
    printf("input callback: %d\n", (int)e); if (e) return 1;
    e = AudioUnitInitialize(au); printf("initialize: %d\n", (int)e); if (e) return 1;
    Float64 latency = 0; UInt32 lsz = sizeof latency;
    AudioUnitGetProperty(au, kAudioUnitProperty_Latency, kAudioUnitScope_Global, 0, &latency, &lsz);
    printf("latency: %.4f s\n", latency);

    // two seconds of the tone, with notes on channels 1 and 2; the output must be there and finite
    static float L[512], R[512];
    struct { AudioBufferList list; AudioBuffer second; } abl;
    AudioTimeStamp ts = {}; ts.mFlags = kAudioTimeStampSampleTimeValid;
    double peak = 0;
    for (int i = 0; i < 172; i++) {
      if (i % 20 == 0) {
        e = MusicDeviceMIDIEvent(au, 0x90 | (i / 20 % 2), 48 + i / 20, 100, 0);
        if (e) { printf("FAIL: MIDI note refused (%d)\n", (int)e); return 1; }
      }
      abl.list.mNumberBuffers = 2;
      abl.list.mBuffers[0] = { 1, sizeof L, L }; abl.second = { 1, sizeof R, R };
      AudioUnitRenderActionFlags fl = 0;
      e = AudioUnitRender(au, &fl, &ts, 0, 512, &abl.list);
      if (e) { printf("FAIL: render %d\n", (int)e); return 1; }
      for (int k = 0; k < 512; k++) {
        if (!std::isfinite(L[k]) || !std::isfinite(R[k])) { printf("FAIL: not finite\n"); return 1; }
        peak = std::fmax(peak, std::fmax(std::fabs(L[k]), std::fabs(R[k])));
      }
      ts.mSampleTime += 512;
    }
    printf("render: peak %.3f\n", peak);
    if (peak < 0.05) { printf("FAIL: the tone did not come through\n"); return 1; }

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
    if (std::fabs(v.frame.size.width - 1200) > 1 || std::fabs(v.frame.size.height - 660) > 1) { printf("FAIL: expected 1200 x 660 (100%%)\n"); return 1; }

    NSWindow* w = [[NSWindow alloc] initWithContentRect:v.frame styleMask:NSWindowStyleMaskTitled backing:NSBackingStoreBuffered defer:NO];
    [w setContentView:v];
    [w makeKeyAndOrderFront:nil];
    [NSApp activateIgnoringOtherApps:YES];
    pump(3.0);
    long dark = 0, light = 0;
    Capture(w, v, argc > 1 ? argv[1] : nullptr, &dark, &light);
    printf("closed: dark %ld, light %ld\n", dark, light);
    if (dark < 100 || light < 1000) { printf("FAIL: the editor drew (almost) nothing\n"); return 1; }

    // click "LFOs" (layout 85, 829 from the top-left, at 100% = 0.75; the view may be flipped or not)
    NSView* target = v;
    while (target.subviews.count) target = target.subviews[0];
    const NSPoint inView = NSMakePoint(85 * 0.75, target.isFlipped ? 829 * 0.75 : target.bounds.size.height - 829 * 0.75);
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
