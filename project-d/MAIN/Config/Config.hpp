#pragma once
#include "Structs.hpp"
#include <algorithm>
#include <cmath>

namespace Config
{
    struct AppConfig {
        Structs::AimConfig Aim;
        Structs::KmboxConfig Kmbox;
        Structs::VisualsConfig Visuals;
        Structs::FuserConfig Fuser;
        Structs::MiscConfig Misc;

        static AppConfig& Get()
        {
            static AppConfig instance;
            return instance;
        }

        bool Init(const std::string& configFile = "config.json")
        {
            std::string configDir = "configs";
            if (!std::filesystem::exists(configDir))
            {
                if (!std::filesystem::create_directory(configDir))
                {
                    LOG_ERROR("Could not create config directory: {}", configDir);
                    return false;
                }
            }

            std::string fullPath = configDir + "/" + configFile;
            if (!std::filesystem::exists(fullPath))
            {
                bool anyProfile = false;
                std::error_code ec;
                for (const auto& entry : std::filesystem::directory_iterator(configDir, ec))
                    if (entry.is_regular_file() && entry.path().extension() == ".json") { anyProfile = true; break; }
                if (anyProfile)
                {
                    LOG_INFO("No {}: starting from default settings", fullPath);
                    return LoadFromJson(DefaultJson());
                }
                if (!CheckFileExists(fullPath))
                {
                    LOG_ERROR("Configuration initialization failed. If you did not have one, fill out the newly created file.");
                    return false;
                }
            }

            if (!LoadFromFile(fullPath))
            {
                LOG_ERROR("Couldn't load the specified config file");
                return false;
            }

            return true;
        }

        std::string Serialized() const
        {
            nlohmann::json j;

            SaveAim(j["Aim"], Aim);

            j["Kmbox"]["Enabled"] = Kmbox.Enabled;
            j["Kmbox"]["Backend"] = Kmbox.Backend;
            j["Kmbox"]["ComPort"] = Kmbox.ComPort;
            j["Kmbox"]["Ip"] = Kmbox.Ip;
            j["Kmbox"]["Port"] = Kmbox.Port;
            j["Kmbox"]["Uuid"] = Kmbox.Uuid;

            SaveVisuals(j["Visuals"], Visuals);
            SaveFuser(j["Fuser"], Fuser);
            SaveMisc(j["Misc"], Misc);
            return j.dump(4);
        }

        bool SaveToFile(const std::string& filename, bool overwrite = true)
        {
            std::string fullPath = filename;
            LOG_INFO("Attempting to save config to file: {}", fullPath);

            const std::string serialized = Serialized();
            const auto destination = std::filesystem::absolute(std::filesystem::path(fullPath));
            wchar_t temporary[MAX_PATH]{};
            if (!GetTempFileNameW(destination.parent_path().c_str(), L"cfg", 0, temporary)) return false;
            std::ofstream file(std::filesystem::path(temporary), std::ios::binary | std::ios::trunc);
            file.write(serialized.data(), static_cast<std::streamsize>(serialized.size()));
            file.flush();
            bool complete = file.good();
            file.close();
            complete = complete && !file.fail();
            const DWORD flags = MOVEFILE_WRITE_THROUGH | (overwrite ? MOVEFILE_REPLACE_EXISTING : 0);
            const bool saved = complete && MoveFileExW(temporary, destination.c_str(), flags);
            if (!saved) DeleteFileW(temporary);
            return saved;
        }

        bool DeleteConfigFile(const std::string& filename)
        {
            std::string fullPath = filename;
            LOG_INFO("Attempting to delete config file: {}", fullPath);
            if (std::filesystem::remove(fullPath))
            {
                LOG_INFO("Config file deleted successfully: {}", fullPath);
                return true;
            }
            else
            {
                LOG_ERROR("Failed to delete config file: {}", fullPath);
            }
            return false;
        }

