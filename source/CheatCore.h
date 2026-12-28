#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif

#define IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_ENABLE_FREETYPE

#include <vector>
#include <utility>
#include <algorithm>
#include <string>
#include <string_view>
#include <cstdio>
#include <thread>
#include <chrono>
#include <cmath>
#include <mutex>
#include <atomic>
#include <unordered_set>
#include <unordered_map>
#include <array>
#include <deque>
#include <cwctype>
#include <cwchar>
#include <cctype>
#include <limits>
#include <new>
#include <Windows.h>
#include <D3D11.h>
#include <dxgi.h>
#include "../imgui/imgui.h"
#include "../imgui/imgui_impl_dx11.h"
#include "../imgui/imgui_impl_win32.h"
#include "../imgui/imgui_freetype.h"
#include "../ThirdParty/MinHook/MinHook.h"
#include "Offsets.h"

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "freetype.lib")

inline void ApplyCustomTheme();
inline void RenderMenu();
inline void UnloadCheat();
inline DWORD WINAPI RunUnloadHotkeyLoop(LPVOID);

inline std::atomic<bool> g_fov_applied{ false };
inline std::atomic<bool> g_fov_runtime_allowed{ false };
inline std::atomic<uintptr_t> g_outline_dispatch_camera_manager{ 0 };
inline bool ApplyCameraFov(uintptr_t cam, uintptr_t cameraComponent, bool enabled, float value);
inline void ShutdownFovHook();
inline void InstallCameraProcessEventHook(uintptr_t sampleObject);
inline bool IsGameWindowForeground();
inline bool IsHexTotemActor(uintptr_t actor);

using CameraProcessEvent_t = void(__fastcall*)(void*, void*, void*);
inline CameraProcessEvent_t oCameraProcessEvent = nullptr;
inline std::atomic<bool> g_camera_process_event_hooked{ false };
inline uintptr_t g_camera_process_event_address = 0;
// ============================================================================
// SAFE MEMORY
// ============================================================================
namespace Memory {
    inline uintptr_t base = 0;

    template <typename T>
    inline T read(uintptr_t addr) {
        T out{};
        if (addr < 0x10000 || addr > 0x7FFFFFFFFFFF) return out;
        SIZE_T bytes = 0;
        if (!ReadProcessMemory(GetCurrentProcess(), (LPCVOID)addr, &out, sizeof(T), &bytes))
            return T{};
        return out;
    }

    template <typename T>
    inline bool write(uintptr_t addr, const T& val) {
        if (addr < 0x10000 || addr > 0x7FFFFFFFFFFF) return false;
        SIZE_T bytes = 0;
        return WriteProcessMemory(GetCurrentProcess(), (LPVOID)addr, &val, sizeof(T), &bytes) != FALSE;
    }

    inline bool valid(uintptr_t ptr) { return ptr > 0x400000 && ptr < 0x7FFFFFFFFFFF; }

    inline bool IsValidModuleBase(uintptr_t b) {
        if (b < 0x10000) return false;
        IMAGE_DOS_HEADER dos{};
        if (!ReadProcessMemory(GetCurrentProcess(), (LPCVOID)b, &dos, sizeof(dos), nullptr)) return false;
        if (dos.e_magic != IMAGE_DOS_SIGNATURE) return false;
        IMAGE_NT_HEADERS nt{};
        if (!ReadProcessMemory(GetCurrentProcess(), (LPCVOID)(b + dos.e_lfanew), &nt, sizeof(nt), nullptr)) return false;
        return nt.Signature == IMAGE_NT_SIGNATURE;
    }
}

// ============================================================================
// SDK
// ============================================================================
#ifndef _D3DMATRIX_DEFINED
#define _D3DMATRIX_DEFINED
typedef struct _D3DMATRIX {
    union {
        struct { float _11, _12, _13, _14, _21, _22, _23, _24, _31, _32, _33, _34, _41, _42, _43, _44; };
        float m[4][4];
    };
} D3DMATRIX;
#endif

namespace SDK {
    struct FVector {
        float X, Y, Z;
        FVector() : X(0), Y(0), Z(0) {}
        FVector(float x, float y, float z) : X(x), Y(y), Z(z) {}
        float Dot(const FVector& o) const { return X * o.X + Y * o.Y + Z * o.Z; }
        FVector operator-(const FVector& o) const { return FVector(X - o.X, Y - o.Y, Z - o.Z); }
        FVector operator+(const FVector& o) const { return FVector(X + o.X, Y + o.Y, Z + o.Z); }
        float Distance(const FVector& v) const {
            float dx = X - v.X, dy = Y - v.Y, dz = Z - v.Z;
            return std::sqrt(dx * dx + dy * dy + dz * dz);
        }
        bool IsFinite() const { return std::isfinite(X) && std::isfinite(Y) && std::isfinite(Z); }
        bool IsSane() const {
            return IsFinite() &&
                X > -200000.0f && X < 200000.0f &&
                Y > -200000.0f && Y < 200000.0f &&
                Z > -200000.0f && Z < 200000.0f;
        }
    };
    struct FRotator { float Pitch, Yaw, Roll; };
    struct FMinimalViewInfo {
        FVector Location;
        FRotator Rotation;
        float FOV;
        float DesiredFOV;
        bool IsSane() const {
            return Location.IsSane() &&
                std::isfinite(Rotation.Pitch) && Rotation.Pitch >= -89.0f && Rotation.Pitch <= 89.0f &&
                std::isfinite(Rotation.Yaw) && Rotation.Yaw >= -360.0f && Rotation.Yaw <= 360.0f &&
                std::isfinite(Rotation.Roll) && Rotation.Roll >= -45.0f && Rotation.Roll <= 45.0f &&
                std::isfinite(FOV) && FOV >= 30.0f && FOV <= 170.0f;
        }
    };

    inline bool ReadCameraView(uintptr_t cameraManager, FMinimalViewInfo& outView) {
        if (!Memory::valid(cameraManager)) return false;
        outView = Memory::read<FMinimalViewInfo>(cameraManager + Offsets::CameraCachePrivate + Offsets::Cam_POV);
        if (outView.IsSane()) return true;
        outView = Memory::read<FMinimalViewInfo>(cameraManager + Offsets::CameraCache + Offsets::Cam_POV);
        return outView.IsSane();
    }
}

// ============================================================================
// CONFIG / TYPES
// ============================================================================
enum class EntityType : int {
    Pallet = 0, Generator, Window, Killer, Survivor,
    Trap, Hatch, Hook, Totem, Gate, Chest, Locker, Count
};

struct ChamConfig {
    bool  enabled;
    float color[4];
    SDK::FVector extent;
    SDK::FVector offset;
};

namespace config {
    inline std::string GetVirtualKeyDisplayName(int key) {
        switch (key) {
        case VK_BACK: return "Backspace";
        case VK_TAB: return "Tab";
        case VK_RETURN: return "Enter";
        case VK_PAUSE: return "Pause";
        case VK_CAPITAL: return "Caps Lock";
        case VK_ESCAPE: return "Escape";
        case VK_SPACE: return "Space";
        case VK_PRIOR: return "Page Up";
        case VK_NEXT: return "Page Down";
        case VK_END: return "End";
        case VK_HOME: return "Home";
        case VK_LEFT: return "Left";
        case VK_UP: return "Up";
        case VK_RIGHT: return "Right";
        case VK_DOWN: return "Down";
        case VK_INSERT: return "Insert";
        case VK_DELETE: return "Delete";
        case VK_NUMLOCK: return "Num Lock";
        case VK_MULTIPLY: return "Num *";
        case VK_ADD: return "Num +";
        case VK_SUBTRACT: return "Num -";
        case VK_DECIMAL: return "Num .";
        case VK_DIVIDE: return "Num /";
        case VK_LSHIFT:
        case VK_RSHIFT: return "Shift";
        case VK_LCONTROL:
        case VK_RCONTROL: return "Ctrl";
        case VK_LMENU:
        case VK_RMENU: return "Alt";
        case VK_LBUTTON: return "Mouse Left";
        case VK_RBUTTON: return "Mouse Right";
        case VK_MBUTTON: return "Mouse Middle";
        case VK_XBUTTON1: return "Mouse X1";
        case VK_XBUTTON2: return "Mouse X2";
        default: break;
        }

        if (key >= VK_NUMPAD0 && key <= VK_NUMPAD9)
            return "Num " + std::to_string(key - VK_NUMPAD0);
        if (key >= VK_F1 && key <= VK_F24)
            return "F" + std::to_string(key - VK_F1 + 1);

        char name[64]{};
        const UINT scan = MapVirtualKeyA(static_cast<UINT>(key), MAPVK_VK_TO_VSC_EX);
        LONG keyData = static_cast<LONG>((scan & 0xFFu) << 16);
        if ((scan & 0xFF00u) != 0)
            keyData |= (1L << 24);
        if (GetKeyNameTextA(keyData, name, static_cast<int>(sizeof(name))) > 0)
            return name;
        return "VK " + std::to_string(key);
    }

