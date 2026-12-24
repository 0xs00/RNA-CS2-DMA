#include <Pch.hpp>
#include "Launcher.hpp"
#include "../../Resources/AppIcon.h"

#include <CommCtrl.h>
#include <Uxtheme.h>
#include <atomic>
#include <deque>
#include <mutex>
#include "spdlog/sinks/base_sink.h"

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "uxtheme.lib")
#pragma comment(linker, "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

namespace
{
    constexpr const char* kTitle   = "RNA";
    constexpr const char* kGame    = "Counter-Strike 2";
    constexpr const char* kGameTag = "CS2";
    constexpr const char* kVersion = "1.0.0";

    constexpr COLORREF kBg       = RGB(37, 37, 37);
    constexpr COLORREF kTitleBg  = RGB(30, 30, 30);
    constexpr COLORREF kPanel    = RGB(43, 43, 43);
    constexpr COLORREF kTabIdle  = RGB(33, 33, 33);
    constexpr COLORREF kWell     = RGB(31, 31, 31);
    constexpr COLORREF kBorder   = RGB(62, 62, 62);
    constexpr COLORREF kBorderHi = RGB(95, 95, 95);
    constexpr COLORREF kFrame    = RGB(70, 70, 70);
    constexpr COLORREF kText     = RGB(214, 214, 214);
    constexpr COLORREF kTextDim  = RGB(150, 150, 150);
    constexpr COLORREF kTextOff  = RGB(95, 95, 95);
    constexpr COLORREF kSel      = RGB(56, 56, 56);
    constexpr COLORREF kBtn      = RGB(49, 49, 49);
    constexpr COLORREF kBtnHot   = RGB(60, 60, 60);
    constexpr COLORREF kBtnDown  = RGB(40, 40, 40);
    constexpr COLORREF kBtnOff   = RGB(38, 38, 38);
    constexpr COLORREF kCloseHot = RGB(170, 50, 50);
    constexpr COLORREF kAccent   = RGB(110, 165, 115);
    constexpr COLORREF kError    = RGB(215, 95, 95);

    constexpr int kW = 420;
    constexpr int kH = 320;
    constexpr int kTitleH = 30;

    constexpr RECT kRcClose   { kW - 36, 0, kW, kTitleH - 1 };
    constexpr RECT kRcPanel   { 10, 60, kW - 10, kH - 10 };
    constexpr RECT kRcTabInj  { 10, 38, 78, kRcPanel.top + 1 };
    constexpr RECT kRcTabLogs { 77, 38, 125, kRcPanel.top + 1 };
    constexpr RECT kRcList    { 20, 70, 170, kH - 20 };
    constexpr RECT kRcItem    { kRcList.left + 1, kRcList.top + 1, kRcList.right - 1, kRcList.top + 23 };
    constexpr int  kInfoX = 184;
    constexpr RECT kRcBar     { kInfoX, 250, kW - 20, 256 };
    constexpr RECT kRcButton  { kInfoX, 266, kW - 20, 294 };
    constexpr RECT kRcLogWell { 16, 66, kW - 16, kH - 16 };

    constexpr UINT WM_APP_LOG = WM_APP + 1;

    enum class Phase { Idle, Running, Failed };
    enum class Tab   { Injector, Logs };
    enum class Hit   { None, Close, TabInjector, TabLogs, Button };

    HWND   g_wnd = nullptr;
    HWND   g_hLog = nullptr;
    HFONT  g_font = nullptr;
    HFONT  g_fontBold = nullptr;
    HFONT  g_fontMono = nullptr;
    HBRUSH g_wellBrush = nullptr;
    HICON  g_icon16 = nullptr;

    Phase       g_phase = Phase::Idle;
    Tab         g_tab = Tab::Injector;
    Hit         g_hot = Hit::None;
    Hit         g_pressed = Hit::None;
    bool        g_tracking = false;
    float       g_pct = 0.f;
    std::string g_status = "ready";
    bool        g_statusError = false;

    bool g_injectClicked = false;
    bool g_cancelled = false;
    bool g_dismissed = false;

    std::mutex              g_logMx;
    std::deque<std::string> g_history;
    std::string             g_pending;
    HWND                    g_logTarget = nullptr;
    std::atomic<bool>       g_sinkActive{ true };
    constexpr size_t        kMaxHistory = 1000;