        std::vector<std::string> ListConfigs(const std::string& directory)
        {
            std::vector<std::string> configs;
            for (const auto& entry : std::filesystem::directory_iterator(directory))
            {
                if (entry.is_regular_file() && entry.path().extension() == ".json")
                {
                    configs.push_back(entry.path().filename().string());
                }
            }
            return configs;
        }

        bool LoadFromJson(const nlohmann::json& j)
        {
            try {
                if (!j.is_object() || j.empty()) return false;
                for (const char* section : { "Aim", "Kmbox", "Visuals", "Fuser", "Misc" })
                    if (j.contains(section) && !j[section].is_object()) return false;
                AppConfig next = *this;
                next.LoadConfigSection(j, "Aim", next.Aim);
                next.LoadConfigSection(j, "Kmbox", next.Kmbox);
                next.LoadVisuals(j, next.Visuals);
                next.LoadFuser(j, next.Fuser);
                next.LoadMisc(j, next.Misc);
                *this = std::move(next);
                return true;
            }
            catch (const std::exception& e) {
                LOG_ERROR("Invalid config: {}", e.what());
                return false;
            }
        }

        bool LoadFromFile(const std::string& filename)
        {
            std::ifstream file(filename);
            if (file.is_open())
            {
                nlohmann::json j;
                try { file >> j; }
                catch (const std::exception& e) {
                    LOG_ERROR("Invalid config file: {}", e.what());
                    return false;
                }
                if (!LoadFromJson(j)) return false;

                LOG_INFO("Loaded config from file: {}", filename);
                return true;
            }
            else
            {
                LOG_ERROR("Could not open config file: {}", filename);
                return false;
            }
        }

        bool LoadFromClipboard()
        {
            if (OpenClipboard(nullptr))
            {
                HANDLE clipboardData = GetClipboardData(CF_TEXT);
                if (clipboardData)
                {
                    char* clipboardText = static_cast<char*>(GlobalLock(clipboardData));
                    if (clipboardText)
                    {
                        try
                        {
                            nlohmann::json j = nlohmann::json::parse(clipboardText);
                            LoadConfigSection(j, "Aim", Aim);
                            LoadConfigSection(j, "Kmbox", Kmbox);
                            LoadVisuals(j, Visuals);
                            LOG_INFO("Loaded config from clipboard");
                            GlobalUnlock(clipboardData);
                            CloseClipboard();
                            return true;
                        }
                        catch (nlohmann::json::parse_error& e)
                        {
                            LOG_ERROR("JSON parse error in clipboard data: {}", e.what());
                        }
                    }
                    GlobalUnlock(clipboardData);
                }
                CloseClipboard();
            }
            return false;
        }

    private:
        bool CheckFileExists(const std::string& filename)
        {
            if (!std::filesystem::exists(filename))
            {
                if (CreateDefaultConfigFile(filename))
                {
                    LOG_WARN("Created default config file: {}", filename);
                    return true;
                }
                else
                {
                    LOG_ERROR("Could not create config file: {}", filename);
                    return false;
                }
            }
            return true;
        }

        static nlohmann::json DefaultJson()
        {
            nlohmann::json j;
            j["Kmbox"]["Enabled"] = false;
            j["Kmbox"]["Backend"] = 1;
            j["Kmbox"]["ComPort"] = 1;
            j["Kmbox"]["Ip"] = "";
            j["Kmbox"]["Port"] = 0;
            j["Kmbox"]["Uuid"] = "";
            SaveAim(j["Aim"], Structs::AimConfig{});
            SaveVisuals(j["Visuals"], Structs::VisualsConfig{});
            SaveFuser(j["Fuser"], Structs::FuserConfig{});
            SaveMisc(j["Misc"], Structs::MiscConfig{});
            return j;
        }

        bool CreateDefaultConfigFile(const std::string& filename)
        {
            std::ofstream file(filename);
            if (file.is_open())
            {
                const nlohmann::json j = DefaultJson();
                file << j.dump(4);
                file.close();
                return true;
            }
            return false;
        }

