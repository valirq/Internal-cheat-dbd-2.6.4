// Game function lookup, interaction helpers, and gameplay feature calls.
// Included by CheatCore.h after the shared core declarations.

inline void ResolveRequiredGameFunctions() {
    if (g_functionsResolved || !globals.base_address) return;
    std::lock_guard<std::mutex> guard(g_functionResolveMutex);
    if (g_functionsResolved) return;
    const ULONGLONG now = GetTickCount64();
    if (g_lastFunctionResolveTick && now - g_lastFunctionResolveTick < 5000) return;
    g_lastFunctionResolveTick = now;

    const uintptr_t objectArray = globals.base_address + Offsets::GObjects;
    const uintptr_t chunks = Memory::read<uintptr_t>(objectArray + 0x00);
    const int32_t numElements = Memory::read<int32_t>(objectArray + 0x14);
    const int32_t numChunks = Memory::read<int32_t>(objectArray + 0x1C);
    if (!Memory::valid(chunks) || numElements <= 0 || numElements > 0x200000 ||
        numChunks <= 0 || numChunks > 64) return;

    std::unordered_map<uintptr_t, std::wstring> classNames;
    classNames.reserve(256);
    constexpr int32_t elementsPerChunk = 0x10000;
    constexpr uintptr_t objectItemSize = 0x18;

    for (int32_t index = 0; index < numElements; ++index) {
        const int32_t chunkIndex = index / elementsPerChunk;
        const int32_t withinChunk = index % elementsPerChunk;
        if (chunkIndex >= numChunks) break;

        const uintptr_t chunk = Memory::read<uintptr_t>(chunks + static_cast<uintptr_t>(chunkIndex) * 8);
        if (!Memory::valid(chunk)) continue;
        const uintptr_t item = chunk + static_cast<uintptr_t>(withinChunk) * objectItemSize;
        const uintptr_t object = Memory::read<uintptr_t>(item);
        if (!Memory::valid(object)) continue;

        const uintptr_t classPtr = Memory::read<uintptr_t>(object + Offsets::Object_ClassPrivate);
        if (!Memory::valid(classPtr)) continue;

        auto classIt = classNames.find(classPtr);
        if (classIt == classNames.end())
            classIt = classNames.emplace(classPtr, ReadUObjectName(classPtr)).first;

        if (classIt->second == L"class") {
            const std::wstring className = ReadUObjectName(object);
            if (className == L"outlineupdatestrategy") g_classOutlineUpdateStrategy = object;
            else if (className == L"dbdoutlinecomponent") g_classDBDOutlineComponent = object;
            continue;
        }
        if (classIt->second != L"function") continue;

        const std::wstring functionName = ReadUObjectName(object);
        const bool interesting =
            functionName == L"getactorbounds" ||
            functionName == L"k2_getactorlocation" ||
            functionName == L"getplayercamera" ||
            functionName == L"getcameraview" ||
            functionName == L"blueprintupdatecamera" ||
            functionName == L"blueprintmodifycamera" ||
            functionName == L"blueprintupdatecamerashake" ||
            functionName == L"setfieldofview" ||
            functionName == L"getfovangle" ||
            functionName == L"getcomponentbyclass" ||
            functionName == L"getparentactor" ||
            functionName == L"getattachparentactor" ||
            functionName == L"getinteractable" ||
            functionName == L"isdead" ||
            functionName == L"isdeadorinparadise" ||
            functionName == L"getisbroken" ||
            functionName == L"getissabotaged" ||
            functionName == L"settargetcolor" ||
            functionName == L"setfadeintensity" ||
            functionName == L"refreshoutlinecomponent" ||
            functionName == L"getgate";
        if (!interesting) continue;

        const uintptr_t outer = Memory::read<uintptr_t>(object + 0x20);
        const std::wstring outerName = ReadUObjectName(outer);
        if (outerName == L"actor") {
            if (functionName == L"getactorbounds") g_fnActorGetBounds = object;
            else if (functionName == L"k2_getactorlocation") g_fnActorGetLocation = object;
            else if (functionName == L"getcomponentbyclass") g_fnActorGetComponentByClass = object;
            else if (functionName == L"getparentactor") g_fnActorGetParentActor = object;
            else if (functionName == L"getattachparentactor") g_fnActorGetAttachParentActor = object;
        }
        else if (outerName == L"dbdplayer" && functionName == L"getplayercamera") {
            g_fnDBDGetPlayerCamera = object;
        }
        else if (outerName == L"interactor" && functionName == L"getinteractable") {
            g_fnInteractorGetInteractable = object;
        }
        else if (outerName == L"cameracomponent" && functionName == L"getcameraview") {
            g_fnCameraGetCameraView = object;
        }
        else if (functionName == L"blueprintupdatecamera" &&
            outerName.find(L"playercameramanager") != std::wstring::npos) {
            g_fnCameraManagerBlueprintUpdateCamera = object;
        }
        else if (functionName == L"blueprintmodifycamera" &&
            outerName.find(L"cameramodifier") != std::wstring::npos) {
            g_fnCameraModifierBlueprintModifyCamera = object;
        }
        else if (outerName == L"camerashake" &&
            functionName == L"blueprintupdatecamerashake") {
            g_fnCameraShakeBlueprintUpdateCameraShake = object;
        }
        else if (outerName == L"cameracomponent" && functionName == L"setfieldofview") {
            g_fnCameraComponentSetFieldOfView = object;
        }
        else if (outerName.find(L"playercameramanager") != std::wstring::npos &&
            functionName == L"getfovangle") {
            g_fnCameraManagerGetFovAngle = object;
        }
        else if (outerName.find(L"dbdoutlinecomponent") != std::wstring::npos) {
            if (functionName == L"settargetcolor") g_fnOutlineSetTargetColor = object;
            else if (functionName == L"setfadeintensity") g_fnOutlineSetFadeIntensity = object;
            else if (functionName == L"refreshoutlinecomponent") g_fnOutlineRefresh = object;
        }
        else if (outerName.find(L"gatefactory") != std::wstring::npos &&
            functionName == L"getgate") {
            g_fnGateFactoryGetGate = object;
        }
        else if (outerName == L"camperhealthcomponent" && functionName == L"isdead") {
            g_fnCamperHealthIsDead = object;
        }
        else if (outerName == L"camperplayer" && functionName == L"isdeadorinparadise") {
            g_fnCamperPlayerIsDeadOrInParadise = object;
        }
        else if (outerName == L"meathook" && functionName == L"getisbroken") {
            g_fnMeatHookGetIsBroken = object;
        }
        else if (outerName == L"meathook" && functionName == L"getissabotaged") {
            g_fnMeatHookGetIsSabotaged = object;
        }

        const bool coreFunctionsResolved =
            g_fnActorGetBounds && g_fnActorGetLocation && g_fnDBDGetPlayerCamera &&
            g_fnActorGetComponentByClass && g_fnActorGetParentActor &&
            g_fnActorGetAttachParentActor &&
            g_fnCameraGetCameraView &&
            g_fnCameraManagerBlueprintUpdateCamera && g_fnCameraModifierBlueprintModifyCamera &&
            g_fnCameraShakeBlueprintUpdateCameraShake &&
            g_fnCameraComponentSetFieldOfView && g_fnCameraManagerGetFovAngle &&
            g_fnOutlineSetTargetColor && g_fnOutlineSetFadeIntensity &&
            g_fnCamperHealthIsDead && g_fnCamperPlayerIsDeadOrInParadise &&
            g_fnMeatHookGetIsBroken && g_fnMeatHookGetIsSabotaged &&
            g_fnGateFactoryGetGate &&
            g_classOutlineUpdateStrategy && g_classDBDOutlineComponent;
        // Do not stop at the core-function boundary before the optional refresh
        // function is encountered later in the object array.
        if (coreFunctionsResolved && (g_fnOutlineRefresh || index + 1 == numElements))
            break;
    }

    g_functionsResolved = g_fnActorGetBounds && g_fnActorGetLocation && g_fnDBDGetPlayerCamera &&
        g_fnActorGetComponentByClass && g_fnActorGetParentActor &&
        g_fnActorGetAttachParentActor &&
        g_fnCameraGetCameraView &&
        g_fnCameraManagerBlueprintUpdateCamera && g_fnCameraModifierBlueprintModifyCamera &&
        g_fnCameraShakeBlueprintUpdateCameraShake &&
        g_fnCameraComponentSetFieldOfView && g_fnCameraManagerGetFovAngle &&
        g_fnOutlineSetTargetColor &&
        g_fnOutlineSetFadeIntensity &&
        g_fnCamperHealthIsDead && g_fnCamperPlayerIsDeadOrInParadise &&
        g_fnMeatHookGetIsBroken && g_fnMeatHookGetIsSabotaged &&
        g_fnGateFactoryGetGate &&
        g_classOutlineUpdateStrategy && g_classDBDOutlineComponent;
}

