// Outline overrides, outline color handling, and actor/entity classification.
// Included by CheatCore.h after game function and component lookup helpers.

// Engine outline override state.
struct EngineOutlineOverride {
    uintptr_t actor = 0;
    // Cache the exact EscapeOutlineUpdateStrategy that owns the live component.
    // This lets the ProcessEvent hook follow component replacement without
    // resolving a UFunction from inside the interception path.
    uintptr_t strategy = 0;
    FLinearColorData color{};
    float fadeIntensity = 1.0f;
    EntityType type = EntityType::Count;
};
inline std::mutex g_engineOutlineOverrideMutex;
inline std::unordered_map<uintptr_t, EngineOutlineOverride> g_engineOutlineOverrides;
inline std::atomic<ULONGLONG> g_lastOutlineStrategyEnforceTick{ 0 };
inline std::atomic<unsigned long long> g_outlineOverrideEventHitCount{ 0 };
inline std::atomic<unsigned long long> g_outlineOverrideEventMissCount{ 0 };

inline bool ApplyOutlineStrategyColorWithStrategy(
    uintptr_t actor, uintptr_t strategy, uintptr_t outlineComponent,
    const FLinearColorData& color) {
    if (!Memory::valid(actor) || !Memory::valid(strategy) ||
        !IsDBDOutlineComponent(outlineComponent) ||
        !IsOutlineUpdateStrategyComponent(strategy))
        return false;

    const uintptr_t linkedComponent = Memory::read<uintptr_t>(
        strategy + Offsets::OutlineStrategy_OutlineComponent);
    if (linkedComponent != outlineComponent)
        return false;

    std::vector<uintptr_t> offsets;
    if (!GetOutlineStrategyColorOffsets(strategy, offsets) || offsets.empty())
        return false;

    const uintptr_t strategyClass = Memory::read<uintptr_t>(strategy + Offsets::Object_ClassPrivate);
    const int32_t strategyIndex = Memory::read<int32_t>(strategy + Offsets::UObject_Index);

    std::lock_guard<std::mutex> lock(g_outlineStrategySnapshotMutex);
    auto snapshotIt = g_outlineStrategySnapshots.find(outlineComponent);
    if (snapshotIt == g_outlineStrategySnapshots.end() ||
        snapshotIt->second.strategy != strategy ||
        snapshotIt->second.strategyClass != strategyClass ||
        snapshotIt->second.strategyIndex != strategyIndex) {
        if (snapshotIt != g_outlineStrategySnapshots.end()) {
            const OutlineStrategySnapshot& oldSnapshot = snapshotIt->second;
            const bool oldObjectStillMatches = Memory::valid(oldSnapshot.strategy) &&
                Memory::read<uintptr_t>(oldSnapshot.strategy + Offsets::Object_ClassPrivate) == oldSnapshot.strategyClass &&
                Memory::read<int32_t>(oldSnapshot.strategy + Offsets::UObject_Index) == oldSnapshot.strategyIndex;
            if (oldObjectStillMatches) {
                for (const auto& saved : oldSnapshot.colors)
                    Memory::write<FLinearColorData>(oldSnapshot.strategy + saved.offset, saved.original);
            }
            g_outlineStrategySnapshots.erase(snapshotIt);
        }

        OutlineStrategySnapshot snapshot{};
        snapshot.ownerActor = actor;
        snapshot.strategy = strategy;
        snapshot.strategyClass = strategyClass;
        snapshot.strategyIndex = strategyIndex;
        for (const uintptr_t offset : offsets) {
            const FLinearColorData original = Memory::read<FLinearColorData>(strategy + offset);
            if (!std::isfinite(original.R) || !std::isfinite(original.G) ||
                !std::isfinite(original.B) || !std::isfinite(original.A))
                continue;
            snapshot.colors.push_back({ offset, original });
        }
        if (snapshot.colors.empty()) return false;
        snapshotIt = g_outlineStrategySnapshots.emplace(outlineComponent, std::move(snapshot)).first;
    }

    snapshotIt->second.ownerActor = actor;
    bool wroteAny = false;
    for (const auto& saved : snapshotIt->second.colors)
        wroteAny = Memory::write<FLinearColorData>(strategy + saved.offset, color) || wroteAny;
    if (wroteAny)
        g_outlineStrategyWriteCount.fetch_add(1, std::memory_order_relaxed);
    else
        g_outlineStrategyWriteFailCount.fetch_add(1, std::memory_order_relaxed);
    return wroteAny;
}

inline bool ApplyOutlineStrategyColor(
    uintptr_t actor, uintptr_t outlineComponent, const FLinearColorData& color) {
    if (!Memory::valid(actor) || !IsDBDOutlineComponent(outlineComponent) ||
        !g_classOutlineUpdateStrategy)
        return false;

    const uintptr_t strategy = QueryActorOutlineStrategy(actor, outlineComponent);
    return ApplyOutlineStrategyColorWithStrategy(actor, strategy, outlineComponent, color);
}

inline bool IsOutlineStrategyColorCurrent(
    uintptr_t actor, uintptr_t outlineComponent, const FLinearColorData& color) {
    if (!Memory::valid(actor) || !IsDBDOutlineComponent(outlineComponent) ||
        !g_classOutlineUpdateStrategy)
        return false;

    const uintptr_t strategy = QueryActorOutlineStrategy(actor, outlineComponent);
    if (!Memory::valid(strategy)) return false;

    std::vector<uintptr_t> offsets;
    if (!GetOutlineStrategyColorOffsets(strategy, offsets) || offsets.empty())
        return false;

    constexpr float epsilon = 0.001f;
    for (const uintptr_t offset : offsets) {
        const FLinearColorData current = Memory::read<FLinearColorData>(strategy + offset);
        if (!std::isfinite(current.R) || !std::isfinite(current.G) ||
            !std::isfinite(current.B) || !std::isfinite(current.A) ||
            std::fabs(current.R - color.R) > epsilon ||
            std::fabs(current.G - color.G) > epsilon ||
            std::fabs(current.B - color.B) > epsilon ||
            std::fabs(current.A - color.A) > epsilon)
            return false;
    }
    return true;
}

inline bool IsComponentStillOverridden(uintptr_t outlineComponent) {
    if (!outlineComponent) return false;
    std::lock_guard<std::mutex> lock(g_engineOutlineOverrideMutex);
    return g_engineOutlineOverrides.find(outlineComponent) !=
        g_engineOutlineOverrides.end();
}

inline void RestoreOutlineStrategyColor(uintptr_t actor, uintptr_t outlineComponent, bool force = false) {
    (void)actor;
    if (!outlineComponent) return;

    if (!force && IsComponentStillOverridden(outlineComponent))
        return;

    std::lock_guard<std::mutex> lock(g_outlineStrategySnapshotMutex);
    const auto it = g_outlineStrategySnapshots.find(outlineComponent);
    if (it == g_outlineStrategySnapshots.end()) return;
    if (Memory::valid(it->second.strategy) &&
        Memory::read<uintptr_t>(it->second.strategy + Offsets::Object_ClassPrivate) == it->second.strategyClass &&
        Memory::read<int32_t>(it->second.strategy + Offsets::UObject_Index) == it->second.strategyIndex) {
        for (const auto& saved : it->second.colors)
            Memory::write<FLinearColorData>(it->second.strategy + saved.offset, saved.original);
    }
    g_outlineStrategySnapshots.erase(it);
}