        template<typename T>
        void LoadConfigSection(const nlohmann::json& j, const std::string& sectionName, T& configSection)
        {
            if (j.contains(sectionName))
            {
                const auto& section = j[sectionName];
                for (const auto& [key, value] : section.items())
                {
                    if (section.contains(key))
                    {
                        if constexpr (std::is_same_v<T, Structs::AimConfig>)
                        {
                            if (key == "TriggerKey") configSection.TriggerKey = value.get<int>();
                            else if (key == "TriggerKeyMode") configSection.TriggerKeyMode = value.get<int>();
                            else if (key == "AimbotFovColor") configSection.AimbotFovColor = ImVec4(value[0].get<float>(), value[1].get<float>(), value[2].get<float>(), value[3].get<float>());
                            else if (key == "AimbotKey") configSection.AimbotKey = value.get<int>();
                            else if (key == "AimbotKeyMode") configSection.AimbotKeyMode = value.get<int>();
                            else if (key == "TriggerNoMapFallback") configSection.TriggerNoMapFallback = value.get<bool>();
                        }
                        else if constexpr (std::is_same_v<T, Structs::KmboxConfig>)
                        {
                            if (key == "Enabled") configSection.Enabled = value.get<bool>();
                            else if (key == "Backend") configSection.Backend = value.get<int>();
                            else if (key == "ComPort") configSection.ComPort = value.get<int>();
                            else if (key == "Ip") configSection.Ip = value.get<std::string>();
                            else if (key == "Port") configSection.Port = value.get<unsigned short>();
                            else if (key == "Uuid") configSection.Uuid = value.get<std::string>();
                        }
                    }
                }
                if constexpr (std::is_same_v<T, Structs::AimConfig>)
                {
                    LoadLegit(section, configSection.General);
                    if (section.contains("AimIndicator") && section["AimIndicator"].is_object())
                        LoadIndicator(section["AimIndicator"], configSection.AimIndicator);
                    if (section.contains("TriggerIndicator") && section["TriggerIndicator"].is_object())
                        LoadIndicator(section["TriggerIndicator"], configSection.TriggerIndicator);
                    if (section.contains("Weapons") && section["Weapons"].is_object())
                    {
                        const auto& weapons = section["Weapons"];
                        for (int i = 0; i < LegitWeapons::kCount; ++i)
                        {
                            const char* name = LegitWeapons::kList[i].key;
                            if (!weapons.contains(name) || !weapons[name].is_object())
                                continue;
                            LoadValue(weapons[name], "Override", configSection.Weapons[i].Override);
                            LoadLegit(weapons[name], configSection.Weapons[i].Settings);
                        }
                    }
                }
            }
            else
            {
                LOG_ERROR("Config file missing '{}' section", sectionName);
            }
        }

        static void SaveIndicator(nlohmann::json& j, const Structs::StatusIndicator& s)
        {
            j["Enabled"] = s.Enabled;
            SavePos(j, "Pos", s.Pos);
            SaveColor(j, "OnColor", s.OnColor);
            SaveColor(j, "OffColor", s.OffColor);
        }

        static void LoadIndicator(const nlohmann::json& j, Structs::StatusIndicator& s)
        {
            LoadValue(j, "Enabled", s.Enabled);
            LoadPos(j, "Pos", s.Pos);
            LoadColor(j, "OnColor", s.OnColor);
            LoadColor(j, "OffColor", s.OffColor);
        }