inline bool InvokeProcessEvent(uintptr_t object, uintptr_t function, void* params) {
    if (!Memory::valid(object) || !Memory::valid(function)) return false;
    const uintptr_t vtable = Memory::read<uintptr_t>(object);
    if (!Memory::valid(vtable)) return false;
    const uintptr_t processEvent = Memory::read<uintptr_t>(vtable + 0x40 * sizeof(uintptr_t));
    if (!Memory::valid(processEvent)) return false;

    const uint32_t oldFlags = Memory::read<uint32_t>(function + 0x88);
    if ((oldFlags & 0x00000400u) == 0)
        Memory::write<uint32_t>(function + 0x88, oldFlags | 0x00000400u);

    bool called = true;
#if defined(_MSC_VER)
    __try {
        using ProcessEventFn = void(__fastcall*)(void*, void*, void*);
        reinterpret_cast<ProcessEventFn>(processEvent)(reinterpret_cast<void*>(object),
            reinterpret_cast<void*>(function), params);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {
        called = false;
    }
#else
    using ProcessEventFn = void(__fastcall*)(void*, void*, void*);
    reinterpret_cast<ProcessEventFn>(processEvent)(reinterpret_cast<void*>(object),
        reinterpret_cast<void*>(function), params);
#endif

    if ((oldFlags & 0x00000400u) == 0)
        Memory::write<uint32_t>(function + 0x88, oldFlags);
    return called;
}

inline uintptr_t QueryActorRelationship(uintptr_t actor, uintptr_t function) {
    if (!Memory::valid(actor) || !Memory::valid(function)) return 0;
    struct Params { uintptr_t returnValue = 0; } params{};
    if (!InvokeProcessEvent(actor, function, &params)) return 0;
    return Memory::valid(params.returnValue) ? params.returnValue : 0;
}

inline uintptr_t QueryInteractorInteractable(uintptr_t interactor) {
    if (!Memory::valid(interactor) || !Memory::valid(g_fnInteractorGetInteractable)) return 0;
    struct Params { uintptr_t returnValue = 0; } params{};
    if (!InvokeProcessEvent(interactor, g_fnInteractorGetInteractable, &params)) return 0;
    return Memory::valid(params.returnValue) ? params.returnValue : 0;
}

struct BoolReturnParams {
    bool returnValue = false;
};
static_assert(sizeof(BoolReturnParams) == 0x1,
    "DBD bool-return UFunction parameter layout mismatch");

inline bool QueryBoolFunction(uintptr_t object, uintptr_t function, bool& value) {
    value = false;
    if (!Memory::valid(object) || !Memory::valid(function)) return false;
    BoolReturnParams params{};
    if (!InvokeProcessEvent(object, function, &params)) return false;
    value = params.returnValue;
    return true;
}

inline bool IsSurvivorEliminated(uintptr_t actor) {
    if (!Memory::valid(actor)) return false;

    bool dead = false;
    const uintptr_t healthComponent = Memory::read<uintptr_t>(
        actor + Offsets::CamperPlayer_HealthComponent);
    if (Memory::valid(healthComponent) &&
        QueryBoolFunction(healthComponent, g_fnCamperHealthIsDead, dead) && dead)
        return true;

    bool deadOrGone = false;
    return QueryBoolFunction(actor, g_fnCamperPlayerIsDeadOrInParadise, deadOrGone) &&
        deadOrGone;
}

inline bool IsMeatHookActor(uintptr_t actor) {
    if (!Memory::valid(actor)) return false;
    uintptr_t classPtr = Memory::read<uintptr_t>(actor + Offsets::Object_ClassPrivate);
    for (int depth = 0; depth < 24 && Memory::valid(classPtr); ++depth) {
        if (ReadUObjectName(classPtr) == L"meathook") return true;
        classPtr = Memory::read<uintptr_t>(classPtr + Offsets::Class_SuperStruct);
    }
    return false;
}

inline bool IsMeatHookBroken(uintptr_t actor) {
    if (!IsMeatHookActor(actor)) return false;

    // The SDK exposes the replicated sabotage state directly. Read it first;
    // the Blueprint getters remain a fallback for builds where the field is not set.
    if (Memory::read<uint8_t>(actor + Offsets::MeatHook_IsSabotaged) != 0)
        return true;

    bool broken = false;
    if (QueryBoolFunction(actor, g_fnMeatHookGetIsBroken, broken) && broken)
        return true;

    bool sabotaged = false;
    return QueryBoolFunction(actor, g_fnMeatHookGetIsSabotaged, sabotaged) && sabotaged;
}

inline std::mutex g_ufunctionResolveMutex;
inline std::unordered_map<std::wstring, uintptr_t> g_ufunctionCache;

inline uintptr_t FindUFunctionByName(const std::wstring& lowerName,
    const std::wstring& optionalOuterName = L"") {
    if (lowerName.empty() || !globals.base_address) return 0;

    {
        std::lock_guard<std::mutex> lock(g_ufunctionResolveMutex);
        const auto it = g_ufunctionCache.find(lowerName);
        if (it != g_ufunctionCache.end() && Memory::valid(it->second))
            return it->second;
    }

    const uintptr_t objectArray = globals.base_address + Offsets::GObjects;
    const uintptr_t chunks = Memory::read<uintptr_t>(objectArray + 0x00);
    const int32_t numElements = Memory::read<int32_t>(objectArray + 0x14);
    const int32_t numChunks = Memory::read<int32_t>(objectArray + 0x1C);
    if (!Memory::valid(chunks) || numElements <= 0 || numElements > 0x200000 ||
        numChunks <= 0 || numChunks > 64) return 0;

    constexpr int32_t elementsPerChunk = 0x10000;
    constexpr uintptr_t objectItemSize = 0x18;

    for (int32_t index = 0; index < numElements; ++index) {
        const int32_t chunkIndex = index / elementsPerChunk;
        const int32_t withinChunk = index % elementsPerChunk;
        if (chunkIndex >= numChunks) break;

        const uintptr_t chunk = Memory::read<uintptr_t>(
            chunks + static_cast<uintptr_t>(chunkIndex) * 8);
        if (!Memory::valid(chunk)) continue;
        const uintptr_t item = chunk + static_cast<uintptr_t>(withinChunk) * objectItemSize;
        const uintptr_t object = Memory::read<uintptr_t>(item);
        if (!Memory::valid(object)) continue;

        const uintptr_t classPtr = Memory::read<uintptr_t>(object + Offsets::Object_ClassPrivate);
        if (!Memory::valid(classPtr)) continue;

        if (ReadUObjectName(classPtr) != L"function") continue;

        const std::wstring fnName = ReadUObjectName(object);
        if (fnName != lowerName) continue;

        if (!optionalOuterName.empty()) {
            const uintptr_t outer = Memory::read<uintptr_t>(object + 0x20);
            if (ReadUObjectName(outer) != optionalOuterName) continue;
        }

        {
            std::lock_guard<std::mutex> lock(g_ufunctionResolveMutex);
            g_ufunctionCache[lowerName] = object;
        }
        return object;
    }
    return 0;
}

// ============================================================================
// SERVER SPEED HACK
// ============================================================================
inline std::atomic<ULONGLONG> g_lastServerMoveTick{ 0 };
inline std::atomic<uintptr_t> g_serverMoveFn{ 0 };
inline std::atomic<ULONGLONG> g_lastServerMoveRealTick{ 0 };
inline std::atomic<bool> g_speedHackActive{ false };

struct Character_ServerMoveParams {
    float Timestamp;
    SDK::FVector InAccel;
    SDK::FVector ClientLoc;
    uint8_t CompressedMoveFlags;
    uint8_t ClientRoll;
    uint8_t pad0[2];
    uint32_t View;
    uint8_t pad1[4];
    uintptr_t ClientMovementBase;
    uint32_t ClientBaseBoneName;
    uint8_t pad2[4];
    uint8_t ClientMovementMode;
    uint8_t pad3[7];
};
static_assert(sizeof(Character_ServerMoveParams) == 0x40,
    "Character_ServerMove params layout mismatch");

inline uint32_t PackControlRotation(const SDK::FRotator& rot) {
    const int32_t pitch = static_cast<int32_t>(std::lround(rot.Pitch * 65536.0f / 360.0f)) & 0xFFFF;
    const int32_t yaw = static_cast<int32_t>(std::lround(rot.Yaw * 65536.0f / 360.0f)) & 0xFFFF;
    return (static_cast<uint32_t>(pitch) << 16) | static_cast<uint32_t>(yaw);
}

inline void UpdateCustomTimeDilationSpeedHack(uintptr_t localPawn) {
    if (!Memory::valid(localPawn)) return;

    const float mult = std::clamp(config::GetSpeedPresetMultiplier(), 1.0f, 1.1f);
    Memory::write<float>(localPawn + Offsets::CustomTimeDilation, mult);
}

inline void UpdateServerMoveSpeedHack(uintptr_t localPawn) {
    if (!Memory::valid(localPawn)) return;

    const ULONGLONG now = GetTickCount64();
    if (now - g_lastServerMoveTick.load(std::memory_order_relaxed) < 16) return;
    g_lastServerMoveTick.store(now, std::memory_order_relaxed);

    const ULONGLONG prevTick = g_lastServerMoveRealTick.load(std::memory_order_relaxed);
    const float dt = prevTick ? static_cast<float>(now - prevTick) * 0.001f : 0.016f;
    g_lastServerMoveRealTick.store(now, std::memory_order_relaxed);
    if (!std::isfinite(dt) || dt <= 0.001f || dt > 0.1f) return;

    uintptr_t fn = g_serverMoveFn.load(std::memory_order_acquire);
    if (!Memory::valid(fn)) {
        fn = FindUFunctionByName(L"servermove", L"character");
        if (Memory::valid(fn))
            g_serverMoveFn.store(fn, std::memory_order_release);
    }
    if (!Memory::valid(fn)) return;

    const uintptr_t movement = Memory::read<uintptr_t>(
        localPawn + Offsets::Character_CharacterMovement);
    if (!Memory::valid(movement)) return;

    const uintptr_t capsule = Memory::read<uintptr_t>(
        localPawn + Offsets::Character_CapsuleComponent);
    const uintptr_t posComponent = Memory::valid(capsule) ? capsule : localPawn;

    const SDK::FVector currentLoc = Memory::read<SDK::FVector>(
        posComponent + Offsets::ComponentToWorld_Translation);
    if (!currentLoc.IsSane()) return;

    const SDK::FVector velocity = Memory::read<SDK::FVector>(
        movement + Offsets::Movement_Velocity);
    const SDK::FVector acceleration = Memory::read<SDK::FVector>(
        movement + Offsets::Movement_Acceleration);

    const uint8_t movementMode = Memory::read<uint8_t>(
        movement + Offsets::Movement_MovementMode);
    const uint8_t customMovementMode = Memory::read<uint8_t>(
        movement + Offsets::Movement_CustomMovementMode);

    SDK::FRotator controlRotation{};
    const uintptr_t playerState = Memory::read<uintptr_t>(
        localPawn + Offsets::Pawn_PlayerState);
    const uintptr_t pc = Memory::valid(playerState)
        ? Memory::read<uintptr_t>(playerState + Offsets::Actor_Owner)
        : 0;
    if (Memory::valid(pc))
        controlRotation = Memory::read<SDK::FRotator>(
            pc + Offsets::Controller_ControlRotation);

    const float mult = std::clamp(config::GetSpeedPresetMultiplier(), 1.0f, 1.1f);
    const SDK::FVector targetLoc(
        currentLoc.X + velocity.X * mult * dt,
        currentLoc.Y + velocity.Y * mult * dt,
        currentLoc.Z + velocity.Z * mult * dt);

    uint8_t compressedFlags = 0;
    if (movementMode == 2) compressedFlags |= 0x01;
    else if (movementMode == 1) compressedFlags |= 0x02;
    else if (movementMode == 3) compressedFlags |= 0x04;
    else if (movementMode == 4) compressedFlags |= 0x08;

    Character_ServerMoveParams params{};
    params.Timestamp = static_cast<float>(now) * 0.001f;
    params.InAccel = acceleration;
    params.ClientLoc = targetLoc;
    params.CompressedMoveFlags = compressedFlags;
    params.ClientRoll = 0;
    params.View = PackControlRotation(controlRotation);
    params.ClientMovementBase = 0;
    params.ClientBaseBoneName = 0;
    params.ClientMovementMode = movementMode;
    if (customMovementMode != 0)
        params.ClientMovementMode = static_cast<uint8_t>(
            (movementMode & 0x0F) | ((customMovementMode & 0x0F) << 4));

    InvokeProcessEvent(localPawn, fn, &params);

    uint8_t flags = Memory::read<uint8_t>(movement + Offsets::Movement_CheatFlyingFlags);
    flags |= 0x01;
    Memory::write<uint8_t>(movement + Offsets::Movement_CheatFlyingFlags, flags);
}

inline void UpdateSpeedHack(uintptr_t localPawn) {
    if (!config::g_speedHackEnabled) {
        if (g_speedHackActive.load(std::memory_order_acquire) &&
            Memory::valid(localPawn)) {
            Memory::write<float>(localPawn + Offsets::CustomTimeDilation, 1.0f);
        }
        g_speedHackActive.store(false, std::memory_order_release);
        return;
    }

    if (!Memory::valid(localPawn)) return;
    g_speedHackActive.store(true, std::memory_order_release);

    if (config::g_speedHackUseCustomTimeDilation) {
        UpdateCustomTimeDilationSpeedHack(localPawn);
    }
    else {
        UpdateServerMoveSpeedHack(localPawn);
    }
}

struct JumpRuntimeState {
    uintptr_t pawn = 0;
    uintptr_t movement = 0;
    uintptr_t cameraManager = 0;
    int32_t pawnIndex = -1;
    int32_t movementIndex = -1;
    int32_t cameraManagerIndex = -1;
    float originalJumpZVelocity = 0.0f;
    int32_t originalJumpMaxCount = 0;
    bool haveJumpZVelocity = false;
    bool haveJumpMaxCount = false;
    bool interactionInProgress = false;
};
inline JumpRuntimeState g_jumpRuntime{};
inline std::atomic<uintptr_t> g_jumpFunction{ 0 };
inline std::atomic<uintptr_t> g_stopJumpingFunction{ 0 };

// The worker only publishes intent. Jump/StopJumping and temporary movement
// parameter writes are executed from the local PlayerCameraManager callback.
struct CharacterJumpRequest {
    uintptr_t pawn = 0;
    uintptr_t movement = 0;
    uintptr_t cameraManager = 0;
    int32_t pawnIndex = -1;
    int32_t movementIndex = -1;
    int32_t cameraManagerIndex = -1;
    uintptr_t jumpFunction = 0;
    uintptr_t stopFunction = 0;
    float originalJumpZVelocity = 0.0f;
    int32_t originalJumpMaxCount = 0;
    bool haveJumpZVelocity = false;
    bool haveJumpMaxCount = false;
    bool enabled = false;
    bool allowJump = false;
    bool interactionInProgress = false;
    bool keyDown = false;
};
inline std::mutex g_characterJumpRequestMutex;
inline CharacterJumpRequest g_characterJumpRequest{};

struct CharacterJumpGameThreadState {
    uintptr_t pawn = 0;
    uintptr_t cameraManager = 0;
    int32_t pawnIndex = -1;
    int32_t cameraManagerIndex = -1;
    bool keyWasDown = false;
};
inline CharacterJumpGameThreadState g_characterJumpGameThreadState{};

inline void PublishCharacterJumpRequest(const CharacterJumpRequest& request) {
    std::lock_guard<std::mutex> lock(g_characterJumpRequestMutex);
    g_characterJumpRequest = request;
}

inline void RestoreJumpState() {
    const JumpRuntimeState previous = g_jumpRuntime;

    // Raw restoration is safe here; never call Unreal ProcessEvent from this worker.
    if (Memory::valid(previous.movement) && previous.haveJumpZVelocity)
        Memory::write<float>(previous.movement + Offsets::Movement_JumpZVelocity,
            previous.originalJumpZVelocity);
    if (Memory::valid(previous.pawn) && previous.haveJumpMaxCount)
        Memory::write<int32_t>(previous.pawn + Offsets::Character_JumpMaxCount,
            previous.originalJumpMaxCount);

    if (previous.pawn && previous.cameraManager) {
        CharacterJumpRequest request{};
        request.pawn = previous.pawn;
        request.movement = previous.movement;
        request.cameraManager = previous.cameraManager;
        request.pawnIndex = previous.pawnIndex;
        request.movementIndex = previous.movementIndex;
        request.cameraManagerIndex = previous.cameraManagerIndex;
        request.stopFunction = g_stopJumpingFunction.load(std::memory_order_acquire);
        request.interactionInProgress = previous.interactionInProgress;
        request.keyDown = (GetAsyncKeyState(VK_SPACE) & 0x8000) != 0;
        request.enabled = false;
        PublishCharacterJumpRequest(request);
    }

    g_jumpRuntime = {};
}

inline bool IsCharacterInteractionInProgress(uintptr_t pawn) {
    if (!Memory::valid(pawn)) return false;
    const uintptr_t handler = Memory::read<uintptr_t>(
        pawn + Offsets::Player_InteractionHandler);
    return Memory::valid(handler) &&
        Memory::read<uint8_t>(handler + Offsets::Handler_InteractionInProgress) != 0;
}

inline bool IsCharacterSkillCheckActive(uintptr_t pawn) {
    if (!Memory::valid(pawn)) return false;
    const uintptr_t playerState = Memory::read<uintptr_t>(
        pawn + Offsets::Pawn_PlayerState);
    if (!Memory::valid(playerState)) return false;
    return Memory::read<uint8_t>(
        playerState + Offsets::PlayerState_SkillCheckData +
        Offsets::SkillData_IsActive) != 0;
}

inline void TickCharacterJump(uintptr_t pawn, uintptr_t controller) {
    if (!config::g_jumpEnabled || !Memory::valid(pawn) ||
        !Memory::valid(controller) || !IsGameWindowForeground()) {
        RestoreJumpState();
        return;
    }

    const uintptr_t movement = Memory::read<uintptr_t>(
        pawn + Offsets::Character_CharacterMovement);
    const uintptr_t cameraManager = Memory::read<uintptr_t>(
        controller + Offsets::PlayerCameraManager);
    if (!Memory::valid(movement) || !Memory::valid(cameraManager)) {
        RestoreJumpState();
        return;
    }

    if (g_jumpRuntime.pawn &&
        (g_jumpRuntime.pawn != pawn || g_jumpRuntime.movement != movement ||
            g_jumpRuntime.cameraManager != cameraManager))
        RestoreJumpState();

    if (!g_jumpRuntime.pawn) {
        g_jumpRuntime.pawn = pawn;
        g_jumpRuntime.movement = movement;
        g_jumpRuntime.cameraManager = cameraManager;
        g_jumpRuntime.pawnIndex = Memory::read<int32_t>(pawn + Offsets::UObject_Index);
        g_jumpRuntime.movementIndex = Memory::read<int32_t>(movement + Offsets::UObject_Index);
        g_jumpRuntime.cameraManagerIndex = Memory::read<int32_t>(
            cameraManager + Offsets::UObject_Index);

        const float jumpZ = Memory::read<float>(
            movement + Offsets::Movement_JumpZVelocity);
        const int32_t jumpCount = Memory::read<int32_t>(
            pawn + Offsets::Character_JumpMaxCount);
        if (std::isfinite(jumpZ) && jumpZ >= 0.0f && jumpZ <= 2000.0f) {
            g_jumpRuntime.originalJumpZVelocity = jumpZ;
            g_jumpRuntime.haveJumpZVelocity = true;
        }
        if (jumpCount >= 0 && jumpCount <= 8) {
            g_jumpRuntime.originalJumpMaxCount = jumpCount;
            g_jumpRuntime.haveJumpMaxCount = true;
        }
    }

    static ULONGLONG lastFunctionResolve = 0;
    uintptr_t jumpFn = g_jumpFunction.load(std::memory_order_acquire);
    uintptr_t stopFn = g_stopJumpingFunction.load(std::memory_order_acquire);
    const ULONGLONG resolveNow = GetTickCount64();
    if ((!Memory::valid(jumpFn) || !Memory::valid(stopFn)) &&
        resolveNow - lastFunctionResolve >= 5000) {
        lastFunctionResolve = resolveNow;
        if (!Memory::valid(jumpFn)) {
            jumpFn = FindUFunctionByName(L"jump", L"character");
            if (Memory::valid(jumpFn))
                g_jumpFunction.store(jumpFn, std::memory_order_release);
        }
        if (!Memory::valid(stopFn)) {
            stopFn = FindUFunctionByName(L"stopjumping", L"character");
            if (Memory::valid(stopFn))
                g_stopJumpingFunction.store(stopFn, std::memory_order_release);
        }
    }

    const bool interaction = IsCharacterInteractionInProgress(pawn);
    const bool skillCheck = IsCharacterSkillCheckActive(pawn);
    const uint8_t movementMode = Memory::read<uint8_t>(
        movement + Offsets::Movement_MovementMode);
    const bool walking = movementMode == 1; // EMovementMode::MOVE_Walking
    const bool keyDown = (GetAsyncKeyState(VK_SPACE) & 0x8000) != 0;

    g_jumpRuntime.interactionInProgress = interaction;

    CharacterJumpRequest request{};
    request.pawn = pawn;
    request.movement = movement;
    request.cameraManager = cameraManager;
    request.pawnIndex = g_jumpRuntime.pawnIndex;
    request.movementIndex = g_jumpRuntime.movementIndex;
    request.cameraManagerIndex = g_jumpRuntime.cameraManagerIndex;
    request.jumpFunction = jumpFn;
    request.stopFunction = stopFn;
    request.originalJumpZVelocity = g_jumpRuntime.originalJumpZVelocity;
    request.originalJumpMaxCount = g_jumpRuntime.originalJumpMaxCount;
    request.haveJumpZVelocity = g_jumpRuntime.haveJumpZVelocity;
    request.haveJumpMaxCount = g_jumpRuntime.haveJumpMaxCount;
    request.enabled = true;
    request.interactionInProgress = interaction;
    request.allowJump = Memory::valid(jumpFn) && walking && !interaction && !skillCheck;
    request.keyDown = keyDown;
    PublishCharacterJumpRequest(request);
}

inline void ApplyCharacterJumpOnGameThread(uintptr_t cameraManager) {
    CharacterJumpRequest request{};
    {
        std::lock_guard<std::mutex> lock(g_characterJumpRequestMutex);
        request = g_characterJumpRequest;
    }

    if (!Memory::valid(cameraManager) || request.cameraManager != cameraManager)
        return;

    const bool cameraMatches = request.cameraManagerIndex >= 0 &&
        Memory::read<int32_t>(cameraManager + Offsets::UObject_Index) ==
            request.cameraManagerIndex;
    const bool pawnMatches = Memory::valid(request.pawn) && request.pawnIndex >= 0 &&
        Memory::read<int32_t>(request.pawn + Offsets::UObject_Index) == request.pawnIndex;
    const bool movementMatches = Memory::valid(request.movement) &&
        request.movementIndex >= 0 &&
        Memory::read<int32_t>(request.movement + Offsets::UObject_Index) ==
            request.movementIndex;

    if (!cameraMatches || !pawnMatches || !movementMatches) {
        if (g_characterJumpGameThreadState.cameraManager == cameraManager)
            g_characterJumpGameThreadState = {};
        return;
    }

    const bool sameRuntime =
        g_characterJumpGameThreadState.pawn == request.pawn &&
        g_characterJumpGameThreadState.pawnIndex == request.pawnIndex &&
        g_characterJumpGameThreadState.cameraManager == cameraManager;
    if (!sameRuntime) {
        g_characterJumpGameThreadState = {};
        g_characterJumpGameThreadState.pawn = request.pawn;
        g_characterJumpGameThreadState.pawnIndex = request.pawnIndex;
        g_characterJumpGameThreadState.cameraManager = cameraManager;
        g_characterJumpGameThreadState.cameraManagerIndex = request.cameraManagerIndex;
    }

    const bool interaction = IsCharacterInteractionInProgress(request.pawn);
    const bool skillCheck = IsCharacterSkillCheckActive(request.pawn);
    const uint8_t movementMode = Memory::read<uint8_t>(
        request.movement + Offsets::Movement_MovementMode);
    const bool canCallJump = request.enabled && request.allowJump &&
        !interaction && !skillCheck && movementMode == 1 &&
        Memory::valid(request.jumpFunction);

    if (!request.enabled) {
        // Do not issue StopJumping while the game is completing a vault/interaction.
        if (g_characterJumpGameThreadState.keyWasDown && !interaction &&
            Memory::valid(request.stopFunction))
            InvokeProcessEvent(request.pawn, request.stopFunction, nullptr);
        g_characterJumpGameThreadState = {};
        return;
    }

    if (!canCallJump) {
        // Track the physical key state even while vaulting so a held Space key
        // cannot become a delayed jump immediately after the interaction ends.
        if (!interaction && !skillCheck && !request.keyDown &&
            g_characterJumpGameThreadState.keyWasDown &&
            Memory::valid(request.stopFunction))
            InvokeProcessEvent(request.pawn, request.stopFunction, nullptr);
        g_characterJumpGameThreadState.keyWasDown = request.keyDown;
        return;
    }

    const float currentJumpZ = Memory::read<float>(
        request.movement + Offsets::Movement_JumpZVelocity);
    if (std::isfinite(currentJumpZ) && currentJumpZ < 100.0f)
        Memory::write<float>(request.movement + Offsets::Movement_JumpZVelocity, 420.0f);

    const int32_t currentJumpCount = Memory::read<int32_t>(
        request.pawn + Offsets::Character_JumpMaxCount);
    if (currentJumpCount < 1 || currentJumpCount > 8)
        Memory::write<int32_t>(request.pawn + Offsets::Character_JumpMaxCount, 1);

    if (request.keyDown && !g_characterJumpGameThreadState.keyWasDown)
        InvokeProcessEvent(request.pawn, request.jumpFunction, nullptr);
    else if (!request.keyDown && g_characterJumpGameThreadState.keyWasDown &&
        Memory::valid(request.stopFunction))
        InvokeProcessEvent(request.pawn, request.stopFunction, nullptr);

    g_characterJumpGameThreadState.keyWasDown = request.keyDown;
}

// ============================================================================
// MOONWALK (hold bind; survivor only)
// Keep pawn facing opposite the camera while the bind is held. The controller
// rotation remains untouched, so camera look stays independent.
// ============================================================================
struct K2SetActorRotationParams {
    SDK::FRotator NewRotation{};
    bool bTeleportPhysics = false;
    bool ReturnValue = false;
    uint8_t padding[2]{};
};

inline std::atomic<uintptr_t> g_moonwalkSetActorRotationFunction{ 0 };

struct MoonwalkRuntime {
    uintptr_t lastPawn = 0;
    uintptr_t lastController = 0;
    uintptr_t lastCameraManager = 0;
    int32_t lastPawnIndex = -1;
    int32_t lastControllerIndex = -1;
    bool active = false;
};
inline MoonwalkRuntime g_moonwalkRuntime{};

struct MoonwalkRequest {
    uintptr_t pawn = 0;
    uintptr_t controller = 0;
    uintptr_t cameraManager = 0;
    int32_t pawnIndex = -1;
    int32_t controllerIndex = -1;
    bool enabled = false;
};
inline std::mutex g_moonwalkRequestMutex;
inline MoonwalkRequest g_moonwalkRequest{};

inline bool IsMoonwalkSurvivor(uintptr_t pawn) {
    if (!Memory::valid(pawn)) return false;
    const uintptr_t playerState = Memory::read<uintptr_t>(pawn + Offsets::Pawn_PlayerState);
    if (!Memory::valid(playerState)) return false;
    return Memory::read<uint8_t>(playerState + Offsets::GameRole) == 2;
}

inline bool SetMoonwalkPawnFacing(uintptr_t pawn, uintptr_t controller, bool reversed) {
    if (!Memory::valid(pawn) || !Memory::valid(controller)) return false;
    uintptr_t fn = g_moonwalkSetActorRotationFunction.load(std::memory_order_acquire);
    if (!Memory::valid(fn)) {
        fn = FindUFunctionByName(L"k2_setactorrotation", L"actor");
        if (!Memory::valid(fn)) return false;
        g_moonwalkSetActorRotationFunction.store(fn, std::memory_order_release);
    }
    const SDK::FRotator viewRotation = Memory::read<SDK::FRotator>(
        controller + Offsets::Controller_ControlRotation);
    if (!std::isfinite(viewRotation.Yaw)) return false;
    SDK::FRotator target{};
    target.Yaw = viewRotation.Yaw + (reversed ? 180.0f : 0.0f);
    if (target.Yaw > 180.0f) target.Yaw -= 360.0f;
    if (target.Yaw < -180.0f) target.Yaw += 360.0f;
    K2SetActorRotationParams params{};
    params.NewRotation = target;
    params.bTeleportPhysics = false;
    return InvokeProcessEvent(pawn, fn, &params) && params.ReturnValue;
}

// Worker-thread entry points only publish a request. They never call ProcessEvent.
inline void RestoreMoonwalk(uintptr_t /*pawn*/) {
    std::lock_guard<std::mutex> lock(g_moonwalkRequestMutex);
    g_moonwalkRequest.enabled = false;
}

inline void TickMoonwalk(uintptr_t pawn, uintptr_t controller) {
    if (!Memory::valid(pawn) || !Memory::valid(controller)) {
        RestoreMoonwalk(0);
        return;
    }

    const uintptr_t cameraManager = Memory::read<uintptr_t>(
        controller + Offsets::PlayerCameraManager);
    const bool wantActive = Memory::valid(cameraManager) &&
        config::g_moonwalkEnabled.load(std::memory_order_acquire) &&
        globals.cheat_enabled && globals.in_match && IsMoonwalkSurvivor(pawn) &&
        !config::g_captureMoonwalkBind.load(std::memory_order_acquire) &&
        (GetAsyncKeyState(config::GetMoonwalkBindKey()) & 0x8000) != 0;

    if (wantActive) {
        uintptr_t serverMove = g_serverMoveFn.load(std::memory_order_acquire);
        if (!Memory::valid(serverMove)) {
            serverMove = FindUFunctionByName(L"servermove", L"character");
            if (Memory::valid(serverMove))
                g_serverMoveFn.store(serverMove, std::memory_order_release);
        }
    }

    std::lock_guard<std::mutex> lock(g_moonwalkRequestMutex);
    g_moonwalkRequest.pawn = pawn;
    g_moonwalkRequest.controller = controller;
    g_moonwalkRequest.cameraManager = cameraManager;
    g_moonwalkRequest.pawnIndex = Memory::read<int32_t>(pawn + Offsets::UObject_Index);
    g_moonwalkRequest.controllerIndex = Memory::read<int32_t>(controller + Offsets::UObject_Index);
    g_moonwalkRequest.enabled = wantActive;
}

// Called only from hkCameraProcessEvent after the local PlayerCameraManager update.
inline void ApplyMoonwalkOnGameThread(uintptr_t cameraManager) {
    MoonwalkRequest request{};
    {
        std::lock_guard<std::mutex> lock(g_moonwalkRequestMutex);
        request = g_moonwalkRequest;
    }
    if (!Memory::valid(cameraManager) || request.cameraManager != cameraManager)
        return;

    const bool requestObjectsMatch = Memory::valid(request.pawn) &&
        Memory::valid(request.controller) && request.pawnIndex >= 0 &&
        request.controllerIndex >= 0 &&
        Memory::read<int32_t>(request.pawn + Offsets::UObject_Index) == request.pawnIndex &&
        Memory::read<int32_t>(request.controller + Offsets::UObject_Index) == request.controllerIndex;
    const bool sameRuntimeObject = g_moonwalkRuntime.active && requestObjectsMatch &&
        g_moonwalkRuntime.lastPawn == request.pawn &&
        g_moonwalkRuntime.lastController == request.controller &&
        g_moonwalkRuntime.lastCameraManager == cameraManager &&
        g_moonwalkRuntime.lastPawnIndex == request.pawnIndex &&
        g_moonwalkRuntime.lastControllerIndex == request.controllerIndex;

    // Never call a stale Pawn after travel/respawn. A new pawn invalidates the old
    // runtime record; the UObject call is made only for the currently published pawn.
    if (g_moonwalkRuntime.active && !sameRuntimeObject)
        g_moonwalkRuntime = {};

    if (!request.enabled) {
        if (sameRuntimeObject && requestObjectsMatch)
            SetMoonwalkPawnFacing(request.pawn, request.controller, false);
        g_moonwalkRuntime = {};
        return;
    }

    if (!requestObjectsMatch || !IsMoonwalkSurvivor(request.pawn)) {
        g_moonwalkRuntime = {};
        return;
    }

    if (SetMoonwalkPawnFacing(request.pawn, request.controller, true)) {
        g_moonwalkRuntime.lastPawn = request.pawn;
        g_moonwalkRuntime.lastController = request.controller;
        g_moonwalkRuntime.lastCameraManager = cameraManager;
        g_moonwalkRuntime.lastPawnIndex = request.pawnIndex;
        g_moonwalkRuntime.lastControllerIndex = request.controllerIndex;
        g_moonwalkRuntime.active = true;
    }
}

// Change only the View value sent in the normal Character.ServerMove RPC.
// Local ControlRotation/camera are left untouched. This is the network-facing
// path missing from a client-only K2_SetActorRotation call.
inline bool ApplyMoonwalkToOutgoingServerMove(uintptr_t pawn,
    uintptr_t function, void* params) {
    const uintptr_t serverMove = g_serverMoveFn.load(std::memory_order_acquire);
    if (!params || !Memory::valid(pawn) || !Memory::valid(serverMove) ||
        function != serverMove)
        return false;

    MoonwalkRequest request{};
    {
        std::lock_guard<std::mutex> lock(g_moonwalkRequestMutex);
        request = g_moonwalkRequest;
    }
    if (!request.enabled || request.pawn != pawn ||
        !Memory::valid(request.controller) || request.pawnIndex < 0 ||
        request.controllerIndex < 0 ||
        Memory::read<int32_t>(pawn + Offsets::UObject_Index) != request.pawnIndex ||
        Memory::read<int32_t>(request.controller + Offsets::UObject_Index) !=
            request.controllerIndex)
        return false;

    SDK::FRotator remoteView = Memory::read<SDK::FRotator>(
        request.controller + Offsets::Controller_ControlRotation);
    if (!std::isfinite(remoteView.Yaw) || !std::isfinite(remoteView.Pitch))
        return false;

    remoteView.Yaw += 180.0f;
    if (remoteView.Yaw > 180.0f) remoteView.Yaw -= 360.0f;
    if (remoteView.Yaw < -180.0f) remoteView.Yaw += 360.0f;

    auto* moveParams = reinterpret_cast<Character_ServerMoveParams*>(params);
    moveParams->View = PackControlRotation(remoteView);
    return true;
}

inline std::wstring ReadGameString(uintptr_t address) {
    if (!Memory::valid(address)) return {};
    const RawFString value = Memory::read<RawFString>(address);
    if (!Memory::valid(reinterpret_cast<uintptr_t>(value.Data)) ||
        value.NumElements <= 0 || value.NumElements > 4096 ||
        value.MaxElements < value.NumElements)
        return {};

    std::wstring result;
    result.reserve(static_cast<size_t>(value.NumElements));
    for (int32_t i = 0; i < value.NumElements; ++i) {
        const wchar_t ch = Memory::read<wchar_t>(reinterpret_cast<uintptr_t>(value.Data) +
            static_cast<uintptr_t>(i) * sizeof(wchar_t));
        if (ch == L'\0') break;
        result.push_back(ch);
    }
    return result;
}

inline std::wstring ToLowerWide(std::wstring value) {
    std::transform(value.begin(), value.end(), value.begin(),
        [](wchar_t ch) { return static_cast<wchar_t>(std::towlower(ch)); });
    return value;
}

inline bool IsExitGateControlText(const std::wstring& source) {
    const std::wstring value = ToLowerWide(source);
    std::wstring compact;
    compact.reserve(value.size());
    for (wchar_t ch : value) {
        if (std::iswalnum(ch)) compact.push_back(ch);
    }

    const bool gateContext = compact.find(L"exitgate") != std::wstring::npos ||
        compact.find(L"gateexit") != std::wstring::npos ||
        compact.find(L"escapegate") != std::wstring::npos ||
        compact.find(L"exitdoor") != std::wstring::npos ||
        compact.find(L"escapedoor") != std::wstring::npos ||
        compact.find(L"gateswitch") != std::wstring::npos ||
        compact.find(L"switchgate") != std::wstring::npos ||
        compact.find(L"gatelever") != std::wstring::npos ||
        compact.find(L"gatepanel") != std::wstring::npos ||
        compact.find(L"gatecontrol") != std::wstring::npos ||
        compact.find(L"gatebutton") != std::wstring::npos;
    if (!gateContext) return false;

    const bool explicitControl = compact.find(L"switch") != std::wstring::npos ||
        compact.find(L"lever") != std::wstring::npos ||
        compact.find(L"panel") != std::wstring::npos ||
        compact.find(L"control") != std::wstring::npos ||
        compact.find(L"button") != std::wstring::npos;
    if (explicitControl) return true;

    const bool explicitGateAction = compact.find(L"activateexitgate") != std::wstring::npos ||
        compact.find(L"powerexitgate") != std::wstring::npos ||
        compact.find(L"openexitgate") != std::wstring::npos ||
        compact.find(L"raiseexitgate") != std::wstring::npos ||
        compact.find(L"startopengate") != std::wstring::npos;
    const bool doorOnly = compact.find(L"escapedoor") != std::wstring::npos ||
        compact.find(L"exitdoormesh") != std::wstring::npos;
    return explicitGateAction && !doorOnly;
}

inline bool IsEscapeDoorActor(uintptr_t actor) {
    if (!Memory::valid(actor)) return false;
    uintptr_t classPtr = Memory::read<uintptr_t>(actor + Offsets::Object_ClassPrivate);
    for (int depth = 0; depth < 24 && Memory::valid(classPtr); ++depth) {
        const std::wstring name = ReadUObjectName(classPtr);
        // Accept Blueprint-generated EscapeDoor class names.
        if (name == L"escapedoor" || name.find(L"escapedoor") != std::wstring::npos)
            return true;
        classPtr = Memory::read<uintptr_t>(classPtr + Offsets::Class_SuperStruct);
    }
    return false;
}

inline bool IsGateRelatedActor(uintptr_t actor) {
    if (!Memory::valid(actor)) return false;
    uintptr_t classPtr = Memory::read<uintptr_t>(actor + Offsets::Object_ClassPrivate);
    for (int depth = 0; depth < 24 && Memory::valid(classPtr); ++depth) {
        const std::wstring name = ReadUObjectName(classPtr);
        const size_t gatePos = name.find(L"gate");
        const bool standaloneGateToken = gatePos != std::wstring::npos &&
            (gatePos == 0 || !std::iswalnum(name[gatePos - 1])) &&
            (gatePos + 4 >= name.size() || !std::iswalnum(name[gatePos + 4]));
        if (standaloneGateToken || name == L"andgate" || name == L"timergate" ||
            name.find(L"gatefactory") != std::wstring::npos ||
            name.find(L"exitgate") != std::wstring::npos ||
            name.find(L"escapegate") != std::wstring::npos ||
            name.find(L"escapedoor") != std::wstring::npos ||
            name.find(L"exitdoor") != std::wstring::npos ||
            name.find(L"exitswitch") != std::wstring::npos ||
            name.find(L"gatelever") != std::wstring::npos)
            return true;
        classPtr = Memory::read<uintptr_t>(classPtr + Offsets::Class_SuperStruct);
    }
    return false;
}

inline uintptr_t FindExitGateControlInteractor(uintptr_t actor, SDK::FVector* outWorldLocation = nullptr) {
    if (!Memory::valid(actor)) return 0;

    uintptr_t interactorsData = 0;
    int interactorsCount = 0;
    if (!ReadTArray(actor + Offsets::Interactable_Interactors,
        interactorsData, interactorsCount, 16))
        return 0;

    const uintptr_t root = Memory::read<uintptr_t>(actor + Offsets::RootComponent);
    const SDK::FVector ownerLocation = Memory::valid(root)
        ? Memory::read<SDK::FVector>(root + Offsets::ComponentToWorld_Translation)
        : SDK::FVector{};

    uintptr_t bestInteractor = 0;
    SDK::FVector bestLocation{};
    int bestScore = -1;
    float bestDistance = (std::numeric_limits<float>::max)();

    // Some EscapeDoor builds use generic interactor names. Allow a proximity
// fallback only for a confirmed EscapeDoor.
    const bool allowEscapeDoorFallback = IsEscapeDoorActor(actor) || IsGateRelatedActor(actor);
    uintptr_t fallbackInteractor = 0;
    SDK::FVector fallbackLocation{};
    float fallbackDistance = (std::numeric_limits<float>::max)();

    for (int i = 0; i < interactorsCount; ++i) {
        const uintptr_t interactor = Memory::read<uintptr_t>(
            interactorsData + static_cast<uintptr_t>(i) * sizeof(uintptr_t));
        if (!Memory::valid(interactor)) continue;

        const SDK::FVector interactorLocation = Memory::read<SDK::FVector>(
            interactor + Offsets::ComponentToWorld_Translation);
        if (outWorldLocation && !interactorLocation.IsSane()) continue;

        std::wstring interactionContext =
            ReadGameString(interactor + Offsets::Interactor_Name);

        uintptr_t definitionsData = 0;
        int definitionsCount = 0;
        if (ReadTArray(interactor + Offsets::Interactor_Definitions,
            definitionsData, definitionsCount, 16)) {
            for (int j = 0; j < definitionsCount; ++j) {
                const uintptr_t definition = Memory::read<uintptr_t>(
                    definitionsData + static_cast<uintptr_t>(j) * sizeof(uintptr_t));
                if (!Memory::valid(definition)) continue;
                interactionContext += L" ";
                interactionContext += ReadGameString(
                    definition + Offsets::InteractionDefinition_ID);
            }
        }

        std::wstring compactContext;
        compactContext.reserve(interactionContext.size());
        for (wchar_t ch : interactionContext) {
            if (std::iswalnum(ch))
                compactContext.push_back(static_cast<wchar_t>(std::towlower(ch)));
        }
        const bool explicitControl = compactContext.find(L"switch") != std::wstring::npos ||
            compactContext.find(L"lever") != std::wstring::npos ||
            compactContext.find(L"panel") != std::wstring::npos ||
            compactContext.find(L"button") != std::wstring::npos ||
            compactContext.find(L"control") != std::wstring::npos;
        // Accept generic control names only when the owning actor is an EscapeDoor.
        const bool doorOwnedControl = allowEscapeDoorFallback && explicitControl;

        float distance = (std::numeric_limits<float>::max)();
        if (ownerLocation.IsSane() && interactorLocation.IsSane()) {
            distance = ownerLocation.Distance(interactorLocation);
            if (!std::isfinite(distance))
                distance = (std::numeric_limits<float>::max)();
        }

        if (!IsExitGateControlText(interactionContext) && !doorOwnedControl) {
            // Fallback to the nearest valid interactor only when it belongs to
            // an EscapeDoor. This covers builds with generic/localized names.
            if (allowEscapeDoorFallback && interactorLocation.IsSane() &&
                (!fallbackInteractor || distance < fallbackDistance)) {
                fallbackDistance = distance;
                fallbackInteractor = interactor;
                fallbackLocation = interactorLocation;
            }
            continue;
        }

        int score = explicitControl ? 10 : 5;
        if (compactContext.find(L"activate") != std::wstring::npos ||
            compactContext.find(L"power") != std::wstring::npos ||
            compactContext.find(L"startopen") != std::wstring::npos)
            score += 2;
        if (compactContext.find(L"exitgate") != std::wstring::npos ||
            compactContext.find(L"escapegate") != std::wstring::npos)
            score += 2;

        const bool better = score > bestScore ||
            (score == bestScore && distance < bestDistance) ||
            (score == bestScore && distance == bestDistance &&
                (!bestInteractor || interactor < bestInteractor));
        if (!better) continue;

        bestScore = score;
        bestDistance = distance;
        bestInteractor = interactor;
        bestLocation = interactorLocation;
    }

    // Prefer a semantically identified control. Use the EscapeDoor-only
    // fallback only when no named control was found at all.
    if (!bestInteractor && fallbackInteractor) {
        bestInteractor = fallbackInteractor;
        bestLocation = fallbackLocation;
    }

    if (bestInteractor && outWorldLocation && bestLocation.IsSane())
        *outWorldLocation = bestLocation;
    return bestInteractor;
}

inline bool HasExitGateControlInteraction(uintptr_t actor) {
    return Memory::valid(FindExitGateControlInteractor(actor, nullptr));
}

inline std::string WideToUtf8(const std::wstring& value) {
    if (value.empty()) return {};
    const int needed = WideCharToMultiByte(CP_UTF8, 0, value.data(),
        static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0 || needed > 16384) return {};
    std::string result(static_cast<size_t>(needed), '\0');
    if (WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()),
        result.data(), needed, nullptr, nullptr) != needed)
        return {};
    return result;
}

