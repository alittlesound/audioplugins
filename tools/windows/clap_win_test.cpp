// Windows test host for the CLAP versions of all six plug-ins (the counterpart of each plug-in's au_gui_test.mm).
//   clap_win_test.exe <plugin.clap> <closed.bmp> [--size W H] [--drawer X Y OPEN_H <open.bmp>]
// 1. loads the plug-in and plays it for a few seconds: MIDI notes on every channel and, for an effect (a plug-in
//    with an audio input), a test signal into its input; fails if the output stays silent or is not a number;
// 2. opens the editor in a window, lets it draw, saves a screenshot and fails if the window is blank, or if
//    --size is given and the editor is not W x H;
// 3. with --drawer: clicks the LFO drawer button at X, Y (window pixels at 100 %), checks that the editor grows to
//    OPEN_H, and saves a second screenshot.
// On a machine without a real GPU, put Mesa's opengl32.dll next to this exe.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <vector>
#include <clap/clap.h>

static const void* HostGetExtension(const clap_host*, const char*) { return nullptr; }
static void HostNoop(const clap_host*) {}
static clap_host gHost = { CLAP_VERSION, nullptr, "alittlesound test host", "alittlesound", "", "1.0",
                           HostGetExtension, HostNoop, HostNoop, HostNoop };

struct EventList { std::vector<clap_event_midi> ev; };
static uint32_t InSize(const clap_input_events* l) { return (uint32_t)((EventList*)l->ctx)->ev.size(); }
static const clap_event_header* InGet(const clap_input_events* l, uint32_t i) { return &((EventList*)l->ctx)->ev[i].header; }
static bool OutPush(const clap_output_events*, const clap_event_header*) { return true; }

static clap_event_midi Midi(uint32_t time, uint8_t s, uint8_t d1, uint8_t d2)
{
  clap_event_midi m{};
  m.header.size = sizeof m; m.header.time = time; m.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
  m.header.type = CLAP_EVENT_MIDI; m.port_index = 0; m.data[0] = s; m.data[1] = d1; m.data[2] = d2;
  return m;
}

static int Fail(const char* what) { fprintf(stderr, "FAIL: %s\n", what); fflush(stdout); return 1; }

static bool SaveBmp(const char* path, int w, int h, const std::vector<uint32_t>& px)
{
  FILE* f = fopen(path, "wb"); if (!f) return false;
  BITMAPFILEHEADER fh{}; BITMAPINFOHEADER ih{};
  ih.biSize = sizeof ih; ih.biWidth = w; ih.biHeight = -h; ih.biPlanes = 1; ih.biBitCount = 32; ih.biCompression = BI_RGB;
  fh.bfType = 0x4D42; fh.bfOffBits = sizeof fh + sizeof ih; fh.bfSize = fh.bfOffBits + (DWORD)(px.size() * 4);
  fwrite(&fh, sizeof fh, 1, f); fwrite(&ih, sizeof ih, 1, f); fwrite(px.data(), 4, px.size(), f); fclose(f);
  return true;
}

static void Pump(int ms)
{
  const DWORD end = GetTickCount() + ms;
  while ((int)(end - GetTickCount()) > 0) {
    MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
    Sleep(10);
  }
}

// Captures the host window's client area; returns how many different colours it saw (capped at 200).
static size_t Capture(HWND host, const char* path)
{
  RECT cr; GetClientRect(host, &cr); const int cw = cr.right, ch = cr.bottom;
  HDC wdc = GetDC(host), mdc = CreateCompatibleDC(wdc);
  HBITMAP bmp = CreateCompatibleBitmap(wdc, cw, ch); HGDIOBJ old = SelectObject(mdc, bmp);
  if (!PrintWindow(host, mdc, PW_CLIENTONLY | PW_RENDERFULLCONTENT)) BitBlt(mdc, 0, 0, cw, ch, wdc, 0, 0, SRCCOPY);
  BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = cw; bi.bmiHeader.biHeight = -ch;
  bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
  std::vector<uint32_t> px((size_t)cw * ch);
  GetDIBits(mdc, bmp, 0, ch, px.data(), &bi, DIB_RGB_COLORS);
  SelectObject(mdc, old); DeleteObject(bmp); DeleteDC(mdc); ReleaseDC(host, wdc);
  if (path) SaveBmp(path, cw, ch, px);
  std::set<uint32_t> colours; for (size_t i = 0; i < px.size(); i += 7) { colours.insert(px[i] & 0xFFFFFF); if (colours.size() >= 200) break; }
  printf("screenshot %dx%d, %zu%s colours -> %s\n", cw, ch, colours.size(), colours.size() >= 200 ? "+" : "", path ? path : "-");
  return colours.size();
}

static HWND MakeHostWindow(uint32_t w, uint32_t h)
{
  WNDCLASSW wc{}; wc.lpfnWndProc = DefWindowProcW; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"AltsTestHost";
  wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH); RegisterClassW(&wc);
  RECT r{ 0, 0, (LONG)w, (LONG)h }; AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
  return CreateWindowW(L"AltsTestHost", L"plug-in test", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 0, 0,
                       r.right - r.left, r.bottom - r.top, nullptr, nullptr, wc.hInstance, nullptr);
}