inline void RestoreAllOutlineStrategyColors() {
    std::lock_guard<std::mutex> lock(g_outlineStrategySnapshotMutex);
    for (const auto& entry : g_outlineStrategySnapshots) {
        const auto& snapshot = entry.second;
        if (!Memory::valid(snapshot.strategy) ||
            Memory::read<uintptr_t>(snapshot.strategy + Offsets::Object_ClassPrivate) != snapshot.strategyClass ||
            Memory::read<int32_t>(snapshot.strategy + Offsets::UObject_Index) != snapshot.strategyIndex)
            continue;
        for (const auto& saved : snapshot.colors)
            Memory::write<FLinearColorData>(snapshot.strategy + saved.offset, saved.original);
    }
    g_outlineStrategySnapshots.clear();
}

enum class EngineOutlineCommandType : uint8_t { ApplyColor, SetFade };
struct EngineOutlineCommand {
    uintptr_t actor = 0;
    uintptr_t component = 0;
    EngineOutlineCommandType type = EngineOutlineCommandType::ApplyColor;
    FLinearColorData color{};
    float fadeIntensity = 1.0f;
    uint8_t retryCount = 0;
    bool refreshComponent = true;
};
inline std::mutex g_engineOutlineQueueMutex;
inline std::deque<EngineOutlineCommand> g_engineOutlineQueue;

inline uintptr_t ResolveOutlineComponentFromEventObject(uintptr_t object) {
    if (!Memory::valid(object)) return 0;
    if (IsDBDOutlineComponent(object)) return object;
    if (IsOutlineUpdateStrategyComponent(object)) {
        const uintptr_t component = Memory::read<uintptr_t>(
            object + Offsets::OutlineStrategy_OutlineComponent);
        if (IsDBDOutlineComponent(component)) return component;
    }
    return 0;
}

inline void MigrateOutlineStrategySnapshot(
    uintptr_t oldComponent, uintptr_t newComponent, uintptr_t currentStrategy) {
    if (!oldComponent || !newComponent || oldComponent == newComponent)
        return;

    std::lock_guard<std::mutex> lock(g_outlineStrategySnapshotMutex);
    const auto oldIt = g_outlineStrategySnapshots.find(oldComponent);
    if (oldIt == g_outlineStrategySnapshots.end())
        return;

    const bool oldObjectStillMatches = Memory::valid(oldIt->second.strategy) &&
        Memory::read<uintptr_t>(oldIt->second.strategy + Offsets::Object_ClassPrivate) ==
        oldIt->second.strategyClass &&
        Memory::read<int32_t>(oldIt->second.strategy + Offsets::UObject_Index) ==
        oldIt->second.strategyIndex;

    if (oldObjectStillMatches && oldIt->second.strategy == currentStrategy) {
        // Preserve the pre-override colors when the component pointer changes
        // but the underlying EscapeOutlineUpdateStrategy UObject is unchanged.
        OutlineStrategySnapshot migrated = oldIt->second;
        const auto newIt = g_outlineStrategySnapshots.find(newComponent);
        if (newIt != g_outlineStrategySnapshots.end())
            g_outlineStrategySnapshots.erase(newIt);
        g_outlineStrategySnapshots.emplace(newComponent, std::move(migrated));
    }
    else if (oldObjectStillMatches) {
        for (const auto& saved : oldIt->second.colors)
            Memory::write<FLinearColorData>(oldIt->second.strategy + saved.offset, saved.original);
    }
    g_outlineStrategySnapshots.erase(oldComponent);
}

// Resolve the exact strategy through the actor's owned component arrays.
// This helper deliberately avoids ProcessEvent so it is safe to use from the
// ProcessEvent interception path itself.
inline uintptr_t FindActorOutlineStrategyInArrays(
    uintptr_t actor, uintptr_t requiredComponent = 0,
    EntityType requiredType = EntityType::Count) {
    if (!Memory::valid(actor)) return 0;

    const uintptr_t componentArrays[] = {
        actor + Offsets::Actor_BlueprintCreatedComponents,
        actor + Offsets::Actor_InstanceComponents
    };

    // Prefer a concrete Gate strategy. Only fall back to an unclassified base
    // strategy when this build does not expose the Escape strategy class name.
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
                if (!IsOutlineUpdateStrategyComponent(strategy)) continue;

                const EntityType strategyType = ClassifyOutlineStrategyInstance(strategy);
                const bool typeMatch = requiredType == EntityType::Count ||
                    strategyType == requiredType ||
                    (allowGenericGateFallback && strategyType == EntityType::Count);
                if (!typeMatch) continue;

                const uintptr_t component = Memory::read<uintptr_t>(
                    strategy + Offsets::OutlineStrategy_OutlineComponent);
                if (!IsDBDOutlineComponent(component)) continue;
                if (requiredComponent && component != requiredComponent) continue;
                return strategy;
            }
        }
    }
    return 0;
}

inline bool IsOutlineStrategyLinkedTo(
    uintptr_t strategy, uintptr_t component) {
    return Memory::valid(strategy) &&
        IsOutlineUpdateStrategyComponent(strategy) &&
        IsDBDOutlineComponent(component) &&
        Memory::read<uintptr_t>(
            strategy + Offsets::OutlineStrategy_OutlineComponent) == component;
}

// An outline Blueprint event may be dispatched on a nested UObject rather than
// directly on its actor/component. Follow the UObject Outer chain, but accept
// the match only after the caller also verifies the actor's exact strategy ->
// DBDOutlineComponent link.
inline bool IsObjectOwnedByActor(uintptr_t object, uintptr_t actor) {
    if (!Memory::valid(object) || !Memory::valid(actor)) return false;
    uintptr_t current = object;
    for (int depth = 0; depth < 10 && Memory::valid(current); ++depth) {
        if (current == actor) return true;
        const uintptr_t outer = Memory::read<uintptr_t>(current + 0x20);
        if (!Memory::valid(outer) || outer == current) break;
        current = outer;
    }
    return false;
}