    inline ChamConfig chams[(int)EntityType::Count] = {
        { true,{ 0.0f, 1.0f, 0.0f, 1.0f },{ 85.0f, 20.0f, 55.0f },{ 0.0f, 0.0f, 55.0f } },
        { true,{ 1.0f, 1.0f, 0.0f, 1.0f },{ 70.0f, 50.0f, 75.0f },{ 0.0f, 0.0f, 75.0f } },
        { true,{ 0.0f, 1.0f, 1.0f, 1.0f },{ 75.0f, 20.0f, 55.0f },{ 0.0f, 0.0f, 55.0f } },
        { true,{ 1.0f, 0.0f, 0.0f, 1.0f },{ 35.0f, 35.0f, 90.0f },{ 0.0f, 0.0f, 0.0f } },
        { true,{ 1.0f, 0.5f, 0.0f, 1.0f },{ 32.0f, 32.0f, 85.0f },{ 0.0f, 0.0f, 0.0f } },
        { true,{ 1.0f, 0.2f, 0.6f, 1.0f },{ 25.0f, 25.0f, 10.0f },{ 0.0f, 0.0f, 10.0f } },
        { true,{ 1.0f, 0.8f, 0.0f, 1.0f },{ 50.0f, 50.0f, 12.0f },{ 0.0f, 0.0f, 12.0f } },
        { true,{ 0.2f, 0.8f, 1.0f, 1.0f },{ 40.0f, 40.0f, 100.0f },{ 0.0f, 0.0f, 100.0f } },
        { true,{ 0.7f, 0.3f, 1.0f, 1.0f },{ 30.0f, 30.0f, 40.0f },{ 0.0f, 0.0f, 40.0f } },
        { true,{ 0.8f, 0.2f, 1.0f, 1.0f },{ 100.0f, 30.0f, 100.0f },{ 0.0f, 0.0f, 100.0f } },
        { true,{ 0.95f, 0.65f, 0.20f, 1.0f },{ 38.0f, 38.0f, 42.0f },{ 0.0f, 0.0f, 42.0f } },
        { true,{ 0.35f, 0.75f, 0.95f, 1.0f },{ 45.0f, 45.0f, 100.0f },{ 0.0f, 0.0f, 100.0f } },
    };

    inline bool g_totemHexOnly = false;
    inline bool g_speedHack = false;
    inline bool g_speedHackEnabled = false;
    inline bool g_speedHackUseCustomTimeDilation = true;
    inline bool g_jumpEnabled = false;
    inline std::atomic<bool> g_moonwalkEnabled{ false };
    inline std::atomic<int> g_moonwalkBindVirtualKey{ VK_XBUTTON2 };
    inline std::atomic<bool> g_captureMoonwalkBind{ false };
    inline std::atomic<bool> g_moonwalkBindWaitRelease{ false };
    inline bool g_moonwalkToggleState = false;
    inline std::atomic<int> g_speedBindVirtualKey{ VK_XBUTTON1 };
    inline std::atomic<bool> g_captureSpeedBind{ false };
    inline std::atomic<bool> g_speedBindWaitRelease{ false };
    inline bool g_speedToggleState = false;

    inline int GetSpeedBindKey() {
        const int key = g_speedBindVirtualKey.load(std::memory_order_acquire);
        return (key > 0 && key < 256) ? key : VK_XBUTTON1;
    }

    inline constexpr float GetSpeedPresetMultiplier() noexcept { return 1.10f; }

    inline void PollSpeedBindCapture();

    inline std::string GetSpeedBindName() {
        return GetVirtualKeyDisplayName(GetSpeedBindKey());
    }

    inline bool  g_fovEnabled = false;
    inline float g_fovValue = 105.0f;
    inline bool  g_autoSkillCheck = false;
    inline std::atomic<bool> g_autoHookStruggle{ false };
    inline int   g_skillCheckBindVK = VK_SPACE;
    inline bool  g_captureSkillCheckBind = false;
    inline bool  g_skillCheckBindWaitRelease = false;
    inline int   g_menuToggleBindVirtualKey = VK_INSERT;
    inline bool  g_captureMenuToggleBind = false;
    inline bool  g_menuToggleBindWaitRelease = false;
    inline bool  g_menuToggleIgnoreHeld = false;

    inline int GetMenuToggleBindKey() {
        return (g_menuToggleBindVirtualKey > 0 && g_menuToggleBindVirtualKey < 256)
            ? g_menuToggleBindVirtualKey : VK_INSERT;
    }

    inline std::string GetMenuToggleBindName() {
        return GetVirtualKeyDisplayName(GetMenuToggleBindKey());
    }

    inline int   g_skillCheckTarget = 0;
    inline std::atomic<int> g_skillCheckStatus{ 0 };

    inline int GetSkillCheckBindKey() {
        return (g_skillCheckBindVK > 0 && g_skillCheckBindVK < 256)
            ? g_skillCheckBindVK : VK_SPACE;
    }

    inline std::string GetSkillCheckBindName() {
        return GetVirtualKeyDisplayName(GetSkillCheckBindKey());
    }

    inline int g_language = 0; // 0 = English, 1 = Russian
    inline bool IsRussian() noexcept { return g_language == 1; }

    inline bool  g_espEnabled = true;
    // Independent render distance for each ESP category. Values are quantized to 5 m.
    inline std::array<float, static_cast<size_t>(EntityType::Count)> g_espDistanceMeters = [] {
        std::array<float, static_cast<size_t>(EntityType::Count)> values{};
        values.fill(100.0f);
        return values;
        }();
    // Text labels are independent from native outline/chams visibility.
    inline std::array<bool, static_cast<size_t>(EntityType::Count)> g_entityTextEnabled = {
        true, true, true, true, true, true, true, true, true, true, true, true
    };
    // Per-player ESP master and distance filtering. Index 0 = Killer, index 1 = Survivor.
    inline std::array<bool, 2> g_playerEspEnabled = { true, true };
    inline std::array<bool, 2> g_playerDistanceEnabled = { true, true };
    inline int PlayerDistanceSlot(EntityType type) noexcept {
        if (type == EntityType::Killer) return 0;
        if (type == EntityType::Survivor) return 1;
        return -1;
    }
    inline std::array<std::atomic<int>, static_cast<size_t>(EntityType::Count)> g_entityCounts{};
    inline std::array<std::atomic<int>, static_cast<size_t>(EntityType::Count)> g_outlineComponentCounts{};

    // --- Server-authoritative features ---
}

struct FQuat4 { float X = 0.0f, Y = 0.0f, Z = 0.0f, W = 1.0f; };
struct Entity {
    SDK::FVector position;
    EntityType type = EntityType::Count;
    uintptr_t actor = 0;
    uintptr_t rootComponent = 0;
    uintptr_t outlineActor = 0;
    uintptr_t outlineComponent = 0;
    bool outlineLookupAttempted = false;
    ULONGLONG outlineNextLookupTick = 0;
    std::string displayName;
    SDK::FVector extent{};
    SDK::FVector worldBoundsOrigin{};
    SDK::FVector scale{ 1.0f, 1.0f, 1.0f };
    FQuat4 rotation{};
    bool hasRotation = false;
    bool hasWorldBounds = false;
    float labelTopOffset = 0.0f;
    bool hasLabelTopOffset = false;
    // Gate labels use a confirmed switch/interactor anchor when available.
    // This lets the overlay retain the last stable label position across scan gaps.
    bool hasGateControlAnchor = false;
};
struct LocalPlayer { SDK::FMinimalViewInfo FMinimalViewInfo; };

inline const char* EntityTypeDisplayName(EntityType type);

struct Globals {
    int ScreenWidth = 1920, ScreenHeight = 1080;
    uintptr_t base_address = 0;
    std::atomic<bool> show_menu{ false };
    std::atomic<bool> should_exit{ false };
    std::atomic<bool> cheat_enabled{ true };
    float ScreenCenterX = 960.0f, ScreenCenterY = 540.0f;
    std::atomic<bool> world_ready{ false };
    std::atomic<bool> game_ready{ false };
    std::atomic<bool> in_match{ false };
    std::atomic<bool> unloading{ false };
    HMODULE self_module = nullptr;
    HANDLE entity_thread = nullptr;
    HANDLE local_thread = nullptr;
    HANDLE unload_hotkey_thread = nullptr;
    DWORD unload_hotkey_thread_id = 0;
    std::atomic<bool> unload_hotkey_ready{ false };
    std::atomic<bool> unload_requested{ false };

    std::atomic<int> speed_status{ 0 };
};
inline Globals globals;

namespace config {
    // Returns -1 for Escape, 0 while waiting/no key, or the captured virtual key.
    inline int PollCapturedVirtualKey(bool& waitRelease, bool allowInsert = true) {
        if (waitRelease) {
            for (int vk = 1; vk < 256; ++vk) {
                if (GetAsyncKeyState(vk) & 0x8000)
                    return 0;
            }
            waitRelease = false;
            return 0;
        }

        if (GetAsyncKeyState(VK_ESCAPE) & 0x8000)
            return -1;

        for (int vk = 1; vk < 256; ++vk) {
            if (vk == VK_ESCAPE || vk == VK_F11 || vk == VK_END ||
                (!allowInsert && vk == VK_INSERT))
                continue;
            if (GetAsyncKeyState(vk) & 0x8000)
                return vk;
        }
        return 0;
    }

    inline void PollMenuToggleBindCapture() {
        if (!g_captureMenuToggleBind)
            return;
        if (!globals.show_menu || globals.unloading.load(std::memory_order_acquire)) {
            g_captureMenuToggleBind = false;
            g_menuToggleBindWaitRelease = false;
            return;
        }
        const int key = PollCapturedVirtualKey(g_menuToggleBindWaitRelease, true);
        if (key < 0)
            g_captureMenuToggleBind = false;
        else if (key > 0) {
            g_menuToggleBindVirtualKey = key;
            g_captureMenuToggleBind = false;
        }
    }