        static void SaveLegit(nlohmann::json& j, const Structs::LegitSettings& s)
        {
            j["Aimbot"] = s.Aimbot;
            j["AimVisible"] = s.AimVisible;
            j["AimFriendly"] = s.AimFriendly;
            j["DrawFov"] = s.DrawFov;
            j["AimbotFov"] = s.AimbotFov;
            j["AimbotSmoothX"] = s.AimbotSmoothX;
            j["AimbotSmoothY"] = s.AimbotSmoothY;
            j["AimbotBoneMask"] = s.AimbotBoneMask;
            j["AimbotPriority"] = s.AimbotPriority;
            j["AimbotSwitchDelayMs"] = s.AimbotSwitchDelayMs;
            j["HumanEnabled"] = s.HumanEnabled;
            j["Deadzone"] = s.Deadzone;
            j["DeadzonePx"] = s.DeadzonePx;
            j["MaxAimTime"] = s.MaxAimTime;
            j["AimPath"] = s.AimPath;
            j["PathCurve"] = s.PathCurve;
            j["SmoothType"] = s.SmoothType;
            j["MinSpeed"] = s.MinSpeed;
            j["MaxSpeed"] = s.MaxSpeed;
            j["BezierX1"] = s.BezierX1;
            j["BezierY1"] = s.BezierY1;
            j["BezierX2"] = s.BezierX2;
            j["BezierY2"] = s.BezierY2;
            j["Trigger"] = s.Trigger;
            j["TriggerDelayMin"] = s.TriggerDelayMin;
            j["TriggerDelayMax"] = s.TriggerDelayMax;
            j["TriggerCooldownMs"] = s.TriggerCooldownMs;
            j["TriggerBoneMask"] = s.TriggerBoneMask;
            j["TriggerStillOnly"] = s.TriggerStillOnly;
            j["TriggerMaxSpeed"] = s.TriggerMaxSpeed;
            j["AimSmokeCheck"] = s.AimSmokeCheck;
            j["AimAirCheck"] = s.AimAirCheck;
            j["AimFlashCheck"] = s.AimFlashCheck;
            j["AimScopeCheck"] = s.AimScopeCheck;
            j["TriggerAirCheck"] = s.TriggerAirCheck;
            j["TriggerFlashCheck"] = s.TriggerFlashCheck;
            j["TriggerScopeCheck"] = s.TriggerScopeCheck;
            j["Rcs"] = s.Rcs;
            j["RcsReturn"] = s.RcsReturn;
            j["RcsBulletStart"] = s.RcsBulletStart;
            j["RcsBulletEnd"] = s.RcsBulletEnd;
            j["RcsX"] = s.RcsX;
            j["RcsY"] = s.RcsY;
        }

