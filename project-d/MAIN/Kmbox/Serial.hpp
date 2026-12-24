#pragma once

#include <string>
#include <vector>
#include <mutex>
#include <cstdint>

class KmBoxSerial
{
public:
    int Open(int comPort, int baud = 115200);
    void Close();

    bool IsOpen() const { return m_Handle != nullptr; }

    int Move(int dx, int dy);
    int Left(bool down);
    int Right(bool down);
    int Middle(bool down);

    int AutoBaud(int comPort);

    int ScanAndConnect(std::vector<int>* probed = nullptr);

    const std::string& LastProbeReply() const { return m_LastProbeReply; }
    bool Verified() const { return m_Verified; }
    int  Baud() const { return m_Baud; }

    int WalkTest();

private:
    int Write(const char* data, size_t len);

    void*       m_Handle = nullptr;
    std::mutex  m_Mutex;
    int         m_LastLeft = -1;
    int         m_LastRight = -1;
    int         m_LastMiddle = -1;
    int         m_Baud = 0;
    bool        m_Verified = false;
    std::string m_LastProbeReply;
};

inline KmBoxSerial KmboxSerial;

namespace KmboxOutput
{
    bool IsConnected();
    int  MouseMove(int dx, int dy);
    int  MouseLeft(bool down);
    int  MouseRight(bool down);
    int  MouseMiddle(bool down);
}
