#pragma once
#include "CheatCore.h"
#include <fstream>
#include <sstream>
#include <filesystem>
#include <iomanip>

namespace ConfigSystem {

    inline std::string GetConfigPath() {
        char localAppData[MAX_PATH]{};
        const DWORD len = GetEnvironmentVariableA("LOCALAPPDATA", localAppData, MAX_PATH);
        std::string baseDir;
        if (len > 0 && len < MAX_PATH)
            baseDir = std::string(localAppData) + "\\kittycheat";
        else
            baseDir = "kittycheat";

        std::error_code ec;
        std::filesystem::create_directories(baseDir, ec);

        return baseDir + "\\InternalConfig.ini";
    }

    inline std::string BuildConfigContents() {
        std::ostringstream out;
        out << std::setprecision(9);
        out << "[General]\n";
        out << "language=" << (config::IsRussian() ? 1 : 0) << "\n";
        out << "esp_enabled=" << (config::g_espEnabled ? 1 : 0) << "\n";
        out << "player_killer_enabled=" << (config::g_playerEspEnabled[0] ? 1 : 0) << "\n";
        out << "player_survivor_enabled=" << (config::g_playerEspEnabled[1] ? 1 : 0) << "\n";
        out << "player_distance_killer_enabled=" << (config::g_playerDistanceEnabled[0] ? 1 : 0) << "\n";
        out << "player_distance_survivor_enabled=" << (config::g_playerDistanceEnabled[1] ? 1 : 0) << "\n";
        out << "speed_hack=" << (config::g_speedHack ? 1 : 0) << "\n";
        out << "speed_hack_enabled=" << (config::g_speedHackEnabled ? 1 : 0) << "\n";
        out << "speed_hack_use_custom_time_dilation="
            << (config::g_speedHackUseCustomTimeDilation ? 1 : 0) << "\n";
        out << "jump_enabled=" << (config::g_jumpEnabled ? 1 : 0) << "\n";
        out << "totem_hex_only=" << (config::g_totemHexOnly ? 1 : 0) << "\n";
        for (int i = 0; i < static_cast<int>(EntityType::Count); ++i) {
            out << "esp_distance_" << i << "_m="
                << config::g_espDistanceMeters[static_cast<size_t>(i)] << "\n";
        }
        out << "moonwalk_enabled=" << (config::g_moonwalkEnabled.load() ? 1 : 0) << "\n";
        out << "moonwalk_bind=" << config::g_moonwalkBindVirtualKey.load() << "\n";
        out << "speed_bind=" << config::g_speedBindVirtualKey.load() << "\n";
        out << "auto_skill_check=" << (config::g_autoSkillCheck ? 1 : 0) << "\n";
        out << "auto_hook_struggle=" << (config::g_autoHookStruggle.load() ? 1 : 0) << "\n";
        out << "skill_check_target=" << config::g_skillCheckTarget << "\n";
        out << "skill_check_bind=" << config::g_skillCheckBindVK << "\n";
        out << "fov_enabled=" << (config::g_fovEnabled ? 1 : 0) << "\n";
        out << "fov_value=" << config::g_fovValue << "\n";
        out << "menu_bind=" << config::g_menuToggleBindVirtualKey << "\n";

        out << "\n[Chams]\n";
        for (int i = 0; i < static_cast<int>(EntityType::Count); ++i) {
            out << "text_" << i << "_enabled="
                << (config::g_entityTextEnabled[static_cast<size_t>(i)] ? 1 : 0) << "\n";
            out << "cham_" << i << "_enabled="
                << (config::chams[i].enabled ? 1 : 0) << "\n";
            out << "cham_" << i << "_color="
                << config::chams[i].color[0] << ","
                << config::chams[i].color[1] << ","
                << config::chams[i].color[2] << ","
                << config::chams[i].color[3] << "\n";
        }
        return out.str();
    }

    inline std::string g_lastAutoSavedContents;
    inline bool g_autoSaveReady = false;
    inline ULONGLONG g_lastAutoSaveCheckMs = 0;

    inline bool WriteConfigContents(const std::string& contents) {
        std::ofstream out(GetConfigPath(), std::ios::binary | std::ios::trunc);
        if (!out.is_open())
            return false;
        out.write(contents.data(), static_cast<std::streamsize>(contents.size()));
        out.flush();
        return out.good();
    }

    inline void Save() {
        const std::string contents = BuildConfigContents();
        if (WriteConfigContents(contents)) {
            g_lastAutoSavedContents = contents;
            g_autoSaveReady = true;
        }
    }

