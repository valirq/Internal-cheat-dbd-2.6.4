// DXGI Present hook, hook setup/unload, and camera FOV/ProcessEvent handling.
// Included by CheatCore.h after the render/input hook declarations.

// Forward declaration: the implementation lives in Menu.h, which is included
// after CheatCore.h in dllmain.cpp.
inline void ReleaseKittycheatLogoTexture();

inline HRESULT __stdcall hkPresent(IDXGISwapChain* pSwapChain, UINT SyncInterval, UINT Flags) {
    HookCallGuard hookCall;
    if (!oPresent) return DXGI_ERROR_INVALID_CALL;

    // Present and teardown must use the same lock, including the pass-through
    // path, so UnloadCheat cannot clear/release the context during Present.
    std::lock_guard<std::mutex> d3dLock(g_d3d_mutex);
    if (globals.unloading.load(std::memory_order_acquire))
        return oPresent(pSwapChain, SyncInterval, Flags);
    if (g_overlaySwapChain && pSwapChain != g_overlaySwapChain)
        return oPresent(pSwapChain, SyncInterval, Flags);

    static bool init = false;
    if (!init) {
        if (!pSwapChain)
            return oPresent ? oPresent(pSwapChain, SyncInterval, Flags) : DXGI_ERROR_INVALID_CALL;

        if (!d3d_device) {
            if (FAILED(pSwapChain->GetDevice(__uuidof(ID3D11Device),
                reinterpret_cast<void**>(&d3d_device))) || !d3d_device) {
                ReleaseD3DResources();
                return oPresent ? oPresent(pSwapChain, SyncInterval, Flags) : DXGI_ERROR_INVALID_CALL;
            }
        }
        if (!d3d_device_ctx)
            d3d_device->GetImmediateContext(&d3d_device_ctx);
        if (!d3d_device_ctx || !CreateRTV(pSwapChain)) {
            ReleaseD3DResources();
            return oPresent ? oPresent(pSwapChain, SyncInterval, Flags) : DXGI_ERROR_INVALID_CALL;
        }

        DXGI_SWAP_CHAIN_DESC swapChainDesc{};
        if (FAILED(pSwapChain->GetDesc(&swapChainDesc)) || !swapChainDesc.OutputWindow) {
            ReleaseD3DResources();
            return oPresent ? oPresent(pSwapChain, SyncInterval, Flags) : DXGI_ERROR_INVALID_CALL;
        }
        HWND hwnd = swapChainDesc.OutputWindow;
        DWORD windowPid = 0;
        GetWindowThreadProcessId(hwnd, &windowPid);
        if (!IsWindow(hwnd) || windowPid != GetCurrentProcessId()) {
            ReleaseD3DResources();
            return oPresent ? oPresent(pSwapChain, SyncInterval, Flags) : DXGI_ERROR_INVALID_CALL;
        }

        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.Fonts->FontBuilderIO = ImGuiFreeType::GetBuilderForFreeType();
        // Nicknames arrive as UTF-8 from FString; load a font atlas that contains
        // Cyrillic glyphs so Russian player names render instead of tofu boxes.
        const ImWchar* cyrillicRanges = io.Fonts->GetGlyphRangesCyrillic();
        char windowsDirectory[MAX_PATH]{};
        const UINT windowsLength = GetWindowsDirectoryA(windowsDirectory, MAX_PATH);
        if (windowsLength > 0 && windowsLength < MAX_PATH) {
            const std::string fontsDirectory = std::string(windowsDirectory) + "\\Fonts\\";
            const char* fontFiles[] = { "segoeui.ttf", "arial.ttf", "tahoma.ttf", "calibri.ttf" };
            for (const char* fontFile : fontFiles) {
                const std::string fontPath = fontsDirectory + fontFile;
                io.FontDefault = io.Fonts->AddFontFromFileTTF(
                    fontPath.c_str(), 17.0f, nullptr, cyrillicRanges);
                if (io.FontDefault) break;
            }
        }
        if (!io.FontDefault) {
            ImFontConfig fallbackFontConfig{};
            fallbackFontConfig.GlyphRanges = cyrillicRanges;
            io.FontDefault = io.Fonts->AddFontDefault(&fallbackFontConfig);
        }
        io.IniFilename = nullptr;
        ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
        ImGui::GetIO().MouseDrawCursor = false;
        ApplyCustomTheme();

        const bool win32Ready = ImGui_ImplWin32_Init(hwnd);
        const bool dx11Ready = win32Ready && ImGui_ImplDX11_Init(d3d_device, d3d_device_ctx);
        if (!win32Ready || !dx11Ready) {
            if (dx11Ready) ImGui_ImplDX11_Shutdown();
            if (win32Ready) ImGui_ImplWin32_Shutdown();
            ImGui::DestroyContext();
            ReleaseD3DResources();
            return oPresent ? oPresent(pSwapChain, SyncInterval, Flags) : DXGI_ERROR_INVALID_CALL;
        }

        global::overlay = new (std::nothrow) Overlay();
        global::m_cheat = new (std::nothrow) Cheat();
        if (!global::overlay || !global::m_cheat) {
            delete global::overlay; global::overlay = nullptr;
            delete global::m_cheat; global::m_cheat = nullptr;
            ImGui_ImplDX11_Shutdown();
            ImGui_ImplWin32_Shutdown();
            ImGui::DestroyContext();
            ReleaseD3DResources();
            return oPresent ? oPresent(pSwapChain, SyncInterval, Flags) : DXGI_ERROR_INVALID_CALL;
        }

        if (!oWndProc) {
            SetLastError(0);
            const LONG_PTR previous = SetWindowLongPtr(hwnd, GWLP_WNDPROC,
                reinterpret_cast<LONG_PTR>(hkWndProc));
            if (previous != 0 || GetLastError() == 0) {
                oWndProc = reinterpret_cast<WNDPROC>(previous);
                g_hookedWindow = hwnd;
            }
        }

        if (!g_overlaySwapChain) {
            pSwapChain->AddRef();
            g_overlaySwapChain = pSwapChain;
        }

        g_imgui_ready.store(true, std::memory_order_release);
        init = true;
    }

    if (!d3d_render_target && !CreateRTV(pSwapChain))
        return oPresent ? oPresent(pSwapChain, SyncInterval, Flags) : DXGI_ERROR_INVALID_CALL;
    if (!g_imgui_ready.load(std::memory_order_acquire))
        return oPresent ? oPresent(pSwapChain, SyncInterval, Flags) : DXGI_ERROR_INVALID_CALL;

    static bool previousMenuToggleDown = false;
    const int menuToggleKey = config::GetMenuToggleBindKey();
    const bool menuToggleDown = (GetAsyncKeyState(menuToggleKey) & 0x8000) != 0;

    if (config::g_menuToggleIgnoreHeld) {
        previousMenuToggleDown = menuToggleDown;
        if (!menuToggleDown)
            config::g_menuToggleIgnoreHeld = false;
    }
    else {
        const bool capturingAnyBind = config::g_captureMenuToggleBind ||
            config::g_captureSkillCheckBind ||
            config::g_captureSpeedBind.load(std::memory_order_acquire) ||
            config::g_captureMoonwalkBind.load(std::memory_order_acquire);
        if (!capturingAnyBind && menuToggleDown && !previousMenuToggleDown) {
            globals.show_menu = !globals.show_menu;
            SetMenuInputMode(globals.show_menu);
        }
        previousMenuToggleDown = menuToggleDown;
    }
    HWND hwnd = g_hookedWindow && IsWindow(g_hookedWindow)
        ? g_hookedWindow : FindWindowA("UnrealWindow", nullptr);
    if (hwnd) {
        RECT r;
        if (GetClientRect(hwnd, &r)) {
            int w = r.right - r.left, h = r.bottom - r.top;
            if (w > 100 && h > 100) {
                globals.ScreenWidth = w;
                globals.ScreenHeight = h;
                globals.ScreenCenterX = w / 2.0f;
                globals.ScreenCenterY = h / 2.0f;
            }
        }
    }

    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();

    ApplyFOVInPresent();
    const bool menuWasVisible = globals.show_menu;
    RenderMenu();
    config::PollSpeedBindCapture();
    config::PollMoonwalkBindCapture();
    config::PollMenuToggleBindCapture();
    config::PollSkillCheckBindCapture();
    ConfigSystem::AutoSaveIfChanged();
    if (menuWasVisible != globals.show_menu)
        SetMenuInputMode(globals.show_menu);
    SetMenuInputMode(globals.show_menu);
    if (globals.show_menu) {
        SetCursor(LoadCursor(nullptr, IDC_ARROW));
        EnsureNativeSystemCursorVisible();
    }
    Esp::Draw();

    ImGui::Render();
    if (d3d_device_ctx && d3d_render_target) {
        // Present shares Unreal's immediate context. Preserve the complete
        // output-merger target set while drawing the overlay.
        ID3D11RenderTargetView* previousRTVs[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
        ID3D11DepthStencilView* previousDSV = nullptr;
        d3d_device_ctx->OMGetRenderTargets(
            D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, previousRTVs, &previousDSV);

        d3d_device_ctx->OMSetRenderTargets(1, &d3d_render_target, nullptr);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

        d3d_device_ctx->OMSetRenderTargets(
            D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, previousRTVs, previousDSV);
        for (ID3D11RenderTargetView* previousRTV : previousRTVs) {
            if (previousRTV)
                previousRTV->Release();
        }
        if (previousDSV)
            previousDSV->Release();
    }
    return oPresent ? oPresent(pSwapChain, SyncInterval, Flags) : DXGI_ERROR_INVALID_CALL;
}

inline bool InitHook() {
    const MH_STATUS mhInit = MH_Initialize();
    if (mhInit != MH_OK && mhInit != MH_ERROR_ALREADY_INITIALIZED)
        return false;

    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    g_showCursorTarget = user32 ? reinterpret_cast<void*>(GetProcAddress(user32, "ShowCursor")) : nullptr;
    if (g_showCursorTarget &&
        MH_CreateHook(g_showCursorTarget, reinterpret_cast<void*>(&hkShowCursor),
            reinterpret_cast<void**>(&oShowCursor)) == MH_OK) {
        MH_EnableHook(g_showCursorTarget);
    }

    void* setCursorTarget = user32 ? reinterpret_cast<void*>(GetProcAddress(user32, "SetCursor")) : nullptr;
    if (setCursorTarget &&
        MH_CreateHook(setCursorTarget, reinterpret_cast<void*>(&hkSetCursor),
            reinterpret_cast<void**>(&oSetCursor)) == MH_OK) {
        MH_EnableHook(setCursorTarget);
    }

    WNDCLASSEXA wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_CLASSDC;
    wc.lpfnWndProc = DefWindowProcA;
    wc.hInstance = GetModuleHandle(nullptr);
    wc.lpszClassName = "InternalD3DInitWindow";
    const ATOM atom = RegisterClassExA(&wc);
    if (!atom && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        MH_DisableHook(MH_ALL_HOOKS);
        while (g_activeHookCalls.load(std::memory_order_acquire) != 0)
            Sleep(1);
        MH_Uninitialize();
        oShowCursor = nullptr;
        oSetCursor = nullptr;
        g_showCursorTarget = nullptr;
        return false;
    }

    HWND hwnd = CreateWindowA(wc.lpszClassName, "", WS_OVERLAPPEDWINDOW,
        0, 0, 100, 100, nullptr, nullptr, wc.hInstance, nullptr);
    if (!hwnd) {
        UnregisterClassA(wc.lpszClassName, wc.hInstance);
        MH_DisableHook(MH_ALL_HOOKS);
        while (g_activeHookCalls.load(std::memory_order_acquire) != 0)
            Sleep(1);
        MH_Uninitialize();
        oShowCursor = nullptr;
        oSetCursor = nullptr;
        g_showCursorTarget = nullptr;
        return false;
    }

    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 1;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hwnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    IDXGISwapChain* sc = nullptr;
    ID3D11Device* dev = nullptr;
    ID3D11DeviceContext* ctx = nullptr;
    const HRESULT deviceResult = D3D11CreateDeviceAndSwapChain(nullptr,
        D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION,
        &sd, &sc, &dev, nullptr, &ctx);

    bool hooksReady = false;
    if (SUCCEEDED(deviceResult) && sc && dev && ctx) {
        void** vtable = *reinterpret_cast<void***>(sc);
        void* present = vtable ? vtable[8] : nullptr;
        void* resize = vtable ? vtable[13] : nullptr;
        const bool presentCreated = present &&
            MH_CreateHook(present, &hkPresent, reinterpret_cast<void**>(&oPresent)) == MH_OK;
        const bool resizeCreated = resize &&
            MH_CreateHook(resize, &hkResizeBuffers, reinterpret_cast<void**>(&oResizeBuffers)) == MH_OK;
        if (presentCreated && resizeCreated) {
            const bool presentEnabled = MH_EnableHook(present) == MH_OK;
            const bool resizeEnabled = MH_EnableHook(resize) == MH_OK;
            hooksReady = presentEnabled && resizeEnabled;
        }
    }

    if (sc) sc->Release();
    if (dev) dev->Release();
    if (ctx) ctx->Release();
    DestroyWindow(hwnd);
    UnregisterClassA(wc.lpszClassName, wc.hInstance);

    if (!hooksReady) {
        MH_DisableHook(MH_ALL_HOOKS);
        while (g_activeHookCalls.load(std::memory_order_acquire) != 0)
            Sleep(1);
        MH_Uninitialize();
        oPresent = nullptr;
        oResizeBuffers = nullptr;
        oShowCursor = nullptr;
        oSetCursor = nullptr;
        g_showCursorTarget = nullptr;
        return false;
    }
    return true;
}

// ============================================================================
// UNLOAD
// ============================================================================
inline void UnloadCheat() {
    if (globals.unloading.exchange(true)) return;

    globals.should_exit.store(true, std::memory_order_release);
    globals.cheat_enabled.store(false, std::memory_order_release);
    globals.show_menu.store(false, std::memory_order_release);
    ClipCursor(nullptr);

    if (globals.entity_thread) {
        WaitForSingleObject(globals.entity_thread, INFINITE);
        CloseHandle(globals.entity_thread);
        globals.entity_thread = nullptr;
    }
    if (globals.local_thread) {
        WaitForSingleObject(globals.local_thread, INFINITE);
        CloseHandle(globals.local_thread);
        globals.local_thread = nullptr;
    }
    if (globals.unload_hotkey_thread) {
        if (GetCurrentThreadId() != globals.unload_hotkey_thread_id)
            WaitForSingleObject(globals.unload_hotkey_thread, INFINITE);
        CloseHandle(globals.unload_hotkey_thread);
        globals.unload_hotkey_thread = nullptr;
        globals.unload_hotkey_thread_id = 0;
    }

    bool wndProcDetached = true;
    if (oWndProc && g_hookedWindow && IsWindow(g_hookedWindow)) {
        const LONG_PTR currentWndProc = GetWindowLongPtr(g_hookedWindow, GWLP_WNDPROC);
        if (currentWndProc == reinterpret_cast<LONG_PTR>(&hkWndProc)) {
            SetLastError(0);
            SetWindowLongPtr(g_hookedWindow, GWLP_WNDPROC,
                reinterpret_cast<LONG_PTR>(oWndProc));
            wndProcDetached = GetWindowLongPtr(g_hookedWindow, GWLP_WNDPROC) !=
                reinterpret_cast<LONG_PTR>(&hkWndProc);
        }
        else {
            // Another subclass may still chain through hkWndProc. Keep this
            // module resident unless we can prove our callback was detached.
            wndProcDetached = false;
        }
        // Keep oWndProc valid for any WndProc callback already in flight.
    }

    // SetWindowLongPtr prevents new messages from entering hkWndProc, but a
    // message may already have captured the old procedure on the window thread.
    // A synchronous WM_NULL round-trip acts as a window-thread barrier. If the
    // thread does not answer, keep this DLL resident instead of risking a call
    // into an unloaded module.
    if (wndProcDetached && g_hookedWindow && IsWindow(g_hookedWindow)) {
        DWORD_PTR barrierResult = 0;
        const LRESULT barrierSent = SendMessageTimeoutW(
            g_hookedWindow, WM_NULL, 0, 0,
            SMTO_ABORTIFHUNG | SMTO_BLOCK, 1000, &barrierResult);
        if (barrierSent == 0)
            wndProcDetached = false;
    }

    // Do not call Immediate Context methods from the unload worker. The game
    // owns the shared context on its render thread; ClearState/Flush/GetData
    // here can race the display driver during DLL teardown. COM references are
    // released only after hooks are disabled and active callbacks have drained.

    MH_STATUS disableStatus = MH_OK;
    {
        std::lock_guard<std::mutex> hookInstallLock(g_camera_process_event_mutex);
        disableStatus = MH_DisableHook(MH_ALL_HOOKS);
    }

    if (disableStatus != MH_OK) {
        // Keep the module resident: at least one callback may still point here.
        // All workers are stopped and unloading callbacks only forward to originals.
        OutputDebugStringA("Internal: MinHook could not disable all detours; unload aborted and module left resident.\n");
        SetMenuInputMode(false);
        return;
    }

    while (g_activeHookCalls.load(std::memory_order_acquire) != 0)
        Sleep(1);

    if (wndProcDetached) {
        oWndProc = nullptr;
        g_hookedWindow = nullptr;
    }
    SetMenuInputMode(false);
    MH_Uninitialize();

    RestoreSpeedState();
    ShutdownFovHook();
    ClearAllEngineOutlineOverrides();
    {
        std::lock_guard<std::mutex> lock(g_engineOutlineQueueMutex);
        g_engineOutlineQueue.clear();
    }
    RestoreAllOutlineStrategyColors();

    {
        std::lock_guard<std::mutex> d3dLock(g_d3d_mutex);
        // At this point MinHook is disabled and g_activeHookCalls is zero, so
        // no overlay callback can still be using these COM objects.
        ReleaseKittycheatLogoTexture();
        if (g_imgui_ready.exchange(false, std::memory_order_acq_rel)) {
            ImGui_ImplDX11_Shutdown();
            ImGui_ImplWin32_Shutdown();
            ImGui::DestroyContext();
        }
        ReleaseD3DResources();
    }

    delete global::overlay; global::overlay = nullptr;
    delete global::m_cheat; global::m_cheat = nullptr;

    oPresent = nullptr;
    oResizeBuffers = nullptr;
    oCameraProcessEvent = nullptr;
    oShowCursor = nullptr;
    oSetCursor = nullptr;
    g_showCursorTarget = nullptr;
    g_camera_process_event_hooked.store(false, std::memory_order_release);
    g_camera_process_event_address = 0;

    if (!wndProcDetached) {
        OutputDebugStringA("Internal: window procedure is still chained; hooks stopped but module left resident.\n");
        return;
    }

    if (globals.self_module) {
        HMODULE self = globals.self_module;
        globals.self_module = nullptr;
        FreeLibraryAndExitThread(self, 0);
    }
}

// ============================================================================
// CAMERA / FOV IMPLEMENTATION
// ============================================================================
struct CameraFovSnapshot {
    uintptr_t cameraManager = 0;
    uintptr_t cameraComponent = 0;

    float defaultFov = 0.0f;
    float normalFov = 0.0f;
    float targetingFov = 0.0f;
    float componentFov = 0.0f;

    float viewTargetFov = 0.0f;
    float viewTargetDesiredFov = 0.0f;
    float pendingViewTargetFov = 0.0f;
    float pendingViewTargetDesiredFov = 0.0f;

    float publicFov = 0.0f;
    float publicDesiredFov = 0.0f;
    float publicLastFov = 0.0f;
    float publicLastDesiredFov = 0.0f;
    float privateFov = 0.0f;
    float privateDesiredFov = 0.0f;
    float privateLastFov = 0.0f;
    float privateLastDesiredFov = 0.0f;

    bool haveDefault = false;
    bool haveNormal = false;
    bool haveTargeting = false;
    bool haveComponent = false;
    bool haveViewTargetFov = false;
    bool haveViewTargetDesiredFov = false;
    bool havePendingViewTargetFov = false;
    bool havePendingViewTargetDesiredFov = false;
    bool havePublicFov = false;
    bool havePublicDesiredFov = false;
    bool havePublicLastFov = false;
    bool havePublicLastDesiredFov = false;
    bool havePrivateFov = false;
    bool havePrivateDesiredFov = false;
    bool havePrivateLastFov = false;
    bool havePrivateLastDesiredFov = false;
    bool valid = false;
};

inline CameraFovSnapshot g_camera_fov_snapshot{};
inline std::atomic<uintptr_t> g_fov_target_camera_component{ 0 };
inline std::atomic<uintptr_t> g_fov_target_camera_manager{ 0 };
inline std::atomic<unsigned long long> g_outlineColorInterceptCount{ 0 };
inline std::atomic<unsigned long long> g_outlineFadeInterceptCount{ 0 };
inline std::atomic<unsigned long long> g_outlineRefreshInterceptCount{ 0 };

inline void ProcessPendingEngineOutlineCommands() {
    static thread_local bool draining = false;
    if (draining) return;

    std::deque<EngineOutlineCommand> pending;
    {
        std::lock_guard<std::mutex> lock(g_engineOutlineQueueMutex);
        if (g_engineOutlineQueue.empty()) return;
        pending.swap(g_engineOutlineQueue);
    }

    draining = true;
    for (EngineOutlineCommand& command : pending) {
        const uintptr_t actor = command.actor;
        const uintptr_t component = command.component;
        if (!Memory::valid(actor) || !Memory::valid(component) ||
            !IsDBDOutlineComponent(component))
            continue;

        bool applied = false;
        if (command.type == EngineOutlineCommandType::ApplyColor) {
            const bool strategyColorSet = ApplyOutlineStrategyColor(
                actor, component, command.color);
            bool colorSet = false;
            if (Memory::valid(g_fnOutlineSetTargetColor)) {
                colorSet = InvokeProcessEvent(component,
                    g_fnOutlineSetTargetColor, &command.color);
            }
            colorSet = colorSet || strategyColorSet;

            // Fade is applied only on first attach/component replacement. The
            // camera callback no longer replays Fade every frame, while the
            // ProcessEvent hook clamps subsequent game updates to the stored value.
            bool fadeSet = true;
            if (command.refreshComponent) {
                fadeSet = false;
                if (Memory::valid(g_fnOutlineSetFadeIntensity)) {
                    struct FadeParams { float fadeIntensity; } fade{
                        (std::clamp)(command.fadeIntensity, 0.0f, 1.0f)
                    };
                    fadeSet = InvokeProcessEvent(component,
                        g_fnOutlineSetFadeIntensity, &fade);
                }
            }
            applied = colorSet && fadeSet;
        }
        else {
            if (command.fadeIntensity <= 0.001f) {
                bool stillOverridden = false;
                {
                    std::lock_guard<std::mutex> lock(g_engineOutlineOverrideMutex);
                    stillOverridden = g_engineOutlineOverrides.find(component) !=
                        g_engineOutlineOverrides.end();
                }
                if (!stillOverridden)
                    RestoreOutlineStrategyColor(actor, component, true);
            }
            else {
                EngineOutlineOverride overrideState{};
                bool haveOverride = false;
                {
                    std::lock_guard<std::mutex> lock(g_engineOutlineOverrideMutex);
                    const auto it = g_engineOutlineOverrides.find(component);
                    if (it != g_engineOutlineOverrides.end()) {
                        overrideState = it->second;
                        haveOverride = true;
                    }
                }
                if (haveOverride)
                    ApplyOutlineStrategyColor(actor, component, overrideState.color);
            }
            const bool canRefresh = !command.refreshComponent || Memory::valid(g_fnOutlineRefresh);
            if (Memory::valid(g_fnOutlineSetFadeIntensity) && canRefresh) {
                struct FadeParams { float fadeIntensity; } fade{
                    (std::clamp)(command.fadeIntensity, 0.0f, 1.0f)
                };
                const bool fadeSet = InvokeProcessEvent(component,
                    g_fnOutlineSetFadeIntensity, &fade);
                applied = fadeSet;
            }
        }

        if (!applied && command.retryCount < 8 &&
            Memory::valid(actor) && Memory::valid(component)) {
            ++command.retryCount;
            RequeueEngineOutlineCommand(command);
        }
    }

    draining = false;
}

inline bool IsValidFovValue(float value) {
    return std::isfinite(value) && value >= 30.0f && value <= 170.0f;
}

inline float GetClampedCameraFov(float requestedValue) {
    if (!std::isfinite(requestedValue)) requestedValue = 105.0f;
    return (std::clamp)(requestedValue, 90.0f, 120.0f);
}

inline uintptr_t GetCameraPublicPovAddress(uintptr_t cam) {
    return cam + Offsets::CameraCache + Offsets::Cam_POV;
}

inline uintptr_t GetCameraPrivatePovAddress(uintptr_t cam) {
    return cam + Offsets::CameraCachePrivate + Offsets::Cam_POV;
}

inline uintptr_t GetCameraPublicLastPovAddress(uintptr_t cam) {
    return cam + Offsets::LastFrameCameraCache + Offsets::Cam_POV;
}

inline uintptr_t GetCameraPrivateLastPovAddress(uintptr_t cam) {
    return cam + Offsets::LastFrameCameraCachePrivate + Offsets::Cam_POV;
}

inline void ForceCameraFovFields(uintptr_t cameraManager, uintptr_t cameraComponent, float fov) {
    if (!Memory::valid(cameraManager) || !IsValidFovValue(fov)) return;

    const auto& snapshot = g_camera_fov_snapshot;
    if (snapshot.haveDefault)
        Memory::write<float>(cameraManager + Offsets::Cam_DefaultFOV, fov);
    if (snapshot.haveNormal)
        Memory::write<float>(cameraManager + Offsets::Cam_NormalFOV, fov);
    if (snapshot.haveTargeting)
        Memory::write<float>(cameraManager + Offsets::Cam_TargetingFOV, fov);

    const uintptr_t viewTargetPov = cameraManager + Offsets::Cam_ViewTarget + Offsets::Cam_ViewTarget_POV;
    const uintptr_t pendingViewTargetPov = cameraManager + Offsets::Cam_PendingViewTarget + Offsets::Cam_ViewTarget_POV;
    if (snapshot.haveViewTargetFov)
        Memory::write<float>(viewTargetPov + Offsets::Cam_FOV, fov);
    if (snapshot.haveViewTargetDesiredFov)
        Memory::write<float>(viewTargetPov + Offsets::Cam_DesiredFOV, fov);
    if (snapshot.havePendingViewTargetFov)
        Memory::write<float>(pendingViewTargetPov + Offsets::Cam_FOV, fov);
    if (snapshot.havePendingViewTargetDesiredFov)
        Memory::write<float>(pendingViewTargetPov + Offsets::Cam_DesiredFOV, fov);

    const uintptr_t publicPov = GetCameraPublicPovAddress(cameraManager);
    const uintptr_t privatePov = GetCameraPrivatePovAddress(cameraManager);
    const uintptr_t publicLastPov = GetCameraPublicLastPovAddress(cameraManager);
    const uintptr_t privateLastPov = GetCameraPrivateLastPovAddress(cameraManager);
    if (snapshot.havePublicFov)
        Memory::write<float>(publicPov + Offsets::Cam_FOV, fov);
    if (snapshot.havePublicDesiredFov)
        Memory::write<float>(publicPov + Offsets::Cam_DesiredFOV, fov);
    if (snapshot.havePublicLastFov)
        Memory::write<float>(publicLastPov + Offsets::Cam_FOV, fov);
    if (snapshot.havePublicLastDesiredFov)
        Memory::write<float>(publicLastPov + Offsets::Cam_DesiredFOV, fov);
    if (snapshot.havePrivateFov)
        Memory::write<float>(privatePov + Offsets::Cam_FOV, fov);
    if (snapshot.havePrivateDesiredFov)
        Memory::write<float>(privatePov + Offsets::Cam_DesiredFOV, fov);
    if (snapshot.havePrivateLastFov)
        Memory::write<float>(privateLastPov + Offsets::Cam_FOV, fov);
    if (snapshot.havePrivateLastDesiredFov)
        Memory::write<float>(privateLastPov + Offsets::Cam_DesiredFOV, fov);

    if (snapshot.haveComponent && Memory::valid(cameraComponent))
        Memory::write<float>(cameraComponent + Offsets::CameraComponent_FieldOfView, fov);
}

enum class EngineOutlineEventKind : uint8_t {
    None,
    SetTargetColor,
    SetFadeIntensity,
    RefreshOutlineComponent
};

// Resolve the three outline events by their UObject text name as a fallback to
// pointer-based discovery. Cache both matches and misses because ProcessEvent
// is called frequently and UFunction objects remain stable during a match.
inline EngineOutlineEventKind GetOutlineEventKindByText(uintptr_t function) {
    if (!Memory::valid(function)) return EngineOutlineEventKind::None;
    static std::mutex cacheMutex;
    static std::unordered_map<uintptr_t, EngineOutlineEventKind> cache;
    {
        std::lock_guard<std::mutex> lock(cacheMutex);
        const auto it = cache.find(function);
        if (it != cache.end()) return it->second;
    }

    const std::wstring name = ReadUObjectName(function);
    EngineOutlineEventKind kind = EngineOutlineEventKind::None;
    if (name == L"settargetcolor") kind = EngineOutlineEventKind::SetTargetColor;
    else if (name == L"setfadeintensity") kind = EngineOutlineEventKind::SetFadeIntensity;
    else if (name == L"refreshoutlinecomponent") kind = EngineOutlineEventKind::RefreshOutlineComponent;

    {
        std::lock_guard<std::mutex> lock(cacheMutex);
        if (cache.size() > 4096) cache.clear();
        cache.emplace(function, kind);
    }
    return kind;
}

inline void __fastcall hkCameraProcessEvent(void* object, void* function, void* params) {
    HookCallGuard hookCall;
    const uintptr_t calledFunction = reinterpret_cast<uintptr_t>(function);
    const uintptr_t objectAddr = reinterpret_cast<uintptr_t>(object);

    // ServerMove is the normal outbound movement RPC. Rewrite only its packed
    // view yaw while Moonwalk is held, so the server can replicate the reversed
    // facing to remote clients without rotating the local camera.
    if (!globals.unloading && params)
        ApplyMoonwalkToOutgoingServerMove(objectAddr, calledFunction, params);

    bool isOutlineTargetColor = Memory::valid(g_fnOutlineSetTargetColor) &&
        calledFunction == g_fnOutlineSetTargetColor;
    bool isOutlineFade = Memory::valid(g_fnOutlineSetFadeIntensity) &&
        calledFunction == g_fnOutlineSetFadeIntensity;
    bool isOutlineRefresh = Memory::valid(g_fnOutlineRefresh) &&
        calledFunction == g_fnOutlineRefresh;

    if (!(isOutlineTargetColor || isOutlineFade || isOutlineRefresh)) {
        switch (GetOutlineEventKindByText(calledFunction)) {
        case EngineOutlineEventKind::SetTargetColor:
            isOutlineTargetColor = true;
            if (!Memory::valid(g_fnOutlineSetTargetColor))
                g_fnOutlineSetTargetColor = calledFunction;
            break;
        case EngineOutlineEventKind::SetFadeIntensity:
            isOutlineFade = true;
            if (!Memory::valid(g_fnOutlineSetFadeIntensity))
                g_fnOutlineSetFadeIntensity = calledFunction;
            break;
        case EngineOutlineEventKind::RefreshOutlineComponent:
            isOutlineRefresh = true;
            if (!Memory::valid(g_fnOutlineRefresh))
                g_fnOutlineRefresh = calledFunction;
            break;
        default:
            break;
        }
    }
    else {
        // Refresh discovered function pointers opportunistically as well.
        if (isOutlineTargetColor && !Memory::valid(g_fnOutlineSetTargetColor))
            g_fnOutlineSetTargetColor = calledFunction;
        if (isOutlineFade && !Memory::valid(g_fnOutlineSetFadeIntensity))
            g_fnOutlineSetFadeIntensity = calledFunction;
        if (isOutlineRefresh && !Memory::valid(g_fnOutlineRefresh))
            g_fnOutlineRefresh = calledFunction;
    }

    uintptr_t refreshOldComponent = 0;
    EngineOutlineOverride refreshOverrideState{};
    bool rebindOutlineAfterRefresh = false;
    if (Memory::valid(objectAddr) &&
        !globals.unloading.load(std::memory_order_acquire) &&
        (isOutlineTargetColor || isOutlineFade || isOutlineRefresh)) {
        uintptr_t matchedComponent = 0;
        EngineOutlineOverride overrideState{};
        const bool matchedOverride =
            FindEngineOutlineOverrideForEventObject(objectAddr, matchedComponent, overrideState);
        if (!matchedOverride && (isOutlineTargetColor || isOutlineFade))
            g_outlineOverrideEventMissCount.fetch_add(1, std::memory_order_relaxed);
        if (matchedOverride) {
            if (params && isOutlineTargetColor) {
                *reinterpret_cast<FLinearColorData*>(params) = overrideState.color;
                g_outlineColorInterceptCount.fetch_add(1, std::memory_order_relaxed);
            }
            else if (params && isOutlineFade) {
                // Clamp game Fade updates for registered Chams targets. Do not replay Fade
// from the camera callback.
                *reinterpret_cast<float*>(params) = overrideState.type == EntityType::Gate
                    ? 1.0f
                    : (std::clamp)(overrideState.fadeIntensity, 0.0f, 1.0f);
                g_outlineFadeInterceptCount.fetch_add(1, std::memory_order_relaxed);
            }
            else if (isOutlineRefresh) {
                g_outlineRefreshInterceptCount.fetch_add(1, std::memory_order_relaxed);
                if (matchedComponent && Memory::valid(matchedComponent) &&
                    Memory::valid(overrideState.actor)) {
                    refreshOldComponent = matchedComponent;
                    refreshOverrideState = overrideState;
                    rebindOutlineAfterRefresh = true;
                }
            }
        }
    }

    const uintptr_t targetManager = g_fov_target_camera_manager.load(std::memory_order_relaxed);
    const uintptr_t targetComponent = g_fov_target_camera_component.load(std::memory_order_relaxed);
    const bool isCameraSetFieldOfView = Memory::valid(g_fnCameraComponentSetFieldOfView) &&
        calledFunction == g_fnCameraComponentSetFieldOfView;

    if (isCameraSetFieldOfView && g_fov_runtime_allowed.load(std::memory_order_acquire) && params &&
        Memory::valid(targetComponent) && objectAddr == targetComponent) {
        *reinterpret_cast<float*>(params) = GetClampedCameraFov(config::g_fovValue);
    }

    if (oCameraProcessEvent)
        oCameraProcessEvent(object, function, params);

    // RefreshOutlineComponent may replace the component for generators, windows,
    // gates, and other outline owners. Rebind the exact strategy/component pair
    // after the original call, then restore color once. Fade is only initialized
    // when the component pointer actually changed; ordinary refreshes are clamped
    // by the name-based SetFadeIntensity interception above.
    if (rebindOutlineAfterRefresh && !globals.unloading.load(std::memory_order_acquire) &&
        Memory::valid(refreshOverrideState.actor)) {
        uintptr_t refreshedStrategy = refreshOverrideState.strategy;
        const uintptr_t arrayStrategy = FindActorOutlineStrategyInArrays(
            refreshOverrideState.actor, 0, refreshOverrideState.type);
        if (IsOutlineUpdateStrategyComponent(arrayStrategy)) {
            const uintptr_t arrayComponent = Memory::read<uintptr_t>(
                arrayStrategy + Offsets::OutlineStrategy_OutlineComponent);
            if (IsDBDOutlineComponent(arrayComponent) &&
                (arrayComponent != refreshOldComponent ||
                    !IsOutlineStrategyLinkedTo(refreshedStrategy, refreshOldComponent)))
                refreshedStrategy = arrayStrategy;
        }
        if (!IsOutlineUpdateStrategyComponent(refreshedStrategy))
            refreshedStrategy = QueryActorOutlineStrategyForType(
                refreshOverrideState.actor, refreshOverrideState.type);
        if (!IsOutlineUpdateStrategyComponent(refreshedStrategy))
            refreshedStrategy = QueryActorOutlineStrategy(refreshOverrideState.actor);

        const uintptr_t refreshedComponent = IsOutlineUpdateStrategyComponent(refreshedStrategy)
            ? Memory::read<uintptr_t>(
                refreshedStrategy + Offsets::OutlineStrategy_OutlineComponent)
            : 0;
        if (IsDBDOutlineComponent(refreshedComponent)) {
            MigrateOutlineStrategySnapshot(
                refreshOldComponent, refreshedComponent, refreshedStrategy);

            EngineOutlineOverride rebound = refreshOverrideState;
            rebound.strategy = refreshedStrategy;
            bool reboundStored = false;
            {
                std::lock_guard<std::mutex> lock(g_engineOutlineOverrideMutex);
                const auto oldIt = g_engineOutlineOverrides.find(refreshOldComponent);
                if (oldIt != g_engineOutlineOverrides.end() &&
                    oldIt->second.actor == refreshOverrideState.actor &&
                    oldIt->second.type == refreshOverrideState.type &&
                    refreshOldComponent != refreshedComponent)
                    g_engineOutlineOverrides.erase(oldIt);

                const auto liveIt = g_engineOutlineOverrides.find(refreshedComponent);
                if (liveIt == g_engineOutlineOverrides.end() ||
                    liveIt->second.actor == refreshOverrideState.actor) {
                    g_engineOutlineOverrides[refreshedComponent] = rebound;
                    reboundStored = true;
                }
            }

            if (reboundStored) {
                ApplyOutlineStrategyColorWithStrategy(
                    rebound.actor, refreshedStrategy, refreshedComponent, rebound.color);
                if (rebound.type != EntityType::Gate &&
                    Memory::valid(g_fnOutlineSetTargetColor)) {
                    FLinearColorData color = rebound.color;
                    InvokeProcessEvent(refreshedComponent, g_fnOutlineSetTargetColor, &color);
                }
                if (refreshedComponent != refreshOldComponent &&
                    Memory::valid(g_fnOutlineSetFadeIntensity)) {
                    struct FadeParams { float fadeIntensity; } fade{
                        (std::clamp)(rebound.fadeIntensity, 0.0f, 1.0f)
                    };
                    InvokeProcessEvent(refreshedComponent, g_fnOutlineSetFadeIntensity, &fade);
                }
            }
        }
    }

    const bool isManagerUpdate = Memory::valid(g_fnCameraManagerBlueprintUpdateCamera) &&
        calledFunction == g_fnCameraManagerBlueprintUpdateCamera;
    const bool isCameraView = Memory::valid(g_fnCameraGetCameraView) &&
        calledFunction == g_fnCameraGetCameraView;
    const bool isCameraModifierUpdate = Memory::valid(g_fnCameraModifierBlueprintModifyCamera) &&
        calledFunction == g_fnCameraModifierBlueprintModifyCamera;
    const bool isCameraShakeUpdate = Memory::valid(g_fnCameraShakeBlueprintUpdateCameraShake) &&
        calledFunction == g_fnCameraShakeBlueprintUpdateCameraShake;
    const bool isCameraManagerGetFovAngle = Memory::valid(g_fnCameraManagerGetFovAngle) &&
        calledFunction == g_fnCameraManagerGetFovAngle;

    const uintptr_t dispatchManager = g_outline_dispatch_camera_manager.load(std::memory_order_relaxed);
    const bool isOutlineDispatchObject = Memory::valid(dispatchManager) &&
        objectAddr == dispatchManager;
    if (!globals.unloading &&
        (isOutlineDispatchObject || isCameraView || isManagerUpdate || isCameraModifierUpdate ||
            isCameraShakeUpdate || isCameraSetFieldOfView || isCameraManagerGetFovAngle)) {
        ProcessPendingEngineOutlineCommands();
        // Reapply colors on the game thread. Fade remains event-intercepted.
        if (isManagerUpdate || isOutlineDispatchObject)
            ReapplyActiveEngineOutlineColors();

        // Moonwalk rotation executes from the camera-manager game-thread
        // callback, never from the background local-player worker.
        if (isManagerUpdate) {
            ApplyMoonwalkOnGameThread(objectAddr);
            ApplyCharacterJumpOnGameThread(objectAddr);
        }
    }

    if (!g_fov_runtime_allowed.load(std::memory_order_acquire) || globals.unloading || !params)
        return;

    if (!isManagerUpdate && !isCameraView && !isCameraModifierUpdate && !isCameraShakeUpdate &&
        !isCameraManagerGetFovAngle && !isCameraSetFieldOfView)
        return;

    const float fov = GetClampedCameraFov(config::g_fovValue);

    if (isCameraSetFieldOfView) {
        if (Memory::valid(targetComponent) && objectAddr == targetComponent) {
            Memory::write<float>(targetComponent + Offsets::CameraComponent_FieldOfView, fov);
            ForceCameraFovFields(targetManager, targetComponent, fov);
        }
        return;
    }

    if (isCameraManagerGetFovAngle) {
        if (params && Memory::valid(targetManager) && objectAddr == targetManager) {
            *reinterpret_cast<float*>(params) = fov;
            ForceCameraFovFields(targetManager, targetComponent, fov);
        }
        return;
    }

    if (isCameraModifierUpdate) {
        const uintptr_t modifierManager = Memory::read<uintptr_t>(objectAddr + 0x30);
        if (Memory::valid(targetManager) && modifierManager == targetManager) {
            const uintptr_t newFovAddress = reinterpret_cast<uintptr_t>(params) + 0x38;
            if (Memory::valid(newFovAddress))
                *reinterpret_cast<float*>(newFovAddress) = fov;
            ForceCameraFovFields(targetManager, targetComponent, fov);
        }
        return;
    }

    if (isCameraShakeUpdate) {
        constexpr uintptr_t CameraShakeOwnerOffset = 0x00C0;
        constexpr uintptr_t ModifiedPovOffset = 0x0540;
        const uintptr_t shakeOwner = Memory::read<uintptr_t>(objectAddr + CameraShakeOwnerOffset);
        if (Memory::valid(targetManager) && shakeOwner == targetManager) {
            const uintptr_t modifiedPovAddress = reinterpret_cast<uintptr_t>(params) + ModifiedPovOffset;
            if (Memory::valid(modifiedPovAddress)) {
                auto* modifiedPov = reinterpret_cast<SDK::FMinimalViewInfo*>(modifiedPovAddress);
                modifiedPov->FOV = fov;
                modifiedPov->DesiredFOV = fov;
            }
            ForceCameraFovFields(targetManager, targetComponent, fov);
        }
        return;
    }

    if (isManagerUpdate) {
        if (Memory::valid(targetManager) && objectAddr == targetManager) {
            constexpr uintptr_t NewCameraFOVOffset = 0x20;
            const uintptr_t fovOutput = reinterpret_cast<uintptr_t>(params) + NewCameraFOVOffset;
            if (Memory::valid(fovOutput))
                *reinterpret_cast<float*>(fovOutput) = fov;
            ForceCameraFovFields(targetManager, targetComponent, fov);
        }
        return;
    }

    if (!Memory::valid(targetComponent) || objectAddr != targetComponent)
        return;

    const uintptr_t outputAddress = reinterpret_cast<uintptr_t>(params) + 0x10;
    if (!Memory::valid(outputAddress)) return;

    auto* desiredView = reinterpret_cast<SDK::FMinimalViewInfo*>(outputAddress);
    if (!desiredView->Location.IsSane()) return;

    desiredView->FOV = fov;
    desiredView->DesiredFOV = fov;
    ForceCameraFovFields(targetManager, targetComponent, fov);
}

inline void InstallCameraProcessEventHook(uintptr_t sampleObject) {
    (void)sampleObject;
    if (globals.unloading.load(std::memory_order_acquire) ||
        g_camera_process_event_hooked.load(std::memory_order_acquire))
        return;
    if (!Memory::valid(globals.base_address) ||
        !Memory::IsValidModuleBase(globals.base_address))
        return;

    std::lock_guard<std::mutex> guard(g_camera_process_event_mutex);
    if (globals.unloading.load(std::memory_order_acquire) ||
        g_camera_process_event_hooked.load(std::memory_order_relaxed))
        return;

    const uintptr_t processEvent = globals.base_address + Offsets::ProcessEvent;
    uint8_t probe[16]{};
    SIZE_T bytesRead = 0;
    if (!Memory::valid(processEvent) ||
        !ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<LPCVOID>(processEvent),
            probe, sizeof(probe), &bytesRead) || bytesRead != sizeof(probe))
        return;

    if (MH_CreateHook(reinterpret_cast<void*>(processEvent), &hkCameraProcessEvent,
        reinterpret_cast<void**>(&oCameraProcessEvent)) != MH_OK)
        return;

    if (MH_EnableHook(reinterpret_cast<void*>(processEvent)) != MH_OK) {
        MH_RemoveHook(reinterpret_cast<void*>(processEvent));
        oCameraProcessEvent = nullptr;
        return;
    }

    g_camera_process_event_address = processEvent;
    g_camera_process_event_hooked.store(true, std::memory_order_release);
}

