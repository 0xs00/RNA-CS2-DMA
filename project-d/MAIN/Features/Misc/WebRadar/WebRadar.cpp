#include <Pch.hpp>
#include <WinSock2.h>
#include <WS2tcpip.h>
#include "WebRadar.h"
#include "WebRadarPage.h"
#include "WebRadarMaps.generated.h"
#include "Overviews.h"
#include <SDK.hpp>
#include <Misc/GrenadeLineups.hpp>
#include <Windows.h>
#include <bcrypt.h>
#include "WebRadarSocket.h"
#include <natupnp.h>
#include <netfw.h>
#include <urlmon.h>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <condition_variable>
#include <chrono>
#include <string>

#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")
#pragma comment(lib, "urlmon.lib")

namespace
{
    constexpr auto kDataInterval = std::chrono::microseconds(8334);
    constexpr uint64_t kStaleMs = 500;
    constexpr int kMaxStreams = 16;
    constexpr const wchar_t* kRuleName = L"DMACS Web Radar";

    enum Mode { kLocal, kLan, kPublic };

    std::mutex g_data_mutex;
    std::condition_variable g_data_ready;
    std::string g_data = R"({"map":"","players":[]})";
    uint64_t g_data_version = 0;
    uint64_t g_sample_ms = 0;
    SOCKET g_listen = INVALID_SOCKET;
    HANDLE g_thread = nullptr;
    HANDLE g_publish_thread = nullptr;
    HANDLE g_publish_stop = nullptr;
    HANDLE g_publish_timer = nullptr;
    HANDLE g_net_thread = nullptr;
    std::atomic<bool> g_stop{ false };
    std::atomic<int> g_streams{ 0 };
    bool g_wsa = false;
    Mode g_mode = kLocal;
    uint64_t g_retry_ms = 0;
    std::string g_lan_ip;
    char g_token[33] = "";

    std::mutex g_status_mutex;
    std::string g_status = "Off";
    std::string g_link;

    void SetStatus(const std::string& status, const std::string& link)
    {
        std::lock_guard lock(g_status_mutex);
        g_status = status;
        g_link = link;
    }

    std::string MakeLink(const std::string& host)
    {
        char buf[160];
        std::snprintf(buf, sizeof(buf), "http://%s:%u/?k=%s", host.c_str(), WebRadar::kPort, g_token);
        return buf;
    }

    double WireNumber(float value, double precision = 1.0)
    {
        return std::isfinite(value) ? std::round(static_cast<double>(value) * precision) / precision : 0.0;
    }

    std::string BuildData(std::shared_ptr<const SdkFrame> frame = sdk.Latest())
    {
        const bool fresh = frame && GetTickCount64() - frame->capturedMs < kStaleMs;
        const std::string map = fresh ? grenadeLineups.CurrentMap() : std::string();
        const auto* overview = Overviews::Find(map);
        json data = { {"map", overview ? overview->name : map}, {"players", json::array()},
                      {"style", config.Misc.WebRadar.MapStyle == 1 ? "original" : "black"} };
        if (overview)
            data["overview"] = { {"x", overview->pos_x}, {"y", overview->pos_y},
                                 {"scale", overview->scale}, {"lower", overview->lower_below} };
        if (fresh)
        {
            data["sample_ms"] = frame->capturedMs;
            for (const auto& p : frame->radarPlayers)
            {
                if (!std::isfinite(p.origin.x) || !std::isfinite(p.origin.y) || !std::isfinite(p.origin.z))
                    continue;
                data["players"].push_back({ {"name", p.name}, {"i", p.index}, {"team", p.team},
                    {"hp", p.health}, {"x", WireNumber(p.origin.x)},
                    {"y", WireNumber(p.origin.y)}, {"z", WireNumber(p.origin.z)}, {"yaw", WireNumber(p.eyeYaw)},
                    {"enemy", p.enemy ? 1 : 0}, {"dormant", p.dormant ? 1 : 0},
                    {"me", p.index == frame->localIndex ? 1 : 0} });
            }
            const auto& b = frame->bomb;
            if (b.planted && b.ticking && !b.defused && !b.exploded && b.timeToExplode > 0.f &&
                !b.position.Zero() && std::isfinite(b.position.x) && std::isfinite(b.position.y))
                data["bomb"] = { {"x", WireNumber(b.position.x)}, {"y", WireNumber(b.position.y)}, {"site", b.site == 1 ? "B" : "A"},
                    {"left", WireNumber(b.timeToExplode, 10)}, {"length", WireNumber(b.timerLength, 10)}, {"defusing", b.beingDefused ? 1 : 0},
                    {"defuse_left", WireNumber(b.defuseTimeLeft, 10)} };
        }
        return data.dump(-1, ' ', false, json::error_handler_t::replace);
    }