inline const char* EntityTypeDisplayName(EntityType type) {
    if (config::IsRussian()) {
        switch (type) {
        case EntityType::Pallet: return "Поддон";
        case EntityType::Generator: return "Генератор";
        case EntityType::Window: return "Окно";
        case EntityType::Killer: return "Маньяк";
        case EntityType::Survivor: return "Выживший";
        case EntityType::Trap: return "Ловушка";
        case EntityType::Hatch: return "Люк";
        case EntityType::Hook: return "Крюк";
        case EntityType::Totem: return "Тотем";
        case EntityType::Gate: return "Ворота выхода";
        case EntityType::Chest: return "Сундук";
        case EntityType::Locker: return "Шкаф";
        default: return "Объект";
        }
    }
    switch (type) {
    case EntityType::Pallet: return "Pallet";
    case EntityType::Generator: return "Generator";
    case EntityType::Window: return "Window";
    case EntityType::Killer: return "Killer";
    case EntityType::Survivor: return "Survivor";
    case EntityType::Trap: return "Trap";
    case EntityType::Hatch: return "Hatch";
    case EntityType::Hook: return "Hook";
    case EntityType::Totem: return "Totem";
    case EntityType::Gate: return "Exit Gates";
    case EntityType::Chest: return "Chest";
    case EntityType::Locker: return "Locker";
    default: return "Object";
    }
}