    inline void PollSkillCheckBindCapture() {
        if (!g_captureSkillCheckBind)
            return;
        if (!globals.show_menu || globals.unloading.load(std::memory_order_acquire)) {
            g_captureSkillCheckBind = false;
            g_skillCheckBindWaitRelease = false;
            return;
        }
        const int key = PollCapturedVirtualKey(g_skillCheckBindWaitRelease, true);
        if (key < 0)
            g_captureSkillCheckBind = false;
        else if (key > 0) {
            g_skillCheckBindVK = key;
            g_captureSkillCheckBind = false;
        }
    }

    inline int GetMoonwalkBindKey() {
        const int key = g_moonwalkBindVirtualKey.load(std::memory_order_acquire);
        return (key > 0 && key < 256) ? key : VK_XBUTTON2;
    }

    inline std::string GetMoonwalkBindName() {
        return GetVirtualKeyDisplayName(GetMoonwalkBindKey());
    }

    inline void PollMoonwalkBindCapture() {
        if (!g_captureMoonwalkBind.load(std::memory_order_acquire)) return;
        if (!globals.show_menu || globals.unloading.load(std::memory_order_acquire)) {
            g_captureMoonwalkBind.store(false, std::memory_order_release);
            g_moonwalkBindWaitRelease.store(false, std::memory_order_release);
            return;
        }
        if (g_moonwalkBindWaitRelease.load(std::memory_order_acquire)) {
            for (int vk = 1; vk < 256; ++vk)
                if (GetAsyncKeyState(vk) & 0x8000) return;
            g_moonwalkBindWaitRelease.store(false, std::memory_order_release);
            return;
        }
        if (GetAsyncKeyState(VK_ESCAPE) & 0x8000) {
            g_captureMoonwalkBind.store(false, std::memory_order_release);
            return;
        }
        for (int vk = 1; vk < 256; ++vk) {
            if (vk == VK_ESCAPE || vk == VK_INSERT || vk == VK_F11 || vk == VK_END) continue;
            if (GetAsyncKeyState(vk) & 0x8000) {
                g_moonwalkBindVirtualKey.store(vk, std::memory_order_release);
                g_captureMoonwalkBind.store(false, std::memory_order_release);
                break;
            }
        }
    }

    inline void PollSpeedBindCapture() {
        if (!g_captureSpeedBind.load(std::memory_order_acquire))
            return;

        if (!globals.show_menu || globals.unloading.load(std::memory_order_acquire)) {
            g_captureSpeedBind.store(false, std::memory_order_release);
            g_speedBindWaitRelease.store(false, std::memory_order_release);
            return;
        }

        if (g_speedBindWaitRelease.load(std::memory_order_acquire)) {
            for (int vk = 1; vk < 256; ++vk) {
                if (GetAsyncKeyState(vk) & 0x8000)
                    return;
            }
            g_speedBindWaitRelease.store(false, std::memory_order_release);
            return;
        }

        if (GetAsyncKeyState(VK_ESCAPE) & 0x8000) {
            g_captureSpeedBind.store(false, std::memory_order_release);
            return;
        }

        for (int vk = 1; vk < 256; ++vk) {
            if (vk == VK_ESCAPE || vk == VK_INSERT || vk == VK_F11 || vk == VK_END)
                continue;
            if (GetAsyncKeyState(vk) & 0x8000) {
                g_speedBindVirtualKey.store(vk, std::memory_order_release);
                g_captureSpeedBind.store(false, std::memory_order_release);
                break;
            }
        }
    }
}

inline std::mutex g_state_mutex;
inline std::mutex g_camera_process_event_mutex;

inline const char* UiText(const char* english) {
    if (!english || !config::IsRussian()) return english ? english : "";
    static const std::unordered_map<std::string_view, std::string_view> translations = {
        { "Activation key: %s", "Клавиша активации: %s" },
        { "Language and menu options", "Язык и параметры меню" },
        { "Auto Skill Check", "Автопроверка реакции" },
        { "Automation", "Автоматизация" },
        { "Auto Struggle (Hook Stage 2)", "Автосопротивление (2-я стадия крюка)" },
        { "Camera", "Камера" },
        { "Chams", "Подсветка" },
        { "Chams color", "Цвет подсветки" },
        { "Change bind", "Изменить клавишу" },
        { "Change menu bind", "Изменить клавишу меню" },
        { "Chests", "Сундуки" },
        { "Current bind: %s", "Текущая клавиша: %s" },
        { "Dead by Daylight", "Dead by Daylight" },
        { "ESP / native outlines", "ESP / штатные контуры" },
        { "ESP distance", "Дистанция ESP" },
        { "Exit gates", "Ворота выхода" },
        { "Exploits", "Читы" },
        { "FOV", "FOV" },
        { "FOV changer", "Изменение поля зрения (FOV)" },
        { "Generators", "Генераторы" },
        { "Hatch", "Люк" },
        { "Hold: %s", "Удерживать: %s" },
        { "Hooks", "Крюки" },
        { "Jump (Space)", "Прыжок (Пробел)" },
        { "Killer", "Маньяк" },
        { "Killer glow", "Свечение маньяка" },
        { "Kittycheat", "Kittycheat" },
        { "Language", "Язык" },
        { "Lockers", "Шкафы" },
        { "Menu", "Меню" },
        { "Moonwalk", "Лунная походка" },
        { "Movement", "Движение" },
        { "Movement, automation and camera options", "Движение, автоматизация и камера" },
        { "Only Hex Totems", "Только гекс-тотемы" },
        { "Pallets", "Поддоны" },
        { "Player and world overlay options", "Отображение игроков и объектов мира" },
        { "Players", "Игроки" },
        { "Preferences", "Предпочтения" },
        { "Settings", "Настройки" },
        { "Speed Hack (1.10x)", "Ускорение (1.10x)" },
        { "Survivor only; camera stays independent.", "Только для выжившего; камера не меняется." },
        { "Survivors", "Выжившие" },
        { "Target", "Цель" },
        { "Text", "Текст" },
        { "Toggle bind: %s", "Клавиша меню: %s" },
        { "Totems", "Тотемы" },
        { "Traps", "Ловушки" },
        { "Visuals", "Визуал" },
        { "Waiting for bind...", "Нажмите клавишу..." },
        { "Windows", "Окна" },
        { "World objects", "Объекты мира" },
        { "Mouse Left", "Левая кнопка мыши" },
        { "Mouse Right", "Правая кнопка мыши" },
        { "Mouse Middle", "Колесо мыши" },
        { "Mouse X1", "Боковая кнопка X1" },
        { "Mouse X2", "Боковая кнопка X2" },
        { "Space", "Пробел" },
        { "English", "Английский" },
        { "Russian", "Русский" },
        { "Good", "Хорошая" },
        { "Great", "Отличная" },
        { "Enter", "Ввод" },
        { "Shift", "Shift" },
        { "Ctrl", "Ctrl" },
        { "Alt", "Alt" },
    };
    const auto it = translations.find(english);
    return it != translations.end() ? it->second.data() : english;
}


// ============================================================================
// OVERLAY
// ============================================================================
inline D3DMATRIX CreateMatrix(SDK::FRotator rot) {
    const double DEG_TO_RAD = 3.14159265358979323846 / 180.0;
    double SP = sin(rot.Pitch * DEG_TO_RAD), CP = cos(rot.Pitch * DEG_TO_RAD);
    double SY = sin(rot.Yaw * DEG_TO_RAD), CY = cos(rot.Yaw * DEG_TO_RAD);
    double SR = sin(rot.Roll * DEG_TO_RAD), CR = cos(rot.Roll * DEG_TO_RAD);
    D3DMATRIX m{};
    m.m[0][0] = (float)(CP * CY);                   m.m[0][1] = (float)(CP * SY);                   m.m[0][2] = (float)(SP); m.m[0][3] = 0.f;
    m.m[1][0] = (float)(SR * SP * CY - CR * SY);    m.m[1][1] = (float)(SR * SP * SY + CR * CY);    m.m[1][2] = (float)(-SR * CP); m.m[1][3] = 0.f;
    m.m[2][0] = (float)(-(CR * SP * CY + SR * SY)); m.m[2][1] = (float)(CY * SR - CR * SP * SY);    m.m[2][2] = (float)(CR * CP); m.m[2][3] = 0.f;
    m.m[3][0] = 0.f;                                m.m[3][1] = 0.f;                                m.m[3][2] = 0.f; m.m[3][3] = 1.f;
    return m;
}

class Overlay {
public:
    bool WorldToScreen(const SDK::FMinimalViewInfo& camera, const SDK::FVector& WorldLocation, SDK::FVector& out) {
        out = SDK::FVector(0, 0, 0);
        if (!camera.IsSane() || !WorldLocation.IsSane()) return false;

        D3DMATRIX tempMatrix = CreateMatrix(camera.Rotation);
        SDK::FVector vAxisX(tempMatrix.m[0][0], tempMatrix.m[0][1], tempMatrix.m[0][2]);
        SDK::FVector vAxisY(tempMatrix.m[1][0], tempMatrix.m[1][1], tempMatrix.m[1][2]);
        SDK::FVector vAxisZ(tempMatrix.m[2][0], tempMatrix.m[2][1], tempMatrix.m[2][2]);
        SDK::FVector vDelta = WorldLocation - camera.Location;
        double dX = vDelta.Dot(vAxisY), dY = vDelta.Dot(vAxisZ), dZ = vDelta.Dot(vAxisX);

        if (!std::isfinite(dX) || !std::isfinite(dY) || !std::isfinite(dZ) || dZ < 2.0) return false;

        double tanHalf = tan(camera.FOV * 3.14159265358979323846 / 360.0);
        if (tanHalf <= 0.0001 || !std::isfinite(tanHalf)) return false;

        double sx = globals.ScreenCenterX, sy = globals.ScreenCenterY;
        double px = sx + dX * (sx / tanHalf) / dZ;
        double py = sy - dY * (sx / tanHalf) / dZ;

        if (!std::isfinite(px) || !std::isfinite(py)) return false;
        if (px < -5000.0 || px > globals.ScreenWidth + 5000.0 ||
            py < -5000.0 || py > globals.ScreenHeight + 5000.0) return false;

        out.X = (float)px;
        out.Y = (float)py;
        out.Z = (float)dZ;
        return true;
    }
};