    class UiSink final : public spdlog::sinks::base_sink<std::mutex>
    {
    protected:
        void sink_it_(const spdlog::details::log_msg& msg) override
        {
            if (!g_sinkActive.load(std::memory_order_relaxed))
                return;

            spdlog::memory_buf_t buf;
            formatter_->format(msg, buf);
            std::string line(buf.data(), buf.size());
            while (!line.empty() && (line.back() == '\n' || line.back() == '\r'))
                line.pop_back();
            line += "\r\n";

            HWND notify = nullptr;
            {
                std::lock_guard lk(g_logMx);
                g_history.push_back(line);
                if (g_history.size() > kMaxHistory)
                    g_history.pop_front();
                if (g_logTarget)
                {
                    if (g_pending.empty())
                        notify = g_logTarget;
                    g_pending += line;
                }
            }
            if (notify)
                PostMessageA(notify, WM_APP_LOG, 0, 0);
        }

        void flush_() override {}
    };

    std::string BuildDate()
    {
        std::string s = __DATE__;
        if (const auto p = s.find("  "); p != std::string::npos)
            s.erase(p, 1);
        return s;
    }

    void Fill(HDC dc, const RECT& r, COLORREF c)
    {
        SetDCBrushColor(dc, c);
        FillRect(dc, &r, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    }

    void Frame(HDC dc, const RECT& r, COLORREF c)
    {
        SetDCBrushColor(dc, c);
        FrameRect(dc, &r, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    }

    void Text(HDC dc, const char* s, RECT r, COLORREF c, UINT fmt, HFONT f)
    {
        SelectObject(dc, f);
        SetTextColor(dc, c);
        SetBkMode(dc, TRANSPARENT);
        DrawTextA(dc, s, -1, &r, fmt | DT_NOPREFIX);
    }

    int TextWidth(HDC dc, const char* s, HFONT f)
    {
        SelectObject(dc, f);
        SIZE sz{};
        GetTextExtentPoint32A(dc, s, static_cast<int>(strlen(s)), &sz);
        return sz.cx;
    }

    void KeyValue(HDC dc, int y, const char* key, const char* value, COLORREF valueColor)
    {
        constexpr UINT fmt = DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS;
        RECT r{ kInfoX, y, kW - 20, y + 18 };
        Text(dc, key, r, kTextDim, fmt, g_font);
        r.left += TextWidth(dc, key, g_font) + 4;
        Text(dc, value, r, valueColor, fmt, g_font);
    }

    bool In(const RECT& r, POINT p) { return PtInRect(&r, p) != FALSE; }

    Hit HitTest(POINT p)
    {
        if (In(kRcClose, p))   return Hit::Close;
        if (In(kRcTabInj, p))  return Hit::TabInjector;
        if (In(kRcTabLogs, p)) return Hit::TabLogs;
        if (g_tab == Tab::Injector && In(kRcButton, p)) return Hit::Button;
        return Hit::None;
    }

    bool ButtonEnabled() { return g_phase != Phase::Running; }

    void Redraw()
    {
        if (g_wnd)
            InvalidateRect(g_wnd, nullptr, FALSE);
    }

    void AppendLog(const std::string& chunk)
    {
        if (!g_hLog || chunk.empty())
            return;

        int len = GetWindowTextLengthA(g_hLog);
        if (len > 256 * 1024)
        {
            const int line = static_cast<int>(SendMessageA(g_hLog, EM_LINEFROMCHAR, len / 4, 0));
            const int cut  = static_cast<int>(SendMessageA(g_hLog, EM_LINEINDEX, line + 1, 0));
            if (cut > 0)
            {
                SendMessageA(g_hLog, EM_SETSEL, 0, cut);
                SendMessageA(g_hLog, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(""));
                len = GetWindowTextLengthA(g_hLog);
            }
        }

        SendMessageA(g_hLog, EM_SETSEL, len, len);
        SendMessageA(g_hLog, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(chunk.c_str()));
    }

    void DrainPendingLogs()
    {
        std::string chunk;
        {
            std::lock_guard lk(g_logMx);
            chunk.swap(g_pending);
        }
        AppendLog(chunk);
    }

    void SetTab(Tab t)
    {
        g_tab = t;
        if (g_hLog)
        {
            ShowWindow(g_hLog, t == Tab::Logs ? SW_SHOW : SW_HIDE);
            if (t == Tab::Logs)
            {
                const int len = GetWindowTextLengthA(g_hLog);
                SendMessageA(g_hLog, EM_SETSEL, len, len);
                SendMessageA(g_hLog, EM_SCROLLCARET, 0, 0);
            }
        }
        if (t == Tab::Injector && g_wnd)
            SetFocus(g_wnd);
        Redraw();
    }

    void StartInject()
    {
        if (g_phase != Phase::Idle)
            return;
        g_phase = Phase::Running;
        g_injectClicked = true;
        g_pct = 0.f;
        g_status = "starting...";
        g_statusError = false;
        Redraw();
        PostQuitMessage(0);
    }

    void RequestClose()
    {
        switch (g_phase)
        {
        case Phase::Idle:
            g_cancelled = true;
            PostQuitMessage(0);
            break;
        case Phase::Running:
            ExitProcess(0);
        case Phase::Failed:
            g_dismissed = true;
            PostQuitMessage(0);
            break;
        }
    }

    void OnClick(Hit h)
    {
        switch (h)
        {
        case Hit::Close:       RequestClose(); break;
        case Hit::TabInjector: SetTab(Tab::Injector); break;
        case Hit::TabLogs:     SetTab(Tab::Logs); break;
        case Hit::Button:
            if (g_phase == Phase::Idle)        StartInject();
            else if (g_phase == Phase::Failed) RequestClose();
            break;
        default: break;
        }
    }

    void PaintTab(HDC dc, const RECT& r, const char* label, bool active, bool hot)
    {
        if (active)
        {
            Fill(dc, r, kPanel);
            Frame(dc, r, kBorder);
            Fill(dc, RECT{ r.left + 1, kRcPanel.top, r.right - 1, kRcPanel.top + 1 }, kPanel);
            Text(dc, label, RECT{ r.left, r.top, r.right, kRcPanel.top }, kText,
                 DT_CENTER | DT_VCENTER | DT_SINGLELINE, g_font);
        }
        else
        {
            const RECT rr{ r.left, r.top + 3, r.right, r.bottom };
            Fill(dc, rr, kTabIdle);
            Frame(dc, rr, kBorder);
            Text(dc, label, RECT{ rr.left, rr.top, rr.right, kRcPanel.top }, hot ? kText : kTextDim,
                 DT_CENTER | DT_VCENTER | DT_SINGLELINE, g_font);
        }
    }

    void PaintInjector(HDC dc)
    {
        Fill(dc, kRcList, kWell);
        Frame(dc, kRcList, kBorder);
        Fill(dc, kRcItem, kSel);
        const int iconY = kRcItem.top + (kRcItem.bottom - kRcItem.top - 16) / 2;
        if (g_icon16)
            DrawIconEx(dc, kRcItem.left + 6, iconY, g_icon16, 16, 16, 0, nullptr, DI_NORMAL);
        Text(dc, kGameTag, RECT{ kRcItem.left + 28, kRcItem.top, kRcItem.right - 4, kRcItem.bottom },
             kText, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, g_font);

        static const std::string built = BuildDate();
        const COLORREF statusColor = (g_phase == Phase::Failed || g_statusError) ? kError
                                   : (g_phase == Phase::Running && g_pct >= 1.f) ? kAccent
                                   : kText;
        KeyValue(dc, 72,  "Game:",        kGame,            kText);
        KeyValue(dc, 92,  "Version:",     kVersion,         kText);
        KeyValue(dc, 112, "Last update:", built.c_str(),    kText);
        KeyValue(dc, 132, "Status:",      g_status.c_str(), statusColor);

        if (g_phase != Phase::Idle)
        {
            Fill(dc, kRcBar, kWell);
            Frame(dc, kRcBar, kBorder);
            const int inner = (kRcBar.right - kRcBar.left) - 2;
            const int fill  = static_cast<int>(inner * g_pct);
            if (fill > 0)
                Fill(dc, RECT{ kRcBar.left + 1, kRcBar.top + 1, kRcBar.left + 1 + fill, kRcBar.bottom - 1 },
                     g_phase == Phase::Failed ? kError : kAccent);
        }

        const bool enabled = ButtonEnabled();
        const bool hot     = enabled && g_hot == Hit::Button;
        const bool down    = hot && g_pressed == Hit::Button;
        Fill(dc, kRcButton, !enabled ? kBtnOff : down ? kBtnDown : hot ? kBtnHot : kBtn);
        Frame(dc, kRcButton, hot ? kBorderHi : kBorder);
        const char* label = g_phase == Phase::Idle ? "inject"
                          : g_phase == Phase::Running ? "injecting..."
                          : "close";
        Text(dc, label, kRcButton, enabled ? kText : kTextOff, DT_CENTER | DT_VCENTER | DT_SINGLELINE, g_font);
    }

    void Paint(HDC dc)
    {
        const RECT all{ 0, 0, kW, kH };
        Fill(dc, all, kBg);

        Fill(dc, RECT{ 0, 0, kW, kTitleH }, kTitleBg);
        Fill(dc, RECT{ 0, kTitleH - 1, kW, kTitleH }, kBorder);
        Text(dc, kTitle, RECT{ 12, 0, kW - 40, kTitleH - 1 }, kText, DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_fontBold);

        const bool closeHot = g_hot == Hit::Close;
        if (closeHot)
            Fill(dc, kRcClose, kCloseHot);
        {
            const int cx = (kRcClose.left + kRcClose.right) / 2;
            const int cy = (kRcClose.top + kRcClose.bottom) / 2;
            SetDCPenColor(dc, closeHot ? RGB(255, 255, 255) : kTextDim);
            HGDIOBJ old = SelectObject(dc, GetStockObject(DC_PEN));
            MoveToEx(dc, cx - 4, cy - 4, nullptr); LineTo(dc, cx + 5, cy + 5);
            MoveToEx(dc, cx + 4, cy - 4, nullptr); LineTo(dc, cx - 5, cy + 5);
            SelectObject(dc, old);
        }

        Fill(dc, kRcPanel, kPanel);
        Frame(dc, kRcPanel, kBorder);
        PaintTab(dc, kRcTabInj,  "injector", g_tab == Tab::Injector, g_hot == Hit::TabInjector);
        PaintTab(dc, kRcTabLogs, "logs",     g_tab == Tab::Logs,     g_hot == Hit::TabLogs);

        if (g_tab == Tab::Injector)
            PaintInjector(dc);
        else
        {
            Fill(dc, kRcLogWell, kWell);
            Frame(dc, kRcLogWell, kBorder);
        }

        Frame(dc, all, kFrame);
    }

    LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
    {
        switch (msg)
        {
        case WM_NCHITTEST:
        {
            POINT p{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
            ScreenToClient(hwnd, &p);
            if (p.y < kTitleH && !In(kRcClose, p))
                return HTCAPTION;
            return HTCLIENT;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT:
        {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(hwnd, &ps);
            HDC mem = CreateCompatibleDC(dc);
            HBITMAP bmp = CreateCompatibleBitmap(dc, kW, kH);
            HGDIOBJ oldBmp = SelectObject(mem, bmp);
            HGDIOBJ oldFont = SelectObject(mem, g_font);
            Paint(mem);
            BitBlt(dc, 0, 0, kW, kH, mem, 0, 0, SRCCOPY);
            SelectObject(mem, oldFont);
            SelectObject(mem, oldBmp);
            DeleteObject(bmp);
            DeleteDC(mem);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLOREDIT:
            if (reinterpret_cast<HWND>(lParam) == g_hLog)
            {
                HDC dc = reinterpret_cast<HDC>(wParam);
                SetTextColor(dc, kText);
                SetBkColor(dc, kWell);
                return reinterpret_cast<LRESULT>(g_wellBrush);
            }
            break;
        case WM_MOUSEMOVE:
        {
            if (!g_tracking)
            {
                TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, hwnd, 0 };
                g_tracking = TrackMouseEvent(&tme) != FALSE;
            }
            const Hit h = HitTest(POINT{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) });
            if (h != g_hot) { g_hot = h; Redraw(); }
            return 0;
        }
        case WM_MOUSELEAVE:
            g_tracking = false;
            if (g_hot != Hit::None) { g_hot = Hit::None; Redraw(); }
            return 0;
        case WM_LBUTTONDOWN:
            g_pressed = HitTest(POINT{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) });
            if (g_pressed != Hit::None)
                SetCapture(hwnd);
            Redraw();
            return 0;
        case WM_LBUTTONUP:
        {
            const Hit pressed = g_pressed;
            g_pressed = Hit::None;
            if (GetCapture() == hwnd)
                ReleaseCapture();
            if (pressed != Hit::None && pressed == HitTest(POINT{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) }))
                OnClick(pressed);
            Redraw();
            return 0;
        }
        case WM_CAPTURECHANGED:
            if (g_pressed != Hit::None) { g_pressed = Hit::None; Redraw(); }
            return 0;
        case WM_KEYDOWN:
            if (wParam == VK_RETURN && g_tab == Tab::Injector)
                OnClick(Hit::Button);
            return 0;
        case WM_APP_LOG:
            DrainPendingLogs();
            return 0;
        case WM_CLOSE:
            RequestClose();
            return 0;
        case WM_DESTROY:
            return 0;
        }
        return DefWindowProcA(hwnd, msg, wParam, lParam);
    }

    HFONT MakeFont(int height, int weight, const char* face, DWORD pitch)
    {
        return CreateFontA(-height, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, pitch, face);
    }

    bool CreateLauncher(HINSTANCE hInst)
    {
        g_font      = MakeFont(12, FW_NORMAL,   "Segoe UI", DEFAULT_PITCH | FF_SWISS);
        g_fontBold  = MakeFont(12, FW_SEMIBOLD, "Segoe UI", DEFAULT_PITCH | FF_SWISS);
        g_fontMono  = MakeFont(12, FW_NORMAL,   "Consolas", FIXED_PITCH | FF_MODERN);
        g_wellBrush = CreateSolidBrush(kWell);
        g_icon16    = static_cast<HICON>(LoadImageW(hInst, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, 16, 16, 0));

        WNDCLASSEXA wc{ sizeof(wc) };
        wc.lpfnWndProc   = WndProc;
        wc.hInstance     = hInst;
        wc.hIcon         = LoadIconW(hInst, MAKEINTRESOURCEW(IDI_APP_ICON));
        wc.hIconSm       = g_icon16;
        wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
        wc.lpszClassName = "RNALauncher";
        RegisterClassExA(&wc);

        RECT work{};
        SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
        const int x = work.left + ((work.right - work.left) - kW) / 2;
        const int y = work.top + ((work.bottom - work.top) - kH) / 2;

        g_wnd = CreateWindowExA(WS_EX_APPWINDOW, "RNALauncher", kTitle,
                                WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN,
                                x, y, kW, kH, nullptr, nullptr, hInst, nullptr);
        if (!g_wnd)
            return false;

        INITCOMMONCONTROLSEX icc{ sizeof(icc), ICC_STANDARD_CLASSES };
        InitCommonControlsEx(&icc);

        g_hLog = CreateWindowExA(0, "EDIT", "",
                                 WS_CHILD | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                                 kRcLogWell.left + 4, kRcLogWell.top + 3,
                                 (kRcLogWell.right - kRcLogWell.left) - 5,
                                 (kRcLogWell.bottom - kRcLogWell.top) - 4,
                                 g_wnd, nullptr, hInst, nullptr);
        if (g_hLog)
        {
            SendMessageA(g_hLog, WM_SETFONT, reinterpret_cast<WPARAM>(g_fontMono), TRUE);
            SendMessageA(g_hLog, EM_SETLIMITTEXT, 0, 0);
            SetWindowTheme(g_hLog, L"DarkMode_Explorer", nullptr);

            std::string seed;
            {
                std::lock_guard lk(g_logMx);
                for (const auto& l : g_history)
                    seed += l;
                g_pending.clear();
                g_logTarget = g_wnd;
            }
            AppendLog(seed);
        }

        ShowWindow(g_wnd, SW_SHOW);
        UpdateWindow(g_wnd);
        SetForegroundWindow(g_wnd);
        SetFocus(g_wnd);
        return true;
    }

    void PumpMessages()
    {
        MSG m;
        while (PeekMessageA(&m, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&m);
            DispatchMessageA(&m);
        }
    }
}

void Launcher::AttachLogSink()
{
    static bool attached = false;
    if (attached)
        return;
    attached = true;

    auto sink = std::make_shared<UiSink>();
    sink->set_pattern("%H:%M:%S [%l] %v");
    spdlog::default_logger()->sinks().push_back(sink);
}

bool Launcher::Prompt()
{
    g_injectClicked = false;
    g_cancelled = false;
    g_dismissed = false;
    if (!g_wnd)
    {
        g_phase = Phase::Idle;
        g_tab = Tab::Injector;
        g_pct = 0.f;
        g_status = "ready";
        g_statusError = false;
        HINSTANCE hInst = GetModuleHandleA(nullptr);
        if (!CreateLauncher(hInst))
            return false;
    }

    MSG m;
    while (GetMessageA(&m, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&m);
        DispatchMessageA(&m);
    }

    return g_injectClicked && !g_cancelled;
}

bool Launcher::WaitFor(const char* what, int seconds, const std::function<bool()>& find)
{
    const ULONGLONG start = GetTickCount64();
    const ULONGLONG limit = static_cast<ULONGLONG>(std::max(seconds, 1)) * 1000ULL;
    for (;;)
    {
        if (find())
            return true;
        const ULONGLONG elapsed = GetTickCount64() - start;
        if (elapsed >= limit)
            return false;
        const ULONGLONG next = std::min(limit, (elapsed / 1000ULL + 1ULL) * 1000ULL);
        for (ULONGLONG now = elapsed; now < next; now = GetTickCount64() - start)
        {
            if (g_wnd)
            {
                char text[96];
                std::snprintf(text, sizeof(text), "waiting for %s... %llus", what, (limit - now + 999ULL) / 1000ULL);
                g_status = text;
                g_statusError = false;
                g_pct = static_cast<float>(now) / static_cast<float>(limit);
                Redraw();
                UpdateWindow(g_wnd);
                PumpMessages();
            }
            Sleep(30);
        }
    }
}

void Launcher::Rearm(const char* label)
{
    g_phase = Phase::Idle;
    g_pct = 0.f;
    g_status = label ? label : "ready";
    g_statusError = true;
    g_injectClicked = false;
    if (g_wnd)
    {
        ShowWindow(g_wnd, SW_RESTORE);
        SetForegroundWindow(g_wnd);
        SetFocus(g_wnd);
        Redraw();
    }
}

void Launcher::SetProgress(float pct, const char* label)
{
    if (!g_wnd) return;
    g_pct = std::clamp(pct, 0.f, 1.f);
    if (label)
        g_status = label;
    Redraw();
    UpdateWindow(g_wnd);
    PumpMessages();
}

void Launcher::Fail(const char* label)
{
    if (!g_wnd) return;

    g_phase = Phase::Failed;
    g_pct = 1.f;
    g_status = label ? label : "failed";
    g_dismissed = false;
    DrainPendingLogs();
    SetTab(Tab::Logs);
    ShowWindow(g_wnd, SW_RESTORE);
    SetForegroundWindow(g_wnd);

    MSG m;
    while (!g_dismissed && GetMessageA(&m, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&m);
        DispatchMessageA(&m);
    }

    Launcher::Close();
}

void Launcher::Close()
{
    g_sinkActive = false;
    {
        std::lock_guard lk(g_logMx);
        g_logTarget = nullptr;
        g_pending.clear();
    }

    if (g_wnd)
    {
        DestroyWindow(g_wnd);
        g_wnd = nullptr;
        g_hLog = nullptr;
        PumpMessages();
    }

    UnregisterClassA("RNALauncher", GetModuleHandleA(nullptr));

    for (HFONT* f : { &g_font, &g_fontBold, &g_fontMono })
        if (*f) { DeleteObject(*f); *f = nullptr; }
    if (g_wellBrush) { DeleteObject(g_wellBrush); g_wellBrush = nullptr; }
    if (g_icon16)    { DestroyIcon(g_icon16);     g_icon16 = nullptr; }
}
