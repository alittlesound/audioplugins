// Windows test host for the FMDrum81 CLAP plug-in (the counterpart of au_gui_test.mm on the Mac).
//   clap_win_test.exe <FMDrum81.clap> <screenshot.bmp>
// 1. loads the plug-in, plays notes and fails if the output stays silent;
// 2. opens the editor in a window, lets it draw, saves a screenshot and fails if the window is blank.
// On a machine without a real GPU, put Mesa's opengl32.dll next to this exe.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <vector>
#include <set>
#include <string>
#include <clap/clap.h>

static const void* HostGetExtension(const clap_host*, const char*) { return nullptr; }
static void HostNoop(const clap_host*) {}
static clap_host gHost = { CLAP_VERSION, nullptr, "FMDrum81 test host", "alittlesound", "", "1.0",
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

static int Fail(const char* what) { fprintf(stderr, "FAIL: %s\n", what); return 1; }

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

int main(int argc, char** argv)
{
  if (argc < 3) { fprintf(stderr, "usage: clap_win_test <plugin.clap> <screenshot.bmp>\n"); return 2; }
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

  // ---- audio: notes on every MIDI channel, then measure the output
  const double rate = 48000; const uint32_t block = 512;
  if (!p->activate(p, rate, 1, block)) return Fail("activate failed");
  if (!p->start_processing(p)) return Fail("start_processing failed");
  std::vector<float> L(block), R(block); float* chans[2] = { L.data(), R.data() };
  clap_audio_buffer out{}; out.data32 = chans; out.channel_count = 2;
  EventList events; clap_input_events in{ &events, InSize, InGet }; clap_output_events outEv{ nullptr, OutPush };
  double peak = 0, energy = 0; int64_t steady = 0;
  for (int b = 0; b < (int)(2.0 * rate / block); b++) {
    events.ev.clear();
    if (b % 20 == 0)   // a note on every channel every ~0.2 s (velocity 127), note 60 and 36
      for (uint8_t ch = 0; ch < 16; ch++) { events.ev.push_back(Midi(0, 0x90 | ch, 60, 127)); events.ev.push_back(Midi(0, 0x90 | ch, 36, 127)); }
    if (b % 20 == 10)
      for (uint8_t ch = 0; ch < 16; ch++) { events.ev.push_back(Midi(0, 0x80 | ch, 60, 0)); events.ev.push_back(Midi(0, 0x80 | ch, 36, 0)); }
    clap_process pr{}; pr.steady_time = steady; pr.frames_count = block; pr.transport = nullptr;
    pr.audio_outputs = &out; pr.audio_outputs_count = 1; pr.in_events = &in; pr.out_events = &outEv;
    if (p->process(p, &pr) == CLAP_PROCESS_ERROR) return Fail("process returned an error");
    for (uint32_t i = 0; i < block; i++) {
      if (!std::isfinite(L[i]) || !std::isfinite(R[i])) return Fail("output is not a number");
      peak = std::max(peak, (double)std::max(std::fabs(L[i]), std::fabs(R[i]))); energy += L[i] * L[i] + R[i] * R[i];
    }
    steady += block;
  }
  p->stop_processing(p);
  printf("audio: peak %.4f, energy %.2f\n", peak, energy);
  if (peak < 1e-3) return Fail("the plug-in stayed silent");

  // ---- editor
  auto* gui = (const clap_plugin_gui*)p->get_extension(p, CLAP_EXT_GUI);
  if (!gui || !gui->is_api_supported(p, CLAP_WINDOW_API_WIN32, false)) return Fail("no Win32 editor");
  if (!gui->create(p, CLAP_WINDOW_API_WIN32, false)) return Fail("editor create failed");
  gui->set_scale(p, 1.0);
  uint32_t w = 0, h = 0; if (!gui->get_size(p, &w, &h) || !w || !h) return Fail("editor has no size");
  printf("editor size: %u x %u\n", w, h);
  WNDCLASSW wc{}; wc.lpfnWndProc = DefWindowProcW; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"FMDTestHost";
  wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH); RegisterClassW(&wc);
  RECT r{ 0, 0, (LONG)w, (LONG)h }; AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
  HWND host = CreateWindowW(L"FMDTestHost", L"FMDrum81 test", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 0, 0,
                            r.right - r.left, r.bottom - r.top, nullptr, nullptr, wc.hInstance, nullptr);
  if (!host) return Fail("could not create the host window");
  clap_window win{}; win.api = CLAP_WINDOW_API_WIN32; win.win32 = host;
  if (!gui->set_parent(p, &win)) return Fail("set_parent failed");
  gui->show(p);
  SetForegroundWindow(host);
  Pump(3000);

  // capture the client area
  RECT cr; GetClientRect(host, &cr); const int cw = cr.right, ch = cr.bottom;
  HDC wdc = GetDC(host), mdc = CreateCompatibleDC(wdc);
  HBITMAP bmp = CreateCompatibleBitmap(wdc, cw, ch); HGDIOBJ old = SelectObject(mdc, bmp);
  if (!PrintWindow(host, mdc, PW_CLIENTONLY | PW_RENDERFULLCONTENT)) BitBlt(mdc, 0, 0, cw, ch, wdc, 0, 0, SRCCOPY);
  BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = cw; bi.bmiHeader.biHeight = -ch;
  bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
  std::vector<uint32_t> px((size_t)cw * ch);
  GetDIBits(mdc, bmp, 0, ch, px.data(), &bi, DIB_RGB_COLORS);
  SelectObject(mdc, old); DeleteObject(bmp); DeleteDC(mdc); ReleaseDC(host, wdc);
  SaveBmp(argv[2], cw, ch, px);
  std::set<uint32_t> colours; for (size_t i = 0; i < px.size(); i += 7) { colours.insert(px[i] & 0xFFFFFF); if (colours.size() > 200) break; }
  printf("screenshot %dx%d, %zu+ colours -> %s\n", cw, ch, colours.size(), argv[2]);

  gui->hide(p); gui->destroy(p); DestroyWindow(host);
  p->deactivate(p); p->destroy(p); entry->deinit(); FreeLibrary(dll);
  if (colours.size() < 20) return Fail("the editor window is blank");
  printf("OK\n");
  return 0;
}