class Cheat {
public:
    std::vector<Entity> entities;

    LocalPlayer GetLocalPlayer() {
        LocalPlayer lp = {};
        if (!globals.base_address || !globals.game_ready) return lp;
        uintptr_t uworld = Memory::read<uintptr_t>(globals.base_address + Offsets::GWorld);
        if (!Memory::valid(uworld)) return lp;
        uintptr_t gi = Memory::read<uintptr_t>(uworld + Offsets::OwningGameInstance);
        if (!Memory::valid(gi)) return lp;
        uintptr_t lpa = Memory::read<uintptr_t>(gi + Offsets::LocalPlayers);
        if (!Memory::valid(lpa)) return lp;
        uintptr_t lp_ptr = Memory::read<uintptr_t>(lpa);
        if (!Memory::valid(lp_ptr)) return lp;
        uintptr_t pc = Memory::read<uintptr_t>(lp_ptr + Offsets::PlayerController);
        if (!Memory::valid(pc)) return lp;
        uintptr_t cam = Memory::read<uintptr_t>(pc + Offsets::PlayerCameraManager);
        if (!Memory::valid(cam)) return lp;
        SDK::ReadCameraView(cam, lp.FMinimalViewInfo);
        return lp;
    }
};

namespace global { inline Overlay* overlay = nullptr; inline Cheat* m_cheat = nullptr; }

struct ComponentWorldTransform {
    SDK::FVector position{};
    SDK::FVector scale{ 1.0f, 1.0f, 1.0f };
    FQuat4 rotation{};
    bool hasPosition = false;
    bool hasRotation = false;
};

inline bool IsNonZeroVector(const SDK::FVector& value) {
    return std::fabs(value.X) > 0.01f || std::fabs(value.Y) > 0.01f || std::fabs(value.Z) > 0.01f;
}

inline ComponentWorldTransform ReadComponentWorldTransform(uintptr_t component) {
    ComponentWorldTransform result{};
    if (!Memory::valid(component)) return result;

    const SDK::FVector world = Memory::read<SDK::FVector>(component + Offsets::ComponentToWorld_Translation);
    const FQuat4 quat = Memory::read<FQuat4>(component + 0x0180);
    const SDK::FVector scale = Memory::read<SDK::FVector>(component + 0x01A0);

    if (world.IsSane() && IsNonZeroVector(world)) {
        result.position = world;
        result.hasPosition = true;
    }

    const double quatLengthSq = static_cast<double>(quat.X) * quat.X +
        static_cast<double>(quat.Y) * quat.Y + static_cast<double>(quat.Z) * quat.Z +
        static_cast<double>(quat.W) * quat.W;
    if (std::isfinite(quatLengthSq) && quatLengthSq > 0.50 && quatLengthSq < 1.50) {
        const float invLength = static_cast<float>(1.0 / std::sqrt(quatLengthSq));
        result.rotation = { quat.X * invLength, quat.Y * invLength, quat.Z * invLength, quat.W * invLength };
        result.hasRotation = true;
    }

    if (scale.IsSane() && scale.X > 0.01f && scale.X < 20.0f &&
        scale.Y > 0.01f && scale.Y < 20.0f && scale.Z > 0.01f && scale.Z < 20.0f)
        result.scale = scale;

    if (!result.hasPosition) {
        const uintptr_t parent = Memory::read<uintptr_t>(component + Offsets::Scene_AttachParent);
        if (!Memory::valid(parent)) {
            const SDK::FVector relative = Memory::read<SDK::FVector>(component + Offsets::RelativeLocation);
            if (relative.IsSane()) {
                result.position = relative;
                result.hasPosition = true;
            }
        }
    }
    return result;
}

inline SDK::FVector ReadActorWorldPosition(uintptr_t actor, uintptr_t preferredComponent, ComponentWorldTransform* outTransform = nullptr) {
    ComponentWorldTransform transform = ReadComponentWorldTransform(preferredComponent);
    if (!transform.hasPosition) {
        const uintptr_t root = Memory::read<uintptr_t>(actor + Offsets::RootComponent);
        if (root != preferredComponent) {
            const ComponentWorldTransform rootTransform = ReadComponentWorldTransform(root);
            if (rootTransform.hasPosition) transform = rootTransform;
        }
    }

    if (!transform.hasPosition) {
        const SDK::FVector replicated = Memory::read<SDK::FVector>(actor + Offsets::ReplicatedMovement_Location);
        if (replicated.IsSane() && IsNonZeroVector(replicated)) {
            transform.position = replicated;
            transform.hasPosition = true;
        }
    }

    if (outTransform) *outTransform = transform;
    return transform.hasPosition ? transform.position : SDK::FVector{};
}

inline SDK::FVector RotateVectorByQuat(const SDK::FVector& v, const FQuat4& q) {
    const SDK::FVector qv(q.X, q.Y, q.Z);
    const SDK::FVector t(
        2.0f * (qv.Y * v.Z - qv.Z * v.Y),
        2.0f * (qv.Z * v.X - qv.X * v.Z),
        2.0f * (qv.X * v.Y - qv.Y * v.X));
    const SDK::FVector cross(
        qv.Y * t.Z - qv.Z * t.Y,
        qv.Z * t.X - qv.X * t.Z,
        qv.X * t.Y - qv.Y * t.X);
    return SDK::FVector(v.X + q.W * t.X + cross.X,
        v.Y + q.W * t.Y + cross.Y, v.Z + q.W * t.Z + cross.Z);
}

// ============================================================================
// ESP text labels. Geometry highlighting is handled by DBD's own outline
// component; the overlay no longer draws any 2D boxes around world actors.
// ============================================================================
namespace Esp {
    inline float FallbackLabelTopOffset(EntityType type) {
        switch (type) {
        case EntityType::Generator: return 65.0f;
        case EntityType::Pallet:    return 80.0f;
        case EntityType::Window:    return 190.0f;
        case EntityType::Hook:      return 225.0f;
        case EntityType::Totem:     return 65.0f;
        case EntityType::Trap:      return 25.0f;
        case EntityType::Hatch:     return 55.0f;
        case EntityType::Gate:      return 24.0f;
        case EntityType::Chest:     return 95.0f;
        case EntityType::Locker:    return 185.0f;
        case EntityType::Killer:
        case EntityType::Survivor:  return 175.0f;
        default:                    return 80.0f;
        }
    }

    // Read the character capsule transform at render time. The entity worker
    // scans the world independently and can finish a frame later than Present;
    // using the live capsule keeps the nickname attached to the current pawn.
    inline bool ResolveLiveCharacterAnchor(
        const Entity& entity,
        SDK::FVector& outPosition,
        float& outTopOffset)
    {
        outTopOffset = 0.0f;
        if ((entity.type != EntityType::Killer && entity.type != EntityType::Survivor) ||
            !Memory::valid(entity.actor))
            return false;

        const uintptr_t capsule = Memory::read<uintptr_t>(
            entity.actor + Offsets::Character_CapsuleComponent);
        ComponentWorldTransform transform{};
        if (Memory::valid(capsule)) {
            transform = ReadComponentWorldTransform(capsule);

            const float halfHeight = Memory::read<float>(
                capsule + Offsets::Capsule_HalfHeight);
            if (std::isfinite(halfHeight) && halfHeight >= 35.0f && halfHeight <= 180.0f)
                outTopOffset = halfHeight + 7.0f;
        }

        // A few pawn variants expose the capsule late or without a usable
        // ComponentToWorld. Fall back to the current root transform, not to an
        // extrapolated position that could drift away from the character.
        if (!transform.hasPosition) {
            const uintptr_t root = Memory::read<uintptr_t>(
                entity.actor + Offsets::RootComponent);
            if (Memory::valid(root) && root != capsule)
                transform = ReadComponentWorldTransform(root);
        }

        if (!transform.hasPosition || !transform.position.IsSane())
            return false;

        outPosition = transform.position;
        return true;
    }

    inline std::string MakeSingleLineLabel(const std::string& value) {
        std::string result;
        result.reserve(value.size());
        bool previousSpace = false;
        for (unsigned char ch : value) {
            if (ch == '\r' || ch == '\n' || ch == '\t') {
                if (!previousSpace && !result.empty())
                    result.push_back(' ');
                previousSpace = true;
                continue;
            }
            if (ch < 0x20 || ch == 0x7F)
                continue;
            result.push_back(static_cast<char>(ch));
            previousSpace = (ch == ' ');
        }
        while (!result.empty() && result.back() == ' ')
            result.pop_back();
        return result;
    }