    inline void AutoSaveIfChanged() {
        const ULONGLONG now = GetTickCount64();
        if (g_lastAutoSaveCheckMs != 0 && now - g_lastAutoSaveCheckMs < 250)
            return;
        g_lastAutoSaveCheckMs = now;

        const std::string contents = BuildConfigContents();
        if (!g_autoSaveReady) {
            Save();
            return;
        }
        if (contents == g_lastAutoSavedContents)
            return;
        if (WriteConfigContents(contents))
            g_lastAutoSavedContents = contents;
    }

    inline void Load() {
        std::ifstream in(GetConfigPath());
        if (!in.is_open()) return;

        std::string line;
        bool haveGlobalDistance = false;
        float legacyGlobalDistance = 100.0f;
        std::array<bool, static_cast<size_t>(EntityType::Count)> haveCategoryDistance{};
        while (std::getline(in, line)) {
            if (line.empty() || line[0] == '[' || line[0] == ';' || line[0] == '#')
                continue;
            const size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            std::string key = line.substr(0, eq);
            std::string val = line.substr(eq + 1);
            while (!key.empty() && (key.back() == ' ' || key.back() == '\r')) key.pop_back();
            while (!val.empty() && (val.back() == ' ' || val.back() == '\r')) val.pop_back();

            auto toInt = [](const std::string& s, int def) {
                try { return std::stoi(s); }
                catch (...) { return def; }
                };
            auto toFloat = [](const std::string& s, float def) {
                try { return std::stof(s); }
                catch (...) { return def; }
                };

            if (key == "language") config::g_language = (toInt(val, 0) == 1) ? 1 : 0;
            else if (key == "esp_enabled") config::g_espEnabled = toInt(val, 1) != 0;
            else if (key == "player_killer_enabled") config::g_playerEspEnabled[0] = toInt(val, 1) != 0;
            else if (key == "player_survivor_enabled") config::g_playerEspEnabled[1] = toInt(val, 1) != 0;
            else if (key == "player_distance_killer_enabled") config::g_playerDistanceEnabled[0] = toInt(val, 1) != 0;
            else if (key == "player_distance_survivor_enabled") config::g_playerDistanceEnabled[1] = toInt(val, 1) != 0;
            else if (key == "esp_max_distance_m") {
                // Migrate the temporary global slider to categories that do not
                // already have an explicit saved distance.
                legacyGlobalDistance = (std::clamp)(toFloat(val, 100.0f), 5.0f, 500.0f);
                legacyGlobalDistance = std::round(legacyGlobalDistance / 5.0f) * 5.0f;
                haveGlobalDistance = true;
            }
            else if (key.rfind("esp_distance_", 0) == 0) {
                const size_t suffix = key.find("_m", 13);
                if (suffix != std::string::npos) {
                    const int idx = toInt(key.substr(13, suffix - 13), -1);
                    if (idx >= 0 && idx < static_cast<int>(EntityType::Count)) {
                        float distance = (std::clamp)(toFloat(val, 100.0f), 5.0f, 500.0f);
                        distance = std::round(distance / 5.0f) * 5.0f;
                        config::g_espDistanceMeters[static_cast<size_t>(idx)] = distance;
                        haveCategoryDistance[static_cast<size_t>(idx)] = true;
                    }
                }
            }
            else if (key == "speed_hack") {
                const bool on = toInt(val, 0) != 0;
                config::g_speedHack = on;
                config::g_speedHackEnabled = on;
            }
            else if (key == "speed_hack_enabled")
                config::g_speedHackEnabled = toInt(val, 0) != 0;
            else if (key == "speed_hack_use_custom_time_dilation")
                config::g_speedHackUseCustomTimeDilation = toInt(val, 1) != 0;
            else if (key == "jump_enabled") config::g_jumpEnabled = toInt(val, 0) != 0;
            else if (key == "totem_hex_only") config::g_totemHexOnly = toInt(val, 0) != 0;
            else if (key == "moonwalk_enabled") config::g_moonwalkEnabled.store(toInt(val, 0) != 0);
            else if (key == "moonwalk_bind") config::g_moonwalkBindVirtualKey.store(toInt(val, VK_XBUTTON2));
            else if (key == "speed_bind") config::g_speedBindVirtualKey.store(toInt(val, VK_XBUTTON1));
            else if (key == "auto_skill_check") config::g_autoSkillCheck = toInt(val, 0) != 0;
            else if (key == "auto_hook_struggle") config::g_autoHookStruggle.store(toInt(val, 0) != 0);
            else if (key == "skill_check_target")
                config::g_skillCheckTarget = (std::clamp)(toInt(val, 0), 0, 1);
            else if (key == "skill_check_bind") {
                const int bind = toInt(val, VK_SPACE);
                config::g_skillCheckBindVK = (bind > 0 && bind < 256) ? bind : VK_SPACE;
            }
            else if (key == "fov_enabled") config::g_fovEnabled = toInt(val, 0) != 0;
            else if (key == "fov_value") config::g_fovValue = toFloat(val, 105.0f);
            else if (key == "menu_bind") {
                const int bind = toInt(val, VK_INSERT);
                config::g_menuToggleBindVirtualKey = (bind > 0 && bind < 256) ? bind : VK_INSERT;
            }
            else if (key.rfind("text_", 0) == 0) {
                const size_t pos = key.find('_', 5);
                if (pos != std::string::npos && key.substr(pos + 1) == "enabled") {
                    const int idx = toInt(key.substr(5, pos - 5), -1);
                    if (idx >= 0 && idx < static_cast<int>(EntityType::Count))
                        config::g_entityTextEnabled[static_cast<size_t>(idx)] = toInt(val, 1) != 0;
                }
            }
            else if (key.rfind("cham_", 0) == 0) {
                const size_t pos = key.find('_', 5);
                if (pos != std::string::npos) {
                    const int idx = toInt(key.substr(5, pos - 5), -1);
                    if (idx >= 0 && idx < static_cast<int>(EntityType::Count)) {
                        if (key.substr(pos + 1) == "enabled")
                            config::chams[idx].enabled = toInt(val, 1) != 0;
                        else if (key.substr(pos + 1) == "color") {
                            std::stringstream ss(val);
                            std::string token;
                            int c = 0;
                            while (std::getline(ss, token, ',') && c < 4) {
                                config::chams[idx].color[c++] = toFloat(token, 1.0f);
                            }
                        }
                    }
                }
            }
        }
        if (haveGlobalDistance) {
            for (size_t i = 0; i < haveCategoryDistance.size(); ++i) {
                if (!haveCategoryDistance[i])
                    config::g_espDistanceMeters[i] = legacyGlobalDistance;
            }
        }
    }

