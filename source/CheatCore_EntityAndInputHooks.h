// Entity update worker, skill-check automation, window/input and D3D resize hooks.
// Included by CheatCore.h after the entity and outline helpers.

inline DWORD WINAPI RunEntityUpdateLoop(LPVOID) {
    struct CachedEntity {
        Entity entity{};
        ULONGLONG lastSeen = 0;
        bool hasGateControlAnchor = false;
    };
    std::unordered_map<uintptr_t, CachedEntity> entityCache;
    entityCache.reserve(1024);
    struct OutlineState {
        uintptr_t entityActor = 0;
        uintptr_t outlineActor = 0;
        uintptr_t component = 0;
        EntityType type = EntityType::Count;
        std::array<uint8_t, 4> color{};
        ULONGLONG lastSeenTick = 0;
        ULONGLONG fadeUpdateTick = 0;
        float fadeIntensity = 0.0f;
        bool active = false;
        bool initialized = false;
        // Stable identity for an exit gate, independent of which Gate/EscapeDoor
        // actor happened to be discovered first during a scan.
        uintptr_t gateRootComponent = 0;
        SDK::FVector gateAnchorPosition{};
    };
    // Gate and EscapeDoor aliases share state through their outline component.
    std::unordered_map<uintptr_t, OutlineState> outlineStates;
    outlineStates.reserve(512);

    auto hasOtherActiveOutlineOwner = [&](uintptr_t component, uintptr_t exceptActor) {
        if (!component) return false;

        // Preserve the component's active owner even when an alias actor is
        // discarded before it has entered entityCache for this scan.
        const auto activeState = outlineStates.find(component);
        if (activeState != outlineStates.end() && activeState->second.active &&
            Memory::valid(activeState->second.entityActor) &&
            activeState->second.entityActor != exceptActor)
            return true;

        // Also check cached aliases which may share the same component.
        for (const auto& entry : entityCache) {
            if (entry.first == exceptActor || !Memory::valid(entry.first))
                continue;
            if (entry.second.entity.outlineComponent == component)
                return true;
        }

        return false;
        };

    auto releaseOutlineState = [&](uintptr_t component, uintptr_t exceptActor) {
        if (!component) return;
        const auto outlineIt = outlineStates.find(component);
        if (outlineIt == outlineStates.end()) return;

        // Keep the gate override while its strategy still owns the component.
        if (outlineIt->second.type == EntityType::Gate && outlineIt->second.active &&
            IsDBDOutlineComponent(component)) {
            EngineOutlineOverride pinned{};
            bool havePinned = false;
            {
                std::lock_guard<std::mutex> lock(g_engineOutlineOverrideMutex);
                const auto overrideIt = g_engineOutlineOverrides.find(component);
                if (overrideIt != g_engineOutlineOverrides.end() &&
                    overrideIt->second.type == EntityType::Gate) {
                    pinned = overrideIt->second;
                    havePinned = true;
                }
            }

            uintptr_t liveStrategy = havePinned ? pinned.strategy : 0;
            // The strategy-to-component link is the authoritative association.
            bool strategyStillLinked = Memory::valid(liveStrategy) &&
                IsOutlineUpdateStrategyComponent(liveStrategy) &&
                Memory::read<uintptr_t>(liveStrategy + Offsets::OutlineStrategy_OutlineComponent) == component;
            if (!strategyStillLinked) {
                const uintptr_t owners[] = {
                    outlineIt->second.outlineActor,
                    outlineIt->second.entityActor,
                    havePinned ? pinned.actor : 0
                };
                for (const uintptr_t owner : owners) {
                    if (!Memory::valid(owner)) continue;
                    uintptr_t candidate = QueryActorOutlineStrategy(owner, component);
                    if (!Memory::valid(candidate))
                        candidate = QueryActorOutlineStrategyForType(owner, EntityType::Gate);
                    if (Memory::valid(candidate) &&
                        IsOutlineUpdateStrategyComponent(candidate) &&
                        Memory::read<uintptr_t>(candidate + Offsets::OutlineStrategy_OutlineComponent) == component) {
                        liveStrategy = candidate;
                        strategyStillLinked = true;
                        if (!havePinned) {
                            pinned.actor = owner;
                            pinned.type = EntityType::Gate;
                            pinned.color = {
                                outlineIt->second.color[0] / 255.0f,
                                outlineIt->second.color[1] / 255.0f,
                                outlineIt->second.color[2] / 255.0f,
                                outlineIt->second.color[3] / 255.0f
                            };
                            pinned.fadeIntensity = 1.0f;
                            havePinned = true;
                        }
                        break;
                    }
                }
            }
            if (strategyStillLinked) {
                if (havePinned) {
                    pinned.strategy = liveStrategy;
                    pinned.type = EntityType::Gate;
                    pinned.fadeIntensity = 1.0f;
                    std::lock_guard<std::mutex> lock(g_engineOutlineOverrideMutex);
                    g_engineOutlineOverrides[component] = pinned;
                }
                return;
            }
        }

        const bool shared = hasOtherActiveOutlineOwner(component, exceptActor);
        // Keep shared state while any cached gate still references the component.
        if (shared) return;

        if (outlineIt->second.active && Memory::valid(component))
            SetEngineOutlineFade(outlineIt->second.outlineActor
                ? outlineIt->second.outlineActor : component, component, 0.0f);
        RestoreOutlineStrategyColor(outlineIt->second.outlineActor
            ? outlineIt->second.outlineActor : component, component, true);
        ClearEngineOutlineOverride(component);
        outlineStates.erase(outlineIt);
        };

    ULONGLONG cameraUnavailableSince = 0;
    bool cameraUnavailableReset = false;

    auto resetWorld = [&]() {
        for (const auto& entry : outlineStates) {
            if (entry.second.active && Memory::valid(entry.second.component))
                SetEngineOutlineFade(entry.second.outlineActor ? entry.second.outlineActor : entry.first, entry.second.component, 0.0f);
        }
        entityCache.clear();
        outlineStates.clear();
        ClearAllEngineOutlineOverrides();
        RestoreAllOutlineStrategyColors();
        globals.game_ready = false;
        globals.world_ready = false;
        globals.in_match = false;
        for (auto& count : config::g_entityCounts) count.store(0);
        for (auto& count : config::g_outlineComponentCounts) count.store(0);
        ClearEntitySnapshot();
        };

    while (!globals.should_exit && !globals.unloading) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));

        if (!globals.base_address || !Memory::IsValidModuleBase(globals.base_address) || !globals.cheat_enabled) {
            resetWorld();
            continue;
        }

        const uintptr_t uworld = Memory::read<uintptr_t>(globals.base_address + Offsets::GWorld);
        if (!Memory::valid(uworld)) { resetWorld(); continue; }

        const uintptr_t gi = Memory::read<uintptr_t>(uworld + Offsets::OwningGameInstance);
        if (!Memory::valid(gi)) { resetWorld(); continue; }

        const uintptr_t lpa = Memory::read<uintptr_t>(gi + Offsets::LocalPlayers);
        if (!Memory::valid(lpa)) { resetWorld(); continue; }

        const uintptr_t lp = Memory::read<uintptr_t>(lpa);
        if (!Memory::valid(lp)) { resetWorld(); continue; }

        const uintptr_t pc = Memory::read<uintptr_t>(lp + Offsets::PlayerController);
        if (!Memory::valid(pc)) { resetWorld(); continue; }

        globals.game_ready = true;

        const uintptr_t cam = Memory::read<uintptr_t>(pc + Offsets::PlayerCameraManager);
        SDK::FMinimalViewInfo view{};
        if (!Memory::valid(cam) || !SDK::ReadCameraView(cam, view)) {
            const ULONGLONG now = GetTickCount64();
            if (!cameraUnavailableSince) cameraUnavailableSince = now;
            if (!cameraUnavailableReset && now - cameraUnavailableSince > 1500) {
                resetWorld();
                cameraUnavailableReset = true;
            }
            continue;
        }
        cameraUnavailableSince = 0;
        cameraUnavailableReset = false;

        const uintptr_t game_state = Memory::read<uintptr_t>(uworld + Offsets::UWorld_GameState);
        const uintptr_t persistent_level = Memory::read<uintptr_t>(uworld + Offsets::PersistentLevel);
        const uintptr_t localPlayerState = Memory::read<uintptr_t>(pc + Offsets::PlayerState);
        uintptr_t local_pawn = Memory::read<uintptr_t>(pc + Offsets::AcknowledgedPawn);
        if (!Memory::valid(local_pawn))
            local_pawn = Memory::read<uintptr_t>(pc + Offsets::Pawn);
        if (!Memory::valid(local_pawn) && Memory::valid(localPlayerState))
            local_pawn = Memory::read<uintptr_t>(localPlayerState + Offsets::PlayerState_PawnPrivate);
        if (!Memory::valid(game_state) || !Memory::valid(persistent_level) || !Memory::valid(local_pawn)) {
            resetWorld();
            continue;
        }

        const bool gameLevelLoaded = Memory::read<uint8_t>(game_state + Offsets::GameState_GameLevelLoaded) != 0;
        const bool levelReady = Memory::read<uint8_t>(game_state + Offsets::GameState_LevelReadyToPlay) != 0;
        const bool localPlayerLevelLoaded = Memory::valid(localPlayerState) &&
            Memory::read<uint8_t>(localPlayerState + Offsets::PlayerState_GameLevelLoaded) != 0;
        if (!gameLevelLoaded && !levelReady && !localPlayerLevelLoaded) {
            resetWorld();
            continue;
        }

        globals.world_ready = true;
        globals.in_match = true;
        ResolveRequiredGameFunctions();

        std::vector<Entity> list;
        list.reserve(768);
        std::unordered_set<uintptr_t> used;
        used.reserve(768);
        std::unordered_set<uintptr_t> hookOutlineComponents;
        hookOutlineComponents.reserve(8);
        std::unordered_set<uintptr_t> gateEscapeDoorActors;
        gateEscapeDoorActors.reserve(8);
        std::unordered_set<uintptr_t> gateControlAnchorActors;
        gateControlAnchorActors.reserve(8);

        auto discardDuplicateActor = [&](uintptr_t actor) {
            used.insert(actor);
            const auto cached = entityCache.find(actor);
            if (cached != entityCache.end() && cached->second.entity.outlineComponent)
                releaseOutlineState(cached->second.entity.outlineComponent, actor);
            entityCache.erase(actor);
            };

        auto sameGateEntity = [&](const Entity& a, const Entity& b) {
            if (a.type != EntityType::Gate || b.type != EntityType::Gate)
                return false;
            if (a.actor && a.actor == b.actor) return true;
            if (a.outlineActor && a.outlineActor == b.outlineActor) return true;
            if (a.outlineComponent && a.outlineComponent == b.outlineComponent) return true;
            if (a.rootComponent && a.rootComponent == b.rootComponent) return true;
            if (a.position.IsSane() && b.position.IsSane()) {
                const float separation = a.position.Distance(b.position);
                // Switch and door actors may have separate roots, but still
                // represent one physical exit gate. The two map exits are far apart.
                if (std::isfinite(separation) && separation <= 250.0f)
                    return true;
            }
            return false;
            };

        auto hasGateControlAnchor = [&](uintptr_t actor) {
            if (gateControlAnchorActors.find(actor) != gateControlAnchorActors.end())
                return true;
            const auto cached = entityCache.find(actor);
            return cached != entityCache.end() && cached->second.hasGateControlAnchor;
            };

        auto preferGateEntity = [&](const Entity& candidate, const Entity& current) {
            const bool candidateHasAnchor = hasGateControlAnchor(candidate.actor);
            const bool currentHasAnchor = hasGateControlAnchor(current.actor);
            if (candidateHasAnchor != currentHasAnchor)
                return candidateHasAnchor;
            const bool candidateIsDoor = IsEscapeDoorActor(candidate.actor);
            const bool currentIsDoor = IsEscapeDoorActor(current.actor);
            if (candidateIsDoor != currentIsDoor)
                return !candidateIsDoor;
            // UObject addresses remain stable for the actor lifetime. This final
            // tie-break prevents actor-array order from changing the chosen label.
            return candidate.actor < current.actor;
            };

        auto mergeGateEntityIntoList = [&](const Entity& candidate) {
            for (Entity& current : list) {
                if (!sameGateEntity(candidate, current))
                    continue;
                if (preferGateEntity(candidate, current))
                    current = candidate;
                return true;
            }
            return false;
            };

        auto add_actor = [&](uintptr_t actor, EntityType type) {
            if (!Memory::valid(actor) || used.find(actor) != used.end()) return;

            // Apply one authoritative classification before the actor enters the cache.
            // This keeps both text labels and native outlines in sync.
            if (type == EntityType::Totem && config::g_totemHexOnly &&
                !IsHexTotemActor(actor)) {
                discardDuplicateActor(actor);
                return;
            }

            if (actor == local_pawn) {
                discardDuplicateActor(actor);
                return;
            }
            if (Memory::valid(localPlayerState)) {
                const uintptr_t actorPlayerState = Memory::read<uintptr_t>(actor + Offsets::Pawn_PlayerState);
                if (actorPlayerState == localPlayerState) {
                    discardDuplicateActor(actor);
                    return;
                }
            }
            if (Memory::valid(pc)) {
                const uintptr_t ackPawn = Memory::read<uintptr_t>(pc + Offsets::AcknowledgedPawn);
                if (Memory::valid(ackPawn) && actor == ackPawn) {
                    discardDuplicateActor(actor);
                    return;
                }
            }

            if (type == EntityType::Survivor && IsSurvivorEliminated(actor)) {
                discardDuplicateActor(actor);
                return;
            }
            if (type == EntityType::Hook && IsMeatHookBroken(actor)) {
                discardDuplicateActor(actor);
                return;
            }
            if (type == EntityType::Generator && IsGeneratorFullyRepaired(actor)) {
                discardDuplicateActor(actor);
                return;
            }
            if (type == EntityType::Pallet && IsPalletDestroyed(actor)) {
                discardDuplicateActor(actor);
                return;
            }
            if (type == EntityType::Chest && ShouldHideSearchedChest(actor)) {
                discardDuplicateActor(actor);
                return;
            }
            if (type == EntityType::Trap && HasGateParentActor(actor)) {
                discardDuplicateActor(actor);
                return;
            }

            // Do not add an EscapeDoor separately when a Gate already owns it.
            if (type == EntityType::Gate && IsEscapeDoorActor(actor)) {
                if (gateEscapeDoorActors.find(actor) != gateEscapeDoorActors.end()) {
                    discardDuplicateActor(actor);
                    return;
                }
                for (const auto& entry : entityCache) {
                    if (entry.second.entity.type == EntityType::Gate &&
                        entry.second.entity.outlineActor == actor) {
                        discardDuplicateActor(actor);
                        return;
                    }
                }
            }

            const bool hookOwnOutline = type == EntityType::Hook &&
                IsDBDOutlineComponent(QueryActorOutlineComponentForType(actor, EntityType::Hook));
            const bool gateOwnOutline = type == EntityType::Gate &&
                IsDBDOutlineComponent(QueryActorOutlineComponentForType(actor, EntityType::Gate));
            if (type != EntityType::Hook && !hookOwnOutline && !gateOwnOutline &&
                HasSameTypeParentActor(actor, type, &used)) {
                discardDuplicateActor(actor);
                return;
            }

            Entity entity{};
            entity.type = type;
            entity.actor = actor;
            const auto cachedEntity = entityCache.find(actor);
            bool gateHasControlAnchor = cachedEntity != entityCache.end() &&
                cachedEntity->second.hasGateControlAnchor;
            if (cachedEntity != entityCache.end()) {
                if (cachedEntity->second.entity.type == type)
                    entity.displayName = cachedEntity->second.entity.displayName;
                entity.outlineComponent = cachedEntity->second.entity.outlineComponent;
                entity.outlineActor = cachedEntity->second.entity.outlineActor;
                entity.outlineLookupAttempted = cachedEntity->second.entity.outlineLookupAttempted;
                entity.outlineNextLookupTick = cachedEntity->second.entity.outlineNextLookupTick;
            }
            const bool isPlayer = type == EntityType::Killer || type == EntityType::Survivor;
            if (isPlayer) {
                const std::string currentPlayerName = ReadEntityDisplayName(actor, type);
                if (!currentPlayerName.empty() &&
                    currentPlayerName != EntityTypeDisplayName(type))
                    entity.displayName = currentPlayerName;
                else if (entity.displayName.empty())
                    entity.displayName = EntityTypeDisplayName(type);
            }
            else {
                entity.displayName = EntityTypeDisplayName(type);
            }

            const uintptr_t cachedOutlineActor = entity.outlineActor;
            uintptr_t outlineActor = actor;

            if (type == EntityType::Hook) {
                outlineActor = actor;
            }
            else if (Memory::valid(cachedOutlineActor) &&
                IsDBDOutlineComponent(entity.outlineComponent)) {
                outlineActor = cachedOutlineActor;
            }

            entity.outlineActor = outlineActor;

            const bool outlineOwnerChanged = cachedOutlineActor && cachedOutlineActor != outlineActor;
            if (outlineOwnerChanged || !IsDBDOutlineComponent(entity.outlineComponent))
                entity.outlineLookupAttempted = false;

            // A readable cached UObject is not necessarily the component still
            // assigned to this gate. Re-query when EscapeOutlineUpdateStrategy
            // has switched to a different DBDOutlineComponent.
            if (type == EntityType::Gate &&
                IsDBDOutlineComponent(entity.outlineComponent)) {
                const bool cachedForThisActor = cachedEntity != entityCache.end() &&
                    cachedEntity->second.entity.type == EntityType::Gate &&
                    cachedEntity->second.entity.outlineComponent == entity.outlineComponent;
                const bool liveLink = IsExitGateOutlineLinkedToOwner(outlineActor, entity.outlineComponent) ||
                    IsExitGateOutlineLinkedToOwner(actor, entity.outlineComponent);
                // Do not discard a previously verified gate component just because
                // the strategy/owner array is temporarily unavailable this scan.
                if (!cachedForThisActor && !liveLink) {
                    entity.outlineComponent = 0;
                    entity.outlineLookupAttempted = false;
                    entity.outlineNextLookupTick = 0;
                }
            }
            if (type == EntityType::Hook && IsDBDOutlineComponent(entity.outlineComponent)) {
                if (hookOutlineComponents.find(entity.outlineComponent) != hookOutlineComponents.end()) {
                    entity.outlineComponent = 0;
                    entity.outlineLookupAttempted = false;
                    entity.outlineNextLookupTick = 0;
                }
                else if (entity.outlineLookupAttempted) {
                    hookOutlineComponents.insert(entity.outlineComponent);
                }
            }
            const ULONGLONG outlineLookupNow = GetTickCount64();

            bool gateStickyComponent = false;
            if (type == EntityType::Gate &&
                IsDBDOutlineComponent(entity.outlineComponent)) {
                const bool cachedForThisActor = cachedEntity != entityCache.end() &&
                    cachedEntity->second.entity.type == EntityType::Gate &&
                    cachedEntity->second.entity.outlineComponent == entity.outlineComponent;
                const bool liveLink = IsExitGateOutlineLinkedToOwner(outlineActor, entity.outlineComponent) ||
                    IsExitGateOutlineLinkedToOwner(actor, entity.outlineComponent);
                gateStickyComponent = cachedForThisActor || liveLink;
                if (gateStickyComponent) {
                    entity.outlineLookupAttempted = true;
                    entity.outlineNextLookupTick = outlineLookupNow + 1000;
                }
            }

            const bool canResolveOutlineForType = type == EntityType::Gate ||
                (g_fnActorGetComponentByClass && g_classOutlineUpdateStrategy &&
                    g_classDBDOutlineComponent);
            if (!gateStickyComponent &&
                !entity.outlineLookupAttempted &&
                outlineLookupNow >= entity.outlineNextLookupTick &&
                canResolveOutlineForType) {
                entity.outlineComponent = type == EntityType::Hook
                    ? QueryActorOutlineComponentForTypeUnique(outlineActor, type, hookOutlineComponents)
                    : QueryActorOutlineComponentForType(outlineActor, type);
                // Keep hook lookups unique. Gates must resolve through their Escape outline strategy.
                if (!IsDBDOutlineComponent(entity.outlineComponent) &&
                    type != EntityType::Locker && type != EntityType::Hook &&
                    type != EntityType::Gate)
                    entity.outlineComponent = QueryActorOutlineComponent(outlineActor);

                if (isPlayer && !IsDBDOutlineComponent(entity.outlineComponent)) {
                    entity.outlineComponent = QueryActorComponentByClass(actor, g_classDBDOutlineComponent);
                    if (!IsDBDOutlineComponent(entity.outlineComponent) && Memory::valid(localPlayerState)) {
                        const uintptr_t actorPlayerState = Memory::read<uintptr_t>(actor + Offsets::Pawn_PlayerState);
                        if (Memory::valid(actorPlayerState)) {
                            entity.outlineComponent = QueryActorComponentByClass(actorPlayerState, g_classDBDOutlineComponent);
                            if (IsDBDOutlineComponent(entity.outlineComponent))
                                entity.outlineActor = actorPlayerState;
                        }
                    }
                    else if (IsDBDOutlineComponent(entity.outlineComponent)) {
                        entity.outlineActor = actor;
                    }
                }

                if (!IsDBDOutlineComponent(entity.outlineComponent) &&
                    type != EntityType::Locker) {
                    std::vector<uintptr_t> candidates;
                    candidates.reserve(24);
                    candidates.push_back(Memory::read<uintptr_t>(actor + Offsets::Actor_Owner));
                    candidates.push_back(QueryActorRelationship(actor, g_fnActorGetParentActor));
                    candidates.push_back(QueryActorRelationship(actor, g_fnActorGetAttachParentActor));

                    uintptr_t childData = 0;
                    int childCount = 0;
                    if (ReadTArray(actor + Offsets::Actor_Children, childData, childCount, 16)) {
                        for (int childIndex = 0; childIndex < childCount; ++childIndex) {
                            const uintptr_t child = Memory::read<uintptr_t>(
                                childData + static_cast<uintptr_t>(childIndex) * sizeof(uintptr_t));
                            if (Memory::valid(child) && child != actor)
                                candidates.push_back(child);
                        }
                    }

                    if (type == EntityType::Gate) {
                        const bool cachedGateOutlineValid =
                            Memory::valid(cachedOutlineActor) &&
                            cachedOutlineActor != actor &&
                            IsEscapeDoorActor(cachedOutlineActor) &&
                            IsDBDOutlineComponent(entity.outlineComponent) &&
                            Memory::valid(entity.outlineComponent);

                        if (cachedGateOutlineValid) {
                            outlineActor = cachedOutlineActor;
                            entity.outlineActor = cachedOutlineActor;
                            gateEscapeDoorActors.insert(cachedOutlineActor);
                        }
                        else {
                            for (uintptr_t candidate : candidates) {
                                if (!Memory::valid(candidate) || candidate == actor) continue;
                                if (!IsEscapeDoorActor(candidate)) continue;
                                const uintptr_t escapeOutline =
                                    QueryActorOutlineComponentForType(candidate, EntityType::Gate);
                                if (!IsDBDOutlineComponent(escapeOutline)) continue;
                                outlineActor = candidate;
                                entity.outlineActor = candidate;
                                entity.outlineComponent = escapeOutline;
                                gateEscapeDoorActors.insert(candidate);
                                break;
                            }
                        }
                    }

                    for (int pass = 0; pass < 2 && !IsDBDOutlineComponent(entity.outlineComponent); ++pass) {
                        std::unordered_set<uintptr_t> testedCandidates;
                        testedCandidates.reserve(candidates.size());
                        for (uintptr_t candidate : candidates) {
                            if (!testedCandidates.insert(candidate).second) continue;
                            if (!Memory::valid(candidate) || candidate == actor || candidate == outlineActor)
                                continue;

                            const EntityType candidateClassType = ClassifyActorByClass(candidate);
                            const EntityType candidateStrategyType = ClassifyActorByOutlineStrategy(candidate);
                            const bool isGateEscapeDoor = type == EntityType::Gate &&
                                IsEscapeDoorActor(candidate);
                            const bool typeConflict = !isGateEscapeDoor &&
                                ((candidateClassType != EntityType::Count && candidateClassType != type) ||
                                    (candidateStrategyType != EntityType::Count && candidateStrategyType != type));
                            if (typeConflict) continue;

                            const bool exactTypeMatch = isGateEscapeDoor ||
                                candidateClassType == type || candidateStrategyType == type;
                            if ((pass == 0 && !exactTypeMatch) ||
                                (pass == 1 && exactTypeMatch))
                                continue;

                            uintptr_t candidateOutline = type == EntityType::Hook
                                ? QueryActorOutlineComponentForTypeUnique(candidate, type, hookOutlineComponents)
                                : QueryActorOutlineComponentForType(candidate, type);
                            // Do not accept a gate component unless its owning strategy is verified.
                            if (!IsDBDOutlineComponent(candidateOutline) &&
                                type != EntityType::Hook && type != EntityType::Gate)
                                candidateOutline = QueryActorOutlineComponent(candidate);
                            if (!IsDBDOutlineComponent(candidateOutline)) continue;
                            outlineActor = candidate;
                            entity.outlineActor = candidate;
                            entity.outlineComponent = candidateOutline;
                            if (type == EntityType::Hook)
                                hookOutlineComponents.insert(candidateOutline);
                            if (isGateEscapeDoor)
                                gateEscapeDoorActors.insert(candidate);
                            break;
                        }
                    }
                }
                entity.outlineLookupAttempted = IsDBDOutlineComponent(entity.outlineComponent);
                entity.outlineNextLookupTick = outlineLookupNow + 250;
                if (type == EntityType::Hook && IsDBDOutlineComponent(entity.outlineComponent))
                    hookOutlineComponents.insert(entity.outlineComponent);
            }

            uintptr_t component = Memory::read<uintptr_t>(actor + Offsets::RootComponent);
            entity.rootComponent = Memory::valid(component) ? component : 0;
            const bool isCharacter = type == EntityType::Killer || type == EntityType::Survivor;
            if (isCharacter) {
                const uintptr_t capsule = Memory::read<uintptr_t>(actor + Offsets::Character_CapsuleComponent);
                if (Memory::valid(capsule)) component = capsule;
            }

            SDK::FVector actorLocation{};
            const bool hasActorLocation = QueryActorWorldLocation(actor, actorLocation);
            SDK::FVector boundsOrigin{};
            SDK::FVector boundsExtent{};
            const bool hasBounds = QueryActorWorldBounds(actor, boundsOrigin, boundsExtent);

            SDK::FVector gateSwitchLocation{};
            bool hasGateSwitchLocation = false;
            bool hasCachedGatePosition = false;
            if (type == EntityType::Gate) {
                uintptr_t gateInteractor = 0;
                // The EscapeDoor often owns the interactor array even when the
                // GateFactory child is the actor used for ESP classification.
                if (Memory::valid(outlineActor) && outlineActor != actor)
                    gateInteractor = FindExitGateControlInteractor(outlineActor, &gateSwitchLocation);
                if (!Memory::valid(gateInteractor))
                    gateInteractor = FindExitGateControlInteractor(actor, &gateSwitchLocation);
                if (Memory::valid(gateInteractor) && gateSwitchLocation.IsSane()) {
                    hasGateSwitchLocation = true;
                    gateHasControlAnchor = true;
                    gateControlAnchorActors.insert(actor);
                    // The gate switch is a static world anchor. Once a valid anchor
                    // was found for this actor, keep it instead of following a
                    // different transient interactor returned by the component array.
                    if (cachedEntity != entityCache.end() &&
                        cachedEntity->second.hasGateControlAnchor &&
                        cachedEntity->second.entity.position.IsSane())
                        actorLocation = cachedEntity->second.entity.position;
                    else
                        actorLocation = gateSwitchLocation;
                }
                else {
                    // Interactor arrays can be absent for a scan or two while the
                    // level updates. Reuse the last confirmed switch position.
                    const ULONGLONG now = GetTickCount64();
                    const CachedEntity* bestCachedGate = nullptr;
                    for (const auto& cached : entityCache) {
                        const Entity& previous = cached.second.entity;
                        if (previous.type != EntityType::Gate ||
                            !cached.second.hasGateControlAnchor ||
                            !previous.position.IsSane() ||
                            now - cached.second.lastSeen > 2200)
                            continue;

                        const bool sameActor = cached.first == actor;
                        const bool sameOutlineActor = entity.outlineActor &&
                            previous.outlineActor == entity.outlineActor;
                        const bool sameOutlineComponent = entity.outlineComponent &&
                            previous.outlineComponent == entity.outlineComponent;
                        const bool sameRoot = entity.rootComponent &&
                            previous.rootComponent == entity.rootComponent;
                        if (!sameActor && !sameOutlineActor &&
                            !sameOutlineComponent && !sameRoot)
                            continue;

                        if (!bestCachedGate ||
                            cached.second.lastSeen > bestCachedGate->lastSeen)
                            bestCachedGate = &cached.second;
                    }
                    if (bestCachedGate) {
                        actorLocation = bestCachedGate->entity.position;
                        gateHasControlAnchor = true;
                        gateControlAnchorActors.insert(actor);
                        hasCachedGatePosition = true;
                    }
                }

                // Use the confirmed switch anchor for gate labels and distance checks.
                entity.labelTopOffset = 24.0f;
                entity.hasLabelTopOffset = true;
                // Keep the Gate entity when an interactor scan misses. The outline and text
// anchor are independent.
            }

            ComponentWorldTransform transform{};
            if (!hasActorLocation && !hasGateSwitchLocation && !hasCachedGatePosition) {
                const SDK::FVector componentLocation = ReadActorWorldPosition(actor, component, &transform);
                if (transform.hasPosition && componentLocation.IsSane()) {
                    actorLocation = componentLocation;
                }
                else if (hasBounds) {
                    actorLocation = boundsOrigin;
                }
                else {
                    return;
                }
            }

            if (!actorLocation.IsSane()) return;
            entity.hasGateControlAnchor = type == EntityType::Gate && gateHasControlAnchor;
            entity.position = actorLocation;
            entity.scale = transform.scale;
            entity.rotation = transform.rotation;
            entity.hasRotation = transform.hasRotation;
            if (hasBounds && boundsExtent.IsSane()) {
                entity.extent = boundsExtent;
                entity.worldBoundsOrigin = boundsOrigin;
                entity.hasWorldBounds = true;

                if (type != EntityType::Gate) {
                    const float rawTopOffset = boundsOrigin.Z + boundsExtent.Z - actorLocation.Z;
                    float maxTopOffset = 300.0f;
                    switch (type) {
                    case EntityType::Generator: maxTopOffset = 180.0f; break;
                    case EntityType::Pallet:    maxTopOffset = 140.0f; break;
                    case EntityType::Window:    maxTopOffset = 240.0f; break;
                    case EntityType::Hook:      maxTopOffset = 280.0f; break;
                    case EntityType::Totem:     maxTopOffset = 130.0f; break;
                    case EntityType::Trap:      maxTopOffset = 110.0f; break;
                    case EntityType::Hatch:     maxTopOffset = 130.0f; break;
                    case EntityType::Gate:      maxTopOffset = 280.0f; break;
                    case EntityType::Chest:     maxTopOffset = 160.0f; break;
                    case EntityType::Locker:    maxTopOffset = 240.0f; break;
                    case EntityType::Killer:
                    case EntityType::Survivor:  maxTopOffset = 240.0f; break;
                    default: break;
                    }
                    if (type == EntityType::Generator) {
                        entity.labelTopOffset = 65.0f;
                        entity.hasLabelTopOffset = true;
                    }
                    else if (std::isfinite(rawTopOffset) && rawTopOffset >= 10.0f &&
                        rawTopOffset <= maxTopOffset) {
                        entity.labelTopOffset = rawTopOffset + 5.0f;
                        entity.hasLabelTopOffset = true;
                    }
                }
            }
            if (isCharacter && Memory::valid(component)) {
                const float halfHeight = Memory::read<float>(component + Offsets::Capsule_HalfHeight);
                const float radius = Memory::read<float>(component + Offsets::Capsule_Radius);
                if (std::isfinite(halfHeight) && std::isfinite(radius) &&
                    halfHeight >= 35.0f && halfHeight <= 180.0f && radius >= 15.0f && radius <= 90.0f) {
                    entity.extent = SDK::FVector(radius, radius, halfHeight);
                    entity.worldBoundsOrigin = actorLocation;
                    entity.hasWorldBounds = true;
                    entity.labelTopOffset = halfHeight + 7.0f;
                    entity.hasLabelTopOffset = true;
                }
            }

            if (type == EntityType::Gate && mergeGateEntityIntoList(entity)) {
                // Cache both aliases, but emit only one label for each physical gate.
                used.insert(actor);
                entityCache[actor] = { entity, GetTickCount64(), gateHasControlAnchor };
                return;
            }
            if (type != EntityType::Gate && IsDuplicateEntity(entity, list)) {
                discardDuplicateActor(actor);
                return;
            }

            list.push_back(entity);
            used.insert(actor);
            entityCache[actor] = { entity, GetTickCount64(), gateHasControlAnchor };
            };
        auto add_array = [&](uintptr_t arrayAddress, EntityType type, int maxCount = 2000) {
            uintptr_t data = 0;
            int count = 0;
            if (!ReadTArray(arrayAddress, data, count, maxCount)) return;
            for (int i = 0; i < count; ++i) {
                const uintptr_t actor = Memory::read<uintptr_t>(data + static_cast<uintptr_t>(i) * 0x8);
                add_actor(actor, type);
            }
            };

        uintptr_t playerStatesData = 0;
        int playerStatesCount = 0;
        std::unordered_set<uintptr_t> seenPlayerStates;
        seenPlayerStates.reserve(8);
        if (ReadTArray(game_state + Offsets::GameState_PlayerArray, playerStatesData, playerStatesCount, 32)) {
            for (int i = 0; i < playerStatesCount; ++i) {
                const uintptr_t playerState = Memory::read<uintptr_t>(playerStatesData + static_cast<uintptr_t>(i) * 0x8);
                if (!Memory::valid(playerState)) continue;
                if (playerState == localPlayerState) continue;
                const uintptr_t pawn = Memory::read<uintptr_t>(playerState + Offsets::PlayerState_PawnPrivate);
                if (!Memory::valid(pawn) || pawn == local_pawn) continue;
                if (Memory::read<uintptr_t>(pawn + Offsets::Pawn_PlayerState) != playerState)
                    continue;
                if (!seenPlayerStates.insert(playerState).second) continue;

                EntityType playerType = ClassifyPlayerActorByClass(pawn);
                if (playerType != EntityType::Killer && playerType != EntityType::Survivor) {
                    const uint8_t role = Memory::read<uint8_t>(playerState + Offsets::GameRole);
                    if (role == 1) playerType = EntityType::Killer;
                    else if (role == 2) playerType = EntityType::Survivor;
                }
                if (playerType == EntityType::Killer || playerType == EntityType::Survivor)
                    add_actor(pawn, playerType);
            }
        }

        std::vector<uintptr_t> levels;
        levels.reserve(32);
        levels.push_back(persistent_level);

        uintptr_t levelsData = 0;
        int levelsCount = 0;
        if (ReadTArray(uworld + Offsets::WorldLevels, levelsData, levelsCount, 256)) {
            for (int i = 0; i < levelsCount; ++i) {
                const uintptr_t level = Memory::read<uintptr_t>(levelsData + static_cast<uintptr_t>(i) * 0x8);
                if (!Memory::valid(level)) continue;
                if (std::find(levels.begin(), levels.end(), level) == levels.end())
                    levels.push_back(level);
            }
        }

        add_array(game_state + Offsets::GameState_Generators, EntityType::Generator);
        add_array(game_state + Offsets::GameState_Pallets, EntityType::Pallet);

        const uintptr_t slasherActor = Memory::read<uintptr_t>(game_state + Offsets::GameState_Slasher);
        if (Memory::valid(slasherActor) && slasherActor != local_pawn) {
            const uintptr_t slasherPlayerState = Memory::read<uintptr_t>(slasherActor + Offsets::Pawn_PlayerState);
            if (slasherPlayerState != localPlayerState &&
                (!Memory::valid(slasherPlayerState) || seenPlayerStates.insert(slasherPlayerState).second))
                add_actor(slasherActor, EntityType::Killer);
        }

        std::unordered_set<uintptr_t> authoritativeTrapActors;
        authoritativeTrapActors.reserve(64);
        uintptr_t trapData = 0;
        int trapCount = 0;
        if (ReadTArray(game_state + Offsets::GameState_Traps, trapData, trapCount, 512)) {
            for (int i = 0; i < trapCount; ++i) {
                const uintptr_t trapActor = Memory::read<uintptr_t>(
                    trapData + static_cast<uintptr_t>(i) * sizeof(uintptr_t));
                if (!Memory::valid(trapActor) || used.find(trapActor) != used.end()) continue;

                if (IsGateRelatedActor(trapActor) || IsEscapeDoorActor(trapActor) ||
                    !IsConcreteTrapActor(trapActor, true))
                    continue;

                authoritativeTrapActors.insert(trapActor);
                add_actor(trapActor, EntityType::Trap);
            }
        }

        for (const uintptr_t level : levels) {
            uintptr_t actorsData = 0;
            int actorsCount = 0;
            if (!ReadTArray(level + Offsets::ActorArray, actorsData, actorsCount, 65536)) continue;

            for (int i = 0; i < actorsCount; ++i) {
                const uintptr_t actor = Memory::read<uintptr_t>(actorsData + static_cast<uintptr_t>(i) * 0x8);
                if (!Memory::valid(actor) || actor == local_pawn || used.find(actor) != used.end()) continue;

                if (IsGateFactoryActor(actor)) {
                    // Use GateFactory as the authoritative owner instead of transient door/switch actors.
                    for (uint8_t gateIndex = 0; gateIndex < 2; ++gateIndex) {
                        const uintptr_t gateActor = QueryGateFactoryGate(actor, gateIndex);
                        if (!Memory::valid(gateActor)) continue;
                        // Validate the reflected return before treating it as a
                        // gate. GetGate can return null for an unused enum value,
                        // and a valid UObject pointer alone does not prove that it
                        // is an actor belonging to an exit gate.
                        if (!Memory::valid(gateActor) || IsGateFactoryActor(gateActor))
                            continue;

                        const uintptr_t gateRoot = Memory::read<uintptr_t>(
                            gateActor + Offsets::RootComponent);
                        SDK::FVector gateRootPosition{};
                        bool hasActorTransform = false;
                        if (Memory::valid(gateRoot)) {
                            gateRootPosition = Memory::read<SDK::FVector>(
                                gateRoot + Offsets::ComponentToWorld_Translation);
                            hasActorTransform = gateRootPosition.IsSane();
                        }
                        const bool hasGateIdentity = IsEscapeDoorActor(gateActor) ||
                            IsGateRelatedActor(gateActor) ||
                            ClassifyActorByClass(gateActor) == EntityType::Gate ||
                            HasExitGateControlInteraction(gateActor) ||
                            IsDBDOutlineComponent(
                                QueryActorOutlineComponentForType(gateActor, EntityType::Gate));

                        // GetGate() is a typed GateFactory accessor. Accept a
                        // name-unrecognized result only when it is also a live
                        // actor with a sane root transform; a random UObject or
                        // stale function result must not become an ESP entity.
                        if (hasGateIdentity || hasActorTransform)
                            add_actor(gateActor, EntityType::Gate);
                    }
                    continue;
                }

                EntityType type = ClassifyActorByClass(actor);
                const bool nativeMeatHook = IsMeatHookActor(actor);
                const bool hasMeatHookStrategy =
                    ClassifyActorByOutlineStrategy(actor) == EntityType::Hook;
                if (nativeMeatHook || hasMeatHookStrategy)
                    type = EntityType::Hook;
                if (type == EntityType::Killer || type == EntityType::Survivor)
                    continue;

                if (type == EntityType::Trap && !IsConcreteTrapActor(actor, false))
                    type = EntityType::Count;
                if (type == EntityType::Trap)
                    authoritativeTrapActors.insert(actor);

                if (type != EntityType::Count)
                    add_actor(actor, type);
            }
        }

        const ULONGLONG cacheNow = GetTickCount64();

        // Keep the cache entry while its strategy still references the cached outline component.
        auto gateEntityHasLiveOutline = [](const Entity& gate) -> bool {
            if (gate.type != EntityType::Gate ||
                !IsDBDOutlineComponent(gate.outlineComponent))
                return false;

            return IsExitGateOutlineLinkedToOwner(gate.outlineActor, gate.outlineComponent) ||
                IsExitGateOutlineLinkedToOwner(gate.actor, gate.outlineComponent);
            };

        auto refreshGateEntityOutline = [&](Entity& gate) -> bool {
            if (gate.type != EntityType::Gate)
                return false;
            if (gateEntityHasLiveOutline(gate))
                return true;

            const uintptr_t owners[] = { gate.outlineActor, gate.actor };
            for (const uintptr_t owner : owners) {
                if (!Memory::valid(owner))
                    continue;
                uintptr_t replacement = QueryActorOutlineComponentForType(owner, EntityType::Gate);
                // Accept a strategy when it links to the exact component, even if its class is generic.
                if (!IsDBDOutlineComponent(replacement)) {
                    const uintptr_t linked = QueryActorOutlineStrategy(owner, 0);
                    if (Memory::valid(linked) && IsOutlineUpdateStrategyComponent(linked)) {
                        const uintptr_t candidate = Memory::read<uintptr_t>(
                            linked + Offsets::OutlineStrategy_OutlineComponent);
                        if (IsDBDOutlineComponent(candidate))
                            replacement = candidate;
                    }
                }
                if (!IsDBDOutlineComponent(replacement))
                    continue;
                gate.outlineComponent = replacement;
                if (owner != gate.actor)
                    gate.outlineActor = owner;
                return true;
            }
            return false;
            };

        for (auto it = entityCache.begin(); it != entityCache.end();) {
            if (it->second.entity.type == EntityType::Trap &&
                authoritativeTrapActors.find(it->first) == authoritativeTrapActors.end()) {
                releaseOutlineState(it->second.entity.outlineComponent, it->first);
                it = entityCache.erase(it);
                continue;
            }

            if (it->second.entity.type == EntityType::Pallet && IsPalletDestroyed(it->first)) {
                releaseOutlineState(it->second.entity.outlineComponent, it->first);
                it = entityCache.erase(it);
                continue;
            }

            if (it->second.entity.type == EntityType::Generator &&
                IsGeneratorFullyRepaired(it->first)) {
                releaseOutlineState(it->second.entity.outlineComponent, it->first);
                it = entityCache.erase(it);
                continue;
            }

            if (it->second.entity.type == EntityType::Chest && ShouldHideSearchedChest(it->first)) {
                releaseOutlineState(it->second.entity.outlineComponent, it->first);
                it = entityCache.erase(it);
                continue;
            }
            if (it->second.entity.type == EntityType::Totem && config::g_totemHexOnly &&
                !IsHexTotemActor(it->first)) {
                releaseOutlineState(it->second.entity.outlineComponent, it->first);
                it = entityCache.erase(it);
                continue;
            }

            const bool cachedPlayer = it->second.entity.type == EntityType::Killer ||
                it->second.entity.type == EntityType::Survivor;
            if (cachedPlayer && used.find(it->first) == used.end()) {
                releaseOutlineState(it->second.entity.outlineComponent, it->first);
                it = entityCache.erase(it);
                continue;
            }

            if (used.find(it->first) == used.end()) {
                if (it->second.entity.type == EntityType::Survivor &&
                    IsSurvivorEliminated(it->first)) {
                    releaseOutlineState(it->second.entity.outlineComponent, it->first);
                    it = entityCache.erase(it);
                    continue;
                }
                if (it->second.entity.type == EntityType::Hook &&
                    IsMeatHookBroken(it->first)) {
                    releaseOutlineState(it->second.entity.outlineComponent, it->first);
                    it = entityCache.erase(it);
                    continue;
                }
            }

            const ULONGLONG age = cacheNow - it->second.lastSeen;
            const bool isGate = it->second.entity.type == EntityType::Gate;
            const bool gateStillBacked = isGate &&
                refreshGateEntityOutline(it->second.entity);
            const bool gateOwnerAlive = isGate &&
                (Memory::valid(it->first) ||
                    Memory::valid(it->second.entity.outlineActor));
            // Retain a gate while either known owner is valid; resetWorld() clears the cache on travel.
            if ((!Memory::valid(it->first) && !gateOwnerAlive) ||
                (age > 650 && !gateStillBacked && !gateOwnerAlive)) {
                releaseOutlineState(it->second.entity.outlineComponent, it->first);
                it = entityCache.erase(it);
                continue;
            }
            if (gateStillBacked || gateOwnerAlive)
                it->second.lastSeen = cacheNow;
            if (used.insert(it->first).second) {
                if (it->second.entity.type == EntityType::Gate) {
                    // A cached Gate may be the preferred switch anchor even when
                    // the current actor-array pass discovered its EscapeDoor first.
                    mergeGateEntityIntoList(it->second.entity);
                    bool alreadyRepresented = false;
                    for (const Entity& current : list) {
                        if (sameGateEntity(it->second.entity, current)) {
                            alreadyRepresented = true;
                            break;
                        }
                    }
                    if (!alreadyRepresented)
                        list.push_back(it->second.entity);
                }
                else {
                    const bool hasSameTypeParent = it->second.entity.type != EntityType::Hook &&
                        HasSameTypeParentActor(it->first, it->second.entity.type, &used);
                    const bool hookOwnOutline = it->second.entity.type == EntityType::Hook &&
                        IsDBDOutlineComponent(
                            QueryActorOutlineComponentForType(it->first, EntityType::Hook));
                    if ((hookOwnOutline || !hasSameTypeParent) &&
                        !IsDuplicateEntity(it->second.entity, list))
                        list.push_back(it->second.entity);
                    else {
                        releaseOutlineState(it->second.entity.outlineComponent, it->first);
                        it = entityCache.erase(it);
                        continue;
                    }
                }
            }
            ++it;
        }

        std::unordered_set<uintptr_t> processedOutlineComponents;
        processedOutlineComponents.reserve(list.size());
        std::vector<const Entity*> outlineTargets;
        outlineTargets.reserve(list.size());
        std::unordered_map<uintptr_t, size_t> outlineTargetByComponent;
        outlineTargetByComponent.reserve(list.size());
        std::unordered_map<const Entity*, uintptr_t> outlineTargetComponents;
        outlineTargetComponents.reserve(list.size());

        auto outlineTargetPriority = [&](const Entity& entity) {
            if (entity.type == EntityType::Gate &&
                Memory::valid(entity.outlineActor) &&
                entity.outlineActor != entity.actor &&
                IsEscapeDoorActor(entity.outlineActor))
                return 3;
            return (entity.outlineActor && entity.outlineActor == entity.actor) ? 2 : 0;
            };

        for (const Entity& entity : list) {
            const int typeIndex = static_cast<int>(entity.type);
            if (typeIndex < 0 || typeIndex >= static_cast<int>(EntityType::Count) ||
                !Memory::valid(entity.actor) || !entity.position.IsSane())
                continue;

            uintptr_t outlineComp = IsDBDOutlineComponent(entity.outlineComponent)
                ? entity.outlineComponent : 0;

            if (entity.type == EntityType::Gate) {
                // Pin each physical gate to its first active outline component.
                const OutlineState* lockedGateState = nullptr;
                float bestGateMatch = (std::numeric_limits<float>::max)();
                for (const auto& gateState : outlineStates) {
                    const OutlineState& cachedState = gateState.second;
                    const uintptr_t cachedComponent = gateState.first;
                    if (cachedState.type != EntityType::Gate || !cachedState.active ||
                        !Memory::valid(cachedComponent) || !IsDBDOutlineComponent(cachedComponent))
                        continue;

                    const bool liveOwnerLink =
                        IsExitGateOutlineLinkedToOwner(cachedState.outlineActor, cachedComponent) ||
                        IsExitGateOutlineLinkedToOwner(cachedState.entityActor, cachedComponent);
                    const bool sameKnownGate =
                        (cachedState.entityActor && cachedState.entityActor == entity.actor) ||
                        (cachedState.outlineActor && cachedState.outlineActor == entity.outlineActor) ||
                        (cachedState.gateRootComponent && cachedState.gateRootComponent == entity.rootComponent);
                    if (!liveOwnerLink && !sameKnownGate) continue;

                    float matchScore = (std::numeric_limits<float>::max)();
                    if (cachedState.entityActor && cachedState.entityActor == entity.actor)
                        matchScore = 0.0f;
                    else if (cachedState.outlineActor && cachedState.outlineActor == entity.outlineActor)
                        matchScore = 1.0f;
                    else if (cachedState.gateRootComponent &&
                        cachedState.gateRootComponent == entity.rootComponent)
                        matchScore = 2.0f;
                    // Require actor, outline, or root identity to confirm ownership. Use proximity
// only as a label fallback.

                    if (matchScore == (std::numeric_limits<float>::max)()) continue;

                    if (!lockedGateState || matchScore < bestGateMatch ||
                        (matchScore == bestGateMatch && cachedComponent <
                            (lockedGateState ? lockedGateState->component : (std::numeric_limits<uintptr_t>::max)()))) {
                        lockedGateState = &cachedState;
                        bestGateMatch = matchScore;
                        outlineComp = cachedComponent;
                    }
                }
            }
            if (!outlineComp)
                continue;

            processedOutlineComponents.insert(outlineComp);
            const auto existing = outlineTargetByComponent.find(outlineComp);
            if (existing == outlineTargetByComponent.end()) {
                outlineTargetByComponent.emplace(outlineComp, outlineTargets.size());
                outlineTargets.push_back(&entity);
                outlineTargetComponents[&entity] = outlineComp;
            }
            else {
                const Entity* current = outlineTargets[existing->second];
                if (outlineTargetPriority(entity) > outlineTargetPriority(*current)) {
                    outlineTargets[existing->second] = &entity;
                    outlineTargetComponents.erase(current);
                    outlineTargetComponents[&entity] = outlineComp;
                }
            }
        }

        for (const Entity* entityPtr : outlineTargets) {
            if (!entityPtr) continue;
            const Entity& entity = *entityPtr;
            const int typeIndex = static_cast<int>(entity.type);
            const ChamConfig& cfg = config::chams[typeIndex];
            const float distanceCm = entity.position.Distance(view.Location);
            const float maxDistanceMeters = (std::clamp)(
                config::g_espDistanceMeters[static_cast<size_t>(typeIndex)], 5.0f, 500.0f);
            const int playerDistanceSlot = config::PlayerDistanceSlot(entity.type);
            const bool applyDistanceLimit = playerDistanceSlot < 0 ||
                config::g_playerDistanceEnabled[static_cast<size_t>(playerDistanceSlot)];
            const bool withinDistance = std::isfinite(distanceCm) &&
                (!applyDistanceLimit || distanceCm <= maxDistanceMeters * 100.0f);
            const bool totemAllowed = entity.type != EntityType::Totem ||
                !config::g_totemHexOnly || IsHexTotemActor(entity.actor);
            const bool playerCategoryEnabled = playerDistanceSlot < 0 ||
                config::g_playerEspEnabled[static_cast<size_t>(playerDistanceSlot)];
            const bool shouldBeVisible = config::g_espEnabled && playerCategoryEnabled &&
                cfg.enabled && withinDistance && totemAllowed;

            const auto selectedComponent = outlineTargetComponents.find(&entity);
            const uintptr_t outlineCompKey = selectedComponent != outlineTargetComponents.end()
                ? selectedComponent->second : 0;
            if (!outlineCompKey) continue;

            OutlineState& state = outlineStates[outlineCompKey];
            if (entity.type != EntityType::Gate || !state.active ||
                !Memory::valid(state.entityActor))
                state.entityActor = entity.actor;
            state.type = entity.type;
            if (entity.type == EntityType::Gate) {
                if (!Memory::valid(state.gateRootComponent) &&
                    Memory::valid(entity.rootComponent))
                    state.gateRootComponent = entity.rootComponent;
                if (entity.position.IsSane())
                    state.gateAnchorPosition = entity.position;
            }
            state.lastSeenTick = GetTickCount64();
            if (shouldBeVisible) {
                uintptr_t outlineActor = Memory::valid(entity.outlineActor)
                    ? entity.outlineActor : entity.actor;
                if (entity.type == EntityType::Gate && state.active &&
                    state.component == outlineCompKey &&
                    Memory::valid(state.outlineActor)) {
                    outlineActor = state.outlineActor;
                }
                const std::array<uint8_t, 4> color = {
                    static_cast<uint8_t>((std::clamp)(cfg.color[0], 0.0f, 1.0f) * 255.0f),
                    static_cast<uint8_t>((std::clamp)(cfg.color[1], 0.0f, 1.0f) * 255.0f),
                    static_cast<uint8_t>((std::clamp)(cfg.color[2], 0.0f, 1.0f) * 255.0f),
                    static_cast<uint8_t>((std::clamp)(cfg.color[3], 0.0f, 1.0f) * 255.0f)
                };

                const bool gateComponentLocked = entity.type == EntityType::Gate &&
                    state.active && state.component &&
                    IsDBDOutlineComponent(state.component) &&
                    (IsExitGateOutlineLinkedToOwner(state.outlineActor, state.component) ||
                        IsExitGateOutlineLinkedToOwner(outlineActor, state.component) ||
                        IsExitGateOutlineLinkedToOwner(entity.actor, state.component));

                const bool actorChanged = state.outlineActor != outlineActor;
                const bool componentChanged = !gateComponentLocked &&
                    state.component != outlineCompKey;
                const bool colorChanged = state.color != color;
                // Restore the override record if the component is still active.
                const bool overrideMissing = !IsComponentStillOverridden(outlineCompKey);

                if (!state.active || componentChanged || actorChanged || colorChanged || overrideMissing) {
                    const bool sameInitializedComponent = state.initialized &&
                        !componentChanged && state.component == outlineCompKey;
                    const bool startFadeIn = componentChanged || !state.active;
                    // Initialize the outline as visible; do not restart its native transition during scans.
                    const float initialFade = 1.0f;
                    bool queued = false;
                    // When only the actor changes, move the override without restarting Fade.
                    if (state.component && componentChanged &&
                        !hasOtherActiveOutlineOwner(state.component, entity.actor)) {
                        ClearEngineOutlineOverride(state.component);
                        RestoreOutlineStrategyColor(
                            state.outlineActor ? state.outlineActor : entity.actor,
                            state.component, true);
                        if (state.active && Memory::valid(state.component))
                            SetEngineOutlineFade(state.outlineActor ? state.outlineActor : entity.actor,
                                state.component, 0.0f);
                    }

                    if (entity.type == EntityType::Gate) {
                        // Initialize the exact gate strategy/component pair once. Generic refreshes
// restart the native transition.
                        uintptr_t resolvedGateOwner = 0;
                        queued = ApplyExitGateAura(
                            outlineActor, entity.actor, outlineCompKey,
                            cfg.color, &resolvedGateOwner);
                        if (Memory::valid(resolvedGateOwner))
                            outlineActor = resolvedGateOwner;
                        if (!queued && state.active && state.component == outlineCompKey &&
                            IsComponentStillOverridden(outlineCompKey))
                            queued = true; // Preserve a valid pin during a transient scan miss.
                    }
                    else {
                        // Non-gate targets use the generic queue; ApplyExitGateAura owns gate registration.
                        SetEngineOutlineOverride(outlineActor, outlineCompKey,
                            cfg.color, initialFade, entity.type);
                        const bool refreshComponent = !sameInitializedComponent;
                        queued = SetEngineOutline(outlineActor, outlineCompKey,
                            cfg.color, initialFade, refreshComponent);
                    }
                    state.outlineActor = outlineActor;
                    state.component = outlineCompKey;
                    state.color = color;
                    state.active = queued;
                    state.fadeIntensity = initialFade;
                    state.fadeUpdateTick = GetTickCount64();
                    if (queued) state.initialized = true;
                    if (componentChanged) state.initialized = queued;
                }

                if (state.active && entity.type != EntityType::Gate &&
                    state.fadeIntensity < 1.0f) {
                    const ULONGLONG fadeNow = GetTickCount64();
                    const ULONGLONG elapsed = state.fadeUpdateTick ? fadeNow - state.fadeUpdateTick : 0;
                    state.fadeUpdateTick = fadeNow;
                    state.fadeIntensity = (std::min)(1.0f,
                        state.fadeIntensity + static_cast<float>(elapsed) / 160.0f);
                    SetEngineOutlineFade(outlineActor, outlineCompKey, state.fadeIntensity);
                }
            }
            else {
                const uintptr_t outlineActor = Memory::valid(entity.outlineActor)
                    ? entity.outlineActor : entity.actor;
                if (state.active && Memory::valid(state.component)) {
                    const uintptr_t activeComponent = state.component;
                    const uintptr_t activeActor = Memory::valid(state.outlineActor)
                        ? state.outlineActor : outlineActor;
                    if (entity.type == EntityType::Gate) {
                        // No animated fade for gates: clear once when the user
                        // disables this entity type or moves beyond its range.
                        SetEngineOutlineFade(activeActor, activeComponent, 0.0f);
                        if (!hasOtherActiveOutlineOwner(activeComponent, entity.actor)) {
                            ClearEngineOutlineOverride(activeComponent);
                            RestoreOutlineStrategyColor(activeActor, activeComponent, true);
                        }
                        state.fadeIntensity = 0.0f;
                        state.active = false;
                        state.initialized = false;
                    }
                    else {
                        const ULONGLONG fadeNow = GetTickCount64();
                        const ULONGLONG elapsed = state.fadeUpdateTick ? fadeNow - state.fadeUpdateTick : 0;
                        state.fadeUpdateTick = fadeNow;
                        state.fadeIntensity = (std::max)(0.0f,
                            state.fadeIntensity - static_cast<float>(elapsed) / 160.0f);
                        SetEngineOutlineFade(activeActor, activeComponent, state.fadeIntensity);
                        if (state.fadeIntensity <= 0.001f) {
                            if (!hasOtherActiveOutlineOwner(activeComponent, entity.actor)) {
                                ClearEngineOutlineOverride(activeComponent);
                                RestoreOutlineStrategyColor(activeActor, activeComponent, true);
                            }
                            state.active = false;
                            state.initialized = false;
                        }
                    }
                }
            }
        }

        const ULONGLONG outlineCleanupNow = GetTickCount64();
        for (auto it = outlineStates.begin(); it != outlineStates.end();) {
            const uintptr_t component = it->first;
            const bool componentStillOwned = component &&
                processedOutlineComponents.find(component) != processedOutlineComponents.end();

            if (componentStillOwned) {
                if (!Memory::valid(component)) {
                    it = outlineStates.erase(it);
                    continue;
                }
                it->second.lastSeenTick = outlineCleanupNow;
                ++it;
                continue;
            }

            const ULONGLONG missingGraceMs =
                it->second.type == EntityType::Gate ? 5000 : 650;
            const bool notSeenForGracePeriod = it->second.lastSeenTick != 0 &&
                outlineCleanupNow - it->second.lastSeenTick > missingGraceMs;
            const bool componentInvalid = !Memory::valid(component);
            if (componentInvalid) {
                it = outlineStates.erase(it);
                continue;
            }

            // Keep an active gate override while its component and at least one known owner remain valid.
            bool gateStrategyStillLinked = false;
            if (it->second.type == EntityType::Gate && it->second.active &&
                IsDBDOutlineComponent(component)) {
                EngineOutlineOverride pinned{};
                {
                    std::lock_guard<std::mutex> lock(g_engineOutlineOverrideMutex);
                    const auto overrideIt = g_engineOutlineOverrides.find(component);
                    if (overrideIt != g_engineOutlineOverrides.end() &&
                        overrideIt->second.type == EntityType::Gate)
                        pinned = overrideIt->second;
                }
                const uintptr_t strategy = pinned.strategy;
                gateStrategyStillLinked = Memory::valid(strategy) &&
                    IsOutlineUpdateStrategyComponent(strategy) &&
                    Memory::read<uintptr_t>(
                        strategy + Offsets::OutlineStrategy_OutlineComponent) == component;
            }
            if (it->second.type == EntityType::Gate && it->second.active &&
                IsDBDOutlineComponent(component) &&
                (gateStrategyStillLinked || Memory::valid(it->second.outlineActor) ||
                    Memory::valid(it->second.entityActor))) {
                it->second.lastSeenTick = outlineCleanupNow;
                ++it;
                continue;
            }

            if (notSeenForGracePeriod) {
                // Preserve shared component state while another Gate actor references it.
                if (hasOtherActiveOutlineOwner(component, it->second.entityActor)) {
                    ++it;
                    continue;
                }
                if (it->second.active)
                    SetEngineOutlineFade(it->second.outlineActor
                        ? it->second.outlineActor : component, component, 0.0f);
                RestoreOutlineStrategyColor(it->second.outlineActor
                    ? it->second.outlineActor : component, component, true);
                ClearEngineOutlineOverride(component);
                it = outlineStates.erase(it);
            }
            else {
                ++it;
            }
        }

        if (!globals.unloading.load(std::memory_order_acquire)) {
            std::vector<std::pair<uintptr_t, EngineOutlineOverride>> active;
            {
                std::lock_guard<std::mutex> lock(g_engineOutlineOverrideMutex);
                active.reserve(g_engineOutlineOverrides.size());
                for (const auto& entry : g_engineOutlineOverrides)
                    active.push_back(entry);
            }
            for (const auto& entry : active) {
                const uintptr_t component = entry.first;
                const EngineOutlineOverride& state = entry.second;
                if (state.type == EntityType::Gate ||
                    !Memory::valid(state.actor) || !Memory::valid(component) ||
                    !IsDBDOutlineComponent(component))
                    continue;
                // Gate strategy colors are pinned only from the game-thread camera
                // callback; writing them from this worker can race the gate update.
                ApplyOutlineStrategyColor(state.actor, component, state.color);
            }
        }

        std::array<int, static_cast<size_t>(EntityType::Count)> currentCounts{};
        std::array<int, static_cast<size_t>(EntityType::Count)> currentOutlineCounts{};
        for (const Entity& entity : list) {
            const int typeIndex = static_cast<int>(entity.type);
            if (typeIndex >= 0 && typeIndex < static_cast<int>(EntityType::Count)) {
                const size_t index = static_cast<size_t>(typeIndex);
                ++currentCounts[index];
                if (Memory::valid(entity.outlineComponent) &&
                    IsDBDOutlineComponent(entity.outlineComponent))
                    ++currentOutlineCounts[index];
            }
        }
        for (size_t i = 0; i < currentCounts.size(); ++i) {
            config::g_entityCounts[i].store(currentCounts[i]);
            config::g_outlineComponentCounts[i].store(currentOutlineCounts[i]);
        }

        {
            std::lock_guard<std::mutex> lock(g_state_mutex);
            if (global::m_cheat) global::m_cheat->entities = std::move(list);
        }
    }

    for (const auto& entry : outlineStates) {
        if (!entry.second.active || !Memory::valid(entry.second.component)) continue;
        SetEngineOutlineFade(entry.second.outlineActor ? entry.second.outlineActor : entry.first, entry.second.component, 0.0f);
    }
    ClearEntitySnapshot();
    return 0;
}

