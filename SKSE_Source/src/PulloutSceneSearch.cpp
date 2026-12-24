#include "PulloutSceneSearch.h"
#include "SceneDatabase.h"
#include "SceneRagDatabase.h"
#include "ActionDatabase.h"
#include "ActorPropertiesDatabase.h"
#include "FurnitureDatabase.h"
#include "SceneSimilarity.h"
#include "SkyrimNetIntegration.h"
#include "OStimIntegration.h"
#include <algorithm>
#include <cctype>
#include <random>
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
        return FindPulloutSceneRAG(currentSceneId, threadId, giverPos, receiverPos, nullptr, 0);
    }

    std::string PulloutSceneSearch::FindPulloutSceneRAG(
        const std::string& currentSceneId,
        uint32_t threadId,
        int giverPos,
        int receiverPos,
        const float* queryVector,
        uint32_t queryDim) {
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
                        liveSlots[i].reqs = propsDB.GetActorRequirements(a, hasSchlong);
                        if (hasSchlong) {
                            liveSlots[i].reqs.insert("penis");
                        }
                        liveSlots[i].actorType = propsDB.GetActorType(a);
                        liveSlots[i].effectiveSex = propsDB.GetEffectiveActorSex(a, hasSchlong);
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
                            if (!candSex.empty() && candSex != "any" && candSex != "agender" &&
                                liveSlots[i].effectiveSex != "agender" &&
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
        const bool allowSpawnedFurniture = SkyrimNetIntegration::GetSingleton().IsOStimNetSpawnedFurnitureAllowed();
        auto PassesHardFilters = [&](const SceneData* cand) -> bool {
            if (!cand) return false;
            if (cand->id == currentScene->id) return false;
            if (cand->isTransition) return false;
            const bool blockedByNonRandom = cand->isSpawnedFurniture
                ? !allowSpawnedFurniture
                : cand->noRandomSelection;
            if (blockedByNonRandom) return false;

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

            if (SceneRagDatabase::SceneIsVampireBite(cand)) {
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

                // Tier A: malemasturbation (self-action on giverPos), handjob/blowjob (target=giverPos),
                // or explicit external ejaculation actions (facial, cumonchest, cumonbutt, cumonvulva).
                if (CaseInsensitiveEquals(resolvedType, "malemasturbation")) {
                    if (action.actor == giverPos || action.target == giverPos || action.actor == -1) {
                        bestTier = std::min(bestTier, 0);
                    }
                } else if (CaseInsensitiveEquals(resolvedType, "handjob") || CaseInsensitiveEquals(resolvedType, "blowjob")) {
                    if (action.target == giverPos || action.target == -1) {
                        bestTier = std::min(bestTier, 0);
                    }
                } else if (CaseInsensitiveEquals(resolvedType, "facial") ||
                           CaseInsensitiveEquals(resolvedType, "cumonchest") ||
                           CaseInsensitiveEquals(resolvedType, "cumonbutt") ||
                           CaseInsensitiveEquals(resolvedType, "cumonvulva")) {
                    if (action.actor == giverPos || action.target == receiverPos || action.actor == -1) {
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

        auto& ragDB = SceneRagDatabase::GetSingleton();
        std::vector<float> normQuery;
        if (queryVector && queryDim > 0) {
            if (!ragDB.ProjectQueryVector(queryVector, queryDim, normQuery)) {
                normQuery.assign(queryVector, queryVector + queryDim);
                SceneRagDatabase::NormalizeL2(normQuery);
            }
        }

        const auto& allScenes = SceneDatabase::GetSingleton().GetScenesByActorCount(currentScene->actorCount);

        struct ScoredPullout {
            SceneData* scene = nullptr;
            int priority = 999999;
            bool sameFurniture = false;
            float tieScore = 0.0f;
        };
        std::vector<ScoredPullout> tieredCandidates;

        // Pass 1: Tiered Cascade + Climax-Stage / RAG / Variety Scoring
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

            float tieScore = -0.02f * static_cast<float>(giverDist);
            // External climax-stage (-5 / cumshot) animations have zero intercourse here and are ideal pullout targets.
            if (ragDB.IsClimaxStage(candidate->id)) {
                tieScore += 0.08f;
            }
            if (!normQuery.empty()) {
                std::vector<float> candVec;
                if (ragDB.CopyCenteredSceneEmbedding(candidate->id, candVec) && candVec.size() == normQuery.size()) {
                    tieScore += 0.25f * SceneRagDatabase::DotProduct(normQuery.data(), candVec.data(), normQuery.size());
                }
            }
            tieScore -= ragDB.ComputeSessionNoveltyPenalty(candidate->id);

            tieredCandidates.push_back(ScoredPullout{candidate, priority, sameFurniture, tieScore});
        }

        SceneData* bestCandidate = nullptr;
        int chosenPriority = -1;
        float chosenTieScore = 0.0f;
        size_t chosenBandSize = 0;
        if (!tieredCandidates.empty()) {
            std::sort(tieredCandidates.begin(), tieredCandidates.end(),
                [](const ScoredPullout& a, const ScoredPullout& b) {
                    if (a.priority != b.priority) return a.priority < b.priority;
                    if (a.sameFurniture != b.sameFurniture) return a.sameFurniture > b.sameFurniture;
                    if (a.tieScore != b.tieScore) return a.tieScore > b.tieScore;
                    return a.scene->id < b.scene->id;
                });

            // Rotate among up to 3 close candidates sharing the winning priority & furniture match.
            const auto& top = tieredCandidates[0];
            std::vector<size_t> band;
            for (size_t i = 0; i < tieredCandidates.size() && band.size() < 3; ++i) {
                if (tieredCandidates[i].priority == top.priority &&
                    tieredCandidates[i].sameFurniture == top.sameFurniture &&
                    tieredCandidates[i].tieScore >= top.tieScore - 0.045f) {
                    band.push_back(i);
                } else {
                    break;
                }
            }

            size_t chosen = 0;
            if (band.size() > 1) {
                thread_local std::mt19937 s_rng{std::random_device{}()};
                std::uniform_int_distribution<size_t> dist(0, band.size() - 1);
                chosen = band[dist(s_rng)];
            }
            bestCandidate = tieredCandidates[chosen].scene;
            chosenPriority = tieredCandidates[chosen].priority;
            chosenTieScore = tieredCandidates[chosen].tieScore;
            chosenBandSize = band.size();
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
            ragDB.RecordSceneSelection(bestCandidate->id);
            SKSE::log::info(
                "PulloutSceneSearch: selected '{}' for current scene '{}' (giverPos={}, receiverPos={}, "
                "priority={}, climaxStage={}, tieScore={:+.3f}, candidates={}, band={})",
                bestCandidate->id, currentSceneId, giverPos, receiverPos,
                chosenPriority, ragDB.IsClimaxStage(bestCandidate->id), chosenTieScore,
                tieredCandidates.size(), chosenBandSize);
            return bestCandidate->id;
        }

        SKSE::log::warn("PulloutSceneSearch: no pullout scene found for '{}'", currentSceneId);
        return "";
    }

} // namespace OStimNavigator