inline std::string ReadEntityDisplayName(uintptr_t actor, EntityType type) {
    if (type == EntityType::Killer || type == EntityType::Survivor) {
        const uintptr_t playerState = Memory::read<uintptr_t>(actor + Offsets::Pawn_PlayerState);
        if (Memory::valid(playerState)) {
            const uintptr_t nameOffsets[] = {
                Offsets::PlayerState_PlayerName,
                0x03D0
            };
            for (const uintptr_t nameOffset : nameOffsets) {
                const std::wstring playerName = ReadGameString(playerState + nameOffset);
                const std::string utf8Name = WideToUtf8(playerName);
                if (!utf8Name.empty()) return utf8Name;
            }
        }
    }
    return EntityTypeDisplayName(type);
}

struct ActorGetComponentByClassParams {
    uintptr_t componentClass = 0;
    uintptr_t returnValue = 0;
};
static_assert(sizeof(ActorGetComponentByClassParams) == 0x10,
    "Actor_GetComponentByClass params layout mismatch");

inline uintptr_t QueryActorComponentByClass(uintptr_t actor, uintptr_t componentClass) {
    if (!g_fnActorGetComponentByClass || !Memory::valid(actor) || !Memory::valid(componentClass))
        return 0;
    ActorGetComponentByClassParams params{};
    params.componentClass = componentClass;
    if (!InvokeProcessEvent(actor, g_fnActorGetComponentByClass, &params)) return 0;
    return Memory::valid(params.returnValue) ? params.returnValue : 0;
}