        static void LoadLegit(const nlohmann::json& j, Structs::LegitSettings& s)
        {
            LoadValue(j, "Aimbot", s.Aimbot);
            LoadValue(j, "AimVisible", s.AimVisible);
            LoadValue(j, "AimFriendly", s.AimFriendly);
            LoadValue(j, "DrawFov", s.DrawFov);
            LoadValue(j, "AimbotFov", s.AimbotFov);
            if (j.contains("AimbotSmooth"))
            {
                LoadValue(j, "AimbotSmooth", s.AimbotSmoothX);
                s.AimbotSmoothY = s.AimbotSmoothX;
            }
            LoadValue(j, "AimbotSmoothX", s.AimbotSmoothX);
            LoadValue(j, "AimbotSmoothY", s.AimbotSmoothY);
            LoadValue(j, "AimbotBoneMask", s.AimbotBoneMask);
            LoadValue(j, "AimbotPriority", s.AimbotPriority);
            LoadValue(j, "AimbotSwitchDelayMs", s.AimbotSwitchDelayMs);
            s.AimbotSwitchDelayMs = std::clamp(s.AimbotSwitchDelayMs, 0, Structs::kAimSwitchDelayMaxMs);
            LoadValue(j, "HumanEnabled", s.HumanEnabled);
            LoadValue(j, "Deadzone", s.Deadzone);
            LoadValue(j, "DeadzonePx", s.DeadzonePx);
            LoadValue(j, "MaxAimTime", s.MaxAimTime);
            LoadValue(j, "AimPath", s.AimPath);
            LoadValue(j, "PathCurve", s.PathCurve);
            LoadValue(j, "SmoothType", s.SmoothType);
            LoadValue(j, "MinSpeed", s.MinSpeed);
            LoadValue(j, "MaxSpeed", s.MaxSpeed);
            LoadValue(j, "BezierX1", s.BezierX1);
            LoadValue(j, "BezierY1", s.BezierY1);
            LoadValue(j, "BezierX2", s.BezierX2);
            LoadValue(j, "BezierY2", s.BezierY2);
            auto fit = [](float& v, float lo, float hi, float fallback) { v = std::isfinite(v) ? std::clamp(v, lo, hi) : fallback; };
            fit(s.DeadzonePx, 0.f, 20.f, 3.f);
            fit(s.MaxAimTime, 0.f, 2.f, 0.f);
            fit(s.PathCurve, 0.f, 100.f, 50.f);
            fit(s.MinSpeed, 0.f, 100.f, 2.f);
            fit(s.MaxSpeed, 0.f, 100.f, 6.5f);
            fit(s.BezierX1, 0.f, 1.f, 0.4f); fit(s.BezierY1, 0.f, 1.f, 0.f);
            fit(s.BezierX2, 0.f, 1.f, 0.2f); fit(s.BezierY2, 0.f, 1.f, 1.f);
            s.AimPath = std::clamp(s.AimPath, 0, 1);
            s.SmoothType = std::clamp(s.SmoothType, 0, 1);
            LoadValue(j, "Trigger", s.Trigger);
            if (j.contains("TriggerDelay"))
            {
                LoadValue(j, "TriggerDelay", s.TriggerDelayMin);
                s.TriggerDelayMax = s.TriggerDelayMin;
            }
            LoadValue(j, "TriggerDelayMin", s.TriggerDelayMin);
            LoadValue(j, "TriggerDelayMax", s.TriggerDelayMax);
            LoadValue(j, "TriggerCooldownMs", s.TriggerCooldownMs);
            LoadValue(j, "TriggerBoneMask", s.TriggerBoneMask);
            LoadValue(j, "TriggerStillOnly", s.TriggerStillOnly);
            LoadValue(j, "TriggerMaxSpeed", s.TriggerMaxSpeed);
            LoadValue(j, "AimSmokeCheck", s.AimSmokeCheck);
            LoadValue(j, "AimAirCheck", s.AimAirCheck);
            LoadValue(j, "AimFlashCheck", s.AimFlashCheck);
            LoadValue(j, "AimScopeCheck", s.AimScopeCheck);
            LoadValue(j, "TriggerAirCheck", s.TriggerAirCheck);
            LoadValue(j, "TriggerFlashCheck", s.TriggerFlashCheck);
            LoadValue(j, "TriggerScopeCheck", s.TriggerScopeCheck);
            LoadValue(j, "Rcs", s.Rcs);
            LoadValue(j, "RcsReturn", s.RcsReturn);
            LoadValue(j, "RcsBulletStart", s.RcsBulletStart);
            LoadValue(j, "RcsBulletEnd", s.RcsBulletEnd);
            LoadValue(j, "RcsX", s.RcsX);
            LoadValue(j, "RcsY", s.RcsY);
        }

        static void SaveAim(nlohmann::json& j, const Structs::AimConfig& a)
        {
            SaveLegit(j, a.General);
            j["TriggerKey"] = a.TriggerKey;
            j["TriggerKeyMode"] = a.TriggerKeyMode;
            j["AimbotKey"] = a.AimbotKey;
            j["AimbotKeyMode"] = a.AimbotKeyMode;
            j["AimbotFovColor"] = { a.AimbotFovColor.x, a.AimbotFovColor.y, a.AimbotFovColor.z, a.AimbotFovColor.w };
            j["TriggerNoMapFallback"] = a.TriggerNoMapFallback;
            SaveIndicator(j["AimIndicator"], a.AimIndicator);
            SaveIndicator(j["TriggerIndicator"], a.TriggerIndicator);
            auto& weapons = j["Weapons"];
            weapons = nlohmann::json::object();
            for (int i = 0; i < LegitWeapons::kCount; ++i)
            {
                auto& w = weapons[LegitWeapons::kList[i].key];
                w["Override"] = a.Weapons[i].Override;
                SaveLegit(w, a.Weapons[i].Settings);
            }
        }

        static void SaveColor(nlohmann::json& j, const char* key, const float (&c)[4])
        {
            j[key] = { c[0], c[1], c[2], c[3] };
        }