    DWORD WINAPI PublishThread(LPVOID)
    {
        const HANDLE waits[] = { g_publish_stop, g_publish_timer };
        std::shared_ptr<const SdkFrame> previous;
        auto nextAllowed = std::chrono::steady_clock::time_point{};
        while (!g_stop.load())
        {
            auto frame = sdk.WaitForFrame(previous, std::chrono::milliseconds(50));
            if (g_stop.load() || WaitForSingleObject(g_publish_stop, 0) == WAIT_OBJECT_0) break;
            const auto remaining = nextAllowed - std::chrono::steady_clock::now();
            if (remaining > std::chrono::steady_clock::duration::zero())
            {
                LARGE_INTEGER due{};
                due.QuadPart = -std::max<int64_t>(1, std::chrono::duration_cast<std::chrono::nanoseconds>(remaining).count() / 100);
                if (SetWaitableTimer(g_publish_timer, &due, 0, nullptr, nullptr, FALSE))
                {
                    if (WaitForMultipleObjects(2, waits, FALSE, INFINITE) != WAIT_OBJECT_0 + 1) break;
                }
                else if (WaitForSingleObject(g_publish_stop, 9) == WAIT_OBJECT_0) break;
                frame = sdk.Latest();
            }
            previous = frame;
            try
            {
                std::string data = BuildData(frame);
                std::lock_guard lock(g_data_mutex);
                if (data != g_data)
                {
                    nextAllowed = std::chrono::steady_clock::now() + kDataInterval;
                    g_data.swap(data);
                    g_sample_ms = GetTickCount64();
                    ++g_data_version;
                    g_data_ready.notify_all();
                }
            }
            catch (const std::exception& error)
            {
                LOG_ERROR("web radar publication: {}", error.what());
                std::lock_guard lock(g_data_mutex);
                g_data = R"({"map":"","players":[]})";
                ++g_data_version;
                g_data_ready.notify_all();
            }
        }
        return 0;
    }

    bool SendAll(SOCKET s, const char* data, size_t size)
    {
        while (size)
        {
            const int sent = send(s, data, static_cast<int>(size < 65536 ? size : 65536), 0);
            if (sent <= 0)
                return false;
            data += sent;
            size -= static_cast<size_t>(sent);
        }
        return true;
    }

    void Respond(SOCKET s, const char* status, const char* type, const std::string& body, const char* cache)
    {
        char head[256];
        const int n = std::snprintf(head, sizeof(head),
                                    "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nCache-Control: %s\r\nConnection: close\r\n\r\n",
                                    status, type, body.size(), cache);
        if (SendAll(s, head, static_cast<size_t>(n)))
            SendAll(s, body.data(), body.size());
    }

    bool ReadMapBytes(const std::string& name, std::string& out)
    {
        for (const auto& map : WebRadarMaps::kMaps)
        {
            if (name != map.name) continue;
            const HMODULE module = GetModuleHandleW(nullptr);
            const HRSRC resource = FindResourceW(module, MAKEINTRESOURCEW(map.id), RT_RCDATA);
            if (!resource) return false;
            const DWORD size = SizeofResource(module, resource);
            const HGLOBAL loaded = LoadResource(module, resource);
            const void* bytes = loaded ? LockResource(loaded) : nullptr;
            if (!bytes || !size) return false;
            out.assign(static_cast<const char*>(bytes), size);
            return true;
        }
        return false;
    }

    std::string QueryValue(const std::string& query, const char* name)
    {
        const std::string key = std::string(name) + "=";
        size_t pos = 0;
        while (pos < query.size())
        {
            const size_t end = std::min(query.find('&', pos), query.size());
            if (query.compare(pos, key.size(), key) == 0)
                return query.substr(pos + key.size(), end - pos - key.size());
            pos = end + 1;
        }
        return {};
    }

    std::string StampForSend(std::string body)
    {
        if (!body.empty() && body.back() == '}')
        {
            body.pop_back();
            body += ",\"sent_ms\":" + std::to_string(GetTickCount64()) + "}";
        }
        return body;
    }