    inline void DrawLabel(const Entity& entity, const SDK::FMinimalViewInfo& camera,
        const ChamConfig& cfg) {
        if (!global::overlay || !camera.IsSane() || !config::g_espEnabled)
            return;

        SDK::FVector labelWorld = entity.position;
        const bool isCharacter =
            entity.type == EntityType::Killer || entity.type == EntityType::Survivor;

        // Characters use the capsule top directly: this keeps the nickname
        // centered over the head at every camera distance and avoids the
        // sideways drift caused by projecting the corners of a capsule AABB.
        if (isCharacter) {
            const float topOffset = entity.hasLabelTopOffset &&
                std::isfinite(entity.labelTopOffset) && entity.labelTopOffset >= 5.0f
                ? entity.labelTopOffset : FallbackLabelTopOffset(entity.type);
            labelWorld.Z += topOffset;
        }
        // Gate labels are anchored to the confirmed Interactor world position.
        // Do not move the anchor toward the camera: that shifts the label away
        // from the actual lever and can put it on a neighbouring part of the gate.
        else if (entity.type == EntityType::Gate) {
            const float topOffset = entity.hasLabelTopOffset &&
                std::isfinite(entity.labelTopOffset) && entity.labelTopOffset >= 5.0f
                ? entity.labelTopOffset : FallbackLabelTopOffset(entity.type);
            labelWorld.Z += topOffset;
        }
        // The generator label is anchored to the machine body, not the top of
        // the attached lamp/pole.
        else if (entity.type == EntityType::Generator) {
            const float topOffset = entity.hasLabelTopOffset &&
                std::isfinite(entity.labelTopOffset) && entity.labelTopOffset >= 5.0f
                ? entity.labelTopOffset : FallbackLabelTopOffset(entity.type);
            labelWorld.Z += topOffset;
        }
        // Traps are low-profile objects. Anchor their label to the actual
        // bounds, but scale the lift with the trap size and cap it at 25 units
        // so the text never floats far above the trap.
        else if (entity.type == EntityType::Trap && entity.hasWorldBounds &&
            entity.worldBoundsOrigin.IsSane() && entity.extent.IsSane() &&
            entity.extent.Z >= 2.0f && entity.extent.Z < 2500.0f) {
            labelWorld = entity.worldBoundsOrigin;
            const float trapLift = (std::clamp)(entity.extent.Z * 0.35f, 8.0f, 25.0f);
            labelWorld.Z += trapLift;
        }
        // For ordinary interactables, use one point at the center of the
        // actual world bounds, directly above the visible mesh.
        else if (entity.hasWorldBounds && entity.worldBoundsOrigin.IsSane() &&
            entity.extent.IsSane() && entity.extent.Z >= 2.0f &&
            entity.extent.Z < 2500.0f) {
            labelWorld = entity.worldBoundsOrigin;
            labelWorld.Z += entity.extent.Z + 7.0f;
        }
        else {
            const float topOffset = entity.hasLabelTopOffset &&
                std::isfinite(entity.labelTopOffset) && entity.labelTopOffset >= 5.0f
                ? entity.labelTopOffset : FallbackLabelTopOffset(entity.type);
            labelWorld.Z += topOffset;
        }

        SDK::FVector labelScreen{};
        if (!global::overlay->WorldToScreen(camera, labelWorld, labelScreen))
            return;
        if (!std::isfinite(labelScreen.X) || !std::isfinite(labelScreen.Y) ||
            labelScreen.X < 0.0f || labelScreen.Y < 0.0f ||
            labelScreen.X > static_cast<float>(globals.ScreenWidth) ||
            labelScreen.Y > static_cast<float>(globals.ScreenHeight))
            return;

        const bool hasLocalizedGenericPlayerLabel =
            (entity.type == EntityType::Killer &&
                (entity.displayName.empty() || entity.displayName == "Killer" ||
                    entity.displayName == "Маньяк")) ||
            (entity.type == EntityType::Survivor &&
                (entity.displayName.empty() || entity.displayName == "Survivor" ||
                    entity.displayName == "Выживший"));
        const bool useLocalizedTypeName = !isCharacter || hasLocalizedGenericPlayerLabel;
        const std::string displayName = MakeSingleLineLabel(
            useLocalizedTypeName ? EntityTypeDisplayName(entity.type) : entity.displayName);
        if (displayName.empty()) return;

        ImDrawList* drawList = ImGui::GetBackgroundDrawList();
        if (!drawList) return;

        const ImU32 accentColor = ImColor(
            static_cast<int>((std::clamp)(cfg.color[0], 0.0f, 1.0f) * 255.0f),
            static_cast<int>((std::clamp)(cfg.color[1], 0.0f, 1.0f) * 255.0f),
            static_cast<int>((std::clamp)(cfg.color[2], 0.0f, 1.0f) * 255.0f), 255);
        const float padX = 8.0f;
        const float padY = 4.0f;
        const float screenWidth = static_cast<float>(globals.ScreenWidth);
        const float screenHeight = static_cast<float>(globals.ScreenHeight);
        const float maxTextWidth = (std::max)(48.0f, screenWidth - padX * 2.0f - 12.0f);
        ImFont* font = ImGui::GetFont();
        const float fontSize = ImGui::GetFontSize();
        const char* textBegin = displayName.data();
        const char* textEnd = textBegin + displayName.size();

        // Measure the complete string before deciding whether it needs wrapping.
        // Unlike the previous fixed-width clip rect, this keeps short labels at
        // their natural size and preserves every character of longer names.
        const ImVec2 fullTextSize = font->CalcTextSizeA(
            fontSize, std::numeric_limits<float>::max(), 0.0f, textBegin, textEnd);
        const bool needsWrap = fullTextSize.x > maxTextWidth;

        std::vector<std::pair<const char*, const char*>> textLines;
        textLines.reserve(4);
        float maxLineWidth = 0.0f;
        float totalTextHeight = 0.0f;
        const float lineHeight = fontSize;

        if (!needsWrap) {
            textLines.emplace_back(textBegin, textEnd);
            maxLineWidth = fullTextSize.x;
            totalTextHeight = lineHeight;
        }
        else {
            const float scale = font->FontSize > 0.0f ? fontSize / font->FontSize : 1.0f;
            const char* lineStart = textBegin;
            while (lineStart < textEnd) {
                const char* lineEnd = font->CalcWordWrapPositionA(
                    scale, lineStart, textEnd, maxTextWidth);

                // A long unbroken token may not provide a word boundary. Move
                // forward by one complete UTF-8 code point rather than stopping.
                if (lineEnd <= lineStart) {
                    lineEnd = lineStart + 1;
                    while (lineEnd < textEnd &&
                        (static_cast<unsigned char>(*lineEnd) & 0xC0u) == 0x80u)
                        ++lineEnd;
                }

                const char* visibleEnd = lineEnd;
                while (visibleEnd > lineStart &&
                    (visibleEnd[-1] == ' ' || visibleEnd[-1] == '\t'))
                    --visibleEnd;

                if (visibleEnd > lineStart) {
                    textLines.emplace_back(lineStart, visibleEnd);
                    const ImVec2 lineSize = font->CalcTextSizeA(
                        fontSize, std::numeric_limits<float>::max(), 0.0f, lineStart, visibleEnd);
                    maxLineWidth = (std::max)(maxLineWidth, lineSize.x);
                    totalTextHeight += lineHeight;
                }

                lineStart = lineEnd;
                while (lineStart < textEnd && (*lineStart == ' ' || *lineStart == '\t'))
                    ++lineStart;
            }
        }

        if (textLines.empty()) return;

        const float nameDrawWidth = (std::max)(32.0f,
            (std::min)(maxLineWidth, maxTextWidth));
        const float boxWidth = nameDrawWidth + padX * 2.0f + 3.0f;
        const float boxHeight = totalTextHeight + padY * 2.0f;

        // The card adapts to the exact rendered name width. Only extremely long
        // names wrap, and each wrapped line is centered independently.
        float boxLeft = std::round(labelScreen.X - boxWidth * 0.5f);
        boxLeft = (std::clamp)(boxLeft, 3.0f,
            (std::max)(3.0f, screenWidth - boxWidth - 3.0f));
        float boxTop = std::round(labelScreen.Y - boxHeight - 5.0f);
        if (boxTop < 3.0f) boxTop = labelScreen.Y + 7.0f;
        boxTop = (std::clamp)(boxTop, 3.0f,
            (std::max)(3.0f, screenHeight - boxHeight - 3.0f));
        const ImVec2 boxMin(boxLeft, boxTop);
        const ImVec2 boxMax(boxLeft + boxWidth, boxTop + boxHeight);
        drawList->AddRectFilled(boxMin, boxMax, IM_COL32(8, 11, 15, 205), 4.0f);
        drawList->AddRect(boxMin, boxMax, IM_COL32(255, 255, 255, 35), 4.0f, 0, 1.0f);
        drawList->AddRectFilled(
            ImVec2(boxMin.x, boxMin.y + 3.0f),
            ImVec2(boxMin.x + 3.0f, boxMax.y - 3.0f), accentColor, 2.0f);

        float textY = boxTop + padY;
        for (const auto& line : textLines) {
            const ImVec2 lineSize = font->CalcTextSizeA(
                fontSize, std::numeric_limits<float>::max(), 0.0f, line.first, line.second);
            const float textX = boxLeft + padX + 3.0f +
                (nameDrawWidth - lineSize.x) * 0.5f;
            drawList->AddText(font, fontSize, ImVec2(textX, textY),
                IM_COL32(245, 247, 250, 255), line.first, line.second);
            textY += lineHeight;
        }
    }

