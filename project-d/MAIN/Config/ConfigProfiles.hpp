#pragma once
#include "Config.hpp"

namespace ConfigProfiles
{
    inline bool ValidName(const std::string& name)
    {
        if (name.empty() || name.size() > 40 || name.front() == ' ' || name.back() == ' ') return false;
        std::string upper;
        for (unsigned char c : name) {
            if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                  (c >= '0' && c <= '9') || c == ' ' || c == '_' || c == '-')) return false;
            upper += static_cast<char>(std::toupper(c));
        }
        if (upper == "CON" || upper == "PRN" || upper == "AUX" || upper == "NUL") return false;
        if (upper.size() == 4 && (upper.substr(0, 3) == "COM" || upper.substr(0, 3) == "LPT") &&
            upper[3] >= '1' && upper[3] <= '9') return false;
        return true;
    }
    inline std::filesystem::path Path(const std::string& name) { return std::filesystem::path("configs") / (name + ".json"); }
    inline std::vector<std::string> List(std::string& error)
    {
        std::vector<std::string> names;
        try {
            std::filesystem::create_directories("configs");
            for (const auto& file : std::filesystem::directory_iterator("configs")) {
                const auto name = file.path().stem().string();
                if (file.is_regular_file() && file.path().extension() == ".json" && ValidName(name))
                    names.push_back(name);
            }
            std::sort(names.begin(), names.end());
        } catch (const std::exception&) { error = "Could not read the configs folder."; }
        return names;
    }
    inline bool Save(const std::string& name, Config::AppConfig& value, bool create, std::string& error)
    {
        if (!ValidName(name)) { error = "Use 1-40 letters, numbers, spaces, - or _."; return false; }
        try {
            std::filesystem::create_directories("configs");
            if (create && std::filesystem::exists(Path(name))) { error = "That name already exists. Choose another."; return false; }
            if (value.SaveToFile(Path(name).string(), !create)) return true;
        } catch (const std::exception&) {}
        error = "Could not save. The previous file was kept.";
        return false;
    }
    inline bool Load(const std::string& name, Config::AppConfig& value, std::string& error)
    {
        if (!ValidName(name)) { error = "Invalid profile name."; return false; }
        try { if (value.LoadFromFile(Path(name).string())) return true; }
        catch (const std::exception&) {}
        error = "Could not load this profile. Check the file.";
        return false;
    }
    inline bool Exists(const std::string& name)
    {
        std::error_code ec;
        return ValidName(name) && std::filesystem::is_regular_file(Path(name), ec);
    }
    inline bool Remove(const std::string& name, std::string& error)
    {
        if (!ValidName(name)) { error = "Invalid profile name."; return false; }
        std::error_code ec;
        if (std::filesystem::remove(Path(name), ec)) return true;
        error = ec ? "Could not delete this profile." : "That profile no longer exists.";
        return false;
    }

    struct State
    {
        bool autoLoad = false;
        bool autoSave = false;
        std::string last;
    };
    inline std::filesystem::path StatePath() { return std::filesystem::path("configs") / "profiles.state"; }
    inline State LoadState()
    {
        State s;
        std::ifstream file(StatePath());
        std::string line;
        while (std::getline(file, line))
        {
            const auto eq = line.find('=');
            if (eq == std::string::npos) continue;
            const std::string key = line.substr(0, eq), value = line.substr(eq + 1);
            if (key == "autoload") s.autoLoad = value == "1";
            else if (key == "autosave") s.autoSave = value == "1";
            else if (key == "last" && ValidName(value)) s.last = value;
        }
        return s;
    }
    inline bool SaveState(const State& s)
    {
        std::error_code ec;
        std::filesystem::create_directories("configs", ec);
        std::ofstream file(StatePath(), std::ios::trunc);
        file << "autoload=" << (s.autoLoad ? 1 : 0) << "\nautosave=" << (s.autoSave ? 1 : 0) << "\nlast=" << s.last << "\n";
        return file.good();
    }

    inline std::string& ActiveProfile() { static std::string active; return active; }

    inline std::string StartupLoad(Config::AppConfig& value)
    {
        const State s = LoadState();
        ActiveProfile() = Exists("config") ? "config" : "";
        if (s.autoLoad && !s.last.empty() && s.last != ActiveProfile() && Exists(s.last))
        {
            std::string error;
            if (Load(s.last, value, error)) ActiveProfile() = s.last;
        }
        return ActiveProfile();
    }

    class AutoSaver
    {
        std::string saved;
        std::string pending;
        uint64_t changedMs = 0, checkedMs = 0;
    public:
        void Reset(const Config::AppConfig& value) { saved = value.Serialized(); pending.clear(); }
        bool Tick(Config::AppConfig& value, const std::string& profile, uint64_t nowMs, std::string& error,
                  bool flush = false, uint64_t settleMs = 1000)
        {
            if (!flush && nowMs - checkedMs < 250) return false;
            checkedMs = nowMs;
            std::string current = value.Serialized();
            if (current == saved) { pending.clear(); return false; }
            if (current != pending) { pending = std::move(current); changedMs = nowMs; }
            if (!flush && nowMs - changedMs < settleMs) return false;
            if (!Save(profile, value, false, error)) { saved = pending; return false; }
            saved = pending;
            pending.clear();
            return true;
        }
    };
}
