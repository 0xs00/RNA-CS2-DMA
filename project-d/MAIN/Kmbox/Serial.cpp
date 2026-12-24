#include <Pch.hpp>
#include <Config.hpp>
#include <Globals.hpp>
#include "Serial.hpp"
#include "Manager.hpp"

#include <cstdio>

static bool ConfigurePort(HANDLE h, int baud)
{
    DCB dcb{};
    dcb.DCBlength = sizeof(dcb);
    if (!GetCommState(h, &dcb)) return false;
    dcb.BaudRate = baud;
    dcb.ByteSize = 8;
    dcb.Parity = NOPARITY;
    dcb.StopBits = ONESTOPBIT;
    dcb.fBinary = TRUE;
    dcb.fOutxCtsFlow = FALSE;
    dcb.fOutxDsrFlow = FALSE;
    dcb.fDtrControl = DTR_CONTROL_ENABLE;
    dcb.fRtsControl = RTS_CONTROL_ENABLE;
    dcb.fOutX = FALSE;
    dcb.fInX = FALSE;
    dcb.fParity = FALSE;
    dcb.fErrorChar = FALSE;
    dcb.fNull = FALSE;
    dcb.fAbortOnError = FALSE;
    return SetCommState(h, &dcb) != FALSE;
}

int KmBoxSerial::Open(int comPort, int baud)
{
    Close();

    char path[32];
    std::snprintf(path, sizeof(path), "\\\\.\\COM%d", comPort);

    HANDLE h = CreateFileA(path, GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE)
    {
        DWORD err = GetLastError();
        LOG_WARN("Serial open COM{} failed, err={}", comPort, err);
        return static_cast<int>(err ? err : 1);
    }

    if (!ConfigurePort(h, baud))
    {
        LOG_WARN("Failed to configure COM{} @ {}", comPort, baud);
        CloseHandle(h);
        return 3;
    }

    COMMTIMEOUTS to{};
    to.ReadIntervalTimeout = 50;
    to.ReadTotalTimeoutConstant = 200;
    to.ReadTotalTimeoutMultiplier = 10;
    to.WriteTotalTimeoutConstant = 50;
    to.WriteTotalTimeoutMultiplier = 2;
    SetCommTimeouts(h, &to);

    PurgeComm(h, PURGE_RXCLEAR | PURGE_TXCLEAR);
    EscapeCommFunction(h, SETDTR);
    EscapeCommFunction(h, SETRTS);

    m_Handle = h;
    m_LastLeft = m_LastRight = m_LastMiddle = -1;

    LOG_INFO("Serial opened COM{} @ {} baud", comPort, baud);
    return 0;
}

static int ReadWithTimeout(HANDLE h, char* buf, int max, int timeoutMs)
{
    COMMTIMEOUTS saved{};
    GetCommTimeouts(h, &saved);
    COMMTIMEOUTS to = saved;
    to.ReadIntervalTimeout = MAXDWORD;
    to.ReadTotalTimeoutConstant = timeoutMs;
    to.ReadTotalTimeoutMultiplier = 0;
    SetCommTimeouts(h, &to);
    DWORD got = 0;
    ReadFile(h, buf, max - 1, &got, nullptr);
    SetCommTimeouts(h, &saved);
    if (got >= static_cast<DWORD>(max)) got = max - 1;
    buf[got] = 0;
    return static_cast<int>(got);
}

void KmBoxSerial::Close()
{
    std::lock_guard lock(m_Mutex);
    if (m_Handle)
    {
        CloseHandle(static_cast<HANDLE>(m_Handle));
        m_Handle = nullptr;
    }
}

int KmBoxSerial::Write(const char* data, size_t len)
{
    if (!m_Handle) return 1;
    HANDLE h = static_cast<HANDLE>(m_Handle);
    DWORD written = 0;
    BOOL ok = WriteFile(h, data, static_cast<DWORD>(len), &written, nullptr);
    if (!ok || written != len)
    {
        DWORD err = GetLastError();
        LOG_WARN("Serial write failed, err={}", err);
        return 2;
    }
    return 0;
}

int KmBoxSerial::Move(int dx, int dy)
{
    if (dx == 0 && dy == 0) return 0;
    std::lock_guard lock(m_Mutex);
    char buf[48];
    int n = std::snprintf(buf, sizeof(buf), "km.move(%d,%d)\r", dx, dy);
    if (n <= 0) return 2;
    return Write(buf, static_cast<size_t>(n));
}

int KmBoxSerial::Left(bool down)
{
    std::lock_guard lock(m_Mutex);
    int d = down ? 1 : 0;
    if (d == m_LastLeft) return 0;
    m_LastLeft = d;
    char buf[24];
    int n = std::snprintf(buf, sizeof(buf), "km.left(%d)\r", d);
    return Write(buf, static_cast<size_t>(n));
}

int KmBoxSerial::Right(bool down)
{
    std::lock_guard lock(m_Mutex);
    int d = down ? 1 : 0;
    if (d == m_LastRight) return 0;
    m_LastRight = d;
    char buf[24];
    int n = std::snprintf(buf, sizeof(buf), "km.right(%d)\r", d);
    return Write(buf, static_cast<size_t>(n));
}

int KmBoxSerial::Middle(bool down)
{
    std::lock_guard lock(m_Mutex);
    int d = down ? 1 : 0;
    if (d == m_LastMiddle) return 0;
    m_LastMiddle = d;
    char buf[26];
    int n = std::snprintf(buf, sizeof(buf), "km.middle(%d)\r", d);
    return Write(buf, static_cast<size_t>(n));
}