inline void RestoreCameraFovSnapshot() {
    auto& state = g_camera_fov_snapshot;
    if (state.valid && Memory::valid(state.cameraManager)) {
        const uintptr_t cam = state.cameraManager;

        if (state.haveDefault)
            Memory::write<float>(cam + Offsets::Cam_DefaultFOV, state.defaultFov);
        if (state.haveNormal)
            Memory::write<float>(cam + Offsets::Cam_NormalFOV, state.normalFov);
        if (state.haveTargeting)
            Memory::write<float>(cam + Offsets::Cam_TargetingFOV, state.targetingFov);

        const uintptr_t viewTargetPov = cam + Offsets::Cam_ViewTarget +
            Offsets::Cam_ViewTarget_POV;
        const uintptr_t pendingViewTargetPov = cam + Offsets::Cam_PendingViewTarget +
            Offsets::Cam_ViewTarget_POV;
        if (state.haveViewTargetFov)
            Memory::write<float>(viewTargetPov + Offsets::Cam_FOV, state.viewTargetFov);
        if (state.haveViewTargetDesiredFov)
            Memory::write<float>(viewTargetPov + Offsets::Cam_DesiredFOV, state.viewTargetDesiredFov);
        if (state.havePendingViewTargetFov)
            Memory::write<float>(pendingViewTargetPov + Offsets::Cam_FOV, state.pendingViewTargetFov);
        if (state.havePendingViewTargetDesiredFov)
            Memory::write<float>(pendingViewTargetPov + Offsets::Cam_DesiredFOV,
                state.pendingViewTargetDesiredFov);

        const uintptr_t publicPov = GetCameraPublicPovAddress(cam);
        const uintptr_t privatePov = GetCameraPrivatePovAddress(cam);
        const uintptr_t publicLastPov = GetCameraPublicLastPovAddress(cam);
        const uintptr_t privateLastPov = GetCameraPrivateLastPovAddress(cam);
        if (state.havePublicFov)
            Memory::write<float>(publicPov + Offsets::Cam_FOV, state.publicFov);
        if (state.havePublicDesiredFov)
            Memory::write<float>(publicPov + Offsets::Cam_DesiredFOV, state.publicDesiredFov);
        if (state.havePublicLastFov)
            Memory::write<float>(publicLastPov + Offsets::Cam_FOV, state.publicLastFov);
        if (state.havePublicLastDesiredFov)
            Memory::write<float>(publicLastPov + Offsets::Cam_DesiredFOV, state.publicLastDesiredFov);
        if (state.havePrivateFov)
            Memory::write<float>(privatePov + Offsets::Cam_FOV, state.privateFov);
        if (state.havePrivateDesiredFov)
            Memory::write<float>(privatePov + Offsets::Cam_DesiredFOV, state.privateDesiredFov);
        if (state.havePrivateLastFov)
            Memory::write<float>(privateLastPov + Offsets::Cam_FOV, state.privateLastFov);
        if (state.havePrivateLastDesiredFov)
            Memory::write<float>(privateLastPov + Offsets::Cam_DesiredFOV, state.privateLastDesiredFov);
    }

    if (state.haveComponent && Memory::valid(state.cameraComponent)) {
        Memory::write<float>(state.cameraComponent + Offsets::CameraComponent_FieldOfView,
            state.componentFov);
    }

    state = {};
    g_fov_target_camera_component.store(0, std::memory_order_release);
    g_fov_target_camera_manager.store(0, std::memory_order_release);
    g_fov_applied = false;
}