struct SkillCheckInteractionSnapshot {
    uint8_t IsActive = 0;
    uint8_t Pad01[3]{};
    float HitAreaStart = 0.0f;
    float HitAreaLength = 0.0f;
    float BonusAreaLength = 0.0f;
    float Progress = 0.0f;
    uint8_t IsHexed = 0;
    uint8_t Pad15[3]{};
    int32_t XOffset = 0;
    int32_t YOffset = 0;
};
static_assert(sizeof(SkillCheckInteractionSnapshot) == 0x20, "Skill-check data layout mismatch");

struct AutoSkillCheckRuntime {
    uintptr_t PlayerState = 0;
    int32_t SkillCheckCount = -1;
    float PreviousProgress = -1.0f;
    float ProgressPerSecond = 0.0f;
    ULONGLONG PreviousSampleMs = 0;
    bool WasActive = false;
    bool InputSent = false;
};

inline float NormalizeSkillCheckProgress(float value) {
    value = std::fmod(value, 1.0f);
    if (value < 0.0f) value += 1.0f;
    return value;
}

inline bool IsGameWindowForeground() {
    HWND foreground = GetForegroundWindow();
    if (!foreground) return false;
    DWORD foregroundPid = 0;
    GetWindowThreadProcessId(foreground, &foregroundPid);
    return foregroundPid == GetCurrentProcessId();
}