    inline void ResetDefaults() {
        config::g_espEnabled = true;
        config::g_playerEspEnabled = { true, true };
        config::g_playerDistanceEnabled = { true, true };
        config::g_language = 0;
        config::g_espDistanceMeters.fill(100.0f);
        config::g_speedHack = false;
        config::g_speedHackEnabled = false;
        config::g_speedHackUseCustomTimeDilation = true;
        config::g_jumpEnabled = false;
        config::g_totemHexOnly = false;
        config::g_moonwalkEnabled.store(false);
        config::g_moonwalkBindVirtualKey.store(VK_XBUTTON2);
        config::g_captureMoonwalkBind.store(false);
        config::g_moonwalkBindWaitRelease.store(false);
        config::g_speedBindVirtualKey.store(VK_XBUTTON1);
        config::g_autoSkillCheck = false;
        config::g_autoHookStruggle.store(false);
        config::g_skillCheckTarget = 0;
        config::g_skillCheckBindVK = VK_SPACE;
        config::g_captureSkillCheckBind = false;
        config::g_skillCheckBindWaitRelease = false;
        config::g_captureMenuToggleBind = false;
        config::g_menuToggleBindWaitRelease = false;
        config::g_fovEnabled = false;
        config::g_fovValue = 105.0f;
        config::g_menuToggleBindVirtualKey = VK_INSERT;

        static constexpr float defaultColors[][4] = {
            { 0.0f, 1.0f, 0.0f, 1.0f },{ 1.0f, 1.0f, 0.0f, 1.0f },
            { 0.0f, 1.0f, 1.0f, 1.0f },{ 1.0f, 0.0f, 0.0f, 1.0f },
            { 1.0f, 0.5f, 0.0f, 1.0f },{ 1.0f, 0.2f, 0.6f, 1.0f },
            { 1.0f, 0.8f, 0.0f, 1.0f },{ 0.2f, 0.8f, 1.0f, 1.0f },
            { 0.7f, 0.3f, 1.0f, 1.0f },{ 0.8f, 0.2f, 1.0f, 1.0f },
            { 0.95f, 0.65f, 0.20f, 1.0f },{ 0.35f, 0.75f, 0.95f, 1.0f },
        };
        for (int i = 0; i < static_cast<int>(EntityType::Count); ++i) {
            config::chams[i].enabled = true;
            config::g_entityTextEnabled[static_cast<size_t>(i)] = true;
            for (int c = 0; c < 4; ++c)
                config::chams[i].color[c] = defaultColors[i][c];
        }
    }

    inline bool g_loaded = false;
    inline void EnsureLoaded() {
        if (g_loaded) return;
        g_loaded = true;

        const std::string path = GetConfigPath();
        std::error_code ec;
        const bool hasSavedConfig = std::filesystem::exists(path, ec) &&
            !ec && std::filesystem::file_size(path, ec) > 0 && !ec;

        Load();
        g_lastAutoSavedContents = BuildConfigContents();
        g_autoSaveReady = hasSavedConfig;
        if (!hasSavedConfig)
            Save();
    }
}