inline bool IsDBDOutlineComponent(uintptr_t component) {
    if (!Memory::valid(component)) return false;
    uintptr_t classPtr = Memory::read<uintptr_t>(component + Offsets::Object_ClassPrivate);
    for (int depth = 0; depth < 8 && Memory::valid(classPtr); ++depth) {
        if (Memory::valid(g_classDBDOutlineComponent) && classPtr == g_classDBDOutlineComponent)
            return true;
        // Name fallback keeps the gate outline usable if the UClass pointer was
        // not encountered yet by the lazy global-object resolver.
        const std::wstring className = ReadUObjectName(classPtr);
        if (className.find(L"dbdoutlinecomponent") != std::wstring::npos) return true;
        classPtr = Memory::read<uintptr_t>(classPtr + Offsets::Class_SuperStruct);
    }
    return false;
}

inline bool IsOutlineUpdateStrategyComponent(uintptr_t component) {
    if (!Memory::valid(component)) return false;
    uintptr_t classPtr = Memory::read<uintptr_t>(component + Offsets::Object_ClassPrivate);
    for (int depth = 0; depth < 16 && Memory::valid(classPtr); ++depth) {
        if (Memory::valid(g_classOutlineUpdateStrategy) && classPtr == g_classOutlineUpdateStrategy)
            return true;
        const std::wstring className = ReadUObjectName(classPtr);
        if (className == L"outlineupdatestrategy" ||
            className.find(L"outlineupdatestrategy") != std::wstring::npos)
            return true;
        classPtr = Memory::read<uintptr_t>(classPtr + Offsets::Class_SuperStruct);
    }
    return false;
}