        static void LoadColor(const nlohmann::json& j, const char* key, float (&c)[4])
        {
            if (!j.contains(key) || !j[key].is_array() || j[key].size() < 4)
                return;
            for (int i = 0; i < 4; ++i)
                c[i] = j[key][i].get<float>();
        }

        template<typename T>
        static void LoadValue(const nlohmann::json& j, const char* key, T& out)
        {
            if (j.contains(key))
            {
                try { out = j[key].get<T>(); }
                catch (const nlohmann::json::exception& e) { LOG_ERROR("Config key '{}': {}", key, e.what()); }
            }
        }

        static void SaveGroup(nlohmann::json& j, const Structs::EspGroup& g)
        {
            j["Enabled"] = g.Enabled;
            j["Box"] = g.Box;
            j["Skeleton"] = g.Skeleton;
            j["SkeletonVisCheck"] = g.SkeletonVisCheck;
            j["Head"] = g.Head;
            j["HeadSize"] = g.HeadSize;
            j["Health"] = g.Health;
            j["Name"] = g.Name;
            j["Weapon"] = g.Weapon;
            j["HealthSide"] = g.HealthSide;
            j["HealthGap"] = g.HealthGap;
            j["NameSide"] = g.NameSide;
            j["WeaponSide"] = g.WeaponSide;
            j["WeaponIcon"] = g.WeaponIcon;
            SaveColor(j, "BoxColor", g.BoxColor);
            SaveColor(j, "SkeletonColor", g.SkeletonColor);
            SaveColor(j, "SkeletonHiddenColor", g.SkeletonHiddenColor);
            SaveColor(j, "NameColor", g.NameColor);
        }

        static void LoadGroup(const nlohmann::json& j, Structs::EspGroup& g)
        {
            LoadValue(j, "Enabled", g.Enabled);
            LoadValue(j, "Box", g.Box);
            LoadValue(j, "Skeleton", g.Skeleton);
            LoadValue(j, "SkeletonVisCheck", g.SkeletonVisCheck);
            LoadValue(j, "Head", g.Head);
            LoadValue(j, "HeadSize", g.HeadSize);
            g.HeadSize = std::isfinite(g.HeadSize) ? std::clamp(g.HeadSize, 1.f, 20.f) : 6.f;
            LoadValue(j, "Health", g.Health);
            LoadValue(j, "Name", g.Name);
            LoadValue(j, "Weapon", g.Weapon);
            LoadValue(j, "HealthSide", g.HealthSide);
            LoadValue(j, "HealthGap", g.HealthGap);
            g.HealthGap = std::isfinite(g.HealthGap) ? std::clamp(g.HealthGap, 0.f, 20.f) : 2.f;
            LoadValue(j, "NameSide", g.NameSide);
            LoadValue(j, "WeaponSide", g.WeaponSide);
            LoadValue(j, "WeaponIcon", g.WeaponIcon);
            LoadColor(j, "BoxColor", g.BoxColor);
            LoadColor(j, "SkeletonColor", g.SkeletonColor);
            LoadColor(j, "SkeletonHiddenColor", g.SkeletonHiddenColor);
            LoadColor(j, "NameColor", g.NameColor);
            MigrateSkeletonColors(g);
        }

        static void MigrateSkeletonColors(Structs::EspGroup& g)
        {
            const auto same = [](const float* c, std::initializer_list<float> want)
            {
                int i = 0;
                for (float w : want)
                    if (std::fabs(c[i++] - w) > 0.005f) return false;
                return true;
            };
            const Structs::EspGroup fresh{};
            if (same(g.SkeletonColor, { 1.f, 1.f, 1.f, 0.9f }))
                std::copy(std::begin(fresh.SkeletonColor), std::end(fresh.SkeletonColor), g.SkeletonColor);
            if (same(g.SkeletonHiddenColor, { 0.50f, 0.36f, 0.06f, 0.9f }) ||
                same(g.SkeletonHiddenColor, { 0.10f, 0.25f, 0.55f, 0.9f }) ||
                same(g.SkeletonHiddenColor, { 0.5f, 0.5f, 0.5f, 0.9f }))
                std::copy(std::begin(fresh.SkeletonHiddenColor), std::end(fresh.SkeletonHiddenColor), g.SkeletonHiddenColor);
        }