inline bool FindEngineOutlineOverrideForEventObject(
    uintptr_t object, uintptr_t& matchedComponent, EngineOutlineOverride& state) {
    matchedComponent = 0;
    if (!Memory::valid(object)) return false;

    std::vector<std::pair<uintptr_t, EngineOutlineOverride>> active;
    {
        std::lock_guard<std::mutex> lock(g_engineOutlineOverrideMutex);
        const auto direct = g_engineOutlineOverrides.find(object);
        if (direct != g_engineOutlineOverrides.end()) {
            matchedComponent = direct->first;
            state = direct->second;
            return true;
        }
        active.reserve(g_engineOutlineOverrides.size());
        for (const auto& entry : g_engineOutlineOverrides)
            active.push_back(entry);
    }

    const uintptr_t resolvedComponent = ResolveOutlineComponentFromEventObject(object);
    if (resolvedComponent) {
        for (const auto& entry : active) {
            if (entry.first == resolvedComponent) {
                matchedComponent = entry.first;
                state = entry.second;
                return true;
            }
        }
    }

    // First match the currently registered owner, strategy, rendering strategy,
    // or batch-command object. Owner matches are accepted only when that owner's
    // strategy points at this exact component, preventing cross-object matches.
    for (const auto& entry : active) {
        const uintptr_t component = entry.first;
        EngineOutlineOverride candidateState = entry.second;
        uintptr_t strategy = candidateState.strategy;

        bool ownerMatch = IsObjectOwnedByActor(object, candidateState.actor);
        bool strategyMatch = strategy == object;
        if (ownerMatch && !IsOutlineStrategyLinkedTo(strategy, component)) {
            strategy = FindActorOutlineStrategyInArrays(
                candidateState.actor, component, candidateState.type);
        }
        if (ownerMatch)
            ownerMatch = IsOutlineStrategyLinkedTo(strategy, component);
        if (strategyMatch)
            strategyMatch = IsOutlineStrategyLinkedTo(strategy, component);

        const uintptr_t renderStrategy = Memory::valid(component)
            ? Memory::read<uintptr_t>(component + Offsets::Outline_RenderingStrategy) : 0;
        const uintptr_t batchCommands = Memory::valid(component)
            ? Memory::read<uintptr_t>(component + Offsets::Outline_BatchMeshCommands) : 0;
        const bool renderMatch = object == renderStrategy || object == batchCommands;
        if (!ownerMatch && !strategyMatch && !renderMatch)
            continue;

        candidateState.strategy = strategy;
        matchedComponent = component;
        state = candidateState;
        return true;
    }

    // RefreshOutlineComponent can replace the component while the old override
    // is still registered. Follow the actor's currently owned strategy for every
    // entity type (not only Exit Gates), migrate the saved snapshot, and move the
    // override key to the live component before the nested color/fade event runs.
    for (const auto& entry : active) {
        const uintptr_t oldComponent = entry.first;
        EngineOutlineOverride rebound = entry.second;
        if (!Memory::valid(rebound.actor)) continue;

        uintptr_t strategy = rebound.strategy;
        const uintptr_t currentArrayStrategy = FindActorOutlineStrategyInArrays(
            rebound.actor, 0, rebound.type);
        if (IsOutlineUpdateStrategyComponent(currentArrayStrategy)) {
            const uintptr_t currentArrayComponent = Memory::read<uintptr_t>(
                currentArrayStrategy + Offsets::OutlineStrategy_OutlineComponent);
            if (IsDBDOutlineComponent(currentArrayComponent) &&
                currentArrayComponent != oldComponent)
                strategy = currentArrayStrategy;
        }
        if (!IsOutlineStrategyLinkedTo(strategy, oldComponent) &&
            !IsOutlineUpdateStrategyComponent(strategy))
            strategy = FindActorOutlineStrategyInArrays(
                rebound.actor, 0, rebound.type);
        if (!IsOutlineUpdateStrategyComponent(strategy)) continue;

        const uintptr_t liveComponent = Memory::read<uintptr_t>(
            strategy + Offsets::OutlineStrategy_OutlineComponent);
        if (!IsDBDOutlineComponent(liveComponent)) continue;

        const uintptr_t renderStrategy = Memory::read<uintptr_t>(
            liveComponent + Offsets::Outline_RenderingStrategy);
        const uintptr_t batchCommands = Memory::read<uintptr_t>(
            liveComponent + Offsets::Outline_BatchMeshCommands);
        const bool sameOwner = IsObjectOwnedByActor(object, rebound.actor);
        if (!sameOwner && object != liveComponent && object != strategy &&
            object != renderStrategy && object != batchCommands)
            continue;

        rebound.strategy = strategy;
        if (liveComponent != oldComponent) {
            MigrateOutlineStrategySnapshot(oldComponent, liveComponent, strategy);
            std::lock_guard<std::mutex> lock(g_engineOutlineOverrideMutex);
            const auto oldIt = g_engineOutlineOverrides.find(oldComponent);
            if (oldIt != g_engineOutlineOverrides.end() &&
                oldIt->second.actor == entry.second.actor &&
                oldIt->second.type == entry.second.type)
                g_engineOutlineOverrides.erase(oldIt);
            const auto liveIt = g_engineOutlineOverrides.find(liveComponent);
            if (liveIt == g_engineOutlineOverrides.end() ||
                liveIt->second.actor == rebound.actor)
                g_engineOutlineOverrides[liveComponent] = rebound;
        }
        else {
            std::lock_guard<std::mutex> lock(g_engineOutlineOverrideMutex);
            const auto liveIt = g_engineOutlineOverrides.find(liveComponent);
            if (liveIt != g_engineOutlineOverrides.end() &&
                liveIt->second.actor == rebound.actor)
                liveIt->second.strategy = strategy;
        }

        matchedComponent = liveComponent;
        state = rebound;
        return true;
    }
    return false;
}

inline void ReapplyActiveEngineOutlineOverrides() {
    if (globals.unloading.load(std::memory_order_acquire)) return;

    std::vector<std::pair<uintptr_t, EngineOutlineOverride>> active;
    {
        std::lock_guard<std::mutex> lock(g_engineOutlineOverrideMutex);
        active.reserve(g_engineOutlineOverrides.size());
        for (const auto& entry : g_engineOutlineOverrides) {
            active.push_back(entry);
        }
    }

    for (const auto& entry : active) {
        const uintptr_t component = entry.first;
        const EngineOutlineOverride& state = entry.second;
        if (!Memory::valid(state.actor) || !Memory::valid(component) ||
            !IsDBDOutlineComponent(component))
            continue;

        if (!ApplyOutlineStrategyColor(state.actor, component, state.color))
            continue;
        if (state.type != EntityType::Gate && Memory::valid(g_fnOutlineSetTargetColor)) {
            FLinearColorData color = state.color;
            InvokeProcessEvent(component, g_fnOutlineSetTargetColor, &color);
        }

        if (Memory::valid(g_fnOutlineSetFadeIntensity)) {
            struct FadeParams { float fadeIntensity; } fade{
                (std::clamp)(state.fadeIntensity, 0.0f, 1.0f)
            };
            InvokeProcessEvent(component, g_fnOutlineSetFadeIntensity, &fade);
        }
    }
}

// Reapply colors on the game thread. ProcessEvent controls gate Fade; replaying
// it here restarts the native transition.
inline void ReapplyActiveEngineOutlineColors() {
    if (globals.unloading.load(std::memory_order_acquire)) return;

    std::vector<std::pair<uintptr_t, EngineOutlineOverride>> active;
    {
        std::lock_guard<std::mutex> lock(g_engineOutlineOverrideMutex);
        active.reserve(g_engineOutlineOverrides.size());
        for (const auto& entry : g_engineOutlineOverrides)
            active.push_back(entry);
    }

    for (const auto& entry : active) {
        uintptr_t component = entry.first;
        const EngineOutlineOverride& state = entry.second;
        if (!Memory::valid(state.actor) || !Memory::valid(component) ||
            !IsDBDOutlineComponent(component))
            continue;

        uintptr_t strategy = state.strategy;
        if (!IsOutlineStrategyLinkedTo(strategy, component)) {
            strategy = FindActorOutlineStrategyInArrays(
                state.actor, component, state.type);
            if (!IsOutlineUpdateStrategyComponent(strategy))
                strategy = FindActorOutlineStrategyInArrays(
                    state.actor, 0, state.type);
        }

        bool strategyColorApplied = false;
        if (IsOutlineUpdateStrategyComponent(strategy)) {
            const uintptr_t liveComponent = Memory::read<uintptr_t>(
                strategy + Offsets::OutlineStrategy_OutlineComponent);
            if (IsDBDOutlineComponent(liveComponent)) {
                if (liveComponent != component) {
                    MigrateOutlineStrategySnapshot(component, liveComponent, strategy);
                    EngineOutlineOverride rebound = state;
                    rebound.strategy = strategy;
                    bool reboundStored = false;
                    {
                        std::lock_guard<std::mutex> lock(g_engineOutlineOverrideMutex);
                        const auto oldIt = g_engineOutlineOverrides.find(component);
                        if (oldIt != g_engineOutlineOverrides.end() &&
                            oldIt->second.actor == state.actor &&
                            oldIt->second.type == state.type)
                            g_engineOutlineOverrides.erase(oldIt);
                        const auto liveIt = g_engineOutlineOverrides.find(liveComponent);
                        if (liveIt == g_engineOutlineOverrides.end() ||
                            liveIt->second.actor == state.actor) {
                            g_engineOutlineOverrides[liveComponent] = rebound;
                            reboundStored = true;
                        }
                    }
                    if (!reboundStored) continue;
                    component = liveComponent;
                }
                else {
                    std::lock_guard<std::mutex> lock(g_engineOutlineOverrideMutex);
                    const auto liveIt = g_engineOutlineOverrides.find(component);
                    if (liveIt != g_engineOutlineOverrides.end() &&
                        liveIt->second.actor == state.actor)
                        liveIt->second.strategy = strategy;
                }

                strategyColorApplied = ApplyOutlineStrategyColorWithStrategy(
                    state.actor, strategy, component, state.color);
            }
        }

        // Window strategies may not expose writable color fields, so use SetTargetColor.
// Gate events are intercepted rather than replayed.
        if (!strategyColorApplied)
            strategyColorApplied = ApplyOutlineStrategyColor(
                state.actor, component, state.color);
        if (Memory::valid(g_fnOutlineSetTargetColor)) {
            FLinearColorData color = state.color;
            InvokeProcessEvent(component, g_fnOutlineSetTargetColor, &color);
        }
    }
}