inline uintptr_t QueryActorOutlineStrategy(uintptr_t actor, uintptr_t requiredOutline = 0) {
    if (!Memory::valid(actor)) return 0;

    auto matches = [&](uintptr_t strategy) -> bool {
        if (!IsOutlineUpdateStrategyComponent(strategy)) return false;
        const uintptr_t outline = Memory::read<uintptr_t>(
            strategy + Offsets::OutlineStrategy_OutlineComponent);
        if (!IsDBDOutlineComponent(outline)) return false;
        return !requiredOutline || outline == requiredOutline;
        };

    if (Memory::valid(g_classOutlineUpdateStrategy) && g_fnActorGetComponentByClass) {
        const uintptr_t engineStrategy =
            QueryActorComponentByClass(actor, g_classOutlineUpdateStrategy);
        if (matches(engineStrategy))
            return engineStrategy;
    }

    const uintptr_t componentArrays[] = {
        actor + Offsets::Actor_BlueprintCreatedComponents,
        actor + Offsets::Actor_InstanceComponents
    };
    for (const uintptr_t arrayAddress : componentArrays) {
        uintptr_t data = 0;
        int count = 0;
        if (!ReadTArray(arrayAddress, data, count, 128)) continue;

        for (int i = 0; i < count; ++i) {
            const uintptr_t component = Memory::read<uintptr_t>(
                data + static_cast<uintptr_t>(i) * sizeof(uintptr_t));
            if (matches(component))
                return component;
        }
    }

    return 0;
}