    inline void Draw() {
        struct GateLabelCacheEntry {
            Entity entity{};
            ULONGLONG lastSeenTick = 0;
            bool hasStableAnchor = false;
        };
        // Text uses the most recent valid gate anchor for a short grace period.
        // The entity scan runs independently and can briefly miss an interactor.
        static std::vector<GateLabelCacheEntry> gateLabelCache;

        if (!globals.cheat_enabled || globals.unloading) {
            gateLabelCache.clear();
            return;
        }
        if (!globals.world_ready || !globals.in_match) {
            gateLabelCache.clear();
            return;
        }
        if (!config::g_espEnabled || !global::overlay || !global::m_cheat)
            return;

        LocalPlayer lp = global::m_cheat->GetLocalPlayer();
        if (!lp.FMinimalViewInfo.IsSane()) return;

        std::vector<Entity> snapshot;
        {
            std::lock_guard<std::mutex> lock(g_state_mutex);
            snapshot = global::m_cheat->entities;
        }

        const ULONGLONG now = GetTickCount64();
        auto gateCacheMatchScore = [](const Entity& cached, const Entity& incoming) {
            if (cached.actor && cached.actor == incoming.actor) return 0.0f;
            if (cached.outlineActor && cached.outlineActor == incoming.outlineActor)
                return 1.0f;
            if (cached.outlineComponent &&
                cached.outlineComponent == incoming.outlineComponent)
                return 2.0f;
            if (cached.rootComponent && cached.rootComponent == incoming.rootComponent)
                return 3.0f;
            // Never attach a cached lever position to a different gate using
            // proximity alone. The two gate assemblies can be close to their
            // respective door actors while their interactor anchors differ.
            return (std::numeric_limits<float>::max)();
            };

        // Update stable records first. A fallback door-mesh location must not
        // replace a previously confirmed switch anchor for the same physical gate.
        for (const Entity& ent : snapshot) {
            if (ent.type != EntityType::Gate || !ent.position.IsSane())
                continue;

            size_t bestIndex = gateLabelCache.size();
            float bestScore = (std::numeric_limits<float>::max)();
            for (size_t i = 0; i < gateLabelCache.size(); ++i) {
                const float score = gateCacheMatchScore(gateLabelCache[i].entity, ent);
                if (score < bestScore) {
                    bestScore = score;
                    bestIndex = i;
                }
            }

            if (bestIndex == gateLabelCache.size()) {
                GateLabelCacheEntry entry{};
                entry.entity = ent;
                entry.lastSeenTick = now;
                entry.hasStableAnchor = ent.hasGateControlAnchor;
                gateLabelCache.push_back(std::move(entry));
                continue;
            }

            GateLabelCacheEntry& cached = gateLabelCache[bestIndex];
            const float separation = cached.entity.position.IsSane()
                ? cached.entity.position.Distance(ent.position)
                : (std::numeric_limits<float>::max)();

            if (ent.hasGateControlAnchor) {
                // Confirmed switch positions take precedence and are lightly
                // smoothed to avoid a one-frame location jump from interactor data.
                if (std::isfinite(separation) && separation <= 700.0f) {
                    constexpr float kGateAnchorSmoothing = 0.35f;
                    cached.entity.position.X +=
                        (ent.position.X - cached.entity.position.X) * kGateAnchorSmoothing;
                    cached.entity.position.Y +=
                        (ent.position.Y - cached.entity.position.Y) * kGateAnchorSmoothing;
                    cached.entity.position.Z +=
                        (ent.position.Z - cached.entity.position.Z) * kGateAnchorSmoothing;
                }
                else {
                    cached.entity.position = ent.position;
                }
                cached.hasStableAnchor = true;
                cached.entity.hasGateControlAnchor = true;
            }
            else if (!cached.hasStableAnchor && std::isfinite(separation) &&
                separation <= 700.0f) {
                // Before a switch anchor has been found, smooth the fallback
                // transform rather than allowing actor-array order to flicker it.
                constexpr float kGateFallbackSmoothing = 0.20f;
                cached.entity.position.X +=
                    (ent.position.X - cached.entity.position.X) * kGateFallbackSmoothing;
                cached.entity.position.Y +=
                    (ent.position.Y - cached.entity.position.Y) * kGateFallbackSmoothing;
                cached.entity.position.Z +=
                    (ent.position.Z - cached.entity.position.Z) * kGateFallbackSmoothing;
            }

            // Refresh actor/component identities and display metadata without
            // discarding the retained world anchor.
            if (ent.actor) cached.entity.actor = ent.actor;
            if (ent.rootComponent) cached.entity.rootComponent = ent.rootComponent;
            if (ent.outlineActor) cached.entity.outlineActor = ent.outlineActor;
            if (ent.outlineComponent) cached.entity.outlineComponent = ent.outlineComponent;
            if (!ent.displayName.empty()) cached.entity.displayName = ent.displayName;
            if (ent.hasLabelTopOffset && std::isfinite(ent.labelTopOffset)) {
                cached.entity.labelTopOffset = ent.labelTopOffset;
                cached.entity.hasLabelTopOffset = true;
            }
            cached.lastSeenTick = now;
        }

        // Gate switch anchors are static for the lifetime of the loaded map.
        // Do not expire a confirmed label merely because the actor scan misses
        // the transient interactor for a few seconds. Retire it when both owner
        // actors are actually gone; the world-state guards above clear the cache
        // on travel/unload.
        gateLabelCache.erase(
            std::remove_if(gateLabelCache.begin(), gateLabelCache.end(),
                [&](const GateLabelCacheEntry& entry) {
                    return !Memory::valid(entry.entity.actor) &&
                        !Memory::valid(entry.entity.outlineActor);
                }),
            gateLabelCache.end());

        auto drawEntityLabel = [&](const Entity& ent) {
            const int ti = static_cast<int>(ent.type);
            if (ti < 0 || ti >= static_cast<int>(EntityType::Count) ||
                !ent.position.IsSane())
                return;
            const int playerSlot = config::PlayerDistanceSlot(ent.type);
            if (playerSlot >= 0 && !config::g_playerEspEnabled[static_cast<size_t>(playerSlot)])
                return;
            if (!config::g_entityTextEnabled[static_cast<size_t>(ti)])
                return;
            if (ent.type == EntityType::Totem && config::g_totemHexOnly &&
                !IsHexTotemActor(ent.actor))
                return;

            // Refresh moving character anchors immediately before distance
            // testing and drawing. Static interactables continue using the
            // entity worker's cached world position.
            Entity renderEntity = ent;
            if (ent.type == EntityType::Killer || ent.type == EntityType::Survivor) {
                SDK::FVector livePosition{};
                float liveTopOffset = 0.0f;
                if (ResolveLiveCharacterAnchor(ent, livePosition, liveTopOffset)) {
                    renderEntity.position = livePosition;
                    if (liveTopOffset >= 5.0f) {
                        renderEntity.labelTopOffset = liveTopOffset;
                        renderEntity.hasLabelTopOffset = true;
                    }
                }
            }

            const float distanceCm = renderEntity.position.Distance(lp.FMinimalViewInfo.Location);
            const float maxDistanceMeters = (std::clamp)(
                config::g_espDistanceMeters[static_cast<size_t>(ti)], 5.0f, 500.0f);
            const int playerDistanceSlot = config::PlayerDistanceSlot(ent.type);
            const bool applyDistanceLimit = playerDistanceSlot < 0 ||
                config::g_playerDistanceEnabled[static_cast<size_t>(playerDistanceSlot)];
            if (!std::isfinite(distanceCm) ||
                (applyDistanceLimit && distanceCm > maxDistanceMeters * 100.0f))
                return;

            const ChamConfig& cfg = config::chams[ti];
            DrawLabel(renderEntity, lp.FMinimalViewInfo, cfg);
            };

        // Draw non-gate categories from the live snapshot.
        for (const Entity& ent : snapshot) {
            if (ent.type == EntityType::Gate) continue;
            drawEntityLabel(ent);
        }

        // Draw gates from the stable cache. Prefer a confirmed switch anchor,
        // but keep a world-position fallback so the Exit Gates label never
        // disappears merely because an interactor array is temporarily empty.
        for (const GateLabelCacheEntry& cached : gateLabelCache) {
            if (cached.entity.position.IsSane())
                drawEntityLabel(cached.entity);
        }
    }
}

inline bool ReadTArray(uintptr_t ta, uintptr_t& data, int& num, int maxCount = 2000) {
    data = 0;
    num = 0;
    if (!Memory::valid(ta)) return false;
    data = Memory::read<uintptr_t>(ta);
    num = Memory::read<int>(ta + 0x8);
    return Memory::valid(data) && num > 0 && num <= maxCount;
}

// HexPerkID is an FName; NAME_None is zero. Cleansed Hex totems are not active Hex totems.
inline bool IsHexTotemActor(uintptr_t actor) {
    if (!Memory::valid(actor)) return false;
    const uint64_t hexPerkId = Memory::read<uint64_t>(actor + Offsets::Totem_HexPerkID);
    const uint8_t isCleansed = Memory::read<uint8_t>(actor + Offsets::Totem_IsCleansed);
    return hexPerkId != 0 && isCleansed == 0;
}

