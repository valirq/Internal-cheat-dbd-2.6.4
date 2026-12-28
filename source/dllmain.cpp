#include "CheatCore.h"
#include "Menu.h"

DWORD WINAPI MainThread(LPVOID) {
    HMODULE gameModule = GetModuleHandleW(nullptr);
    if (!gameModule || !Memory::IsValidModuleBase(reinterpret_cast<uintptr_t>(gameModule))) {
        if (globals.self_module) FreeLibraryAndExitThread(globals.self_module, 0);
        return 0;
    }

    Memory::base = reinterpret_cast<uintptr_t>(gameModule);
    globals.base_address = Memory::base;

    // Load the saved language and feature settings before any worker/render thread starts.
    ConfigSystem::EnsureLoaded();

    if (!InitHook()) {
        if (globals.self_module) FreeLibraryAndExitThread(globals.self_module, 0);
        return 0;
    }

    globals.entity_thread = CreateThread(nullptr, 0, RunEntityUpdateLoop, nullptr, 0, nullptr);
    globals.local_thread = CreateThread(nullptr, 0, RunLocalPlayerWorker, nullptr, 0, nullptr);
    if (!globals.entity_thread || !globals.local_thread) {
        UnloadCheat();
        return 0;
    }

    // The watcher waits for unload_hotkey_ready, so it cannot start cleanup
    // before its HANDLE has been stored and published in Globals.
    globals.unload_hotkey_thread = CreateThread(nullptr, 0, RunUnloadHotkeyLoop,
        nullptr, 0, &globals.unload_hotkey_thread_id);
    if (!globals.unload_hotkey_thread) {
        UnloadCheat();
        return 0;
    }
    globals.unload_hotkey_ready.store(true, std::memory_order_release);
    return 0;
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        globals.self_module = hModule;
        DisableThreadLibraryCalls(hModule);
        HANDLE thread = CreateThread(nullptr, 0, MainThread, nullptr, 0, nullptr);
        if (thread) CloseHandle(thread);
    }
    return TRUE;
}