        static void SaveVisuals(nlohmann::json& j, const Structs::VisualsConfig& v)
        {
            j["Enabled"] = v.Enabled;
            j["VSync"] = v.VSync;
            j["Background"] = v.Background;
            j["AutoHideCursor"] = v.AutoHideCursor;
            j["VisibleOnly"] = v.VisibleOnly;
            j["ShowDormant"] = v.ShowDormant;
            j["TeamCheck"] = v.TeamCheck;
            j["VisConfirmSpotted"] = v.VisConfirmSpotted;
            j["MaxDistance"] = v.MaxDistance;
            SaveGroup(j["T"], v.T);
            SaveGroup(j["CT"], v.CT);
            j["BoxType"] = v.BoxType;
            j["BoxThickness"] = v.BoxThickness;
            j["BoxOutline"] = v.BoxOutline;
            j["BoxFilled"] = v.BoxFilled;
            j["BoxRounding"] = v.BoxRounding;
            j["SkeletonType"] = v.SkeletonType;
            j["SkeletonThickness"] = v.SkeletonThickness;
            SaveColor(j, "MenuAccent", v.MenuAccent);
        }

        static void LoadVisuals(const nlohmann::json& root, Structs::VisualsConfig& v)
        {
            if (!root.contains("Visuals"))
            {
                LOG_ERROR("Config file missing 'Visuals' section");
                return;
            }
            const auto& j = root["Visuals"];
            LoadValue(j, "Enabled", v.Enabled);
            LoadValue(j, "VSync", v.VSync);
            LoadValue(j, "Background", v.Background);
            LoadValue(j, "AutoHideCursor", v.AutoHideCursor);
            LoadValue(j, "VisibleOnly", v.VisibleOnly);
            LoadValue(j, "ShowDormant", v.ShowDormant);
            LoadValue(j, "TeamCheck", v.TeamCheck);
            LoadValue(j, "VisConfirmSpotted", v.VisConfirmSpotted);
            LoadValue(j, "MaxDistance", v.MaxDistance);
            if (j.contains("T")) LoadGroup(j["T"], v.T);
            if (j.contains("CT")) LoadGroup(j["CT"], v.CT);
            LoadValue(j, "BoxType", v.BoxType);
            LoadValue(j, "BoxThickness", v.BoxThickness);
            LoadValue(j, "BoxOutline", v.BoxOutline);
            LoadValue(j, "BoxFilled", v.BoxFilled);
            LoadValue(j, "BoxRounding", v.BoxRounding);
            LoadValue(j, "SkeletonType", v.SkeletonType);
            LoadValue(j, "SkeletonThickness", v.SkeletonThickness);
            LoadColor(j, "MenuAccent", v.MenuAccent);
        }

        static void SaveFuser(nlohmann::json& j, const Structs::FuserConfig& f)
        {
            j["Enabled"] = f.Enabled;
        }

        static void LoadFuser(const nlohmann::json& root, Structs::FuserConfig& f)
        {
            if (!root.contains("Fuser"))
                return;
            const auto& j = root["Fuser"];
            LoadValue(j, "Enabled", f.Enabled);
        }

        static void SavePos(nlohmann::json& j, const char* key, const float (&p)[2])
        {
            j[key] = { p[0], p[1] };
        }

        static void LoadPos(const nlohmann::json& j, const char* key, float (&p)[2])
        {
            if (!j.contains(key) || !j[key].is_array() || j[key].size() < 2)
                return;
            p[0] = j[key][0].get<float>();
            p[1] = j[key][1].get<float>();
        }