    DWORD WINAPI StreamThread(LPVOID param)
    {
        SOCKET client = static_cast<SOCKET>(reinterpret_cast<uintptr_t>(param));
        const char head[] = "HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nCache-Control: no-store\r\n"
                            "Connection: keep-alive\r\nX-Accel-Buffering: no\r\n\r\nretry: 1500\n\n";
        bool ok = SendAll(client, head, sizeof(head) - 1);
        uint64_t sent_version = 0;
        uint64_t last_send = GetTickCount64();
        while (ok && !g_stop.load())
        {
            std::string body;
            uint64_t sample_ms = 0;
            {
                std::unique_lock lock(g_data_mutex);
                g_data_ready.wait_for(lock, std::chrono::milliseconds(1000), [&] {
                    return g_stop.load() || g_data_version != sent_version;
                });
                if (g_stop.load()) break;
                if (g_data_version != sent_version)
                {
                    body = g_data;
                    sample_ms = g_sample_ms;
                    sent_version = g_data_version;
                }
            }
            if (!body.empty())
            {
                body = StampForSend(std::move(body));
                body.insert(0, "id: " + std::to_string(sample_ms) + "\ndata: ");
                body += "\n\n";
                ok = SendAll(client, body.data(), body.size());
                last_send = GetTickCount64();
            }
            else if (GetTickCount64() - last_send >= 1000)
            {
                const char ping[] = "event: ping\ndata: {}\n\n";
                ok = SendAll(client, ping, sizeof(ping) - 1);
                last_send = GetTickCount64();
            }
        }
        shutdown(client, SD_SEND);
        closesocket(client);
        g_streams.fetch_sub(1);
        return 0;
    }

    DWORD WINAPI WebSocketThread(LPVOID param)
    {
        const SOCKET client = static_cast<SOCKET>(reinterpret_cast<uintptr_t>(param));
        uint64_t version = 0, lastSend = GetTickCount64(), partialSince = 0;
        std::string incoming;
        auto sendFrame = [&](unsigned opcode, const std::string& body) {
            const auto frame = WebRadarSocket::Frame(opcode, body);
            return SendAll(client, frame.data(), frame.size());
        };
        bool ok = true;
        while (ok && !g_stop.load())
        {
            fd_set reads; FD_ZERO(&reads); FD_SET(client, &reads);
            timeval immediate{};
            const int ready = select(0, &reads, nullptr, nullptr, &immediate);
            if (ready < 0) break;
            if (ready > 0)
            {
                char bytes[256];
                const int count = recv(client, bytes, sizeof(bytes), 0);
                if (count <= 0) break;
                if (incoming.empty()) partialSince = GetTickCount64();
                incoming.append(bytes, count);
                while (!incoming.empty())
                {
                    unsigned opcode = 0; std::string payload;
                    const auto result = WebRadarSocket::Control(incoming, opcode, payload);
                    if (result == WebRadarSocket::ControlResult::NeedMore) break;
                    if (result == WebRadarSocket::ControlResult::Invalid)
                    { sendFrame(8, std::string("\x03\xea", 2)); ok = false; break; }
                    if (opcode == 8) { sendFrame(8, {}); ok = false; break; }
                    if (opcode == 9 && !sendFrame(10, payload)) { ok = false; break; }
                    partialSince = GetTickCount64();
                }
            }
            if (!ok || (!incoming.empty() && GetTickCount64() - partialSince > 2000)) break;
            std::string body;
            {
                std::unique_lock lock(g_data_mutex);
                g_data_ready.wait_for(lock, std::chrono::milliseconds(50), [&] {
                    return g_stop.load() || version != g_data_version;
                });
                if (g_stop.load()) break;
                if (version != g_data_version) { body = g_data; version = g_data_version; }
            }
            if (!body.empty())
            { ok = sendFrame(1, StampForSend(std::move(body))); lastSend = GetTickCount64(); }
            else if (GetTickCount64() - lastSend >= 1000)
            { ok = sendFrame(1, R"({"type":"ping"})"); lastSend = GetTickCount64(); }
        }
        shutdown(client, SD_SEND); closesocket(client); g_streams.fetch_sub(1);
        return 0;
    }

    bool Serve(SOCKET client, bool loopback)
    {
        DWORD timeout = 1000;
        const BOOL noDelay = TRUE;
        setsockopt(client, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&noDelay), sizeof(noDelay));
        setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
        setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
        char request[8192];
        int n = 0;
        const auto deadline = GetTickCount64() + 1000;
        do
        {
            const int received = recv(client, request + n, static_cast<int>(sizeof(request)) - 1 - n, 0);
            if (received <= 0) return false;
            n += received;
            request[n] = '\0';
            if (std::strstr(request, "\r\n\r\n")) break;
            if (n == sizeof(request) - 1 || GetTickCount64() >= deadline || g_stop.load()) return false;
        } while (true);