inline bool SendSkillCheckKeyTap(int virtualKey) {
    if (virtualKey <= 0 || virtualKey >= 256 || !IsGameWindowForeground())
        return false;

    INPUT down{};
    INPUT up{};
    DWORD mouseDownFlag = 0;
    DWORD mouseUpFlag = 0;
    DWORD mouseData = 0;
    const bool mouseButton = virtualKey == VK_LBUTTON || virtualKey == VK_RBUTTON ||
        virtualKey == VK_MBUTTON || virtualKey == VK_XBUTTON1 || virtualKey == VK_XBUTTON2;

    if (mouseButton) {
        down.type = INPUT_MOUSE;
        up.type = INPUT_MOUSE;
        switch (virtualKey) {
        case VK_LBUTTON: mouseDownFlag = MOUSEEVENTF_LEFTDOWN; mouseUpFlag = MOUSEEVENTF_LEFTUP; break;
        case VK_RBUTTON: mouseDownFlag = MOUSEEVENTF_RIGHTDOWN; mouseUpFlag = MOUSEEVENTF_RIGHTUP; break;
        case VK_MBUTTON: mouseDownFlag = MOUSEEVENTF_MIDDLEDOWN; mouseUpFlag = MOUSEEVENTF_MIDDLEUP; break;
        case VK_XBUTTON1: mouseDownFlag = MOUSEEVENTF_XDOWN; mouseUpFlag = MOUSEEVENTF_XUP; mouseData = XBUTTON1; break;
        case VK_XBUTTON2: mouseDownFlag = MOUSEEVENTF_XDOWN; mouseUpFlag = MOUSEEVENTF_XUP; mouseData = XBUTTON2; break;
        default: return false;
        }
        down.mi.dwFlags = mouseDownFlag;
        up.mi.dwFlags = mouseUpFlag;
        down.mi.mouseData = mouseData;
        up.mi.mouseData = mouseData;
    }
    else {
        down.type = INPUT_KEYBOARD;
        down.ki.wVk = static_cast<WORD>(virtualKey);
        up = down;
        up.ki.dwFlags = KEYEVENTF_KEYUP;
    }

    if (SendInput(1, &down, sizeof(INPUT)) != 1)
        return false;

    Sleep(8);
    if (SendInput(1, &up, sizeof(INPUT)) == 1)
        return true;

    if (up.type == INPUT_MOUSE) {
        INPUT release = up;
        SendInput(1, &release, sizeof(INPUT));
    }
    else {
        INPUT release = up;
        SendInput(1, &release, sizeof(INPUT));
    }
    return false;
}