static std::string ProbeDevice(HANDLE h, int timeoutMs)
{
    static const char* kProbes[] = {
        "km.version()\r",
        "km.version()\r\n",
        "\r",
        "km.echo(1)\r",
    };
    for (const char* cmd : kProbes)
    {
        PurgeComm(h, PURGE_RXCLEAR);
        DWORD w = 0;
        WriteFile(h, cmd, static_cast<DWORD>(std::strlen(cmd)), &w, nullptr);
        FlushFileBuffers(h);

        char rx[128]{};
        int n = ReadWithTimeout(h, rx, sizeof(rx), timeoutMs);
        if (n > 0)
        {
            std::string out(rx, rx + n);
            while (!out.empty() && (out.back() == '\r' || out.back() == '\n' || out.back() == 0))
                out.pop_back();
            if (!out.empty())
                return out;
        }
    }
    return {};
}

int KmBoxSerial::AutoBaud(int comPort)
{
    m_LastProbeReply.clear();
    m_Verified = false;
    m_Baud = 0;

    if (Open(comPort, 115200) != 0)
        return 0;

    HANDLE h = static_cast<HANDLE>(m_Handle);

    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    std::string reply = ProbeDevice(h, 150);
    if (!reply.empty())
    {
        m_LastProbeReply = reply;
        m_Verified = true;
        m_Baud = 115200;
        LOG_INFO("MAKCU verified at 115200: {}", reply);
        return 115200;
    }

    static const unsigned char kHighSpeed[] = {
        0xDE, 0xAD, 0x05, 0x00, 0xA5, 0x00, 0x09, 0x3D, 0x00, 0x00, 0x00
    };
    {
        DWORD w = 0;
        WriteFile(h, kHighSpeed, sizeof(kHighSpeed), &w, nullptr);
        FlushFileBuffers(h);
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(60));

    if (ConfigurePort(h, 4000000))
    {
        PurgeComm(h, PURGE_RXCLEAR | PURGE_TXCLEAR);
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        reply = ProbeDevice(h, 200);
        if (!reply.empty())
        {
            m_LastProbeReply = reply;
            m_Verified = true;
            m_Baud = 4000000;
            LOG_INFO("MAKCU verified at 4Mbaud: {}", reply);
            return 4000000;
        }
    }

    ConfigurePort(h, 115200);
    PurgeComm(h, PURGE_RXCLEAR | PURGE_TXCLEAR);
    m_Baud = 115200;
    m_Verified = false;
    LOG_WARN("MAKCU on COM{} did not reply to any probe. Blind mode at 115200.", comPort);
    return 115200;
}

static std::vector<int> EnumerateComPorts()
{
    std::vector<int> ports;
    wchar_t buf[8192]{};
    DWORD n = QueryDosDeviceW(nullptr, buf, _countof(buf));
    if (n == 0) return ports;
    wchar_t* p = buf;
    while (*p)
    {
        if ((p[0] == L'C' || p[0] == L'c') &&
            (p[1] == L'O' || p[1] == L'o') &&
            (p[2] == L'M' || p[2] == L'm'))
        {
            int num = _wtoi(p + 3);
            if (num > 0) ports.push_back(num);
        }
        p += wcslen(p) + 1;
    }
    std::sort(ports.begin(), ports.end());
    return ports;
}

int KmBoxSerial::ScanAndConnect(std::vector<int>* probed)
{
    auto ports = EnumerateComPorts();
    for (int port : ports)
    {
        if (probed) probed->push_back(port);
        if (port == 1 && ports.size() > 1) continue;

        int baud = AutoBaud(port);
        if (baud > 0 && m_Verified)
        {
            LOG_INFO("ScanAndConnect: MAKCU found on COM{}", port);
            return port;
        }
        Close();
    }

    for (auto it = ports.rbegin(); it != ports.rend(); ++it)
    {
        if (*it == 1 && ports.size() > 1) continue;
        if (AutoBaud(*it) > 0)
        {
            LOG_WARN("ScanAndConnect: no verified MAKCU, falling back to COM{} blind", *it);
            return *it;
        }
    }
    return 0;
}

int KmBoxSerial::WalkTest()
{
    int rc = 0;
    for (int i = 0; i < 4; ++i)
    {
        rc = Move(80, 0); if (rc) return rc;
        std::this_thread::sleep_for(std::chrono::milliseconds(60));
        rc = Move(-80, 0); if (rc) return rc;
        std::this_thread::sleep_for(std::chrono::milliseconds(60));
    }
    return 0;
}

namespace KmboxOutput
{
    static std::mutex netMutex;

    bool IsConnected()
    {
        if (config.Kmbox.Backend == 0)
            return KmboxSerial.IsOpen();
        return ProcInfo::KmboxInitialized;
    }

    int MouseMove(int dx, int dy)
    {
        if (config.Kmbox.Backend == 0)
            return KmboxSerial.Move(dx, dy);
        std::lock_guard lock(netMutex);
        return Kmbox.Mouse.Move(dx, dy);
    }

    int MouseLeft(bool down)
    {
        if (config.Kmbox.Backend == 0)
            return KmboxSerial.Left(down);
        std::lock_guard lock(netMutex);
        return Kmbox.Mouse.Left(down);
    }

    int MouseRight(bool down)
    {
        if (config.Kmbox.Backend == 0)
            return KmboxSerial.Right(down);
        std::lock_guard lock(netMutex);
        return Kmbox.Mouse.Right(down);
    }

    int MouseMiddle(bool down)
    {
        if (config.Kmbox.Backend == 0)
            return KmboxSerial.Middle(down);
        std::lock_guard lock(netMutex);
        return Kmbox.Mouse.Middle(down);
    }
}