// ============================================================================
// SPEED HELPERS
// ============================================================================
struct SpeedState {
    uintptr_t pawn = 0;
    uintptr_t movementComponent = 0;
    float originalMaxWalkSpeed = 0.0f;
    float originalMaxWalkSpeedCrouched = 0.0f;
    float originalMaxAcceleration = 0.0f;
    float originalMaxCustomMovementSpeed = 0.0f;
    float originalCustomTimeDilation = 0.0f;
    float originalCamperMaxRunSpeed = 0.0f;
    float originalCamperMaxRunSpeedFatigued = 0.0f;
    float originalCamperMaxRunSpeedInjured = 0.0f;
    float originalCamperMaxWalkSpeedInjured = 0.0f;
    float originalCamperMaxDashAcceleration = 0.0f;
    bool haveWalkSpeed = false;
    bool haveCrouchedSpeed = false;
    bool haveAcceleration = false;
    bool haveCustomSpeed = false;
    bool haveCustomTimeDilation = false;
    bool haveCamperMaxRunSpeed = false;
    bool haveCamperMaxRunSpeedFatigued = false;
    bool haveCamperMaxRunSpeedInjured = false;
    bool haveCamperMaxWalkSpeedInjured = false;
    bool haveCamperMaxDashAcceleration = false;
    bool saved = false;
};
inline SpeedState g_speed_state{};
inline std::mutex g_speed_mutex;

inline bool IsValidMovementValue(float value, float minValue, float maxValue) {
    return std::isfinite(value) && value >= minValue && value <= maxValue;
}

inline std::wstring ReadUObjectName(uintptr_t object);
inline bool IsCamperMovementComponent(uintptr_t movement);

inline void RestoreSpeedState() {
    std::lock_guard<std::mutex> lock(g_speed_mutex);
    if (g_speed_state.saved) {
        const uintptr_t movement = g_speed_state.movementComponent;
        if (g_speed_state.haveCustomTimeDilation && Memory::valid(g_speed_state.pawn))
            Memory::write<float>(g_speed_state.pawn + Offsets::CustomTimeDilation,
                g_speed_state.originalCustomTimeDilation);
        if (Memory::valid(movement)) {
            if (g_speed_state.haveWalkSpeed)
                Memory::write<float>(movement + Offsets::Movement_MaxWalkSpeed, g_speed_state.originalMaxWalkSpeed);
            if (g_speed_state.haveCrouchedSpeed)
                Memory::write<float>(movement + Offsets::Movement_MaxWalkSpeedCrouched, g_speed_state.originalMaxWalkSpeedCrouched);
            if (g_speed_state.haveAcceleration)
                Memory::write<float>(movement + Offsets::Movement_MaxAcceleration, g_speed_state.originalMaxAcceleration);
            if (g_speed_state.haveCustomSpeed)
                Memory::write<float>(movement + Offsets::Movement_MaxCustomMovementSpeed, g_speed_state.originalMaxCustomMovementSpeed);
            if (g_speed_state.haveCamperMaxRunSpeed)
                Memory::write<float>(movement + Offsets::CamperMovement_MaxRunSpeed, g_speed_state.originalCamperMaxRunSpeed);
            if (g_speed_state.haveCamperMaxRunSpeedFatigued)
                Memory::write<float>(movement + Offsets::CamperMovement_MaxRunSpeedFatigued, g_speed_state.originalCamperMaxRunSpeedFatigued);
            if (g_speed_state.haveCamperMaxRunSpeedInjured)
                Memory::write<float>(movement + Offsets::CamperMovement_MaxRunSpeedInjured, g_speed_state.originalCamperMaxRunSpeedInjured);
            if (g_speed_state.haveCamperMaxWalkSpeedInjured)
                Memory::write<float>(movement + Offsets::CamperMovement_MaxWalkSpeedInjured, g_speed_state.originalCamperMaxWalkSpeedInjured);
            if (g_speed_state.haveCamperMaxDashAcceleration)
                Memory::write<float>(movement + Offsets::CamperMovement_MaxDashAcceleration, g_speed_state.originalCamperMaxDashAcceleration);
        }
    }
    g_speed_state = {};
    globals.speed_status = 0;
}

inline void UpdateSpeedState(uintptr_t pawn, bool enabled, float multiplier) {
    std::lock_guard<std::mutex> lock(g_speed_mutex);

    auto restore_locked = []() {
        if (g_speed_state.saved) {
            const uintptr_t movement = g_speed_state.movementComponent;
            if (g_speed_state.haveCustomTimeDilation && Memory::valid(g_speed_state.pawn))
                Memory::write<float>(g_speed_state.pawn + Offsets::CustomTimeDilation,
                    g_speed_state.originalCustomTimeDilation);
            if (Memory::valid(movement)) {
                if (g_speed_state.haveWalkSpeed)
                    Memory::write<float>(movement + Offsets::Movement_MaxWalkSpeed, g_speed_state.originalMaxWalkSpeed);
                if (g_speed_state.haveCrouchedSpeed)
                    Memory::write<float>(movement + Offsets::Movement_MaxWalkSpeedCrouched, g_speed_state.originalMaxWalkSpeedCrouched);
                if (g_speed_state.haveAcceleration)
                    Memory::write<float>(movement + Offsets::Movement_MaxAcceleration, g_speed_state.originalMaxAcceleration);
                if (g_speed_state.haveCustomSpeed)
                    Memory::write<float>(movement + Offsets::Movement_MaxCustomMovementSpeed, g_speed_state.originalMaxCustomMovementSpeed);
                if (g_speed_state.haveCamperMaxRunSpeed)
                    Memory::write<float>(movement + Offsets::CamperMovement_MaxRunSpeed, g_speed_state.originalCamperMaxRunSpeed);
                if (g_speed_state.haveCamperMaxRunSpeedFatigued)
                    Memory::write<float>(movement + Offsets::CamperMovement_MaxRunSpeedFatigued, g_speed_state.originalCamperMaxRunSpeedFatigued);
                if (g_speed_state.haveCamperMaxRunSpeedInjured)
                    Memory::write<float>(movement + Offsets::CamperMovement_MaxRunSpeedInjured, g_speed_state.originalCamperMaxRunSpeedInjured);
                if (g_speed_state.haveCamperMaxWalkSpeedInjured)
                    Memory::write<float>(movement + Offsets::CamperMovement_MaxWalkSpeedInjured, g_speed_state.originalCamperMaxWalkSpeedInjured);
                if (g_speed_state.haveCamperMaxDashAcceleration)
                    Memory::write<float>(movement + Offsets::CamperMovement_MaxDashAcceleration, g_speed_state.originalCamperMaxDashAcceleration);
            }
        }
        g_speed_state = {};
        };

    if (!enabled) {
        restore_locked();
        globals.speed_status = 0;
        return;
    }

    if (!Memory::valid(pawn)) {
        restore_locked();
        globals.speed_status = 1;
        return;
    }

    const uintptr_t movement = Memory::read<uintptr_t>(pawn + Offsets::Character_CharacterMovement);
    if (!Memory::valid(movement)) {
        restore_locked();
        globals.speed_status = 1;
        return;
    }

    if (g_speed_state.saved &&
        (g_speed_state.pawn != pawn || g_speed_state.movementComponent != movement))
        restore_locked();

    if (!g_speed_state.saved) {
        const float walk = Memory::read<float>(movement + Offsets::Movement_MaxWalkSpeed);
        const float crouched = Memory::read<float>(movement + Offsets::Movement_MaxWalkSpeedCrouched);
        const float acceleration = Memory::read<float>(movement + Offsets::Movement_MaxAcceleration);
        const float custom = Memory::read<float>(movement + Offsets::Movement_MaxCustomMovementSpeed);
        const float customTimeDilation = Memory::read<float>(pawn + Offsets::CustomTimeDilation);
        const bool camperMovement = IsCamperMovementComponent(movement);
        const float camperRun = camperMovement ? Memory::read<float>(movement + Offsets::CamperMovement_MaxRunSpeed) : 0.0f;
        const float camperRunFatigued = camperMovement ? Memory::read<float>(movement + Offsets::CamperMovement_MaxRunSpeedFatigued) : 0.0f;
        const float camperRunInjured = camperMovement ? Memory::read<float>(movement + Offsets::CamperMovement_MaxRunSpeedInjured) : 0.0f;
        const float camperWalkInjured = camperMovement ? Memory::read<float>(movement + Offsets::CamperMovement_MaxWalkSpeedInjured) : 0.0f;
        const float camperDashAcceleration = camperMovement ? Memory::read<float>(movement + Offsets::CamperMovement_MaxDashAcceleration) : 0.0f;

        // The SDK offsets are confirmed for this 4.21.1 build. The value ranges
        // below are sanity guards, not guesses for alternate engine versions.
        g_speed_state.pawn = pawn;
        g_speed_state.movementComponent = movement;
        if (IsValidMovementValue(walk, 10.0f, 2000.0f)) {
            g_speed_state.originalMaxWalkSpeed = walk;
            g_speed_state.haveWalkSpeed = true;
        }
        if (IsValidMovementValue(crouched, 10.0f, 2000.0f)) {
            g_speed_state.originalMaxWalkSpeedCrouched = crouched;
            g_speed_state.haveCrouchedSpeed = true;
        }
        if (IsValidMovementValue(acceleration, 10.0f, 10000.0f)) {
            g_speed_state.originalMaxAcceleration = acceleration;
            g_speed_state.haveAcceleration = true;
        }
        if (IsValidMovementValue(custom, 10.0f, 2000.0f)) {
            g_speed_state.originalMaxCustomMovementSpeed = custom;
            g_speed_state.haveCustomSpeed = true;
        }
        if (IsValidMovementValue(customTimeDilation, 0.05f, 5.0f)) {
            g_speed_state.originalCustomTimeDilation = customTimeDilation;
            g_speed_state.haveCustomTimeDilation = true;
        }
        if (camperMovement) {
            if (IsValidMovementValue(camperRun, 10.0f, 2000.0f)) {
                g_speed_state.originalCamperMaxRunSpeed = camperRun;
                g_speed_state.haveCamperMaxRunSpeed = true;
            }
            if (IsValidMovementValue(camperRunFatigued, 10.0f, 2000.0f)) {
                g_speed_state.originalCamperMaxRunSpeedFatigued = camperRunFatigued;
                g_speed_state.haveCamperMaxRunSpeedFatigued = true;
            }
            if (IsValidMovementValue(camperRunInjured, 10.0f, 2000.0f)) {
                g_speed_state.originalCamperMaxRunSpeedInjured = camperRunInjured;
                g_speed_state.haveCamperMaxRunSpeedInjured = true;
            }
            if (IsValidMovementValue(camperWalkInjured, 10.0f, 2000.0f)) {
                g_speed_state.originalCamperMaxWalkSpeedInjured = camperWalkInjured;
                g_speed_state.haveCamperMaxWalkSpeedInjured = true;
            }
            if (IsValidMovementValue(camperDashAcceleration, 1.0f, 100000.0f)) {
                g_speed_state.originalCamperMaxDashAcceleration = camperDashAcceleration;
                g_speed_state.haveCamperMaxDashAcceleration = true;
            }
        }

        g_speed_state.saved = g_speed_state.haveWalkSpeed ||
            g_speed_state.haveCrouchedSpeed || g_speed_state.haveAcceleration ||
            g_speed_state.haveCustomSpeed || g_speed_state.haveCustomTimeDilation ||
            g_speed_state.haveCamperMaxRunSpeed ||
            g_speed_state.haveCamperMaxRunSpeedFatigued || g_speed_state.haveCamperMaxRunSpeedInjured ||
            g_speed_state.haveCamperMaxWalkSpeedInjured || g_speed_state.haveCamperMaxDashAcceleration;
        if (!g_speed_state.saved) {
            globals.speed_status = 4;
            return;
        }
    }

    if (!std::isfinite(multiplier)) multiplier = 1.0f;
    multiplier = (std::clamp)(multiplier, 1.0f, 2.0f);

    bool anyWrite = false;
    bool allWritesOk = true;
    auto apply = [&](bool available, uint64_t offset, float original) {
        if (!available) return;
        const float target = original * multiplier;
        if (!std::isfinite(target) || target <= 0.0f || target > 30000.0f) {
            allWritesOk = false;
            return;
        }
        const bool ok = Memory::write<float>(movement + offset, target);
        anyWrite |= ok;
        allWritesOk &= ok;
        };

    apply(g_speed_state.haveWalkSpeed, Offsets::Movement_MaxWalkSpeed, g_speed_state.originalMaxWalkSpeed);
    apply(g_speed_state.haveCrouchedSpeed, Offsets::Movement_MaxWalkSpeedCrouched, g_speed_state.originalMaxWalkSpeedCrouched);
    apply(g_speed_state.haveAcceleration, Offsets::Movement_MaxAcceleration, g_speed_state.originalMaxAcceleration);
    apply(g_speed_state.haveCustomSpeed, Offsets::Movement_MaxCustomMovementSpeed, g_speed_state.originalMaxCustomMovementSpeed);
    if (g_speed_state.haveCustomTimeDilation) {
        const float target = g_speed_state.originalCustomTimeDilation * multiplier;
        const bool ok = std::isfinite(target) && target >= 0.05f && target <= 5.5f &&
            Memory::write<float>(pawn + Offsets::CustomTimeDilation, target);
        anyWrite |= ok;
        allWritesOk &= ok;
    }
    apply(g_speed_state.haveCamperMaxRunSpeed, Offsets::CamperMovement_MaxRunSpeed, g_speed_state.originalCamperMaxRunSpeed);
    apply(g_speed_state.haveCamperMaxRunSpeedFatigued, Offsets::CamperMovement_MaxRunSpeedFatigued, g_speed_state.originalCamperMaxRunSpeedFatigued);
    apply(g_speed_state.haveCamperMaxRunSpeedInjured, Offsets::CamperMovement_MaxRunSpeedInjured, g_speed_state.originalCamperMaxRunSpeedInjured);
    apply(g_speed_state.haveCamperMaxWalkSpeedInjured, Offsets::CamperMovement_MaxWalkSpeedInjured, g_speed_state.originalCamperMaxWalkSpeedInjured);
    apply(g_speed_state.haveCamperMaxDashAcceleration, Offsets::CamperMovement_MaxDashAcceleration, g_speed_state.originalCamperMaxDashAcceleration);

    // This changes local CharacterMovement parameters only. A remote server
    // still simulates its own authoritative values and can correct the client.
    globals.speed_status = (anyWrite && allWritesOk) ? 3 : 4;
}