inline void ResetAutoSkillCheckRuntime(AutoSkillCheckRuntime& state) {
    state = {};
    state.SkillCheckCount = -1;
    state.PreviousProgress = -1.0f;
    config::g_skillCheckStatus = config::g_autoSkillCheck ? 1 : 0;
}

inline void TickAutoSkillCheck(uintptr_t pawn, AutoSkillCheckRuntime& state) {
    if (!config::g_autoSkillCheck) {
        ResetAutoSkillCheckRuntime(state);
        return;
    }

    const uintptr_t playerState = Memory::read<uintptr_t>(pawn + Offsets::Pawn_PlayerState);
    if (!Memory::valid(playerState)) {
        config::g_skillCheckStatus = 5;
        state.WasActive = false;
        state.InputSent = false;
        state.PreviousProgress = -1.0f;
        return;
    }

    const SkillCheckInteractionSnapshot data = Memory::read<SkillCheckInteractionSnapshot>(
        playerState + Offsets::PlayerState_SkillCheckData);

    if (data.IsActive == 0) {
        state.PlayerState = playerState;
        state.WasActive = false;
        state.InputSent = false;
        state.PreviousProgress = -1.0f;
        state.ProgressPerSecond = 0.0f;
        state.PreviousSampleMs = 0;
        config::g_skillCheckStatus = 1;
        return;
    }

    const float hitStartRaw = data.HitAreaStart;
    const float hitLengthRaw = data.HitAreaLength;
    const float bonusLengthRaw = data.BonusAreaLength;
    const float progressRaw = data.Progress;

    if (!std::isfinite(hitStartRaw) || !std::isfinite(hitLengthRaw) ||
        !std::isfinite(bonusLengthRaw) || !std::isfinite(progressRaw) ||
        hitStartRaw < 0.0f || hitStartRaw > 1.0f ||
        hitLengthRaw <= 0.0f || hitLengthRaw > 1.0f ||
        bonusLengthRaw < 0.0f || bonusLengthRaw > hitLengthRaw ||
        progressRaw < 0.0f || progressRaw > 1.05f) {
        config::g_skillCheckStatus = 5;
        state.PreviousProgress = -1.0f;
        state.ProgressPerSecond = 0.0f;
        return;
    }

    int32_t currentCount = -1;
    const uintptr_t handler = Memory::read<uintptr_t>(pawn + Offsets::Player_InteractionHandler);
    if (Memory::valid(handler)) {
        const uintptr_t skillObject = Memory::read<uintptr_t>(handler + Offsets::Handler_SkillCheck);
        if (Memory::valid(skillObject))
            currentCount = Memory::read<int32_t>(skillObject + Offsets::SkillCheck_Count);
    }

    const bool newCheck = !state.WasActive || state.PlayerState != playerState ||
        (currentCount >= 0 && state.SkillCheckCount >= 0 && currentCount != state.SkillCheckCount);
    if (newCheck) {
        state.PlayerState = playerState;
        state.SkillCheckCount = currentCount;
        state.PreviousProgress = -1.0f;
        state.ProgressPerSecond = 0.0f;
        state.PreviousSampleMs = 0;
        state.InputSent = false;
        state.WasActive = true;
    }
    else if (currentCount >= 0) {
        state.SkillCheckCount = currentCount;
    }

    const float progress = NormalizeSkillCheckProgress(progressRaw);
    // Take the previous sample only after newCheck has reset the runtime. Never
    // carry an angle from the previous skill check into the new interaction.
    const float previousProgress = state.PreviousProgress;
    const ULONGLONG now = GetTickCount64();
    if (state.PreviousProgress >= 0.0f && state.PreviousSampleMs != 0 && now > state.PreviousSampleMs) {
        const float dt = static_cast<float>(now - state.PreviousSampleMs) * 0.001f;
        float delta = progress - state.PreviousProgress;
        if (delta < -0.5f) delta += 1.0f;
        if (delta >= 0.0f && delta <= 0.25f && dt >= 0.001f && dt <= 0.25f) {
            const float measured = delta / dt;
            if (std::isfinite(measured) && measured > 0.0f && measured < 8.0f)
                state.ProgressPerSecond = state.ProgressPerSecond > 0.0f
                ? (state.ProgressPerSecond * 0.65f + measured * 0.35f)
                : measured;
        }
        else if (delta < 0.0f) {
            state.ProgressPerSecond = 0.0f;
        }
    }
    state.PreviousProgress = progress;
    state.PreviousSampleMs = now;
    config::g_skillCheckStatus = 2;

    if (state.InputSent)
        return;

    const bool targetingGreat = config::g_skillCheckTarget == 1 &&
        bonusLengthRaw > 0.0001f;
    bool shouldPress = false;

    if (!targetingGreat) {
        // Accept hits across the complete HitArea.
        const float targetStart = hitStartRaw;
        const float targetLength = hitLengthRaw;
        const float positionInTarget = NormalizeSkillCheckProgress(progress - targetStart);
        const bool alreadyInside = positionInTarget <= targetLength;

        bool crossedTargetStart = false;
        if (previousProgress >= 0.0f) {
            float progressDelta = progress - previousProgress;
            if (progressDelta < -0.5f) progressDelta += 1.0f;
            if (progressDelta >= 0.0f && progressDelta <= 0.25f) {
                const float distanceToStart =
                    NormalizeSkillCheckProgress(targetStart - previousProgress);
                const float prediction = state.ProgressPerSecond > 0.0f
                    ? state.ProgressPerSecond * 0.015f : 0.0f;
                crossedTargetStart = progressDelta > 0.0f &&
                    distanceToStart <= (std::max)(progressDelta, prediction);
            }
        }
        shouldPress = alreadyInside || crossedTargetStart;
    }
    else {
        // Great is the trailing BonusAreaLength portion of HitArea. A narrow window
// can be skipped between worker samples.
        const float greatStart = NormalizeSkillCheckProgress(
            hitStartRaw + hitLengthRaw - bonusLengthRaw);
        const float greatCenter = NormalizeSkillCheckProgress(
            greatStart + bonusLengthRaw * 0.5f);
        const float positionInGreat =
            NormalizeSkillCheckProgress(progress - greatStart);

        // Aim near the center of the Great interval to leave timing margin on both sides.
        const bool reachedGreatCenter = positionInGreat >= bonusLengthRaw * 0.5f &&
            positionInGreat <= bonusLengthRaw;

        bool crossedGreatCenter = false;
        if (previousProgress >= 0.0f) {
            float progressDelta = progress - previousProgress;
            if (progressDelta < -0.5f) progressDelta += 1.0f;
            if (progressDelta > 0.0f && progressDelta <= 0.25f) {
                const float distanceToGreatCenter =
                    NormalizeSkillCheckProgress(greatCenter - previousProgress);
                // A tiny lead covers the worker sample interval without sending
                // the key a full frame before the Great zone.
                const float latencyLead = state.ProgressPerSecond > 0.0f
                    ? state.ProgressPerSecond * 0.003f : 0.0f;
                crossedGreatCenter = distanceToGreatCenter <= progressDelta + latencyLead;
            }
        }
        shouldPress = reachedGreatCenter || crossedGreatCenter;
    }
    if (!shouldPress)
        return;

    if (!IsGameWindowForeground()) {
        config::g_skillCheckStatus = 4;
        return;
    }

    if (SendSkillCheckKeyTap(config::GetSkillCheckBindKey())) {
        state.InputSent = true;
        config::g_skillCheckStatus = 3;
    }
}