inline void SetEngineOutlineOverride(uintptr_t actor, uintptr_t component, const float color[4],
    float fadeIntensity, EntityType type = EntityType::Count) {
    if (!Memory::valid(actor) || !Memory::valid(component) || !color) return;
    EngineOutlineOverride overrideState{};
    overrideState.actor = actor;
    overrideState.color = {
        std::isfinite(color[0]) ? (std::clamp)(color[0], 0.0f, 1.0f) : 1.0f,
        std::isfinite(color[1]) ? (std::clamp)(color[1], 0.0f, 1.0f) : 1.0f,
        std::isfinite(color[2]) ? (std::clamp)(color[2], 0.0f, 1.0f) : 1.0f
    };
    overrideState.color.A = std::isfinite(color[3]) ? (std::clamp)(color[3], 0.0f, 1.0f) : 1.0f;
    overrideState.fadeIntensity = std::isfinite(fadeIntensity)
        ? (std::clamp)(fadeIntensity, 0.0f, 1.0f) : 0.0f;
    overrideState.type = type;
    overrideState.strategy = FindActorOutlineStrategyInArrays(actor, component, type);
    if (!IsOutlineStrategyLinkedTo(overrideState.strategy, component)) {
        const uintptr_t queriedStrategy = QueryActorOutlineStrategy(actor, component);
        if (IsOutlineStrategyLinkedTo(queriedStrategy, component))
            overrideState.strategy = queriedStrategy;
    }
    std::lock_guard<std::mutex> lock(g_engineOutlineOverrideMutex);
    g_engineOutlineOverrides[component] = overrideState;
}

inline void ClearEngineOutlineOverride(uintptr_t component) {
    if (!component) return;
    std::lock_guard<std::mutex> lock(g_engineOutlineOverrideMutex);
    g_engineOutlineOverrides.erase(component);
}

inline void ClearAllEngineOutlineOverrides() {
    std::lock_guard<std::mutex> lock(g_engineOutlineOverrideMutex);
    g_engineOutlineOverrides.clear();
}

inline bool QueueEngineOutlineCommand(const EngineOutlineCommand& command) {
    if (!Memory::valid(command.component)) return false;
    std::lock_guard<std::mutex> lock(g_engineOutlineQueueMutex);

    for (auto it = g_engineOutlineQueue.rbegin(); it != g_engineOutlineQueue.rend(); ++it) {
        if (it->component != command.component) continue;

        if (command.type == EngineOutlineCommandType::SetFade &&
            command.fadeIntensity > 0.001f &&
            it->type == EngineOutlineCommandType::ApplyColor) {
            // Keep the one-shot activation Fade separate from ApplyColor.
            break;
        }

        *it = command;
        return true;
    }

    constexpr size_t MaxQueuedOutlineCommands = 512;
    if (g_engineOutlineQueue.size() >= MaxQueuedOutlineCommands)
        g_engineOutlineQueue.pop_front();
    g_engineOutlineQueue.push_back(command);
    return true;
}

inline bool RequeueEngineOutlineCommand(const EngineOutlineCommand& command) {
    if (!Memory::valid(command.actor) || !Memory::valid(command.component)) return false;
    std::lock_guard<std::mutex> lock(g_engineOutlineQueueMutex);

    for (const auto& queued : g_engineOutlineQueue) {
        if (queued.component == command.component)
            return true;
    }

    constexpr size_t MaxQueuedOutlineCommands = 512;
    if (g_engineOutlineQueue.size() >= MaxQueuedOutlineCommands)
        g_engineOutlineQueue.pop_front();
    g_engineOutlineQueue.push_back(command);
    return true;
}

inline bool SetEngineOutlineFade(uintptr_t actor, uintptr_t outlineComponent, float fadeIntensity) {
    if (!Memory::valid(actor) || !Memory::valid(outlineComponent)) return false;
    const float clampedFade = std::isfinite(fadeIntensity)
        ? (std::clamp)(fadeIntensity, 0.0f, 1.0f) : 0.0f;

    {
        std::lock_guard<std::mutex> lock(g_engineOutlineOverrideMutex);
        const auto it = g_engineOutlineOverrides.find(outlineComponent);
        if (it != g_engineOutlineOverrides.end())
            it->second.fadeIntensity = clampedFade;
    }

    EngineOutlineCommand command{};
    command.actor = actor;
    command.component = outlineComponent;
    command.type = EngineOutlineCommandType::SetFade;
    command.fadeIntensity = clampedFade;
    command.refreshComponent = false;
    return QueueEngineOutlineCommand(command);
}

inline bool SetEngineOutline(uintptr_t actor, uintptr_t outlineComponent, const float color[4], float fadeIntensity,
    bool refreshComponent = true) {
    if (!Memory::valid(actor) || !Memory::valid(outlineComponent) || !color) return false;
    EngineOutlineCommand command{};
    command.actor = actor;
    command.component = outlineComponent;
    command.type = EngineOutlineCommandType::ApplyColor;
    command.color = {
        std::isfinite(color[0]) ? (std::clamp)(color[0], 0.0f, 1.0f) : 1.0f,
        std::isfinite(color[1]) ? (std::clamp)(color[1], 0.0f, 1.0f) : 1.0f,
        std::isfinite(color[2]) ? (std::clamp)(color[2], 0.0f, 1.0f) : 1.0f,
        std::isfinite(color[3]) ? (std::clamp)(color[3], 0.0f, 1.0f) : 1.0f
    };
    command.fadeIntensity = std::isfinite(fadeIntensity)
        ? (std::clamp)(fadeIntensity, 0.0f, 1.0f) : 1.0f;
    command.refreshComponent = refreshComponent;
    return QueueEngineOutlineCommand(command);
}