        if (std::strncmp(request, "GET ", 4) != 0)
        {
            Respond(client, "405 Method Not Allowed", "text/plain", "GET only", "no-store");
            return false;
        }
        const char* target = request + 4;
        const size_t target_len = std::strcspn(target, " \r\n");
        const std::string full(target, target_len);
        const size_t q = full.find('?');
        const std::string path = full.substr(0, q);
        const std::string query = q == std::string::npos ? std::string() : full.substr(q + 1);

        std::string lower(request, static_cast<size_t>(n));
        for (char& c : lower)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        const bool forwarded = lower.find("\ncf-connecting-ip:") != std::string::npos ||
                               lower.find("\nx-forwarded-for:") != std::string::npos;
        if ((!loopback || forwarded) && QueryValue(query, "k") != g_token)
        {
            Respond(client, "403 Forbidden", "text/plain", "RNA web radar: invalid or missing link key", "no-store");
            return false;
        }

        if (path == "/" || path == "/index.html")
        {
            std::string page;
            for (const char* part : WebRadarPage::kParts)
                page += part;
            Respond(client, "200 OK", "text/html; charset=utf-8", page, "no-store");
        }
        else if (path == "/data")
        {
            std::string body;
            {
                std::lock_guard lock(g_data_mutex);
                body = g_data;
            }
            Respond(client, "200 OK", "application/json", StampForSend(std::move(body)), "no-store");
        }
        else if (path == "/ws")
        {
            const std::string headers(request, n);
            const auto key = WebRadarSocket::Header(headers, "sec-websocket-key");
            const auto accept = WebRadarSocket::AcceptKey(key);
            const auto origin = WebRadarSocket::Lower(WebRadarSocket::Header(headers, "origin"));
            const auto host = WebRadarSocket::Lower(WebRadarSocket::Header(headers, "host"));
            const bool sameOrigin = origin.empty() || origin == "http://" + host || origin == "https://" + host;
            if (!sameOrigin)
            { Respond(client, "403 Forbidden", "text/plain", "cross-origin websocket refused", "no-store"); return false; }
            if (accept.empty() || WebRadarSocket::Header(headers, "sec-websocket-version") != "13" ||
                !WebRadarSocket::HasToken(WebRadarSocket::Header(headers, "connection"), "upgrade") ||
                WebRadarSocket::Lower(WebRadarSocket::Header(headers, "upgrade")) != "websocket")
            { Respond(client, "400 Bad Request", "text/plain", "invalid websocket upgrade", "no-store"); return false; }
            if (g_streams.load() >= kMaxStreams)
            { Respond(client, "503 Service Unavailable", "text/plain", "too many viewers", "no-store"); return false; }
            const std::string response = "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: " + accept + "\r\n\r\n";
            if (!SendAll(client, response.data(), response.size())) return false;
            g_streams.fetch_add(1);
            HANDLE t = CreateThread(nullptr, 0, WebSocketThread, reinterpret_cast<LPVOID>(static_cast<uintptr_t>(client)), 0, nullptr);
            if (!t) { g_streams.fetch_sub(1); return false; }
            CloseHandle(t); return true;
        }
        else if (path == "/stream")
        {
            if (g_streams.load() >= kMaxStreams)
            {
                Respond(client, "503 Service Unavailable", "text/plain", "too many viewers", "no-store");
                return false;
            }
            g_streams.fetch_add(1);
            HANDLE t = CreateThread(nullptr, 0, StreamThread, reinterpret_cast<LPVOID>(static_cast<uintptr_t>(client)), 0, nullptr);
            if (!t)
            {
                g_streams.fetch_sub(1);
                return false;
            }
            CloseHandle(t);
            return true;
        }
        else if (path.rfind("/maps/", 0) == 0 && path.size() > 10 && path.compare(path.size() - 4, 4, ".png") == 0)
        {
            const std::string name = path.substr(6, path.size() - 10);
            bool clean = !name.empty();
            for (char c : name)
                clean &= (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
            std::string bytes;
            if (clean && ReadMapBytes(name, bytes))
                Respond(client, "200 OK", "image/png", bytes, "max-age=3600");
            else
                Respond(client, "404 Not Found", "text/plain", "no map image", "no-store");
        }
        else
            Respond(client, "404 Not Found", "text/plain", "not found", "no-store");
        return false;
    }

    DWORD WINAPI ServerThread(LPVOID)
    {
        while (!g_stop.load())
        {
            fd_set set;
            FD_ZERO(&set);
            FD_SET(g_listen, &set);
            timeval tv{ 0, 200 * 1000 };
            const int ready = select(0, &set, nullptr, nullptr, &tv);
            if (ready <= 0)
            {
                if (ready < 0)
                    break;
                continue;
            }
            sockaddr_in from{};
            int from_len = sizeof(from);
            SOCKET client = accept(g_listen, reinterpret_cast<sockaddr*>(&from), &from_len);
            if (client == INVALID_SOCKET)
                continue;
            const bool loopback = from.sin_family == AF_INET && (ntohl(from.sin_addr.s_addr) >> 24) == 127;
            if (Serve(client, loopback))
                continue;
            shutdown(client, SD_SEND);
            closesocket(client);
        }
        return 0;
    }