struct AutoHookStruggleRuntime {
    uintptr_t activeHook = 0;
    ULONGLONG lastInputMs = 0;
};

inline bool FindLocalSecondStageHook(uintptr_t localPawn, uintptr_t& outHook) {
    outHook = 0;
    if (!Memory::valid(localPawn) || !global::m_cheat)
        return false;

    std::vector<Entity> entities;
    {
        std::lock_guard<std::mutex> lock(g_state_mutex);
        if (!global::m_cheat)
            return false;
        entities = global::m_cheat->entities;
    }

    for (const Entity& entity : entities) {
        if (entity.type != EntityType::Hook || !Memory::valid(entity.actor))
            continue;

        const uintptr_t hookedSurvivor = Memory::read<uintptr_t>(
            entity.actor + Offsets::MeatHook_HookedSurvivor);
        if (hookedSurvivor != localPawn)
            continue;

        const bool fullyHooked = Memory::read<uint8_t>(
            entity.actor + Offsets::MeatHook_FullyHooked) != 0;
        const bool canStruggle = Memory::read<uint8_t>(
            entity.actor + Offsets::MeatHook_SurvivorCanStruggle) != 0;
        const bool canAttemptEscape = Memory::read<uint8_t>(
            entity.actor + Offsets::MeatHook_CanSurvivorAttemptEscape) != 0;
        const bool sacrificed = Memory::read<uint8_t>(
            entity.actor + Offsets::MeatHook_IsSacrificed) != 0;

        // Stage two is identified by the hook allowing struggle while escape
        // attempts are no longer available. Unknown/inconsistent states fail closed.
        if (fullyHooked && canStruggle && !canAttemptEscape && !sacrificed) {
            outHook = entity.actor;
            return true;
        }
    }
    return false;
}