// ============================================================================
// UObject class-name resolver. FName::AppendString comes from Basic.hpp in the
// matching Dumper-7 SDK. Class results are cached so each UClass is resolved once.
// ============================================================================
struct RawFName { int32_t ComparisonIndex; int32_t Number; };
struct RawFString { wchar_t* Data; int32_t NumElements; int32_t MaxElements; };

inline bool InvokeAppendString(const RawFName* name, RawFString* output) noexcept {
    if (!name || !output || !globals.base_address) return false;
    using AppendStringFn = void(__fastcall*)(const RawFName*, RawFString&);
    auto fn = reinterpret_cast<AppendStringFn>(globals.base_address + Offsets::AppendString);
    if (!fn) return false;
#if defined(_MSC_VER)
    __try {
        fn(name, *output);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
#else
    fn(name, *output);
#endif
    return output->NumElements > 0 && output->NumElements <= output->MaxElements;
}

inline std::wstring ReadUObjectName(uintptr_t object) {
    if (!Memory::valid(object)) return {};
    const RawFName name = Memory::read<RawFName>(object + Offsets::Object_Name);
    if (name.ComparisonIndex <= 0) return {};

    std::array<wchar_t, 1024> buffer{};
    RawFString output{ buffer.data(), 0, static_cast<int32_t>(buffer.size()) };
    if (!InvokeAppendString(&name, &output)) return {};

    int length = output.NumElements;
    if (length > 0 && buffer[static_cast<size_t>(length - 1)] == L'\0') --length;
    if (length <= 0 || length >= static_cast<int>(buffer.size())) return {};

    std::wstring result(buffer.data(), static_cast<size_t>(length));
    std::transform(result.begin(), result.end(), result.begin(),
        [](wchar_t ch) { return static_cast<wchar_t>(std::towlower(ch)); });
    return result;
}

inline bool IsCamperMovementComponent(uintptr_t movement) {
    if (!Memory::valid(movement)) return false;
    uintptr_t classPtr = Memory::read<uintptr_t>(movement + Offsets::Object_ClassPrivate);
    for (int depth = 0; depth < 16 && Memory::valid(classPtr); ++depth) {
        if (ReadUObjectName(classPtr) == L"campermovementcomponent")
            return true;
        classPtr = Memory::read<uintptr_t>(classPtr + Offsets::Class_SuperStruct);
    }
    return false;
}

// Resolve only the SDK-declared native functions needed for accurate bounds
// and the actual player camera. UFunction objects are located through TUObjectArray.
inline uintptr_t g_fnActorGetBounds = 0;
inline uintptr_t g_fnActorGetLocation = 0;
inline uintptr_t g_fnDBDGetPlayerCamera = 0;
inline uintptr_t g_fnCameraGetCameraView = 0;
inline uintptr_t g_fnCameraManagerBlueprintUpdateCamera = 0;
inline uintptr_t g_fnCameraModifierBlueprintModifyCamera = 0;
inline uintptr_t g_fnCameraShakeBlueprintUpdateCameraShake = 0;
inline uintptr_t g_fnCameraComponentSetFieldOfView = 0;
inline uintptr_t g_fnCameraManagerGetFovAngle = 0;
inline uintptr_t g_fnActorGetComponentByClass = 0;
inline uintptr_t g_fnActorGetParentActor = 0;
inline uintptr_t g_fnActorGetAttachParentActor = 0;
inline uintptr_t g_fnInteractorGetInteractable = 0;
inline uintptr_t g_fnOutlineSetTargetColor = 0;
inline uintptr_t g_fnOutlineSetFadeIntensity = 0;
inline uintptr_t g_fnOutlineRefresh = 0;
inline uintptr_t g_fnGateFactoryGetGate = 0;
inline uintptr_t g_fnCamperHealthIsDead = 0;
inline uintptr_t g_fnCamperPlayerIsDeadOrInParadise = 0;
inline uintptr_t g_fnMeatHookGetIsBroken = 0;
inline uintptr_t g_fnMeatHookGetIsSabotaged = 0;
inline uintptr_t g_classOutlineUpdateStrategy = 0;
inline uintptr_t g_classDBDOutlineComponent = 0;
inline std::mutex g_functionResolveMutex;
inline bool g_functionsResolved = false;
inline ULONGLONG g_lastFunctionResolveTick = 0;

// CheatCore module map (keep this include order):
// 1) CheatCore.h                    - shared types, config, memory, ESP and base state
// 2) CheatCore_GameFunctions.h      - game function lookup and interaction helpers
// 3) CheatCore_OutlineSystem.h      - outline overrides and actor/entity classification
// 4) CheatCore_EntityAndInputHooks.h- entity worker, skill-check and input/window hooks
// 5) CheatCore_RenderAndCamera.h    - DXGI rendering hooks and camera FOV handling
#include "CheatCore_GameFunctions.h"
#include "CheatCore_OutlineSystem.h"
#include "CheatCore_EntityAndInputHooks.h"
namespace ConfigSystem { inline void AutoSaveIfChanged(); }
#include "CheatCore_RenderAndCamera.h"
#include "CheatCore_ConfigSystem.h"