// Gate overrides use the strategy linked to the selected DBDOutlineComponent and initialize Fade only once.
inline bool ApplyExitGateAura(uintptr_t preferredOwner, uintptr_t fallbackOwner,
    uintptr_t outlineComponent, const float color[4], uintptr_t* resolvedOwner = nullptr) {
    if (resolvedOwner) *resolvedOwner = 0;
    if (!color || !Memory::valid(outlineComponent) ||
        !IsDBDOutlineComponent(outlineComponent))
        return false;

    // Resolve by the exact strategy-to-component link; some builds expose only a base strategy class.
    auto resolveOwnerStrategy = [&](uintptr_t owner, uintptr_t& outStrategy) -> bool {
        outStrategy = 0;
        if (!Memory::valid(owner)) return false;

        // Prefer a strategy linked to this exact component.
        const uintptr_t linked = QueryActorOutlineStrategy(owner, outlineComponent);
        const EntityType linkedType = ClassifyOutlineStrategyInstance(linked);
        if (IsOutlineUpdateStrategyComponent(linked) &&
            (linkedType == EntityType::Gate || linkedType == EntityType::Count) &&
            Memory::read<uintptr_t>(linked + Offsets::OutlineStrategy_OutlineComponent) == outlineComponent) {
            outStrategy = linked;
            return true;
        }

        // Fallback: strict Gate classification.
        const uintptr_t strict = QueryActorOutlineStrategyForType(owner, EntityType::Gate);
        if (Memory::valid(strict) &&
            Memory::read<uintptr_t>(strict + Offsets::OutlineStrategy_OutlineComponent) == outlineComponent) {
            outStrategy = strict;
            return true;
        }
        return false;
        };

    uintptr_t owner = 0;
    uintptr_t strategy = 0;

    // Reuse the pinned strategy instead of switching between GateFactory and EscapeDoor aliases.
    EngineOutlineOverride existingGate{};
    bool haveExistingGate = false;
    {
        std::lock_guard<std::mutex> lock(g_engineOutlineOverrideMutex);
        const auto it = g_engineOutlineOverrides.find(outlineComponent);
        if (it != g_engineOutlineOverrides.end() && it->second.type == EntityType::Gate) {
            existingGate = it->second;
            haveExistingGate = true;
        }
    }
    if (haveExistingGate && Memory::valid(existingGate.strategy) &&
        IsOutlineUpdateStrategyComponent(existingGate.strategy) &&
        Memory::read<uintptr_t>(existingGate.strategy + Offsets::OutlineStrategy_OutlineComponent) == outlineComponent) {
        strategy = existingGate.strategy;
        owner = Memory::valid(existingGate.actor) ? existingGate.actor : preferredOwner;
        if (!Memory::valid(owner)) owner = fallbackOwner;
    }

    if (!owner || !Memory::valid(strategy)) {
        if (resolveOwnerStrategy(preferredOwner, strategy))
            owner = preferredOwner;
        else if (fallbackOwner != preferredOwner &&
            resolveOwnerStrategy(fallbackOwner, strategy))
            owner = fallbackOwner;
    }
    if (!owner || !Memory::valid(owner) || !Memory::valid(strategy)) return false;

    const FLinearColorData desired{
        std::isfinite(color[0]) ? (std::clamp)(color[0], 0.0f, 1.0f) : 1.0f,
        std::isfinite(color[1]) ? (std::clamp)(color[1], 0.0f, 1.0f) : 1.0f,
        std::isfinite(color[2]) ? (std::clamp)(color[2], 0.0f, 1.0f) : 1.0f,
        std::isfinite(color[3]) ? (std::clamp)(color[3], 0.0f, 1.0f) : 1.0f
    };

    bool sameOverride = false;
    bool colorOnlyChange = false;
    bool gateAlreadyRegistered = false;
    bool needsInitialFade = true;
    {
        std::lock_guard<std::mutex> lock(g_engineOutlineOverrideMutex);
        const auto it = g_engineOutlineOverrides.find(outlineComponent);
        if (it != g_engineOutlineOverrides.end()) {
            const EngineOutlineOverride& current = it->second;
            constexpr float eps = 0.001f;
            const bool sameColor =
                std::fabs(current.color.R - desired.R) <= eps &&
                std::fabs(current.color.G - desired.G) <= eps &&
                std::fabs(current.color.B - desired.B) <= eps &&
                std::fabs(current.color.A - desired.A) <= eps;
            // Strategy and component identity remain stable when actor aliases change.
            gateAlreadyRegistered = current.strategy == strategy &&
                current.type == EntityType::Gate;
            needsInitialFade = !gateAlreadyRegistered || current.fadeIntensity < 0.999f;
            sameOverride = gateAlreadyRegistered &&
                current.fadeIntensity >= 0.999f && sameColor;
            // Update gate color in place; do not restart its native Fade transition.
            colorOnlyChange = !sameOverride && gateAlreadyRegistered &&
                current.fadeIntensity >= 0.999f;
        }
    }

    if (colorOnlyChange) {
        {
            std::lock_guard<std::mutex> lock(g_engineOutlineOverrideMutex);
            const auto it = g_engineOutlineOverrides.find(outlineComponent);
            if (it != g_engineOutlineOverrides.end() &&
                it->second.type == EntityType::Gate &&
                it->second.strategy == strategy) {
                it->second.actor = owner;
                it->second.color = desired;
                it->second.fadeIntensity = 1.0f;
            }
        }
        // Update the strategy color directly without replaying outline events.
        const bool wroteStrategyColor = ApplyOutlineStrategyColorWithStrategy(
            owner, strategy, outlineComponent, desired);
        if (!wroteStrategyColor && Memory::valid(g_fnOutlineSetTargetColor)) {
            FLinearColorData colorEvent = desired;
            InvokeProcessEvent(outlineComponent, g_fnOutlineSetTargetColor, &colorEvent);
        }
        if (resolvedOwner) *resolvedOwner = owner;
        return true;
    }

    // After registration, ProcessEvent handles game updates. The camera callback
// keeps the strategy color pinned.
    if (sameOverride) {
        {
            std::lock_guard<std::mutex> lock(g_engineOutlineOverrideMutex);
            const auto it = g_engineOutlineOverrides.find(outlineComponent);
            if (it != g_engineOutlineOverrides.end() &&
                it->second.type == EntityType::Gate &&
                it->second.strategy == strategy) {
                it->second.actor = owner;
                it->second.fadeIntensity = 1.0f;
            }
        }
        if (resolvedOwner) *resolvedOwner = owner;
        return true;
    }

    SetEngineOutlineOverride(owner, outlineComponent, color, 1.0f, EntityType::Gate);
    {
        std::lock_guard<std::mutex> lock(g_engineOutlineOverrideMutex);
        const auto it = g_engineOutlineOverrides.find(outlineComponent);
        if (it != g_engineOutlineOverrides.end() &&
            it->second.actor == owner && it->second.type == EntityType::Gate)
            it->second.strategy = strategy;
    }

    // Initialize color and Fade once when the gate override is registered.
    const bool wroteStrategyColor = ApplyOutlineStrategyColorWithStrategy(
        owner, strategy, outlineComponent, desired);
    if (!wroteStrategyColor && Memory::valid(g_fnOutlineSetTargetColor)) {
        FLinearColorData colorEvent = desired;
        InvokeProcessEvent(outlineComponent, g_fnOutlineSetTargetColor, &colorEvent);
    }
    if (needsInitialFade)
        SetEngineOutlineFade(owner, outlineComponent, 1.0f);

    if (resolvedOwner) *resolvedOwner = owner;
    return true;
}

struct ActorGetBoundsParams {
    uint8_t onlyCollidingComponents = 0;
    uint8_t pad[3]{};
    SDK::FVector origin{};
    SDK::FVector boxExtent{};
};
static_assert(sizeof(ActorGetBoundsParams) == 0x1C, "Actor_GetActorBounds params layout mismatch");