inline void TickAutoHookStruggle(uintptr_t pawn, AutoHookStruggleRuntime& state) {
    if (!config::g_autoHookStruggle.load(std::memory_order_acquire) ||
        !Memory::valid(pawn) || !IsGameWindowForeground()) {
        state = {};
        return;
    }

    uintptr_t hook = 0;
    if (!FindLocalSecondStageHook(pawn, hook)) {
        state = {};
        return;
    }

    const ULONGLONG now = GetTickCount64();
    if (state.activeHook != hook) {
        state.activeHook = hook;
        state.lastInputMs = 0;
    }

    // The game expects repeated press/release pulses during the struggle phase.
    constexpr ULONGLONG inputIntervalMs = 105;
    if (state.lastInputMs == 0 || now - state.lastInputMs >= inputIntervalMs) {
        if (SendSkillCheckKeyTap(config::GetSkillCheckBindKey()))
            state.lastInputMs = now;
    }
}

inline DWORD WINAPI RunLocalPlayerWorker(LPVOID) {
    AutoSkillCheckRuntime skillCheckRuntime{};
    skillCheckRuntime.SkillCheckCount = -1;
    skillCheckRuntime.PreviousProgress = -1.0f;
    AutoHookStruggleRuntime hookStruggleRuntime{};
    while (!globals.should_exit && !globals.unloading) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));

        if (!globals.base_address || !Memory::IsValidModuleBase(globals.base_address) ||
            !globals.cheat_enabled || !globals.game_ready || !globals.in_match) {
            config::g_speedToggleState = false;
            RestoreSpeedState();
            RestoreJumpState();
            RestoreMoonwalk(0);
            hookStruggleRuntime = {};
            continue;
        }

        if (globals.show_menu) {
            config::g_speedToggleState = false;
            RestoreSpeedState();
            RestoreJumpState();
            RestoreMoonwalk(0);
            skillCheckRuntime = AutoSkillCheckRuntime{};
            hookStruggleRuntime = {};
            config::g_skillCheckStatus = config::g_autoSkillCheck ? 1 : 0;
            continue;
        }

        uintptr_t uworld = Memory::read<uintptr_t>(globals.base_address + Offsets::GWorld);
        if (!Memory::valid(uworld)) { RestoreSpeedState(); RestoreJumpState(); RestoreMoonwalk(0); hookStruggleRuntime = {}; continue; }
        uintptr_t gi = Memory::read<uintptr_t>(uworld + Offsets::OwningGameInstance);
        if (!Memory::valid(gi)) { RestoreSpeedState(); RestoreJumpState(); RestoreMoonwalk(0); hookStruggleRuntime = {}; continue; }
        uintptr_t lpa = Memory::read<uintptr_t>(gi + Offsets::LocalPlayers);
        if (!Memory::valid(lpa)) { RestoreSpeedState(); RestoreJumpState(); RestoreMoonwalk(0); hookStruggleRuntime = {}; continue; }
        uintptr_t lp = Memory::read<uintptr_t>(lpa);
        if (!Memory::valid(lp)) { RestoreSpeedState(); RestoreJumpState(); RestoreMoonwalk(0); hookStruggleRuntime = {}; continue; }
        uintptr_t pc = Memory::read<uintptr_t>(lp + Offsets::PlayerController);
        if (!Memory::valid(pc)) { RestoreSpeedState(); RestoreJumpState(); RestoreMoonwalk(0); hookStruggleRuntime = {}; continue; }
        uintptr_t pawn = Memory::read<uintptr_t>(pc + Offsets::AcknowledgedPawn);
        if (!Memory::valid(pawn)) { RestoreSpeedState(); RestoreJumpState(); RestoreMoonwalk(0); hookStruggleRuntime = {}; globals.speed_status = 1; continue; }

        TickCharacterJump(pawn, pc);
        TickMoonwalk(pawn, pc);

        const bool captureBind = config::g_captureSpeedBind.load(std::memory_order_acquire);
        const int bindKey = config::GetSpeedBindKey();
        const bool bindDown = !captureBind &&
            (GetAsyncKeyState(bindKey) & 0x8000) != 0;
        config::g_speedToggleState = config::g_speedHack && bindDown;
        UpdateSpeedState(pawn, config::g_speedToggleState, config::GetSpeedPresetMultiplier());

        if (config::g_speedToggleState)
            UpdateSpeedHack(pawn);

        TickAutoSkillCheck(pawn, skillCheckRuntime);
        TickAutoHookStruggle(pawn, hookStruggleRuntime);

    }
    RestoreSpeedState();
    RestoreJumpState();
    RestoreMoonwalk(0);
    return 0;
}