static void FitHost(HWND host, uint32_t w, uint32_t h)
{
  RECT r{ 0, 0, (LONG)w, (LONG)h }; AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
  SetWindowPos(host, nullptr, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER);
}

static void ClickAt(HWND host, int x, int y)
{
  // straight to the plug-in's own window (the host's child at 0, 0): the point may lie below the edge of a small
  // screen (the CI runner's is 1024 x 768), where the host window is cut off
  POINT pt{ x, y };
  HWND target = GetWindow(host, GW_CHILD);
  if (!target) target = host;
  const LPARAM at = MAKELPARAM(pt.x, pt.y);
  SendMessageW(target, WM_MOUSEMOVE, 0, at);
  SendMessageW(target, WM_LBUTTONDOWN, MK_LBUTTON, at);
  Pump(50);
  SendMessageW(target, WM_LBUTTONUP, 0, at);
}

int main(int argc, char** argv)
{
  if (argc < 3) { fprintf(stderr, "usage: clap_win_test <plugin.clap> <closed.bmp> [--size W H] [--drawer X Y OPEN_H <open.bmp>]\n"); return 2; }
  int wantW = 0, wantH = 0, drawerX = -1, drawerY = -1, openH = 0; const char* openPath = nullptr;
  for (int i = 3; i < argc; i++) {
    if (!strcmp(argv[i], "--size") && i + 2 < argc) { wantW = atoi(argv[i + 1]); wantH = atoi(argv[i + 2]); i += 2; }
    else if (!strcmp(argv[i], "--drawer") && i + 4 < argc) { drawerX = atoi(argv[i + 1]); drawerY = atoi(argv[i + 2]); openH = atoi(argv[i + 3]); openPath = argv[i + 4]; i += 4; }
    else { fprintf(stderr, "unknown argument %s\n", argv[i]); return 2; }
  }
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  HMODULE dll = LoadLibraryA(argv[1]);
  if (!dll) return Fail("could not load the .clap file");
  auto* entry = (const clap_plugin_entry*)GetProcAddress(dll, "clap_entry");
  if (!entry || !entry->init(argv[1])) return Fail("no clap_entry, or init failed");
  auto* factory = (const clap_plugin_factory*)entry->get_factory(CLAP_PLUGIN_FACTORY_ID);
  if (!factory || factory->get_plugin_count(factory) < 1) return Fail("no plug-in in the factory");
  const clap_plugin_descriptor* desc = factory->get_plugin_descriptor(factory, 0);
  printf("plug-in: %s %s (%s)\n", desc->name, desc->version, desc->id);
  const clap_plugin* p = factory->create_plugin(factory, &gHost, desc->id);
  if (!p || !p->init(p)) return Fail("create or init failed");

  // ---- audio ports: every port the plug-in has gets a buffer
  auto* ports = (const clap_plugin_audio_ports*)p->get_extension(p, CLAP_EXT_AUDIO_PORTS);
  auto portChannels = [&](bool input) {
    std::vector<uint32_t> ch;
    const uint32_t n = ports ? ports->count(p, input) : (input ? 0 : 1);
    for (uint32_t i = 0; i < n; i++) { clap_audio_port_info info{}; ch.push_back(ports && ports->get(p, i, input, &info) ? info.channel_count : 2); }
    return ch;
  };
  const std::vector<uint32_t> inCh = portChannels(true), outCh = portChannels(false);
  if (outCh.empty() || outCh[0] < 1) return Fail("no audio output");
  const bool effect = !inCh.empty() && inCh[0] > 0;
  printf("audio ports: %zu in, %zu out (main out %u channels)%s\n", inCh.size(), outCh.size(), outCh[0], effect ? " - an effect" : "");

  const double rate = 48000; const uint32_t block = 512;
  struct Port { std::vector<std::vector<float>> data; std::vector<float*> ptr; clap_audio_buffer buf{}; };
  auto makePorts = [&](const std::vector<uint32_t>& chans) {
    std::vector<Port> v(chans.size());
    for (size_t i = 0; i < chans.size(); i++) {
      v[i].data.assign(chans[i], std::vector<float>(block, 0.f));
      for (auto& d : v[i].data) v[i].ptr.push_back(d.data());
      v[i].buf.data32 = v[i].ptr.data(); v[i].buf.channel_count = chans[i];
    }
    return v;
  };
  std::vector<Port> in = makePorts(inCh), out = makePorts(outCh);
  std::vector<clap_audio_buffer> inBufs, outBufs;
  for (auto& q : in) inBufs.push_back(q.buf);
  for (auto& q : out) outBufs.push_back(q.buf);

  // ---- play: 3 s with notes (and, for an effect, a signal: 0.15 s bursts of a 220 Hz tone with noise), then 2 s
  //      of silence for an effect's tail
  if (!p->activate(p, rate, 1, block)) return Fail("activate failed");
  if (!p->start_processing(p)) return Fail("start_processing failed");
  EventList events; clap_input_events inEv{ &events, InSize, InGet }; clap_output_events outEv{ nullptr, OutPush };
  double peak = 0, energy = 0, tail = 0; int64_t steady = 0; uint32_t noise = 12345;
  const int playBlocks = (int)(3.0 * rate / block), totalBlocks = (int)((effect ? 5.0 : 3.0) * rate / block);
  for (int b = 0; b < totalBlocks; b++) {
    events.ev.clear();
    if (b < playBlocks && b % 20 == 0)   // a note on every channel every ~0.2 s (velocity 127), note 60 and 36
      for (uint8_t ch = 0; ch < 16; ch++) { events.ev.push_back(Midi(0, 0x90 | ch, 60, 127)); events.ev.push_back(Midi(0, 0x90 | ch, 36, 127)); }
    if (b % 20 == 10)
      for (uint8_t ch = 0; ch < 16; ch++) { events.ev.push_back(Midi(0, 0x80 | ch, 60, 0)); events.ev.push_back(Midi(0, 0x80 | ch, 36, 0)); }
    for (auto& q : in)
      for (uint32_t i = 0; i < block; i++) {
        const int64_t n = steady + i; float v = 0.f;
        if (b < playBlocks && (n % 24000) < 7200) {
          noise = noise * 1664525u + 1013904223u;
          v = 0.4f * (float)std::sin(2.0 * 3.14159265358979 * 220.0 * n / rate) + 0.1f * ((float)(noise >> 8) / 8388608.f - 1.f);
        }
        for (auto& d : q.data) d[i] = v;
      }
    clap_process pr{}; pr.steady_time = steady; pr.frames_count = block; pr.transport = nullptr;
    pr.audio_inputs = inBufs.empty() ? nullptr : inBufs.data(); pr.audio_inputs_count = (uint32_t)inBufs.size();
    pr.audio_outputs = outBufs.data(); pr.audio_outputs_count = (uint32_t)outBufs.size();
    pr.in_events = &inEv; pr.out_events = &outEv;
    if (p->process(p, &pr) == CLAP_PROCESS_ERROR) return Fail("process returned an error");
    for (size_t o = 0; o < out.size(); o++)
      for (auto& d : out[o].data)
        for (uint32_t i = 0; i < block; i++) {
          if (!std::isfinite(d[i])) return Fail("output is not a number");
          if (o == 0) {
            peak = std::max(peak, (double)std::fabs(d[i])); energy += d[i] * d[i];
            if (b >= playBlocks) tail += d[i] * d[i];
          }
        }
    steady += block;
  }
  p->stop_processing(p);
  printf("audio (main output): peak %.4f, energy %.2f", peak, energy);
  if (effect) printf(", after the input stopped %.4f", tail);
  printf("\n");
  if (peak < 1e-3) return Fail("the plug-in stayed silent");

  // ---- editor
  auto* gui = (const clap_plugin_gui*)p->get_extension(p, CLAP_EXT_GUI);
  if (!gui || !gui->is_api_supported(p, CLAP_WINDOW_API_WIN32, false)) return Fail("no Win32 editor");
  if (!gui->create(p, CLAP_WINDOW_API_WIN32, false)) return Fail("editor create failed");
  gui->set_scale(p, 1.0);
  uint32_t w = 0, h = 0; if (!gui->get_size(p, &w, &h) || !w || !h) return Fail("editor has no size");
  printf("editor size before opening: %u x %u\n", w, h);
  HWND host = MakeHostWindow(w, h);
  if (!host) return Fail("could not create the host window");
  clap_window win{}; win.api = CLAP_WINDOW_API_WIN32; win.win32 = host;
  if (!gui->set_parent(p, &win)) return Fail("set_parent failed");
  gui->show(p);
  SetForegroundWindow(host);
  Pump(1000);
  // the plug-ins apply their saved window size when the editor opens, so the size is checked now (as on the Mac)
  gui->get_size(p, &w, &h);
  printf("editor size: %u x %u\n", w, h);
  FitHost(host, w, h);
  Pump(2000);
  if (wantW && (w != (uint32_t)wantW || h != (uint32_t)wantH)) { fprintf(stderr, "expected %d x %d\n", wantW, wantH); return Fail("wrong editor size"); }
  const size_t closedColours = Capture(host, argv[2]);

  int result = 0;
  if (closedColours < 20) result = Fail("the editor window is blank");
  else if (drawerX >= 0) {
    ClickAt(host, drawerX, drawerY);
    Pump(1500);
    uint32_t w2 = 0, h2 = 0; gui->get_size(p, &w2, &h2);
    printf("after the drawer button: editor %u x %u\n", w2, h2);
    if (h2 != (uint32_t)openH) { fprintf(stderr, "expected the editor to grow to %d\n", openH); result = Fail("the LFO drawer did not open"); }
    else {
      FitHost(host, w2, h2);
      Pump(1500);
      if (Capture(host, openPath) < 20) result = Fail("the open drawer drew nothing");
    }
  }

  gui->hide(p); gui->destroy(p); DestroyWindow(host);
  p->deactivate(p); p->destroy(p); entry->deinit(); FreeLibrary(dll);
  if (!result) printf("OK\n");
  return result;
}