inline bool QueryActorWorldBounds(uintptr_t actor, SDK::FVector& origin, SDK::FVector& extent) {
    if (!g_fnActorGetBounds) return false;
    ActorGetBoundsParams params{};
    params.onlyCollidingComponents = 1;
    if (!InvokeProcessEvent(actor, g_fnActorGetBounds, &params)) return false;
    if (!params.origin.IsSane() || !params.boxExtent.IsSane()) return false;
    const float maxExtent = (std::max)({ params.boxExtent.X, params.boxExtent.Y, params.boxExtent.Z });
    if (maxExtent < 2.0f || params.boxExtent.X > 2000.0f ||
        params.boxExtent.Y > 2000.0f || params.boxExtent.Z > 2500.0f)
        return false;
    params.boxExtent.X = (std::max)(params.boxExtent.X, 2.0f);
    params.boxExtent.Y = (std::max)(params.boxExtent.Y, 2.0f);
    params.boxExtent.Z = (std::max)(params.boxExtent.Z, 2.0f);
    origin = params.origin;
    extent = params.boxExtent;
    return true;
}

inline bool QueryActorWorldLocation(uintptr_t actor, SDK::FVector& location) {
    if (!g_fnActorGetLocation || !Memory::valid(actor)) return false;
    struct Params { SDK::FVector returnValue{}; } params{};
    if (!InvokeProcessEvent(actor, g_fnActorGetLocation, &params)) return false;
    if (!params.returnValue.IsSane()) return false;
    location = params.returnValue;
    return true;
}

inline uintptr_t QueryPlayerCameraComponent(uintptr_t pawn) {
    if (!Memory::valid(pawn)) return 0;

    if (g_fnDBDGetPlayerCamera) {
        struct Params { uintptr_t returnValue = 0; } params{};
        if (InvokeProcessEvent(pawn, g_fnDBDGetPlayerCamera, &params) &&
            Memory::valid(params.returnValue))
            return params.returnValue;
    }

    const uintptr_t camera = Memory::read<uintptr_t>(pawn + Offsets::DBDPlayer_Camera);
    return Memory::valid(camera) ? camera : 0;
}

inline EntityType ClassifyActorByOutlineStrategy(uintptr_t actor) {
    if (!Memory::valid(actor)) return EntityType::Count;

    // Prefer Unreal's class query when available, but don't make it a prerequisite:
    // some builds expose the per-actor Blueprint component arrays before the
    // global UClass/function resolver has populated its cached pointers.
    if (Memory::valid(g_classOutlineUpdateStrategy) && g_fnActorGetComponentByClass) {
        const uintptr_t engineStrategy = QueryActorComponentByClass(actor, g_classOutlineUpdateStrategy);
        const EntityType engineType = ClassifyOutlineStrategyInstance(engineStrategy);
        if (engineType != EntityType::Count) return engineType;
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
            const EntityType type = ClassifyOutlineStrategyInstance(component);
            if (type != EntityType::Count) return type;
        }
    }
    return EntityType::Count;
}

inline bool IsAuxiliaryActorClassName(const std::wstring& name) {
    static constexpr const wchar_t* rejected[] = {
        L"generatordrivenactor", L"gatefactory", L"timergatedecrease", L"crowbomb",
        L"spawnpoint", L"spawn_point", L"playerstart", L"spawner",
        L"trigger", L"outline", L"proxy", L"helper", L"preview",
        L"placement", L"anim", L"mesh", L"component", L"collision",
        L"volume", L"vfx", L"sfx", L"audio", L"widget", L"marker",
        L"indicator", L"effect", L"notify", L"notifier", L"skillcheck",
        L"repair"
    };
    for (const wchar_t* token : rejected) {
        if (name.find(token) != std::wstring::npos) return true;
    }
    return false;
}

inline bool HasClassToken(const std::wstring& name, const wchar_t* token) {
    const size_t tokenLength = std::wcslen(token);
    if (tokenLength == 0) return false;
    size_t pos = name.find(token);
    while (pos != std::wstring::npos) {
        const bool leftBoundary = pos == 0 || !std::iswalnum(name[pos - 1]);
        const size_t end = pos + tokenLength;
        const bool rightBoundary = end >= name.size() || !std::iswalnum(name[end]);
        if (leftBoundary && rightBoundary) return true;
        pos = name.find(token, pos + 1);
    }
    return false;
}

inline EntityType ClassifyClassName(const std::wstring& name) {
    if (name.empty() || IsAuxiliaryActorClassName(name)) return EntityType::Count;
    auto has = [&](const wchar_t* token) { return name.find(token) != std::wstring::npos; };

    if (has(L"slasherplayer")) return EntityType::Killer;
    if (has(L"camperplayer")) return EntityType::Survivor;

    const bool concreteGateName = has(L"gate") &&
        !has(L"gatefactory") && !has(L"timergate") && !has(L"gatetimer");
    if (concreteGateName || HasClassToken(name, L"gate") || has(L"andgate") ||
        has(L"escapedoor") || has(L"exitdoor") || has(L"exitgatedoor") ||
        has(L"escapegatedoor"))
        return EntityType::Gate;

    if (has(L"exitswitch") || has(L"gateswitch") || has(L"switchgate") ||
        has(L"exitlever") || has(L"gatelever") || has(L"exitpanel") ||
        has(L"gatepanel") || has(L"exitdoorswitch") || has(L"escapedoorswitch") ||
        has(L"escapedoorlever") || has(L"gatecontrolpanel") ||
        ((has(L"exitgate") || has(L"escapegate")) && !has(L"door")))
        return EntityType::Gate;

    if (has(L"meathook") || HasClassToken(name, L"hook")) return EntityType::Hook;
    if (HasClassToken(name, L"totem")) return EntityType::Totem;
    if (HasClassToken(name, L"searchable") || HasClassToken(name, L"chest")) return EntityType::Chest;
    if (HasClassToken(name, L"locker")) return EntityType::Locker;
    if (HasClassToken(name, L"generator")) return EntityType::Generator;
    if (HasClassToken(name, L"pallet")) return EntityType::Pallet;
    if (HasClassToken(name, L"window")) return EntityType::Window;

    if (has(L"exitswitch") || has(L"exitlever") || has(L"exitpanel") ||
        (HasClassToken(name, L"exit") &&
            (HasClassToken(name, L"switch") || HasClassToken(name, L"lever") ||
                HasClassToken(name, L"panel") || HasClassToken(name, L"button"))))
        return EntityType::Gate;

    if (HasClassToken(name, L"hatch") || has(L"blacklock")) return EntityType::Hatch;

    if (has(L"beartrap") || has(L"reversebeartrap") ||
        has(L"reversedbeartrap") || has(L"phantomtrap"))
        return EntityType::Trap;

    return EntityType::Count;
}

inline EntityType ClassifyPlayerActorByClass(uintptr_t actor) {
    if (!Memory::valid(actor)) return EntityType::Count;

    uintptr_t classPtr = Memory::read<uintptr_t>(actor + Offsets::Object_ClassPrivate);
    for (int depth = 0; depth < 24 && Memory::valid(classPtr); ++depth) {
        const std::wstring name = ReadUObjectName(classPtr);
        if (name.find(L"slasherplayer") != std::wstring::npos ||
            name == L"thetrapper" || name == L"bp_slasher_thetrapper_c")
            return EntityType::Killer;
        if (name.find(L"camperplayer") != std::wstring::npos ||
            name.find(L"survivorplayer") != std::wstring::npos)
            return EntityType::Survivor;
        classPtr = Memory::read<uintptr_t>(classPtr + Offsets::Class_SuperStruct);
    }

    const std::wstring actorName = ToLowerWide(ReadUObjectName(actor));
    if (actorName.find(L"thetrapper") != std::wstring::npos ||
        actorName.find(L"bp_slasher_thetrapper") != std::wstring::npos)
        return EntityType::Killer;
    return EntityType::Count;
}