    std::string LanAddress()
    {
        char host[256] = "";
        addrinfo hints{}, *result = nullptr;
        hints.ai_family = AF_INET;
        if (gethostname(host, sizeof(host)) != 0 || getaddrinfo(host, nullptr, &hints, &result) != 0)
            return {};
        std::string ip;
        for (addrinfo* a = result; a; a = a->ai_next)
        {
            char text[INET_ADDRSTRLEN] = "";
            const auto* in = reinterpret_cast<sockaddr_in*>(a->ai_addr);
            if (inet_ntop(AF_INET, &in->sin_addr, text, sizeof(text)) && std::strncmp(text, "127.", 4) != 0)
            {
                ip = text;
                break;
            }
        }
        freeaddrinfo(result);
        return ip;
    }

    bool IsPrivate(const std::string& ip)
    {
        unsigned a = 0, b = 0;
        if (sscanf_s(ip.c_str(), "%u.%u", &a, &b) != 2)
            return true;
        return a == 10 || (a == 172 && b >= 16 && b <= 31) || (a == 192 && b == 168) || (a == 100 && b >= 64 && b <= 127) || a == 0;
    }

    template <class T>
    void Release(T*& p)
    {
        if (p)
        {
            p->Release();
            p = nullptr;
        }
    }

    bool AddFirewallRule()
    {
        INetFwPolicy2* policy = nullptr;
        INetFwRules* rules = nullptr;
        INetFwRule* rule = nullptr;
        bool ok = SUCCEEDED(CoCreateInstance(__uuidof(NetFwPolicy2), nullptr, CLSCTX_INPROC_SERVER, __uuidof(INetFwPolicy2), reinterpret_cast<void**>(&policy))) &&
                  SUCCEEDED(policy->get_Rules(&rules));
        if (ok)
        {
            BSTR name = SysAllocString(kRuleName);
            rules->Remove(name);
            ok = SUCCEEDED(CoCreateInstance(__uuidof(NetFwRule), nullptr, CLSCTX_INPROC_SERVER, __uuidof(INetFwRule), reinterpret_cast<void**>(&rule)));
            if (ok)
            {
                wchar_t port[8];
                std::swprintf(port, 8, L"%u", WebRadar::kPort);
                BSTR ports = SysAllocString(port);
                rule->put_Name(name);
                rule->put_Protocol(NET_FW_IP_PROTOCOL_TCP);
                rule->put_LocalPorts(ports);
                rule->put_Direction(NET_FW_RULE_DIR_IN);
                rule->put_Action(NET_FW_ACTION_ALLOW);
                rule->put_Profiles(NET_FW_PROFILE2_ALL);
                rule->put_Enabled(VARIANT_TRUE);
                ok = SUCCEEDED(rules->Add(rule));
                SysFreeString(ports);
            }
            SysFreeString(name);
        }
        Release(rule);
        Release(rules);
        Release(policy);
        return ok;
    }

    void RemoveFirewallRule()
    {
        INetFwPolicy2* policy = nullptr;
        INetFwRules* rules = nullptr;
        if (SUCCEEDED(CoCreateInstance(__uuidof(NetFwPolicy2), nullptr, CLSCTX_INPROC_SERVER, __uuidof(INetFwPolicy2), reinterpret_cast<void**>(&policy))) &&
            SUCCEEDED(policy->get_Rules(&rules)))
        {
            BSTR name = SysAllocString(kRuleName);
            rules->Remove(name);
            SysFreeString(name);
        }
        Release(rules);
        Release(policy);
    }

    IStaticPortMappingCollection* PortMappings(bool cleanup = false)
    {
        IStaticPortMappingCollection* mappings = nullptr;
        for (int attempt = 0; attempt < 4 && !mappings && (cleanup || !g_stop.load()); ++attempt)
        {
            IUPnPNAT* nat = nullptr;
            if (SUCCEEDED(CoCreateInstance(__uuidof(UPnPNAT), nullptr, CLSCTX_ALL, __uuidof(IUPnPNAT), reinterpret_cast<void**>(&nat))))
                nat->get_StaticPortMappingCollection(&mappings);
            Release(nat);
            if (!mappings)
                Sleep(1500);
        }
        return mappings;
    }