        static void SaveMisc(nlohmann::json& j, const Structs::MiscConfig& m)
        {
            j["UtilityTimers"]["Smoke"] = m.UtilityTimers.Smoke;
            j["UtilityTimers"]["Molotov"] = m.UtilityTimers.Molotov;
            j["UtilityTimers"]["MolotovRadius"] = m.UtilityTimers.MolotovRadius;
            j["UtilityTimers"]["GrenadeEsp"] = m.UtilityTimers.GrenadeEsp;
            j["Bomb"]["Enabled"] = m.Bomb.Enabled;
            j["Bomb"]["WorldMarker"] = m.Bomb.WorldMarker;
            SavePos(j["Bomb"], "Pos", m.Bomb.Pos);
            j["Spectators"]["Enabled"] = m.Spectators.Enabled;
            SavePos(j["Spectators"], "Pos", m.Spectators.Pos);
            j["Lineups"]["Enabled"] = m.Lineups.Enabled;
            j["Lineups"]["Range"] = m.Lineups.Range;
            j["Trajectory"]["Enabled"] = m.Trajectory.Enabled;
            SaveColor(j["Trajectory"], "Color", m.Trajectory.Color);
            j["WebRadar"]["Enabled"] = m.WebRadar.Enabled;
            j["WebRadar"]["AllowLan"] = m.WebRadar.AllowLan;
            j["WebRadar"]["Public"] = m.WebRadar.Public;
            j["WebRadar"]["MapStyle"] = m.WebRadar.MapStyle;
            j["Radar"]["Enabled"] = m.Radar.Enabled;
            j["Radar"]["ShowTeam"] = m.Radar.ShowTeam;
            j["Radar"]["ShowDead"] = m.Radar.ShowDead;
        }

        static void LoadMisc(const nlohmann::json& root, Structs::MiscConfig& m)
        {
            if (!root.contains("Misc"))
                return;
            const auto& j = root["Misc"];
            if (j.contains("UtilityTimers"))
            {
                LoadValue(j["UtilityTimers"], "Smoke", m.UtilityTimers.Smoke);
                LoadValue(j["UtilityTimers"], "Molotov", m.UtilityTimers.Molotov);
                LoadValue(j["UtilityTimers"], "MolotovRadius", m.UtilityTimers.MolotovRadius);
                LoadValue(j["UtilityTimers"], "GrenadeEsp", m.UtilityTimers.GrenadeEsp);
            }
            if (j.contains("Bomb"))
            {
                LoadValue(j["Bomb"], "Enabled", m.Bomb.Enabled);
                LoadValue(j["Bomb"], "WorldMarker", m.Bomb.WorldMarker);
                LoadPos(j["Bomb"], "Pos", m.Bomb.Pos);
            }
            if (j.contains("Spectators"))
            {
                LoadValue(j["Spectators"], "Enabled", m.Spectators.Enabled);
                LoadPos(j["Spectators"], "Pos", m.Spectators.Pos);
            }
            if (j.contains("Lineups"))
            {
                LoadValue(j["Lineups"], "Enabled", m.Lineups.Enabled);
                LoadValue(j["Lineups"], "Range", m.Lineups.Range);
            }
            if (j.contains("WebRadar"))
            {
                LoadValue(j["WebRadar"], "Enabled", m.WebRadar.Enabled);
                LoadValue(j["WebRadar"], "AllowLan", m.WebRadar.AllowLan);
                LoadValue(j["WebRadar"], "Public", m.WebRadar.Public);
                LoadValue(j["WebRadar"], "MapStyle", m.WebRadar.MapStyle);
            }
            if (j.contains("Trajectory"))
            {
                LoadValue(j["Trajectory"], "Enabled", m.Trajectory.Enabled);
                LoadColor(j["Trajectory"], "Color", m.Trajectory.Color);
            }
            if (j.contains("Radar"))
            {
                LoadValue(j["Radar"], "Enabled", m.Radar.Enabled);
                LoadValue(j["Radar"], "ShowTeam", m.Radar.ShowTeam);
                LoadValue(j["Radar"], "ShowDead", m.Radar.ShowDead);
            }
        }
    };
}

inline Config::AppConfig& config = Config::AppConfig::Get();