inline DWORD WINAPI RunUnloadHotkeyLoop(LPVOID) {
    while (!globals.unload_hotkey_ready.load(std::memory_order_acquire) &&
        !globals.unloading.load(std::memory_order_acquire))
        Sleep(1);

    bool previousF11 = false;
    bool previousEnd = false;

    while (!globals.unloading.load(std::memory_order_acquire)) {
        const bool f11Down = (GetAsyncKeyState(VK_F11) & 0x8000) != 0;
        const bool endDown = (GetAsyncKeyState(VK_END) & 0x8000) != 0;
        const bool requested = globals.unload_requested.exchange(false, std::memory_order_acq_rel);
        const bool pressed = (f11Down && !previousF11) || (endDown && !previousEnd) || requested;

        previousF11 = f11Down;
        previousEnd = endDown;

        if (pressed) {
            UnloadCheat();
            return 0;
        }

        Sleep(10);
    }

    return 0;
}

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);
typedef HRESULT(__stdcall* Present_t)(IDXGISwapChain*, UINT, UINT);
typedef HRESULT(__stdcall* ResizeBuffers_t)(IDXGISwapChain*, UINT, UINT, UINT, DXGI_FORMAT, UINT);

inline Present_t oPresent = nullptr;
inline ResizeBuffers_t oResizeBuffers = nullptr;
inline ID3D11Device* d3d_device = nullptr;
inline ID3D11DeviceContext* d3d_device_ctx = nullptr;
inline ID3D11RenderTargetView* d3d_render_target = nullptr;
inline IDXGISwapChain* g_overlaySwapChain = nullptr;
inline std::mutex g_d3d_mutex;
inline WNDPROC oWndProc = nullptr;
inline HWND g_hookedWindow = nullptr;
inline bool g_menu_input_mode = false;
inline std::atomic<bool> g_imgui_ready{ false };
inline std::atomic<uint32_t> g_activeHookCalls{ 0 };