    HANDLE g_tunnel_process = nullptr;
    HANDLE g_tunnel_job = nullptr;
    HANDLE g_tunnel_out = nullptr;

    std::wstring CloudflaredPath()
    {
        wchar_t appdata[MAX_PATH] = L"";
        if (!GetEnvironmentVariableW(L"APPDATA", appdata, MAX_PATH))
            return {};
        const std::wstring dir = std::wstring(appdata) + L"\\DMACS";
        CreateDirectoryW(dir.c_str(), nullptr);
        return dir + L"\\cloudflared.exe";
    }

    void DrainTunnelOutput(std::string* collect)
    {
        DWORD avail = 0;
        while (g_tunnel_out && PeekNamedPipe(g_tunnel_out, nullptr, 0, nullptr, &avail, nullptr) && avail)
        {
            char buf[1024];
            DWORD read = 0;
            if (!ReadFile(g_tunnel_out, buf, avail < sizeof(buf) ? avail : sizeof(buf), &read, nullptr) || !read)
                break;
            if (collect)
                collect->append(buf, read);
        }
    }

    void StopTunnel()
    {
        if (g_tunnel_process)
        {
            TerminateProcess(g_tunnel_process, 0);
            WaitForSingleObject(g_tunnel_process, 2000);
            CloseHandle(g_tunnel_process);
            g_tunnel_process = nullptr;
        }
        if (g_tunnel_out)
        {
            CloseHandle(g_tunnel_out);
            g_tunnel_out = nullptr;
        }
        if (g_tunnel_job)
        {
            CloseHandle(g_tunnel_job);
            g_tunnel_job = nullptr;
        }
    }

    std::string StartTunnel()
    {
        const std::wstring exe = CloudflaredPath();
        if (exe.empty())
            return {};
        if (GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES)
        {
            SetStatus("Downloading the tunnel helper (cloudflared, ~40 MB, once)...", "");
            const std::wstring tmp = exe + L".part";
            if (FAILED(URLDownloadToFileW(nullptr, L"https://github.com/cloudflare/cloudflared/releases/latest/download/cloudflared-windows-amd64.exe",
                                          tmp.c_str(), 0, nullptr)) || !MoveFileExW(tmp.c_str(), exe.c_str(), MOVEFILE_REPLACE_EXISTING))
            {
                DeleteFileW(tmp.c_str());
                LOG_INFO("web radar: cloudflared download failed");
                return {};
            }
            LOG_INFO("web radar: cloudflared downloaded");
        }

        SECURITY_ATTRIBUTES sa{ sizeof(sa), nullptr, TRUE };
        HANDLE write_end = nullptr;
        if (!CreatePipe(&g_tunnel_out, &write_end, &sa, 0))
            return {};
        SetHandleInformation(g_tunnel_out, HANDLE_FLAG_INHERIT, 0);
        STARTUPINFOW si{ sizeof(si) };
        si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        si.hStdOutput = write_end;
        si.hStdError = write_end;
        PROCESS_INFORMATION pi{};
        wchar_t cmd[MAX_PATH + 96];
        std::swprintf(cmd, sizeof(cmd) / sizeof(cmd[0]), L"\"%s\" tunnel --no-autoupdate --url http://127.0.0.1:%u", exe.c_str(), WebRadar::kPort);
        const BOOL created = CreateProcessW(nullptr, cmd, nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, nullptr, &si, &pi);
        CloseHandle(write_end);
        if (!created)
        {
            StopTunnel();
            return {};
        }
        g_tunnel_job = CreateJobObjectW(nullptr, nullptr);
        if (g_tunnel_job)
        {
            JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
            limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
            SetInformationJobObject(g_tunnel_job, JobObjectExtendedLimitInformation, &limits, sizeof(limits));
            AssignProcessToJobObject(g_tunnel_job, pi.hProcess);
        }
        ResumeThread(pi.hThread);
        CloseHandle(pi.hThread);
        g_tunnel_process = pi.hProcess;

        SetStatus("Opening the Cloudflare tunnel...", "");
        std::string output;
        for (int waited = 0; waited < 30000 && !g_stop.load(); waited += 100)
        {
            DrainTunnelOutput(&output);
            const size_t at = output.find(".trycloudflare.com");
            if (at != std::string::npos)
            {
                const size_t start = output.rfind("https://", at);
                if (start != std::string::npos)
                    return output.substr(start, at + std::strlen(".trycloudflare.com") - start);
            }
            if (WaitForSingleObject(g_tunnel_process, 0) == WAIT_OBJECT_0)
                break;
            Sleep(100);
        }
        LOG_INFO("web radar: tunnel failed: {}", output.substr(0, 300).c_str());
        StopTunnel();
        return {};
    }