inline bool CaptureCameraFovSnapshot(uintptr_t cam, uintptr_t cameraComponent) {
    if (!Memory::valid(cam)) return false;

    CameraFovSnapshot next{};
    next.cameraManager = cam;
    next.cameraComponent = Memory::valid(cameraComponent) ? cameraComponent : 0;

    next.defaultFov = Memory::read<float>(cam + Offsets::Cam_DefaultFOV);
    next.normalFov = Memory::read<float>(cam + Offsets::Cam_NormalFOV);
    next.targetingFov = Memory::read<float>(cam + Offsets::Cam_TargetingFOV);

    const uintptr_t viewTargetPov = cam + Offsets::Cam_ViewTarget +
        Offsets::Cam_ViewTarget_POV;
    const uintptr_t pendingViewTargetPov = cam + Offsets::Cam_PendingViewTarget +
        Offsets::Cam_ViewTarget_POV;
    next.viewTargetFov = Memory::read<float>(viewTargetPov + Offsets::Cam_FOV);
    next.viewTargetDesiredFov = Memory::read<float>(viewTargetPov + Offsets::Cam_DesiredFOV);
    next.pendingViewTargetFov = Memory::read<float>(pendingViewTargetPov + Offsets::Cam_FOV);
    next.pendingViewTargetDesiredFov = Memory::read<float>(pendingViewTargetPov + Offsets::Cam_DesiredFOV);
    next.haveViewTargetFov = IsValidFovValue(next.viewTargetFov);
    next.haveViewTargetDesiredFov = IsValidFovValue(next.viewTargetDesiredFov);
    next.havePendingViewTargetFov = IsValidFovValue(next.pendingViewTargetFov);
    next.havePendingViewTargetDesiredFov = IsValidFovValue(next.pendingViewTargetDesiredFov);

    const uintptr_t publicPov = GetCameraPublicPovAddress(cam);
    const uintptr_t privatePov = GetCameraPrivatePovAddress(cam);
    const uintptr_t publicLastPov = GetCameraPublicLastPovAddress(cam);
    const uintptr_t privateLastPov = GetCameraPrivateLastPovAddress(cam);
    next.publicFov = Memory::read<float>(publicPov + Offsets::Cam_FOV);
    next.publicDesiredFov = Memory::read<float>(publicPov + Offsets::Cam_DesiredFOV);
    next.publicLastFov = Memory::read<float>(publicLastPov + Offsets::Cam_FOV);
    next.publicLastDesiredFov = Memory::read<float>(publicLastPov + Offsets::Cam_DesiredFOV);
    next.privateFov = Memory::read<float>(privatePov + Offsets::Cam_FOV);
    next.privateDesiredFov = Memory::read<float>(privatePov + Offsets::Cam_DesiredFOV);
    next.privateLastFov = Memory::read<float>(privateLastPov + Offsets::Cam_FOV);
    next.privateLastDesiredFov = Memory::read<float>(privateLastPov + Offsets::Cam_DesiredFOV);

    next.haveDefault = IsValidFovValue(next.defaultFov);
    next.haveNormal = IsValidFovValue(next.normalFov);
    next.haveTargeting = IsValidFovValue(next.targetingFov);
    next.havePublicFov = IsValidFovValue(next.publicFov);
    next.havePublicDesiredFov = IsValidFovValue(next.publicDesiredFov);
    next.havePublicLastFov = IsValidFovValue(next.publicLastFov);
    next.havePublicLastDesiredFov = IsValidFovValue(next.publicLastDesiredFov);
    next.havePrivateFov = IsValidFovValue(next.privateFov);
    next.havePrivateDesiredFov = IsValidFovValue(next.privateDesiredFov);
    next.havePrivateLastFov = IsValidFovValue(next.privateLastFov);
    next.havePrivateLastDesiredFov = IsValidFovValue(next.privateLastDesiredFov);

    if (Memory::valid(next.cameraComponent)) {
        next.componentFov = Memory::read<float>(
            next.cameraComponent + Offsets::CameraComponent_FieldOfView);
        next.haveComponent = IsValidFovValue(next.componentFov);
    }

    if (!next.haveDefault && !next.haveNormal && !next.haveTargeting &&
        !next.havePublicFov && !next.havePrivateFov && !next.havePublicLastFov &&
        !next.havePrivateLastFov && !next.haveComponent)
        return false;

    next.valid = true;
    g_camera_fov_snapshot = next;
    return true;
}