struct HookCallGuard {
    HookCallGuard() noexcept { g_activeHookCalls.fetch_add(1, std::memory_order_acq_rel); }
    ~HookCallGuard() { g_activeHookCalls.fetch_sub(1, std::memory_order_acq_rel); }
    HookCallGuard(const HookCallGuard&) = delete;
    HookCallGuard& operator=(const HookCallGuard&) = delete;
};

inline void ReleaseD3DResources() {
    if (d3d_render_target) { d3d_render_target->Release(); d3d_render_target = nullptr; }
    if (g_overlaySwapChain) { g_overlaySwapChain->Release(); g_overlaySwapChain = nullptr; }
    if (d3d_device_ctx) { d3d_device_ctx->Release(); d3d_device_ctx = nullptr; }
    if (d3d_device) { d3d_device->Release(); d3d_device = nullptr; }
}
inline int g_menu_cursor_show_adjustments = 0;
inline int g_menu_pre_menu_show_count = 0;
inline int g_menu_virtual_show_count = 0;
using ShowCursorFn = int (WINAPI*)(BOOL);
inline ShowCursorFn oShowCursor = nullptr;
inline void* g_showCursorTarget = nullptr;
using SetCursorFn = HCURSOR(WINAPI*)(HCURSOR);
inline SetCursorFn oSetCursor = nullptr;

inline int CallOriginalShowCursor(BOOL show) {
    return oShowCursor ? oShowCursor(show) : ShowCursor(show);
}

inline int WINAPI hkShowCursor(BOOL show) {
    HookCallGuard hookCall;
    if (g_menu_input_mode) {
        if (show) {
            if (g_menu_virtual_show_count < (std::numeric_limits<int>::max)())
                ++g_menu_virtual_show_count;
        }
        else {
            if (g_menu_virtual_show_count > (std::numeric_limits<int>::min)())
                --g_menu_virtual_show_count;
        }
        return g_menu_virtual_show_count;
    }
    return oShowCursor ? oShowCursor(show) : 0;
}

inline HCURSOR WINAPI hkSetCursor(HCURSOR hCursor) {
    HookCallGuard hookCall;
    if (g_menu_input_mode)
        return oSetCursor ? oSetCursor(LoadCursor(nullptr, IDC_ARROW)) : hCursor;
    return oSetCursor ? oSetCursor(hCursor) : hCursor;
}

inline void EnsureNativeSystemCursorVisible() {
    if (g_menu_input_mode)
        SetCursor(LoadCursor(nullptr, IDC_ARROW));
}

inline void SetNativeSystemCursorVisible(bool visible) {
    if (visible) {
        if (g_menu_cursor_show_adjustments == 0) {
            int displayCount = CallOriginalShowCursor(TRUE);
            ++g_menu_cursor_show_adjustments;

            g_menu_pre_menu_show_count = displayCount - 1;
            g_menu_virtual_show_count = g_menu_pre_menu_show_count;

            for (int i = 0; displayCount < 0 && i < 1024; ++i) {
                displayCount = CallOriginalShowCursor(TRUE);
                ++g_menu_cursor_show_adjustments;
            }
        }
        SetCursor(LoadCursor(nullptr, IDC_ARROW));
        return;
    }

    while (g_menu_cursor_show_adjustments > 0) {
        CallOriginalShowCursor(FALSE);
        --g_menu_cursor_show_adjustments;
    }

    long long pendingChanges = static_cast<long long>(g_menu_virtual_show_count) -
        static_cast<long long>(g_menu_pre_menu_show_count);
    while (pendingChanges > 0) {
        CallOriginalShowCursor(TRUE);
        --pendingChanges;
    }
    while (pendingChanges < 0) {
        CallOriginalShowCursor(FALSE);
        ++pendingChanges;
    }
    g_menu_pre_menu_show_count = 0;
    g_menu_virtual_show_count = 0;
}

inline void SetMenuInputMode(bool enabled) {
    if (g_menu_input_mode == enabled)
        return;

    g_menu_input_mode = enabled;
    if (ImGui::GetCurrentContext())
        ImGui::GetIO().MouseDrawCursor = false;

    if (enabled) {
        ClipCursor(nullptr);
        SetNativeSystemCursorVisible(true);
        SetCursor(LoadCursor(nullptr, IDC_ARROW));
    }
    else {
        SetNativeSystemCursorVisible(false);
    }
}

inline bool IsMenuBlockedInputMessage(UINT msg) {
    if (msg == WM_INPUT || msg == WM_APPCOMMAND || msg == WM_TOUCH)
        return true;

    if (msg >= WM_KEYFIRST && msg <= WM_KEYLAST)
        return true;
    if (msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST)
        return true;

    return false;
}

inline LRESULT __stdcall hkWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    HookCallGuard hookCall;
    if (msg == WM_KEYDOWN || msg == WM_KEYUP || msg == WM_SYSKEYDOWN || msg == WM_SYSKEYUP) {
        if (wParam == VK_F11 || wParam == VK_END) {
            if (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN)
                globals.unload_requested.store(true, std::memory_order_release);
            return 0;
        }
    }

    if (globals.unloading.load(std::memory_order_acquire))
        return oWndProc ? CallWindowProc(oWndProc, hWnd, msg, wParam, lParam)
        : DefWindowProc(hWnd, msg, wParam, lParam);

    if (msg == WM_SIZE || msg == WM_DISPLAYCHANGE || msg == WM_WINDOWPOSCHANGED)
        return oWndProc ? CallWindowProc(oWndProc, hWnd, msg, wParam, lParam)
        : DefWindowProc(hWnd, msg, wParam, lParam);

    if (globals.show_menu && g_imgui_ready.load(std::memory_order_acquire)) {
        if (msg == WM_SETCURSOR) {
            EnsureNativeSystemCursorVisible();
            SetCursor(LoadCursor(nullptr, IDC_ARROW));
            return TRUE;
        }

        const LRESULT imguiResult = ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam);

        if (msg == WM_INPUT) {
            if (GET_RAWINPUT_CODE_WPARAM(wParam) == RIM_INPUT)
                return DefWindowProc(hWnd, msg, wParam, lParam);
            return 0;
        }

        if (IsMenuBlockedInputMessage(msg))
            return 0;

        if (imguiResult)
            return imguiResult;
    }

    return oWndProc ? CallWindowProc(oWndProc, hWnd, msg, wParam, lParam)
        : DefWindowProc(hWnd, msg, wParam, lParam);
}

inline bool CreateRTV(IDXGISwapChain* sc) {
    if (!d3d_device || !sc) return false;
    if (d3d_render_target) {
        d3d_render_target->Release();
        d3d_render_target = nullptr;
    }
    ID3D11Texture2D* back = nullptr;
    if (FAILED(sc->GetBuffer(0, IID_PPV_ARGS(&back))) || !back)
        return false;
    const HRESULT hr = d3d_device->CreateRenderTargetView(back, nullptr, &d3d_render_target);
    back->Release();
    return SUCCEEDED(hr) && d3d_render_target != nullptr;
}

inline HRESULT __stdcall hkResizeBuffers(IDXGISwapChain* pSwapChain, UINT BufferCount, UINT Width, UINT Height, DXGI_FORMAT NewFormat, UINT SwapChainFlags) {
    HookCallGuard hookCall;
    if (!oResizeBuffers) return DXGI_ERROR_INVALID_CALL;
    if (!pSwapChain)
        return oResizeBuffers(pSwapChain, BufferCount, Width, Height, NewFormat, SwapChainFlags);

    // Always serialize ResizeBuffers with Present and UnloadCheat. In the
    // unloading path the overlay must detach its back-buffer references too.
    std::lock_guard<std::mutex> d3dLock(g_d3d_mutex);
    if (pSwapChain != g_overlaySwapChain)
        return oResizeBuffers(pSwapChain, BufferCount, Width, Height, NewFormat, SwapChainFlags);

    const bool unloading = globals.unloading.load(std::memory_order_acquire);
    const bool imguiReady = g_imgui_ready.load(std::memory_order_acquire);
    if (imguiReady)
        ImGui_ImplDX11_InvalidateDeviceObjects();

    // ResizeBuffers rejects the call while any pipeline stage still holds a
    // reference to a back-buffer view/resource. ClearState releases all stages.
    if (d3d_device_ctx) {
        d3d_device_ctx->OMSetRenderTargets(0, nullptr, nullptr);
        d3d_device_ctx->ClearState();
        d3d_device_ctx->Flush();
    }

    if (d3d_render_target) {
        d3d_render_target->Release();
        d3d_render_target = nullptr;
    }

    const HRESULT resizeResult =
        oResizeBuffers(pSwapChain, BufferCount, Width, Height, NewFormat, SwapChainFlags);

    // During unload we intentionally leave the overlay detached. Otherwise,
    // recreate the view and ImGui device objects for the current buffers.
    if (!unloading) {
        const bool rtvReady = CreateRTV(pSwapChain);
        if (imguiReady)
            ImGui_ImplDX11_CreateDeviceObjects();

        if (!rtvReady)
            OutputDebugStringA("Internal: failed to recreate the D3D11 back-buffer RTV after ResizeBuffers.\n");
    }

    if (FAILED(resizeResult))
        OutputDebugStringA("Internal: IDXGISwapChain::ResizeBuffers returned a failure HRESULT.\n");

    return resizeResult;
}

inline void ApplyFOVInPresent() {
    const bool fovAllowed = config::g_fovEnabled && globals.cheat_enabled &&
        globals.world_ready.load(std::memory_order_acquire) &&
        globals.in_match.load(std::memory_order_acquire);
    g_fov_runtime_allowed.store(fovAllowed, std::memory_order_release);
    if (!fovAllowed)
        ShutdownFovHook();

    ResolveRequiredGameFunctions();
    if (!globals.base_address) return;
    InstallCameraProcessEventHook(0);

    uintptr_t uworld = Memory::read<uintptr_t>(globals.base_address + Offsets::GWorld);
    if (!Memory::valid(uworld)) return;
    uintptr_t gi = Memory::read<uintptr_t>(uworld + Offsets::OwningGameInstance);
    if (!Memory::valid(gi)) return;
    uintptr_t lpa = Memory::read<uintptr_t>(gi + Offsets::LocalPlayers);
    if (!Memory::valid(lpa)) return;
    uintptr_t lp = Memory::read<uintptr_t>(lpa);
    if (!Memory::valid(lp)) return;
    uintptr_t pc = Memory::read<uintptr_t>(lp + Offsets::PlayerController);
    if (!Memory::valid(pc)) return;
    uintptr_t cam = Memory::read<uintptr_t>(pc + Offsets::PlayerCameraManager);
    uintptr_t pawn = Memory::read<uintptr_t>(pc + Offsets::AcknowledgedPawn);
    if (!Memory::valid(cam)) {
        g_outline_dispatch_camera_manager.store(0, std::memory_order_release);
        return;
    }

    g_outline_dispatch_camera_manager.store(cam, std::memory_order_release);
    InstallCameraProcessEventHook(cam);
    if (!fovAllowed) return;

    const uintptr_t cameraComponent = Memory::valid(pawn) ? QueryPlayerCameraComponent(pawn) : 0;
    g_fov_applied = ApplyCameraFov(cam, cameraComponent, true, config::g_fovValue);
}