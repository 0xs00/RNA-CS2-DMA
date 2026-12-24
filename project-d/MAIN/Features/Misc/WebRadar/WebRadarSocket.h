#pragma once
#include <WinSock2.h>
#include <Windows.h>
#include <bcrypt.h>
#include <string>
#include <cctype>
#include <cstdint>

namespace WebRadarSocket
{
    inline std::string Lower(std::string value)
    {
        for (char& c : value) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return value;
    }
    inline std::string Trim(std::string value)
    {
        const auto first = value.find_first_not_of(" \t\r\n");
        return first == std::string::npos ? "" : value.substr(first, value.find_last_not_of(" \t\r\n") - first + 1);
    }
    inline std::string Header(const std::string& request, const std::string& name)
    {
        std::string value;
        bool found = false;
        size_t pos = request.find("\r\n");
        while (pos != std::string::npos)
        {
            pos += 2;
            const auto end = request.find("\r\n", pos);
            if (end == std::string::npos || end == pos) break;
            const auto colon = request.find(':', pos);
            if (colon < end && Lower(request.substr(pos, colon - pos)) == name)
            {
                if (found) return {};
                value = Trim(request.substr(colon + 1, end - colon - 1)); found = true;
            }
            pos = end;
        }
        return value;
    }
    inline bool HasToken(std::string value, const std::string& token)
    {
        value = Lower(value);
        size_t pos = 0;
        while (pos <= value.size())
        {
            const auto end = value.find(',', pos);
            if (Trim(value.substr(pos, end - pos)) == token) return true;
            if (end == std::string::npos) break;
            pos = end + 1;
        }
        return false;
    }
    inline std::string AcceptKey(const std::string& key)
    {
        static const std::string alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        if (key.size() != 24 || key.substr(22) != "==") return {};
        for (size_t i = 0; i < 22; ++i) if (alphabet.find(key[i]) == std::string::npos) return {};
        if ((alphabet.find(key[21]) & 15) != 0) return {};
        const std::string input = key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
        BCRYPT_ALG_HANDLE algorithm = nullptr;
        BCRYPT_HASH_HANDLE hash = nullptr;
        unsigned char digest[20]{};
        if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA1_ALGORITHM, nullptr, 0) < 0) return {};
        const bool ok = BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0) >= 0 &&
            BCryptHashData(hash, reinterpret_cast<PUCHAR>(const_cast<char*>(input.data())), static_cast<ULONG>(input.size()), 0) >= 0 &&
            BCryptFinishHash(hash, digest, sizeof(digest), 0) >= 0;
        if (hash) BCryptDestroyHash(hash);
        BCryptCloseAlgorithmProvider(algorithm, 0);
        if (!ok) return {};
        std::string result;
        for (size_t i = 0; i < sizeof(digest); i += 3)
        {
            const unsigned value = (unsigned(digest[i]) << 16) |
                (i + 1 < sizeof(digest) ? unsigned(digest[i + 1]) << 8 : 0) |
                (i + 2 < sizeof(digest) ? digest[i + 2] : 0);
            result += alphabet[(value >> 18) & 63]; result += alphabet[(value >> 12) & 63];
            result += i + 1 < sizeof(digest) ? alphabet[(value >> 6) & 63] : '=';
            result += i + 2 < sizeof(digest) ? alphabet[value & 63] : '=';
        }
        return result;
    }
    inline std::string Frame(unsigned opcode, const std::string& payload)
    {
        std::string bytes(1, static_cast<char>(0x80 | opcode));
        const uint64_t size = payload.size();
        if (size < 126) bytes += static_cast<char>(size);
        else if (size <= 65535)
        {
            bytes += char(126); bytes += static_cast<char>(size >> 8); bytes += static_cast<char>(size);
        }
        else
        {
            bytes += char(127);
            for (int shift = 56; shift >= 0; shift -= 8) bytes += static_cast<char>(size >> shift);
        }
        bytes += payload;
        return bytes;
    }
    enum class ControlResult { NeedMore, Ready, Invalid };
    inline ControlResult Control(std::string& bytes, unsigned& opcode, std::string& payload)
    {
        if (bytes.size() < 2) return ControlResult::NeedMore;
        const unsigned a = static_cast<unsigned char>(bytes[0]), b = static_cast<unsigned char>(bytes[1]);
        opcode = a & 15;
        const size_t size = b & 127;
        if ((a & 0xF0) != 0x80 || !(b & 0x80) || (opcode != 8 && opcode != 9 && opcode != 10) || size > 125 ||
            (opcode == 8 && size == 1)) return ControlResult::Invalid;
        if (bytes.size() < 6 + size) return ControlResult::NeedMore;
        payload.resize(size);
        for (size_t i = 0; i < size; ++i) payload[i] = bytes[6 + i] ^ bytes[2 + i % 4];
        bytes.erase(0, 6 + size);
        return ControlResult::Ready;
    }
}