    std::string MapRouterPort()
    {
        IStaticPortMappingCollection* mappings = PortMappings();
        if (!mappings)
            return {};
        std::string external;
        BSTR proto = SysAllocString(L"TCP");
        mappings->Remove(WebRadar::kPort, proto);
        const std::wstring lan(g_lan_ip.begin(), g_lan_ip.end());
        BSTR client = SysAllocString(lan.c_str());
        BSTR desc = SysAllocString(kRuleName);
        IStaticPortMapping* mapping = nullptr;
        if (SUCCEEDED(mappings->Add(WebRadar::kPort, proto, WebRadar::kPort, client, VARIANT_TRUE, desc, &mapping)) && mapping)
        {
            BSTR ip = nullptr;
            if (SUCCEEDED(mapping->get_ExternalIPAddress(&ip)) && ip)
            {
                char text[64] = "";
                WideCharToMultiByte(CP_UTF8, 0, ip, -1, text, sizeof(text), nullptr, nullptr);
                external = text;
                SysFreeString(ip);
            }
        }
        Release(mapping);
        SysFreeString(desc);
        SysFreeString(client);
        SysFreeString(proto);
        Release(mappings);
        return external;
    }

    void UnmapRouterPort()
    {
        IStaticPortMappingCollection* mappings = PortMappings(true);
        if (!mappings)
            return;
        BSTR proto = SysAllocString(L"TCP");
        mappings->Remove(WebRadar::kPort, proto);
        SysFreeString(proto);
        Release(mappings);
    }

    DWORD WINAPI NetThread(LPVOID param)
    {
        const Mode mode = static_cast<Mode>(reinterpret_cast<uintptr_t>(param));
        const HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        const bool firewall = AddFirewallRule();
        const std::string fw_note = firewall ? "" : " (Windows firewall rule failed: allow TCP 22006 by hand)";
        if (mode == kLan)
        {
            SetStatus("LAN link ready" + fw_note, MakeLink(g_lan_ip));
        }
        bool mapped = false;
        if (mode == kPublic)
        {
            const std::string tunnel = StartTunnel();
            if (!tunnel.empty())
            {
                SetStatus("Public link ready (Cloudflare tunnel, works from anywhere)", tunnel + "/?k=" + g_token);
                LOG_INFO("web radar: tunnel {}", tunnel.c_str());
            }
            else if (!g_stop.load())
            {
                SetStatus("Tunnel unavailable; opening port " + std::to_string(WebRadar::kPort) + " on the router...", MakeLink(g_lan_ip));
                const std::string external = MapRouterPort();
                mapped = !external.empty();
                if (!mapped)
                    SetStatus("No tunnel and router UPnP is off: forward TCP " + std::to_string(WebRadar::kPort) + " to " + g_lan_ip +
                              " by hand. LAN link meanwhile." + fw_note, MakeLink(g_lan_ip));
                else if (IsPrivate(external))
                    SetStatus("Your ISP uses CGNAT (" + external + "): not reachable from the internet. LAN link only.", MakeLink(g_lan_ip));
                else
                    SetStatus("Public link ready (router port)" + fw_note, MakeLink(external));
                LOG_INFO("web radar: router mapping -> {}", mapped ? external.c_str() : "failed (UPnP off)");
            }
        }
        while (!g_stop.load())
        {
            DrainTunnelOutput(nullptr);
            if (g_tunnel_process && WaitForSingleObject(g_tunnel_process, 0) == WAIT_OBJECT_0)
            {
                SetStatus("The Cloudflare tunnel closed; toggle Public link to reopen it.", MakeLink(g_lan_ip));
                StopTunnel();
            }
            Sleep(100);
        }
        StopTunnel();
        if (mapped)
            UnmapRouterPort();
        if (firewall)
            RemoveFirewallRule();
        if (SUCCEEDED(co))
            CoUninitialize();
        return 0;
    }

    bool WaitNetThread(DWORD ms)
    {
        if (!g_net_thread)
            return true;
        if (WaitForSingleObject(g_net_thread, ms) != WAIT_OBJECT_0)
            return false;
        CloseHandle(g_net_thread);
        g_net_thread = nullptr;
        return true;
    }

    void StopPublisher()
    {
        if (g_publish_stop) SetEvent(g_publish_stop);
        if (g_publish_thread)
        {
            WaitForSingleObject(g_publish_thread, INFINITE);
            CloseHandle(g_publish_thread);
            g_publish_thread = nullptr;
        }
        if (g_publish_timer) { CloseHandle(g_publish_timer); g_publish_timer = nullptr; }
        if (g_publish_stop) { CloseHandle(g_publish_stop); g_publish_stop = nullptr; }
    }