// Gate strategy ownership can span separate EscapeDoor, switch, and GateFactory
// actors. Use direct links, not distance.
inline bool HasRelatedGateOutlineStrategy(uintptr_t actor) {
    if (!Memory::valid(actor)) return false;

    const uintptr_t owner = Memory::read<uintptr_t>(actor + Offsets::Actor_Owner);
    if (Memory::valid(owner) && owner != actor &&
        Memory::valid(QueryActorOutlineStrategyForType(owner, EntityType::Gate)))
        return true;

    uintptr_t childrenData = 0;
    int childrenCount = 0;
    if (ReadTArray(actor + Offsets::Actor_Children, childrenData, childrenCount, 32)) {
        for (int i = 0; i < childrenCount; ++i) {
            const uintptr_t child = Memory::read<uintptr_t>(
                childrenData + static_cast<uintptr_t>(i) * sizeof(uintptr_t));
            if (!Memory::valid(child) || child == actor) continue;
            if (Memory::valid(QueryActorOutlineStrategyForType(child, EntityType::Gate)))
                return true;
        }
    }

    return false;
}

inline EntityType ClassifyActorByClass(uintptr_t actor) {
    static std::unordered_map<uintptr_t, EntityType> classCache;
    uintptr_t classPtr = Memory::read<uintptr_t>(actor + Offsets::Object_ClassPrivate);
    if (!Memory::valid(classPtr)) return EntityType::Count;

    const EntityType playerType = ClassifyPlayerActorByClass(actor);
    if (playerType != EntityType::Count) return playerType;

    if (IsEscapeDoorActor(actor)) return EntityType::Gate;

    const auto cached = classCache.find(classPtr);
    if (cached != classCache.end() && cached->second != EntityType::Count)
        return cached->second;

    const uintptr_t originalClass = classPtr;
    EntityType result = EntityType::Count;
    bool resolvedAnyName = false;
    bool isInteractableActor = false;
    bool classifiedByOutlineStrategy = false;
    const std::wstring leafClassName = ReadUObjectName(classPtr);
    if (!leafClassName.empty() && IsAuxiliaryActorClassName(leafClassName))
        return EntityType::Count;

    for (int depth = 0; depth < 24 && Memory::valid(classPtr); ++depth) {
        const std::wstring className = ReadUObjectName(classPtr);
        if (!className.empty()) {
            resolvedAnyName = true;
            if (className == L"interactable") isInteractableActor = true;
            if (IsAuxiliaryActorClassName(className)) {
                result = EntityType::Count;
                break;
            }
            result = ClassifyClassName(className);
            if (result != EntityType::Count) break;
        }
        classPtr = Memory::read<uintptr_t>(classPtr + Offsets::Class_SuperStruct);
    }

    if (result == EntityType::Count) {
        const std::wstring actorName = ReadUObjectName(actor);
        if (!actorName.empty() && !IsAuxiliaryActorClassName(actorName)) {
            resolvedAnyName = true;
            result = ClassifyClassName(actorName);
        }
    }

    if (result == EntityType::Count &&
        ((isInteractableActor || IsEscapeDoorActor(actor) || IsGateRelatedActor(actor)) &&
            HasExitGateControlInteraction(actor)))
        result = EntityType::Gate;

    if (result == EntityType::Count) {
        result = ClassifyActorByOutlineStrategy(actor);
        classifiedByOutlineStrategy = result != EntityType::Count;
    }

    // Treat linked door/switch actors as the same gate only when a direct
// ownership link proves the relation.
    if (result == EntityType::Count && HasRelatedGateOutlineStrategy(actor)) {
        result = EntityType::Gate;
        classifiedByOutlineStrategy = true; // do not cache this per-instance result by UClass
    }

    if (resolvedAnyName && result != EntityType::Count && !classifiedByOutlineStrategy) {
        if (classCache.size() > 4096) classCache.clear();
        classCache.emplace(originalClass, result);
    }
    return result;
}

inline bool IsGateFactoryActor(uintptr_t actor) {
    if (!Memory::valid(actor)) return false;
    uintptr_t classPtr = Memory::read<uintptr_t>(actor + Offsets::Object_ClassPrivate);
    for (int depth = 0; depth < 16 && Memory::valid(classPtr); ++depth) {
        const std::wstring name = ReadUObjectName(classPtr);
        if (name.find(L"gatefactory") != std::wstring::npos) return true;
        classPtr = Memory::read<uintptr_t>(classPtr + Offsets::Class_SuperStruct);
    }
    return false;
}

struct GateFactoryGetGateParams {
    uint8_t gateType = 0;
    uint8_t pad[7]{};
    uintptr_t returnValue = 0;
};
static_assert(sizeof(GateFactoryGetGateParams) == 0x10,
    "GateFactory::GetGate params layout mismatch");

inline uintptr_t QueryGateFactoryGate(uintptr_t factory, uint8_t gateType) {
    if (!Memory::valid(factory) || !Memory::valid(g_fnGateFactoryGetGate)) return 0;
    GateFactoryGetGateParams params{};
    params.gateType = gateType;
    if (!InvokeProcessEvent(factory, g_fnGateFactoryGetGate, &params)) return 0;
    return Memory::valid(params.returnValue) ? params.returnValue : 0;
}

inline bool IsPalletDestroyed(uintptr_t actor) {
    return Memory::valid(actor) &&
        Memory::read<uint8_t>(actor + Offsets::Pallet_IsDestroyed) != 0;
}

inline bool IsGeneratorFullyRepaired(uintptr_t actor) {
    return Memory::valid(actor) &&
        Memory::read<uint8_t>(actor + Offsets::Generator_IsRepaired) != 0;
}

inline bool IsActorInstanceOfClass(uintptr_t actor, uintptr_t expectedClass) {
    if (!Memory::valid(actor) || !Memory::valid(expectedClass))
        return false;
    uintptr_t classPtr = Memory::read<uintptr_t>(actor + Offsets::Object_ClassPrivate);
    for (int depth = 0; depth < 24 && Memory::valid(classPtr); ++depth) {
        if (classPtr == expectedClass)
            return true;
        classPtr = Memory::read<uintptr_t>(classPtr + Offsets::Class_SuperStruct);
    }
    return false;
}

inline bool IsSearchableActor(uintptr_t actor) {
    if (!Memory::valid(actor)) return false;
    uintptr_t classPtr = Memory::read<uintptr_t>(actor + Offsets::Object_ClassPrivate);
    for (int depth = 0; depth < 16 && Memory::valid(classPtr); ++depth) {
        const std::wstring className = ReadUObjectName(classPtr);
        if (className == L"searchable" || className == L"asearchable")
            return true;
        classPtr = Memory::read<uintptr_t>(classPtr + Offsets::Class_SuperStruct);
    }
    return false;
}