inline uintptr_t QueryActorOutlineComponent(uintptr_t actor) {
    if (!Memory::valid(actor)) return 0;

    const uintptr_t strategy = QueryActorOutlineStrategy(actor);
    if (Memory::valid(strategy)) {
        const uintptr_t outline = Memory::read<uintptr_t>(
            strategy + Offsets::OutlineStrategy_OutlineComponent);
        if (IsDBDOutlineComponent(outline)) return outline;
    }

    if (Memory::valid(g_classDBDOutlineComponent) && g_fnActorGetComponentByClass) {
        const uintptr_t directOutline = QueryActorComponentByClass(actor, g_classDBDOutlineComponent);
        if (IsDBDOutlineComponent(directOutline))
            return directOutline;
    }

    const uintptr_t componentArrays[] = {
        actor + Offsets::Actor_BlueprintCreatedComponents,
        actor + Offsets::Actor_InstanceComponents
    };
    for (const uintptr_t arrayAddress : componentArrays) {
        uintptr_t data = 0;
        int count = 0;
        if (!ReadTArray(arrayAddress, data, count, 128)) continue;

        for (int i = 0; i < count; ++i) {
            const uintptr_t component = Memory::read<uintptr_t>(
                data + static_cast<uintptr_t>(i) * sizeof(uintptr_t));
            if (IsDBDOutlineComponent(component))
                return component;
        }
    }

    return 0;
}

inline EntityType ClassifyOutlineStrategyInstance(uintptr_t strategy) {
    if (!IsOutlineUpdateStrategyComponent(strategy)) return EntityType::Count;

    uintptr_t classPtr = Memory::read<uintptr_t>(strategy + Offsets::Object_ClassPrivate);
    for (int depth = 0; depth < 16 && Memory::valid(classPtr); ++depth) {
        const std::wstring name = ReadUObjectName(classPtr);
        if (name.find(L"generatoroutlineupdatestrategy") != std::wstring::npos) return EntityType::Generator;
        if (name.find(L"escapeoutlineupdatestrategy") != std::wstring::npos) return EntityType::Gate;
        if (name.find(L"meathookoutlineupdatestrategy") != std::wstring::npos) return EntityType::Hook;
        if (name.find(L"totemoutlineupdatestrategy") != std::wstring::npos) return EntityType::Totem;
        if (name.find(L"hatchoutlineupdatestrategy") != std::wstring::npos) return EntityType::Hatch;
        if (name.find(L"lockeroutlineupdatestrategy") != std::wstring::npos) return EntityType::Locker;
        if (name.find(L"searchableoutlineupdatestrategy") != std::wstring::npos) return EntityType::Chest;
        if (name.find(L"palletoutlineupdatestrategy") != std::wstring::npos) return EntityType::Pallet;
        if (name.find(L"beartrapoutlineupdatestrategy") != std::wstring::npos ||
            name.find(L"rbtoutlineupdatestrategy") != std::wstring::npos)
            return EntityType::Trap;
        if (name.find(L"slasheroutlineupdatestrategy") != std::wstring::npos) return EntityType::Killer;
        if (name.find(L"survivoroutlineupdatestrategy") != std::wstring::npos) return EntityType::Survivor;
        if (name.find(L"vaultableoutlineupdatestrategy") != std::wstring::npos) return EntityType::Window;
        classPtr = Memory::read<uintptr_t>(classPtr + Offsets::Class_SuperStruct);
    }
    return EntityType::Count;
}

inline uintptr_t QueryActorOutlineStrategyForType(uintptr_t actor, EntityType requiredType) {
    if (!Memory::valid(actor)) return 0;

    auto matches = [&](uintptr_t strategy, bool allowGenericGateFallback) {
        if (!IsOutlineUpdateStrategyComponent(strategy)) return false;
        const uintptr_t outline = Memory::read<uintptr_t>(
            strategy + Offsets::OutlineStrategy_OutlineComponent);
        if (!IsDBDOutlineComponent(outline)) return false;

        const EntityType strategyType = ClassifyOutlineStrategyInstance(strategy);
        if (strategyType == requiredType) return true;
        // Some builds expose the gate strategy through the base class name.
        // Allow only an unclassified strategy as a fallback; never let a known
        // Generator/Hook/Window strategy masquerade as an Exit Gate.
        return allowGenericGateFallback && requiredType == EntityType::Gate &&
            strategyType == EntityType::Count;
    };

    const uintptr_t componentArrays[] = {
        actor + Offsets::Actor_BlueprintCreatedComponents,
        actor + Offsets::Actor_InstanceComponents
    };
    // Pass 0: exact strategy class. Pass 1: generic/unclassified gate fallback.
    for (int pass = 0; pass < 2; ++pass) {
        const bool allowGenericGateFallback = pass == 1;
        if (allowGenericGateFallback && requiredType != EntityType::Gate)
            break;
        for (const uintptr_t arrayAddress : componentArrays) {
            uintptr_t data = 0;
            int count = 0;
            if (!ReadTArray(arrayAddress, data, count, 128)) continue;
            for (int i = 0; i < count; ++i) {
                const uintptr_t strategy = Memory::read<uintptr_t>(
                    data + static_cast<uintptr_t>(i) * sizeof(uintptr_t));
                if (matches(strategy, allowGenericGateFallback)) return strategy;
            }
        }
        if (Memory::valid(g_classOutlineUpdateStrategy) && g_fnActorGetComponentByClass) {
            const uintptr_t engineStrategy = QueryActorComponentByClass(actor, g_classOutlineUpdateStrategy);
            if (matches(engineStrategy, allowGenericGateFallback)) return engineStrategy;
        }
    }
    return 0;
}

inline uintptr_t QueryActorOutlineComponentForType(uintptr_t actor, EntityType type) {
    const uintptr_t strategy = QueryActorOutlineStrategyForType(actor, type);
    if (!Memory::valid(strategy)) return 0;
    const uintptr_t outline = Memory::read<uintptr_t>(
        strategy + Offsets::OutlineStrategy_OutlineComponent);
    return IsDBDOutlineComponent(outline) ? outline : 0;
}

// Verify the live ownership link, not just that a cached component pointer
// still looks like a DBDOutlineComponent. Exit-gate strategies can replace their
// linked component while the old UObject remains readable for several seconds.
inline bool IsExitGateOutlineLinkedToOwner(uintptr_t owner, uintptr_t outlineComponent) {
    if (!Memory::valid(owner) || !IsDBDOutlineComponent(outlineComponent))
        return false;

    // Accept a strategy when it links to the exact component, even if its class is generic.
    const uintptr_t linked = QueryActorOutlineStrategy(owner, outlineComponent);
    const EntityType linkedType = ClassifyOutlineStrategyInstance(linked);
    if (IsOutlineUpdateStrategyComponent(linked) &&
        (linkedType == EntityType::Gate || linkedType == EntityType::Count) &&
        Memory::read<uintptr_t>(linked + Offsets::OutlineStrategy_OutlineComponent) == outlineComponent)
        return true;

    const uintptr_t strategy = QueryActorOutlineStrategyForType(owner, EntityType::Gate);
    if (!Memory::valid(strategy))
        return false;
    return Memory::read<uintptr_t>(
        strategy + Offsets::OutlineStrategy_OutlineComponent) == outlineComponent;
}