    void Stop()
    {
        if (!g_thread)
            return;
        g_stop.store(true);
        StopPublisher();
        g_data_ready.notify_all();
        WaitForSingleObject(g_thread, INFINITE);
        closesocket(g_listen);
        g_listen = INVALID_SOCKET;
        CloseHandle(g_thread);
        g_thread = nullptr;
        while (g_streams.load() > 0)
            Sleep(25);
        SetStatus("Off", "");
        LOG_INFO("web radar: stopped");
    }

    void Start(Mode mode)
    {
        if (!WaitNetThread(0))
        {
            SetStatus("Finishing previous network session...", "");
            return;
        }
        if (!g_wsa)
        {
            WSADATA wsa{};
            if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
            {
                SetStatus("Winsock failed", "");
                return;
            }
            g_wsa = true;
        }
        if (!g_token[0])
        {
            unsigned char raw[16];
            if (BCryptGenRandom(nullptr, raw, sizeof(raw), BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
            {
                SetStatus("Session key generation failed", "");
                return;
            }
            for (int i = 0; i < 16; ++i)
                std::snprintf(g_token + i * 2, 3, "%02x", raw[i]);
        }
        g_listen = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        BOOL exclusive = TRUE;
        setsockopt(g_listen, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&exclusive), sizeof(exclusive));
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(WebRadar::kPort);
        addr.sin_addr.s_addr = htonl(mode == kLocal ? INADDR_LOOPBACK : INADDR_ANY);
        if (g_listen == INVALID_SOCKET || ::bind(g_listen, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 || listen(g_listen, 16) != 0)
        {
            char status[96];
            std::snprintf(status, sizeof(status), "Port %u busy (error %d)", WebRadar::kPort, WSAGetLastError());
            SetStatus(status, "");
            LOG_INFO("web radar: {}", status);
            if (g_listen != INVALID_SOCKET)
                closesocket(g_listen);
            g_listen = INVALID_SOCKET;
            return;
        }

        {
            std::lock_guard lock(g_data_mutex);
            g_data = R"({"map":"","players":[]})";
            g_sample_ms = GetTickCount64();
            ++g_data_version;
        }
        g_stop.store(false);
        g_thread = CreateThread(nullptr, 0, ServerThread, nullptr, 0, nullptr);
        if (!g_thread)
        {
            g_stop.store(true);
            closesocket(g_listen);
            g_listen = INVALID_SOCKET;
            SetStatus("Server thread failed", "");
            return;
        }
        g_mode = mode;
        g_publish_stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        g_publish_timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
        if (!g_publish_timer) g_publish_timer = CreateWaitableTimerW(nullptr, FALSE, nullptr);
        if (g_publish_stop && g_publish_timer)
            g_publish_thread = CreateThread(nullptr, 0, PublishThread, nullptr, 0, nullptr);
        if (!g_publish_thread)
        {
            Stop();
            SetStatus("Data publisher failed; toggle Web Radar to retry", "");
            return;
        }
        g_lan_ip = LanAddress();
        if (mode == kLocal || g_lan_ip.empty())
            SetStatus("This PC only", MakeLink("localhost"));
        else
        {
            SetStatus("Preparing network link...", MakeLink(g_lan_ip));
            g_net_thread = CreateThread(nullptr, 0, NetThread, reinterpret_cast<LPVOID>(static_cast<uintptr_t>(mode)), 0, nullptr);
            if (!g_net_thread) SetStatus("Network worker failed; local link only", MakeLink("localhost"));
        }
        LOG_INFO("web radar: serving on port {}, mode {} (embedded maps)", WebRadar::kPort, static_cast<int>(mode));
    }
}

void WebRadar::Tick()
{
    const bool wanted = config.Misc.WebRadar.Enabled && Globals::Running;
    const Mode mode = config.Misc.WebRadar.Public ? kPublic : (config.Misc.WebRadar.AllowLan ? kLan : kLocal);
    if (g_thread && (!wanted || g_mode != mode))
        Stop();
    const uint64_t now = GetTickCount64();
    if (wanted && !g_thread && now - g_retry_ms > 3000)
    {
        g_retry_ms = now;
        Start(mode);
    }
}

void WebRadar::Shutdown()
{
    Stop();
    g_stop.store(true);
    WaitNetThread(INFINITE);
    if (g_wsa)
        WSACleanup();
    g_wsa = false;
}

std::string WebRadar::Status()
{
    std::lock_guard lock(g_status_mutex);
    return g_status;
}

std::string WebRadar::Link()
{
    std::lock_guard lock(g_status_mutex);
    return g_link;
}