inline bool ApplyCameraFov(uintptr_t cam, uintptr_t cameraComponent, bool enabled, float value) {
    if (!enabled) {
        if (g_camera_fov_snapshot.valid) RestoreCameraFovSnapshot();
        else {
            g_fov_target_camera_component.store(0, std::memory_order_release);
            g_fov_applied = false;
        }
        return false;
    }
    if (!Memory::valid(cam)) return false;

    const uintptr_t currentComponent = Memory::valid(cameraComponent) ? cameraComponent : 0;

    if (g_camera_fov_snapshot.valid && g_camera_fov_snapshot.cameraManager != cam)
        RestoreCameraFovSnapshot();

    if (!g_camera_fov_snapshot.valid && !CaptureCameraFovSnapshot(cam, currentComponent)) {
        g_fov_applied = false;
        return false;
    }

    auto& state = g_camera_fov_snapshot;
    if (currentComponent && currentComponent != state.cameraComponent) {
        if (state.haveComponent && Memory::valid(state.cameraComponent)) {
            Memory::write<float>(state.cameraComponent + Offsets::CameraComponent_FieldOfView,
                state.componentFov);
        }

        state.cameraComponent = currentComponent;
        state.componentFov = Memory::read<float>(
            currentComponent + Offsets::CameraComponent_FieldOfView);
        state.haveComponent = IsValidFovValue(state.componentFov);
    }

    g_fov_target_camera_manager.store(cam, std::memory_order_release);
    g_fov_target_camera_component.store(currentComponent, std::memory_order_release);
    InstallCameraProcessEventHook(cam);

    const float fov = GetClampedCameraFov(value);
    bool wrote = false;
    if (state.haveDefault)
        wrote |= Memory::write<float>(cam + Offsets::Cam_DefaultFOV, fov);
    if (state.haveNormal)
        wrote |= Memory::write<float>(cam + Offsets::Cam_NormalFOV, fov);
    if (state.haveTargeting)
        wrote |= Memory::write<float>(cam + Offsets::Cam_TargetingFOV, fov);

    const uintptr_t viewTargetPov = cam + Offsets::Cam_ViewTarget +
        Offsets::Cam_ViewTarget_POV;
    const uintptr_t pendingViewTargetPov = cam + Offsets::Cam_PendingViewTarget +
        Offsets::Cam_ViewTarget_POV;
    wrote |= Memory::write<float>(viewTargetPov + Offsets::Cam_FOV, fov);
    wrote |= Memory::write<float>(viewTargetPov + Offsets::Cam_DesiredFOV, fov);
    wrote |= Memory::write<float>(pendingViewTargetPov + Offsets::Cam_FOV, fov);
    wrote |= Memory::write<float>(pendingViewTargetPov + Offsets::Cam_DesiredFOV, fov);

    const uintptr_t publicPov = GetCameraPublicPovAddress(cam);
    const uintptr_t privatePov = GetCameraPrivatePovAddress(cam);
    const uintptr_t publicLastPov = GetCameraPublicLastPovAddress(cam);
    const uintptr_t privateLastPov = GetCameraPrivateLastPovAddress(cam);
    if (state.havePublicFov)
        wrote |= Memory::write<float>(publicPov + Offsets::Cam_FOV, fov);
    if (state.havePublicDesiredFov)
        wrote |= Memory::write<float>(publicPov + Offsets::Cam_DesiredFOV, fov);
    if (state.havePublicLastFov)
        wrote |= Memory::write<float>(publicLastPov + Offsets::Cam_FOV, fov);
    if (state.havePublicLastDesiredFov)
        wrote |= Memory::write<float>(publicLastPov + Offsets::Cam_DesiredFOV, fov);
    if (state.havePrivateFov)
        wrote |= Memory::write<float>(privatePov + Offsets::Cam_FOV, fov);
    if (state.havePrivateDesiredFov)
        wrote |= Memory::write<float>(privatePov + Offsets::Cam_DesiredFOV, fov);
    if (state.havePrivateLastFov)
        wrote |= Memory::write<float>(privateLastPov + Offsets::Cam_FOV, fov);
    if (state.havePrivateLastDesiredFov)
        wrote |= Memory::write<float>(privateLastPov + Offsets::Cam_DesiredFOV, fov);

    if (state.haveComponent && Memory::valid(state.cameraComponent)) {
        wrote |= Memory::write<float>(state.cameraComponent + Offsets::CameraComponent_FieldOfView,
            fov);
    }

    g_fov_applied = wrote || g_camera_process_event_hooked.load(std::memory_order_acquire);
    return g_fov_applied;
}

inline void ShutdownFovHook() {
    RestoreCameraFovSnapshot();
}