inline bool ScanForSpawnedChestItem(uintptr_t chest, uintptr_t expectedClass,
    bool& itemFound) {
    itemFound = false;
    if (!Memory::valid(chest) || !Memory::valid(expectedClass))
        return false;

    const SDK::FVector chestLocation = ReadActorWorldPosition(chest, 0, nullptr);
    if (!chestLocation.IsSane() || !IsNonZeroVector(chestLocation))
        return false;

    const uintptr_t uworld = Memory::read<uintptr_t>(
        globals.base_address + Offsets::GWorld);
    if (!Memory::valid(uworld))
        return false;

    std::vector<uintptr_t> levels;
    levels.reserve(16);
    const uintptr_t persistentLevel = Memory::read<uintptr_t>(
        uworld + Offsets::PersistentLevel);
    if (Memory::valid(persistentLevel))
        levels.push_back(persistentLevel);

    uintptr_t levelsData = 0;
    int levelsCount = 0;
    if (ReadTArray(uworld + Offsets::WorldLevels, levelsData, levelsCount, 256)) {
        for (int i = 0; i < levelsCount; ++i) {
            const uintptr_t level = Memory::read<uintptr_t>(
                levelsData + static_cast<uintptr_t>(i) * sizeof(uintptr_t));
            if (!Memory::valid(level))
                continue;
            if (std::find(levels.begin(), levels.end(), level) == levels.end())
                levels.push_back(level);
        }
    }

    bool scannedAtLeastOneLevel = false;
    for (const uintptr_t level : levels) {
        uintptr_t actorsData = 0;
        int actorsCount = 0;
        if (!ReadTArray(level + Offsets::ActorArray, actorsData, actorsCount, 65536))
            continue;
        scannedAtLeastOneLevel = true;

        for (int i = 0; i < actorsCount; ++i) {
            const uintptr_t candidate = Memory::read<uintptr_t>(
                actorsData + static_cast<uintptr_t>(i) * sizeof(uintptr_t));
            if (!Memory::valid(candidate) || candidate == chest ||
                !IsActorInstanceOfClass(candidate, expectedClass))
                continue;

            const SDK::FVector itemLocation = ReadActorWorldPosition(candidate, 0, nullptr);
            if (!itemLocation.IsSane() || !IsNonZeroVector(itemLocation))
                continue;
            const float distance = chestLocation.Distance(itemLocation);
            if (std::isfinite(distance) && distance <= 450.0f) {
                itemFound = true;
                return true;
            }
        }
    }
    return scannedAtLeastOneLevel;
}

inline bool ShouldHideSearchedChest(uintptr_t actor) {
    if (!Memory::valid(actor) || !IsSearchableActor(actor))
        return false;

    if (Memory::read<uint8_t>(actor + Offsets::Searchable_HasBeenSearched) == 0)
        return false;

    // A searched chest stays visible while its configured pickup actor is still
    // present beside it. Cache the expensive world scan briefly per UObject identity.
    struct ChestItemCacheEntry {
        int32_t objectIndex = -1;
        ULONGLONG expiresAt = 0;
        bool shouldHide = false;
    };
    static std::unordered_map<uintptr_t, ChestItemCacheEntry> cache;

    const int32_t objectIndex = Memory::read<int32_t>(actor + Offsets::UObject_Index);
    const ULONGLONG now = GetTickCount64();
    const auto cached = cache.find(actor);
    if (cached != cache.end() && cached->second.objectIndex == objectIndex &&
        now < cached->second.expiresAt)
        return cached->second.shouldHide;

    const uintptr_t spawnPoint = Memory::read<uintptr_t>(
        actor + Offsets::Searchable_SpawnPoint);
    const uintptr_t expectedClass = Memory::valid(spawnPoint)
        ? Memory::read<uintptr_t>(spawnPoint + Offsets::SearchableSpawnPoint_ActorToSpawn)
        : 0;
    const uint64_t itemId = Memory::read<uint64_t>(
        actor + Offsets::Searchable_ItemIdToSpawn);

    // If the SDK pointers are unavailable but the chest has an item id, fail open:
    // do not hide an opened chest unless absence of its item can be established.
    bool shouldHide = false;
    if (Memory::valid(expectedClass)) {
        bool itemFound = false;
        const bool scanCompleted = ScanForSpawnedChestItem(actor, expectedClass, itemFound);
        // Fail open if world/position data was unavailable; hide only after a
        // completed scan confirms that the configured item actor is absent.
        shouldHide = scanCompleted && !itemFound;
    }
    else if (itemId == 0) {
        shouldHide = true;
    }

    if (cache.size() > 2048)
        cache.clear();
    cache[actor] = { objectIndex, now + 750, shouldHide };
    return shouldHide;
}

inline float EntityDuplicateRadiusCm(EntityType type) {
    switch (type) {
    case EntityType::Generator: return 150.0f;
    case EntityType::Pallet:    return 20.0f;
    case EntityType::Window:    return 25.0f;
    case EntityType::Hook:      return 0.0f;
    case EntityType::Totem:     return 15.0f;
    case EntityType::Trap:      return 15.0f;
    case EntityType::Hatch:     return 20.0f;
    case EntityType::Gate:      return 20.0f;
    case EntityType::Chest:     return 20.0f;
    case EntityType::Locker:    return 20.0f;
    default:                   return 0.0f;
    }
}

inline bool IsDuplicateEntity(const Entity& candidate, const std::vector<Entity>& existing) {
    for (const Entity& current : existing) {
        if (candidate.actor && candidate.actor == current.actor) return true;
        if (candidate.type != current.type) continue;

        if (candidate.type == EntityType::Gate &&
            candidate.outlineActor && candidate.outlineActor == current.outlineActor)
            return true;

        if (candidate.type != EntityType::Hook) {
            if (candidate.rootComponent && candidate.rootComponent == current.rootComponent) return true;
            if (candidate.outlineComponent && candidate.outlineComponent == current.outlineComponent) return true;
        }

        const float radius = EntityDuplicateRadiusCm(candidate.type);
        if (radius <= 0.0f || !candidate.position.IsSane() || !current.position.IsSane())
            continue;
        const float separation = candidate.position.Distance(current.position);
        if (std::isfinite(separation) && separation <= radius) return true;
    }
    return false;
}

inline bool HasSameTypeParentActor(
    uintptr_t actor, EntityType type,
    const std::unordered_set<uintptr_t>* alreadyListedActors = nullptr) {
    if (!Memory::valid(actor)) return false;

    uintptr_t relations[3] = {
        Memory::read<uintptr_t>(actor + Offsets::Actor_Owner),
        QueryActorRelationship(actor, g_fnActorGetParentActor),
        QueryActorRelationship(actor, g_fnActorGetAttachParentActor)
    };

    for (uintptr_t parent : relations) {
        for (int depth = 0; depth < 3 && Memory::valid(parent) && parent != actor; ++depth) {
            const bool parentAlreadyListed = !alreadyListedActors ||
                alreadyListedActors->find(parent) != alreadyListedActors->end();
            if (parentAlreadyListed && ClassifyActorByClass(parent) == type &&
                IsDBDOutlineComponent(QueryActorOutlineComponentForType(parent, type)))
                return true;

            const uintptr_t nextOwner = Memory::read<uintptr_t>(parent + Offsets::Actor_Owner);
            if (!Memory::valid(nextOwner) || nextOwner == parent) break;
            parent = nextOwner;
        }
    }
    return false;
}

inline bool HasGateParentActor(uintptr_t actor) {
    if (!Memory::valid(actor)) return false;

    uintptr_t relations[3] = {
        Memory::read<uintptr_t>(actor + Offsets::Actor_Owner),
        QueryActorRelationship(actor, g_fnActorGetParentActor),
        QueryActorRelationship(actor, g_fnActorGetAttachParentActor)
    };

    for (uintptr_t parent : relations) {
        for (int depth = 0; depth < 3 && Memory::valid(parent) && parent != actor; ++depth) {
            if (ClassifyActorByClass(parent) == EntityType::Gate ||
                IsGateRelatedActor(parent) || IsEscapeDoorActor(parent))
                return true;
            const uintptr_t nextOwner = Memory::read<uintptr_t>(parent + Offsets::Actor_Owner);
            if (!Memory::valid(nextOwner) || nextOwner == parent) break;
            parent = nextOwner;
        }
    }
    return false;
}

inline void ClearEntitySnapshot() {
    std::lock_guard<std::mutex> lock(g_state_mutex);
    if (global::m_cheat) global::m_cheat->entities.clear();
}

// ============================================================================
// WORKERS
// ============================================================================