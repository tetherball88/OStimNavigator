#include "PulloutSceneSearch.h"
#include "SceneDatabase.h"
#include "ActionDatabase.h"
#include "ActorPropertiesDatabase.h"
#include "FurnitureDatabase.h"
#include "SceneSimilarity.h"
#include "OStimIntegration.h"
#include <algorithm>
#include <cctype>
#include <unordered_set>
#include <vector>
#include <cmath>

namespace OStimNavigator {

    static bool CaseInsensitiveEquals(const std::string& a, const std::string& b) {
        if (a.size() != b.size()) return false;
        for (size_t i = 0; i < a.size(); ++i) {
            if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) {
                return false;
            }
        }
        return true;
    }

    static std::string GetActorEffectiveOrInferredSex(const ActorData& actor) {
        if (CaseInsensitiveEquals(actor.intendedSex, "male")) return "male";
        if (CaseInsensitiveEquals(actor.intendedSex, "female")) return "female";
        bool hasVagina = actor.requirements.count("vagina") > 0;
        bool hasPenis = actor.requirements.count("penis") > 0 || actor.requirements.count("testicles") > 0;
        if (hasVagina && !hasPenis) return "female";
        if (hasPenis && !hasVagina) return "male";
        return "";
    }

    static bool ValidateReqsSubset(
        const std::unordered_set<std::string>& required,
        const std::unordered_set<std::string>& actorReqs)
    {
        if (required.empty()) return true;
        for (const auto& req : required) {
            if (actorReqs.find(req) == actorReqs.end()) return false;
        }
        return true;
    }

    int PulloutSceneSearch::GetPositionTier(const std::vector<std::string>& actorTags) {
        std::unordered_set<std::string> tags;
        tags.reserve(actorTags.size());
        for (const auto& tag : actorTags) {
            std::string lowerTag = tag;
            std::transform(lowerTag.begin(), lowerTag.end(), lowerTag.begin(),
                [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            tags.insert(std::move(lowerTag));
        }

        // Tier 0: standing, suspended, handstanding
        if (tags.count("standing") || tags.count("suspended")) {
            return 0;
        }
        // Tier 1: bendover, allfours
        if (tags.count("bendover") || tags.count("allfours")) {
            return 1;
        }
        // Tier 2: sitting, kneeling, squatting
        if (tags.count("sitting") || tags.count("kneeling") || tags.count("squatting")) {
            return 2;
        }
        // Tier 3: lyingback, lyingside, lyingfront, sleeping, drowsy, onbottom
        if (tags.count("lyingback") || tags.count("lyingside") || tags.count("lyingfront")) {
            return 3;
        }

        // Default to Tier 2
        return 2;
    }

    std::string PulloutSceneSearch::FindPulloutScene(const std::string& currentSceneId, uint32_t threadId, int giverPos, int receiverPos) {
        if (currentSceneId.empty()) return "";

        auto* currentScene = SceneDatabase::GetSingleton().GetSceneByID(currentSceneId);
        if (!currentScene || currentScene->actors.empty()) return "";

        auto& actionDB = ActionDatabase::GetSingleton();
        auto& ostim = OStimIntegration::GetSingleton();
        auto* threadIF = ostim.GetThreadInterface();

        // 1. If giver/receiver positions were not provided, infer them
        if (giverPos < 0 || receiverPos < 0) {
            std::vector<std::pair<int, int>> vaginalPairs;
            std::vector<std::pair<int, int>> analPairs;
            for (const auto& action : currentScene->actions) {
                if (action.type.empty() || action.actor < 0 || action.target < 0) continue;
                std::string resolvedType = actionDB.ResolveActionType(action.type);
                if (resolvedType == "vaginalsex" || actionDB.ActionHasTag(resolvedType, "vaginalsex")) {
                    vaginalPairs.emplace_back(action.actor, action.target);
                } else if (resolvedType == "analsex" || actionDB.ActionHasTag(resolvedType, "analsex")) {
                    analPairs.emplace_back(action.actor, action.target);
                } else if (actionDB.ActionHasTag(resolvedType, "intercourse")) {
                    vaginalPairs.emplace_back(action.actor, action.target);
                }
            }
            if (vaginalPairs.empty() && !analPairs.empty()) {
                vaginalPairs = std::move(analPairs);
            }

            if (vaginalPairs.size() == 1) {
                giverPos = vaginalPairs[0].first;
                receiverPos = vaginalPairs[0].second;
            } else if (vaginalPairs.size() > 1) {
                if (threadIF && threadIF->IsThreadValid(threadId)) {
                    constexpr uint32_t kMaxActors = 8;
                    OstimNG_API::Thread::ActorData buffer[kMaxActors];
                    uint32_t count = threadIF->GetActors(threadId, buffer, kMaxActors);
                    float maxEx = -1.0f;
                    for (const auto& [g, r] : vaginalPairs) {
                        if (g >= 0 && static_cast<uint32_t>(g) < count) {
                            if (buffer[g].excitement > maxEx) {
                                maxEx = buffer[g].excitement;
                                giverPos = g;
                                receiverPos = r;
                            }
                        }
                    }
                }
                if (giverPos < 0) {
                    giverPos = vaginalPairs[0].first;
                    receiverPos = vaginalPairs[0].second;
                }
            }

            // If not directly identified from action roles, infer from intendedSex
            if (giverPos < 0 || giverPos >= static_cast<int>(currentScene->actors.size())) {
                for (size_t i = 0; i < currentScene->actors.size(); ++i) {
                    if (CaseInsensitiveEquals(currentScene->actors[i].intendedSex, "male")) {
                        giverPos = static_cast<int>(i);
                        break;
                    }
                }
            }
            if (giverPos < 0) giverPos = 0;

            if (receiverPos < 0 || receiverPos >= static_cast<int>(currentScene->actors.size()) || receiverPos == giverPos) {
                for (size_t i = 0; i < currentScene->actors.size(); ++i) {
                    if (static_cast<int>(i) != giverPos) {
                        receiverPos = static_cast<int>(i);
                        break;
                    }
                }
            }
            if (receiverPos < 0) receiverPos = 0;
        }

        // Validate bounds
        if (giverPos >= static_cast<int>(currentScene->actors.size())) giverPos = 0;
        if (receiverPos >= static_cast<int>(currentScene->actors.size())) receiverPos = (currentScene->actors.size() > 1) ? 1 : 0;

        int currentGiverTier = GetPositionTier(currentScene->actors[giverPos].tags);
        int currentReceiverTier = GetPositionTier(currentScene->actors[receiverPos].tags);

        auto& furnitureDB = FurnitureDatabase::GetSingleton();
        auto& propsDB = ActorPropertiesDatabase::GetSingleton();

        bool unrestricted = threadIF ? threadIF->IsUnrestrictedNavigation() : false;
        bool intendedSexOnly = threadIF ? threadIF->IsIntendedSexOnly() : true;
        uint32_t targetActorCount = static_cast<uint32_t>(currentScene->actors.size());

        struct LiveSlotInfo {
            RE::Actor* actor = nullptr;
            std::string actorType = "npc";
            std::string effectiveSex;
            std::unordered_set<std::string> reqs;
        };
        std::vector<LiveSlotInfo> liveSlots(targetActorCount);
        std::unordered_set<std::string> allowedFurnitureTypes;

        if (threadIF && threadIF->IsThreadValid(threadId) &&
            threadIF->GetActorCount(threadId) == targetActorCount) {
            if (propsDB.IsLoaded()) {
                propsDB.ClearCache();
            }
            for (uint32_t i = 0; i < targetActorCount; ++i) {
                RE::Actor* a = ostim.GetActorFromThread(threadId, i);
                liveSlots[i].actor = a;
                if (a) {
                    bool hasSchlong = propsDB.IsLoaded() && propsDB.HasSchlongifiedFaction(a);
                    if (propsDB.IsLoaded()) {
                        liveSlots[i].reqs = propsDB.GetActorRequirements(a);
                        if (hasSchlong) {
                            liveSlots[i].reqs.insert("penis");
                        }
                        bool hasPenis = hasSchlong || (liveSlots[i].reqs.count("penis") > 0);
                        liveSlots[i].actorType = propsDB.GetActorType(a);
                        liveSlots[i].effectiveSex = propsDB.GetEffectiveActorSex(a, hasPenis);
                    } else if (auto* base = a->GetActorBase()) {
                        liveSlots[i].effectiveSex = (base->GetSex() == RE::SEXES::kFemale) ? "female" : "male";
                    }
                }
            }
            if (furnitureDB.IsLoaded() && liveSlots[0].actor) {
                allowedFurnitureTypes = furnitureDB.GetFurnitureTypesFromActor(liveSlots[0].actor);
            }
        }
        if (furnitureDB.IsLoaded()) {
            if (allowedFurnitureTypes.empty()) {
                allowedFurnitureTypes = furnitureDB.GetFurnitureTypesFromID(currentScene->furnitureType);
            } else if (!currentScene->furnitureType.empty()) {
                auto sceneFurn = furnitureDB.GetFurnitureTypesFromID(currentScene->furnitureType);
                allowedFurnitureTypes.insert(sceneFurn.begin(), sceneFurn.end());
            }
        }

        // Helper: Slot sex, actor type, and requirement compatibility
        auto IsActorsCompatible = [&](const SceneData* cand) -> bool {
            for (size_t i = 0; i < currentScene->actors.size(); ++i) {
                if (liveSlots[i].actor) {
                    const auto& candType = cand->actors[i].type;
                    if (!candType.empty() && !CaseInsensitiveEquals(candType, liveSlots[i].actorType)) {
                        return false;
                    }
                    if (!unrestricted) {
                        if (intendedSexOnly) {
                            std::string candSex = GetActorEffectiveOrInferredSex(cand->actors[i]);
                            if (!candSex.empty() && liveSlots[i].effectiveSex != "agender" &&
                                !CaseInsensitiveEquals(candSex, liveSlots[i].effectiveSex)) {
                                return false;
                            }
                        }
                        if (propsDB.IsLoaded() &&
                            !ValidateReqsSubset(cand->actors[i].requirements, liveSlots[i].reqs)) {
                            return false;
                        }
                    }
                } else {
                    const auto& curType = currentScene->actors[i].type;
                    const auto& candType = cand->actors[i].type;
                    if (!curType.empty() && !candType.empty() && !CaseInsensitiveEquals(curType, candType)) {
                        return false;
                    }
                    if (!unrestricted && intendedSexOnly) {
                        std::string curSex = GetActorEffectiveOrInferredSex(currentScene->actors[i]);
                        std::string candSex = GetActorEffectiveOrInferredSex(cand->actors[i]);
                        if (!curSex.empty() && !candSex.empty() && !CaseInsensitiveEquals(curSex, candSex)) {
                            return false;
                        }
                    }
                }
            }

            if (!unrestricted && propsDB.IsLoaded() && actionDB.IsLoaded()) {
                for (const auto& sceneAction : cand->actions) {
                    const ActionData* actionData = actionDB.GetAction(sceneAction.type);
                    if (!actionData) continue;

                    if (sceneAction.actor >= 0 && static_cast<uint32_t>(sceneAction.actor) < targetActorCount &&
                        liveSlots[sceneAction.actor].actor &&
                        !ValidateReqsSubset(actionData->actorRequirements, liveSlots[sceneAction.actor].reqs)) {
                        return false;
                    }
                    if (sceneAction.target >= 0 && static_cast<uint32_t>(sceneAction.target) < targetActorCount &&
                        liveSlots[sceneAction.target].actor &&
                        !ValidateReqsSubset(actionData->targetRequirements, liveSlots[sceneAction.target].reqs)) {
                        return false;
                    }
                    if (sceneAction.performer >= 0 && static_cast<uint32_t>(sceneAction.performer) < targetActorCount &&
                        liveSlots[sceneAction.performer].actor &&
                        !ValidateReqsSubset(actionData->performerRequirements, liveSlots[sceneAction.performer].reqs)) {
                        return false;
                    }
                }
            }
            return true;
        };

        // Helper: STRICT zero intercourse
        auto HasIntercourse = [&](const SceneData* cand) -> bool {
            for (const auto& action : cand->actions) {
                if (action.type.empty()) continue;
                std::string resolvedType = actionDB.ResolveActionType(action.type);
                if (CaseInsensitiveEquals(resolvedType, "vaginalsex") ||
                    CaseInsensitiveEquals(resolvedType, "analsex") ||
                    CaseInsensitiveEquals(resolvedType, "tribbing") ||
                    actionDB.ActionHasTag(resolvedType, "intercourse") ||
                    actionDB.ActionHasTag(resolvedType, "vaginalsex")) {
                    return true;
                }
            }
            return false;
        };

        // Helper: Hard filters
        auto PassesHardFilters = [&](const SceneData* cand) -> bool {
            if (!cand) return false;
            if (cand->id == currentScene->id) return false;
            if (cand->isTransition) return false;
            if (cand->noRandomSelection) return false;

            if (cand->actorCount != currentScene->actorCount ||
                cand->actors.size() != currentScene->actors.size()) {
                return false;
            }

            if (furnitureDB.IsLoaded()) {
                if (!furnitureDB.IsSceneCompatible(allowedFurnitureTypes, cand->furnitureType)) {
                    return false;
                }
            } else if (!CaseInsensitiveEquals(cand->furnitureType, currentScene->furnitureType)) {
                return false;
            }

            if (!IsActorsCompatible(cand)) {
                return false;
            }

            if (HasIntercourse(cand)) {
                return false;
            }

            return true;
        };

        // Helper: Action Tier classification (0=A, 1=B, 2=C, 3=D, -1=none)
        auto GetCandidateActionTier = [&](const SceneData* cand) -> int {
            int bestTier = 999;
            for (const auto& action : cand->actions) {
                if (action.type.empty()) continue;
                std::string resolvedType = actionDB.ResolveActionType(action.type);

                // Tier A: malemasturbation (self-action on giverPos), handjob (target=giverPos), blowjob (target=giverPos)
                if (CaseInsensitiveEquals(resolvedType, "malemasturbation")) {
                    if (action.actor == giverPos || action.target == giverPos || action.actor == -1) {
                        bestTier = std::min(bestTier, 0);
                    }
                } else if (CaseInsensitiveEquals(resolvedType, "handjob") || CaseInsensitiveEquals(resolvedType, "blowjob")) {
                    if (action.target == giverPos || action.target == -1) {
                        bestTier = std::min(bestTier, 0);
                    }
                }
                // Tier B: boobjob, footjob (target=giverPos)
                else if (CaseInsensitiveEquals(resolvedType, "boobjob") || CaseInsensitiveEquals(resolvedType, "footjob") || CaseInsensitiveEquals(resolvedType, "grindingpenis")) {
                    if (action.target == giverPos || action.target == -1) {
                        bestTier = std::min(bestTier, 1);
                    }
                }
                // Tier C: buttjob, thighjob (target=giverPos)
                else if (CaseInsensitiveEquals(resolvedType, "buttjob") || CaseInsensitiveEquals(resolvedType, "thighjob")) {
                    if (action.target == giverPos || action.target == -1) {
                        bestTier = std::min(bestTier, 2);
                    }
                }
                // Tier D: any non-penetrative stimulation on giver
                else if (actionDB.ActionHasTag(resolvedType, "sexual") || actionDB.ActionHasTag(resolvedType, "sensual") || actionDB.ActionHasTag(resolvedType, "penilestimulation")) {
                    if (action.target == giverPos || action.actor == giverPos || (action.target == -1 && action.actor == -1)) {
                        bestTier = std::min(bestTier, 3);
                    }
                }
            }
            return (bestTier <= 3) ? bestTier : -1;
        };

        const auto& allScenes = SceneDatabase::GetSingleton().GetScenesByActorCount(currentScene->actorCount);
        SceneData* bestCandidate = nullptr;
        int bestPriority = 999999;
        int bestGiverDist = 999999;
        bool bestSameFurniture = false;

        // Pass 1: Tiered Cascade
        for (auto* candidate : allScenes) {
            if (!PassesHardFilters(candidate)) continue;

            int actionTier = GetCandidateActionTier(candidate);
            if (actionTier < 0) continue;

            int candGiverTier = GetPositionTier(candidate->actors[giverPos].tags);
            int candReceiverTier = GetPositionTier(candidate->actors[receiverPos].tags);

            int giverDist = std::abs(currentGiverTier - candGiverTier);
            int receiverDist = std::abs(currentReceiverTier - candReceiverTier);
            int posDistance = giverDist + receiverDist;

            int priority = (posDistance * 2) + actionTier;
            bool sameFurniture = CaseInsensitiveEquals(candidate->furnitureType, currentScene->furnitureType);

            bool isBetter = false;
            if (!bestCandidate) {
                isBetter = true;
            } else if (priority < bestPriority) {
                isBetter = true;
            } else if (priority == bestPriority && sameFurniture != bestSameFurniture) {
                isBetter = sameFurniture;
            } else if (priority == bestPriority && sameFurniture == bestSameFurniture && giverDist < bestGiverDist) {
                isBetter = true;
            }

            if (isBetter) {
                bestCandidate = candidate;
                bestPriority = priority;
                bestGiverDist = giverDist;
                bestSameFurniture = sameFurniture;
            }
        }

        // Pass 2: Last-resort fallback pass
        if (!bestCandidate) {
            SKSE::log::info("PulloutSceneSearch: no candidate found in tiered cascade for '{}', running fallback pass", currentSceneId);
            int bestFallbackPosDist = 999999;
            bool bestFallbackSameFurniture = false;
            for (auto* candidate : allScenes) {
                if (!PassesHardFilters(candidate)) continue;

                int candGiverTier = GetPositionTier(candidate->actors[giverPos].tags);
                int candReceiverTier = GetPositionTier(candidate->actors[receiverPos].tags);
                int posDistance = std::abs(currentGiverTier - candGiverTier) + std::abs(currentReceiverTier - candReceiverTier);
                bool sameFurniture = CaseInsensitiveEquals(candidate->furnitureType, currentScene->furnitureType);

                if (!bestCandidate || posDistance < bestFallbackPosDist ||
                    (posDistance == bestFallbackPosDist && sameFurniture && !bestFallbackSameFurniture)) {
                    bestCandidate = candidate;
                    bestFallbackPosDist = posDistance;
                    bestFallbackSameFurniture = sameFurniture;
                }
            }
        }

        if (bestCandidate) {
            SKSE::log::info("PulloutSceneSearch: selected '{}' for current scene '{}' (giverPos={}, receiverPos={})",
                bestCandidate->id, currentSceneId, giverPos, receiverPos);
            return bestCandidate->id;
        }

        SKSE::log::warn("PulloutSceneSearch: no pullout scene found for '{}'", currentSceneId);
        return "";
    }

} // namespace OStimNavigator