inline uintptr_t QueryActorOutlineComponentForTypeUnique(
    uintptr_t actor, EntityType type,
    const std::unordered_set<uintptr_t>& reservedComponents) {
    if (!Memory::valid(actor)) return 0;

    const uintptr_t componentArrays[] = {
        actor + Offsets::Actor_BlueprintCreatedComponents,
        actor + Offsets::Actor_InstanceComponents
    };

    for (int pass = 0; pass < 2; ++pass) {
        const bool allowGenericGateFallback = pass == 1;
        if (allowGenericGateFallback && type != EntityType::Gate)
            break;
        for (const uintptr_t arrayAddress : componentArrays) {
            uintptr_t data = 0;
            int count = 0;
            if (!ReadTArray(arrayAddress, data, count, 128)) continue;
            for (int i = 0; i < count; ++i) {
                const uintptr_t strategy = Memory::read<uintptr_t>(
                    data + static_cast<uintptr_t>(i) * sizeof(uintptr_t));
                if (!IsOutlineUpdateStrategyComponent(strategy)) continue;
                const EntityType classified = ClassifyOutlineStrategyInstance(strategy);
                const bool typeMatch = classified == type ||
                    (allowGenericGateFallback && classified == EntityType::Count);
                if (!typeMatch) continue;
                const uintptr_t outline = Memory::read<uintptr_t>(
                    strategy + Offsets::OutlineStrategy_OutlineComponent);
                if (IsDBDOutlineComponent(outline) &&
                    reservedComponents.find(outline) == reservedComponents.end())
                    return outline;
            }
        }
    }

    for (const uintptr_t arrayAddress : componentArrays) {
        uintptr_t data = 0;
        int count = 0;
        if (!ReadTArray(arrayAddress, data, count, 128)) continue;
        for (int i = 0; i < count; ++i) {
            const uintptr_t component = Memory::read<uintptr_t>(
                data + static_cast<uintptr_t>(i) * sizeof(uintptr_t));
            if (!IsDBDOutlineComponent(component) ||
                reservedComponents.find(component) != reservedComponents.end())
                continue;
            const uintptr_t outer = Memory::read<uintptr_t>(component + 0x20);
            if (outer == actor) return component;
        }
    }

    const uintptr_t engineStrategy = (Memory::valid(g_classOutlineUpdateStrategy) && g_fnActorGetComponentByClass)
        ? QueryActorComponentByClass(actor, g_classOutlineUpdateStrategy) : 0;
    if (ClassifyOutlineStrategyInstance(engineStrategy) == type) {
        const uintptr_t outline = Memory::read<uintptr_t>(
            engineStrategy + Offsets::OutlineStrategy_OutlineComponent);
        if (IsDBDOutlineComponent(outline) &&
            reservedComponents.find(outline) == reservedComponents.end())
            return outline;
    }
    return 0;
}

inline uintptr_t QueryLockerExteriorOutlineComponent(uintptr_t actor) {
    if (!Memory::valid(actor)) return 0;
    const uintptr_t strategy = QueryActorOutlineStrategyForType(actor, EntityType::Locker);
    const uintptr_t strategyOutline = Memory::valid(strategy)
        ? Memory::read<uintptr_t>(strategy + Offsets::OutlineStrategy_OutlineComponent) : 0;

    uintptr_t best = 0;
    auto consider = [&](uintptr_t candidate) {
        if (!IsDBDOutlineComponent(candidate) || candidate == strategyOutline) return;
        const uintptr_t renderStrategy = Memory::read<uintptr_t>(
            candidate + Offsets::Outline_RenderingStrategy);
        const uintptr_t batchCommands = Memory::read<uintptr_t>(
            candidate + Offsets::Outline_BatchMeshCommands);
        if (Memory::valid(renderStrategy) && Memory::valid(batchCommands) && !Memory::valid(best)) {
            best = candidate;
        }
        };

    const uintptr_t direct = QueryActorComponentByClass(actor, g_classDBDOutlineComponent);
    consider(direct);
    const uintptr_t arrays[] = {
        actor + Offsets::Actor_BlueprintCreatedComponents,
        actor + Offsets::Actor_InstanceComponents
    };
    for (const uintptr_t arrayAddress : arrays) {
        uintptr_t data = 0;
        int count = 0;
        if (!ReadTArray(arrayAddress, data, count, 128)) continue;
        for (int i = 0; i < count; ++i) {
            const uintptr_t candidate = Memory::read<uintptr_t>(
                data + static_cast<uintptr_t>(i) * sizeof(uintptr_t));
            consider(candidate);
        }
    }
    return Memory::valid(best) ? best :
        (IsDBDOutlineComponent(strategyOutline) ? strategyOutline : 0);
}

inline bool IsConcreteTrapActor(uintptr_t actor, bool allowOwnedTrapStrategy) {
    if (!Memory::valid(actor)) return false;

    uintptr_t classPtr = Memory::read<uintptr_t>(actor + Offsets::Object_ClassPrivate);
    for (int depth = 0; depth < 24 && Memory::valid(classPtr); ++depth) {
        const std::wstring name = ToLowerWide(ReadUObjectName(classPtr));
        if (!name.empty()) {
            static constexpr const wchar_t* helperTokens[] = {
                L"proxy", L"helper", L"preview", L"component", L"mesh",
                L"trigger", L"collision", L"volume", L"spawn",
                L"placement", L"outline"
            };
            for (const wchar_t* token : helperTokens)
                if (name.find(token) != std::wstring::npos) return false;
            if (name.find(L"beartrap") != std::wstring::npos ||
                name.find(L"reversebeartrap") != std::wstring::npos ||
                name.find(L"reversedbeartrap") != std::wstring::npos ||
                name.find(L"phantomtrap") != std::wstring::npos)
                return true;
        }
        classPtr = Memory::read<uintptr_t>(classPtr + Offsets::Class_SuperStruct);
    }

    if (!allowOwnedTrapStrategy) return false;
    const uintptr_t strategy = QueryActorOutlineStrategyForType(actor, EntityType::Trap);
    if (!Memory::valid(strategy)) return false;
    const std::wstring strategyName = ToLowerWide(ReadUObjectName(
        Memory::read<uintptr_t>(strategy + Offsets::Object_ClassPrivate)));
    return strategyName == L"beartrapoutlineupdatestrategy" ||
        strategyName == L"rbtoutlineupdatestrategy";
}

struct FLinearColorData {
    float R = 1.0f;
    float G = 1.0f;
    float B = 1.0f;
    float A = 1.0f;
};
static_assert(sizeof(FLinearColorData) == 0x10, "FLinearColor size mismatch");

struct OutlineStrategySavedColor {
    uintptr_t offset = 0;
    FLinearColorData original{};
};
struct OutlineStrategySnapshot {
    uintptr_t ownerActor = 0;
    uintptr_t strategy = 0;
    uintptr_t strategyClass = 0;
    int32_t strategyIndex = -1;
    std::vector<OutlineStrategySavedColor> colors;
};
inline std::mutex g_outlineStrategySnapshotMutex;
inline std::unordered_map<uintptr_t, OutlineStrategySnapshot> g_outlineStrategySnapshots;
inline std::atomic<unsigned long long> g_outlineStrategyWriteCount{ 0 };
inline std::atomic<unsigned long long> g_outlineStrategyWriteFailCount{ 0 };

inline bool GetOutlineStrategyColorOffsets(uintptr_t strategy, std::vector<uintptr_t>& offsets) {
    offsets.clear();
    if (!Memory::valid(strategy)) return false;

    uintptr_t classPtr = Memory::read<uintptr_t>(strategy + Offsets::Object_ClassPrivate);
    for (int depth = 0; depth < 16 && Memory::valid(classPtr); ++depth) {
        const std::wstring name = ReadUObjectName(classPtr);
        if (name == L"generatoroutlineupdatestrategy") {
            offsets = { Offsets::OutlineGenerator_DefaultColorForSurvivor,
                Offsets::OutlineGenerator_DefaultColorForSlasher,
                Offsets::OutlineGenerator_UnrepairedAuraColor,
                Offsets::OutlineGenerator_FullyRepairedAuraColor };
            return true;
        }
        if (name == L"meathookoutlineupdatestrategy") {
            offsets = { Offsets::OutlineMeatHook_HookedColorSlasher,
                Offsets::OutlineMeatHook_CarryingColorSlasher,
                Offsets::OutlineMeatHook_DefaultColorSlasher,
                Offsets::OutlineMeatHook_VisibleColorCamper };
            return true;
        }
        if (name == L"beartrapoutlineupdatestrategy") {
            offsets = { Offsets::OutlineBearTrap_UnrevealedColor,
                Offsets::OutlineBearTrap_RevealedColorSurvivor };
            return true;
        }
        if (name == L"escapeoutlineupdatestrategy") {
            offsets = { Offsets::OutlineEscape_DoorOpenColorSurvivor,
                Offsets::OutlineEscape_DoorOpenColorKiller };
            return true;
        }
        if (name == L"totemoutlineupdatestrategy") {
            offsets = { Offsets::OutlineTotem_RevealedColorSurvivor };
            return true;
        }
        if (name == L"magicfountainoutlineupdatestrategy") {
            offsets = { Offsets::OutlineMagicFountain_Color };
            return true;
        }
        if (name == L"survivoroutlineupdatestrategy") {
            offsets = { Offsets::OutlineSurvivor_InDangerColor,
                Offsets::OutlineSurvivor_NoRecoveryDyingColor,
                Offsets::OutlineSurvivor_FullRecoveryDyingColor,
                Offsets::OutlineSurvivor_SaviourColor,
                Offsets::OutlineSurvivor_ColorForKiller };
            return true;
        }
        if (name == L"slasheroutlineupdatestrategy") {
            offsets = { Offsets::OutlineSlasher_NonRevealedColor,
                Offsets::OutlineSlasher_RevealedColor };
            return true;
        }
        if (name == L"vaultableoutlineupdatestrategy") {
        }
        if (name == L"defaultoutlineupdatestrategy") {
            offsets = { Offsets::OutlineDefault_RevealedColorToSurvivor,
                Offsets::OutlineDefault_RevealedColorToKiller };
            return true;
        }
        classPtr = Memory::read<uintptr_t>(classPtr + Offsets::Class_SuperStruct);
    }
    return false;
}