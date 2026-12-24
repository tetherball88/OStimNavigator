#include "SceneRagDatabase.h"
#include "ActionDatabase.h"
#include "ActorPropertiesDatabase.h"
#include "FormUtils.h"
#include "FurnitureDatabase.h"
#include "OStimIntegration.h"
#include "OStimNetMetaData.h"
#include "PulloutSceneSearch.h"
#include "SceneDescriptionData.h"
#include "SceneFilter.h"
#include "SkyrimNetIntegration.h"
#include "StringUtils.h"
#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>
#include <random>
#include <unordered_set>

namespace OStimNavigator {

    namespace {
        struct SlotCompatInfo {
            RE::Actor* actor = nullptr;
            int origIndex = -1;
            bool isMale = false;
            bool hasPenis = false;
            std::string effectiveSex;
            std::string actorType = "npc";
            std::unordered_set<std::string> reqs;
        };

        SlotCompatInfo BuildActorSlotInfo(RE::Actor* actor, bool fetchReqs, const ActorPropertiesDatabase& propsDB) {
            SlotCompatInfo info;
            info.actor = actor;
            if (!actor) return info;

            if (auto* base = actor->GetActorBase()) {
                info.isMale = (base->GetSex() == RE::SEXES::kMale);
            }
            bool hasSchlong = propsDB.IsLoaded() && propsDB.HasSchlongifiedFaction(actor);
            if (fetchReqs && propsDB.IsLoaded()) {
                info.reqs = propsDB.GetActorRequirements(actor, hasSchlong);
                if (hasSchlong) info.reqs.insert("penis");
            }
            info.hasPenis = propsDB.IsLoaded() ? hasSchlong : info.isMale;
            if (propsDB.IsLoaded()) {
                info.actorType = propsDB.GetActorType(actor);
                info.effectiveSex = propsDB.GetEffectiveActorSex(actor, hasSchlong);
            } else {
                info.actorType = "npc";
                info.effectiveSex = info.isMale ? "male" : "female";
            }
            return info;
        }

        bool CheckSceneActorCompat(
            const SceneData* scene,
            const std::vector<SlotCompatInfo>& slots,
            bool useIntendedSex,
            bool checkReqs) {
            const uint32_t count = static_cast<uint32_t>(slots.size());
            if (scene->actorCount != count || scene->actors.size() != count) return false;
            for (uint32_t i = 0; i < count; ++i) {
                if (!slots[i].actor) continue;
                const auto& reqType = scene->actors[i].type;
                if (!reqType.empty() && reqType != slots[i].actorType) return false;
                if (useIntendedSex) {
                    const auto& intended = scene->actors[i].intendedSex;
                    if (!intended.empty() && intended != "any" && intended != "agender" &&
                        slots[i].effectiveSex != "agender" && slots[i].effectiveSex != intended) {
                        return false;
                    }
                }
                if (checkReqs) {
                    for (const auto& req : scene->actors[i].requirements) {
                        if (!slots[i].reqs.count(req)) return false;
                    }
                }
            }
            return true;
        }

        std::vector<std::string> SplitCsvLower(std::string_view csv) {
            std::vector<std::string> out;
            size_t start = 0;
            while (start <= csv.size()) {
                size_t comma = csv.find(',', start);
                std::string_view tok = (comma == std::string_view::npos)
                    ? csv.substr(start)
                    : csv.substr(start, comma - start);
                while (!tok.empty() && (tok.front() == ' ' || tok.front() == '\t')) tok.remove_prefix(1);
                while (!tok.empty() && (tok.back() == ' ' || tok.back() == '\t')) tok.remove_suffix(1);
                if (!tok.empty()) {
                    std::string s(tok);
                    StringUtils::ToLower(s);
                    out.push_back(std::move(s));
                }
                if (comma == std::string_view::npos) break;
                start = comma + 1;
            }
            return out;
        }

        std::unordered_set<std::string> BlacklistOtherIntentsSet(const std::string& intent) {
            if (intent == "platonic")      return {"romantic", "lustful", "transactional", "dom", "aggressive"};
            if (intent == "romantic")      return {"platonic", "dom", "aggressive", "transactional"};
            if (intent == "lustful")       return {"platonic", "dom", "aggressive", "transactional"};
            if (intent == "transactional") return {"platonic", "romantic", "aggressive"};
            if (intent == "dom")           return {"platonic", "romantic", "transactional", "aggressive"};
            if (intent == "aggressive")    return {"platonic", "romantic", "lustful", "transactional", "dom"};
            return {};
        }

        std::string ResolveActionKey(const std::string& typeOrAlias, const ActionDatabase& actionDB) {
            return actionDB.IsLoaded()
                ? actionDB.ResolveActionType(typeOrAlias)
                : StringUtils::ToLowerCopy(typeOrAlias);
        }

        bool SceneMatchesActionBySlot(
            const SceneData* scene,
            const std::string& typeOrAlias,
            int actorSlot,
            const ActionDatabase& actionDB,
            int targetSlot = -1) {
            if (!scene) return false;
            const std::string canonical = ResolveActionKey(typeOrAlias, actionDB);
            for (const auto& act : scene->actions) {
                if (act.type.empty()) continue;
                if (actorSlot >= 0 && act.actor != actorSlot) continue;
                if (targetSlot >= 0 && act.target != targetSlot) continue;
                if (ResolveActionKey(act.type, actionDB) == canonical) {
                    return true;
                }
            }
            return false;
        }

        bool SceneMatchesActionOrTag(const SceneData* scene, const std::string& typeOrTag, const ActionDatabase& actionDB) {
            if (!scene) return false;
            if (SceneMatchesActionBySlot(scene, typeOrTag, -1, actionDB)) return true;
            if (actionDB.IsLoaded()) {
                for (const auto& act : scene->actions) {
                    if (!act.type.empty() && actionDB.ActionHasTag(act.type, typeOrTag)) {
                        return true;
                    }
                }
            }
            return false;
        }

        bool SceneMatchesAnyActionCsv(const SceneData* scene, const std::vector<std::string>& actionsOrTags, const ActionDatabase& actionDB) {
            if (actionsOrTags.empty()) return true;
            for (const auto& tok : actionsOrTags) {
                if (SceneMatchesActionOrTag(scene, tok, actionDB)) return true;
            }
            return false;
        }

        bool SceneViolatesActionBlacklist(const SceneData* scene, const std::vector<std::string>& blacklist, const ActionDatabase& actionDB) {
            for (const auto& tok : blacklist) {
                if (SceneMatchesActionOrTag(scene, tok, actionDB)) return true;
            }
            return false;
        }

        // Open-pool playable check when RAG searches with no hardcoded activity:
        // accepts any scene with >= 1 intimate/kink/sensual/sexual action while rejecting
        // 0-action idle stubs, undress stubs, climax/cumshot stages, and purely non-intimate idles.
        bool SceneHasPlayableOpenPoolAction(const SceneData* scene, const ActionDatabase& actionDB) {
            if (!scene || scene->actions.empty()) return false;
            static const std::unordered_set<std::string> kAmbientNonIntimate = {
                "reading", "bathing", "washing", "dancing",
                "spectating", "sleepingsound", "audiblebreathing", "default"
            };
            bool hasIntimateOrActive = false;
            for (const auto& act : scene->actions) {
                if (act.type.empty()) continue;
                const std::string t = actionDB.IsLoaded() ? actionDB.ResolveActionType(act.type) : act.type;
                if (t.rfind("undress_", 0) == 0 || t == "internalclimax" ||
                    t == "facial" || t.rfind("cumon", 0) == 0 || t.rfind("ejaculation_on", 0) == 0) {
                    return false;
                }
                if (actionDB.IsLoaded() &&
                    (actionDB.ActionHasTag(t, "cumshot") || actionDB.ActionHasTag(t, "climax"))) {
                    return false;
                }
                if (kAmbientNonIntimate.count(t) > 0) {
                    continue;
                }
                hasIntimateOrActive = true;
            }
            return hasIntimateOrActive;
        }

        // Canonical OStim action-metadata checks for the optional "Force slow start"
        // opening-scene filter (strictly non-linguistic OStim action/tag metadata).
        bool SceneHasIntercourseOrFisting(const SceneData* scene, const ActionDatabase& actionDB) {
            if (!scene) return false;
            if (scene->phaseRank == 3) return true;
            for (const auto& act : scene->actions) {
                if (act.type.empty()) continue;
                const std::string t = actionDB.IsLoaded() ? actionDB.ResolveActionType(act.type) : act.type;
                if (t == "vaginalsex" || t == "analsex" || t == "tribbing" ||
                    t == "vaginaltailsex" || t == "analtailsex" ||
                    t == "vaginalfisting" || t == "analfisting") {
                    return true;
                }
                if (actionDB.IsLoaded() &&
                    (actionDB.ActionHasTag(t, "intercourse") || actionDB.ActionHasTag(t, "fisting"))) {
                    return true;
                }
            }
            return false;
        }

        bool SceneHasGenitalOrAnalOral(const SceneData* scene, const ActionDatabase& actionDB) {
            if (!scene) return false;
            if (scene->phaseRank == 2) return true;
            for (const auto& act : scene->actions) {
                if (act.type.empty()) continue;
                const std::string t = actionDB.IsLoaded() ? actionDB.ResolveActionType(act.type) : act.type;
                if (t == "lickingnipple" || t == "suckingnipple") continue;
                if (actionDB.IsLoaded() && actionDB.ActionHasTag(t, "oral") &&
                    !actionDB.ActionHasTag(t, "oralnipplestimulation")) {
                    return true;
                }
            }
            return false;
        }

        // Foreplay tier for slow-start openings: zero intercourse, fisting, or genital/anal oral,
        // and at least one erotic/sensual foreplay action (so plain passive hugging/cuddling idles
        // do not hijack foreplay when oral or foreplay scenes exist).
        bool SceneIsSlowStartForeplay(const SceneData* scene, const ActionDatabase& actionDB) {
            if (!scene || scene->actions.empty()) return false;
            if (SceneHasIntercourseOrFisting(scene, actionDB)) return false;
            if (SceneHasGenitalOrAnalOral(scene, actionDB)) return false;
            if (scene->phaseRank == 1) return true;
            static const std::unordered_set<std::string> kSensualForeplayActions = {
                "kissing", "frenchkissing", "kissingneck",
                "gropingbreast", "gropingbutt", "gropingchest",
                "breastsliding", "breastsmothering", "buttsmothering",
                "oralfingering", "spanking", "massaging"
            };
            for (const auto& act : scene->actions) {
                if (act.type.empty()) continue;
                const std::string t = actionDB.IsLoaded() ? actionDB.ResolveActionType(act.type) : act.type;
                if (kSensualForeplayActions.count(t) > 0) return true;
                if (actionDB.IsLoaded() &&
                    (actionDB.ActionHasTag(t, "sexual") || actionDB.ActionHasTag(t, "groping"))) {
                    return true;
                }
            }
            return false;
        }

        // Structural orifice signature from canonicalized OStim scene metadata (zero query-text heuristics).
        // Used only to keep novelty rotation and the RNG variety band loyal to the #1 vector winner's
        // orifice profile so visiting vaginal scenes or sampling the top-K band never flips to anal/oral.
        uint32_t ComputeSceneOrificeMask(const SceneData* scene, const ActionDatabase& actionDB) {
            if (!scene) return 0u;
            uint32_t mask = 0u;
            for (const auto& act : scene->actions) {
                if (act.type.empty()) continue;
                const std::string t = actionDB.IsLoaded() ? actionDB.ResolveActionType(act.type) : act.type;
                const bool isIntercourse = actionDB.IsLoaded() && actionDB.ActionHasTag(t, "intercourse");
                if (t == "vaginalsex" || t == "tribbing" || t == "vaginaltailsex" ||
                    (isIntercourse && actionDB.ActionHasTag(t, "vaginalpenetration"))) {
                    mask |= (1u << 0);
                }
                if (t == "analsex" || t == "analtailsex" ||
                    (isIntercourse && actionDB.ActionHasTag(t, "analpenetration"))) {
                    mask |= (1u << 1);
                }
                if (t == "3pp_kissfellatio1" || t == "3pp_kissfellatio2" || t == "3pp_lickingpenis" ||
                    t == "testicularlicking" ||
                    (actionDB.IsLoaded() && actionDB.ActionHasTag(t, "fellatio"))) {
                    mask |= (1u << 2);
                }
                if (t == "3pp_cunnilingus" ||
                    (actionDB.IsLoaded() && (actionDB.ActionHasTag(t, "cunnilingus") || actionDB.ActionHasTag(t, "anilingus")))) {
                    mask |= (1u << 3);
                }
            }
            return mask;
        }

        enum class StanceMode { None, NotAllStanding, AnyStanding, AllStanding };

        bool SceneMatchesStance(const SceneData* scene, StanceMode mode) {
            if (mode == StanceMode::None || scene->actors.empty()) return true;
            size_t standingCount = 0;
            for (const auto& a : scene->actors) {
                if (std::find(a.tags.begin(), a.tags.end(), "standing") != a.tags.end()) {
                    ++standingCount;
                }
            }
            if (mode == StanceMode::NotAllStanding) return standingCount < scene->actors.size();
            if (mode == StanceMode::AnyStanding)    return standingCount > 0;
            if (mode == StanceMode::AllStanding)    return standingCount == scene->actors.size();
            return true;
        }

        // Average posture height tier across a scene's actors:
        //   0 = standing / suspended
        //   1 = bendover / allfours
        //   2 = sitting / kneeling / squatting
        //   3 = lyingback / lyingside / lyingfront / sleeping / drowsy / onbottom
        // Returns -1.0f if scene has no actors.
        float ComputeSceneAvgPostureTier(const SceneData* scene) {
            if (!scene || scene->actors.empty()) return -1.0f;
            float sum = 0.0f;
            for (const auto& a : scene->actors) {
                int tier = PulloutSceneSearch::GetPositionTier(a.tags);
                // PulloutSceneSearch defaults unknown tags to 2; also map sleeping/drowsy/onbottom to 3.
                if (tier == 2) {
                    for (const auto& tag : a.tags) {
                        std::string lt = StringUtils::ToLowerCopy(tag);
                        if (lt == "sleeping" || lt == "drowsy" || lt == "onbottom") {
                            tier = 3;
                            break;
                        }
                    }
                }
                sum += static_cast<float>(tier);
            }
            return sum / static_cast<float>(scene->actors.size());
        }

        // Strict non-sexual clean check for post-climax afterglow scenes.
        // Rejects any sexual, oral, intercourse, groping, masturbation, kink, climax,
        // undress, or ambient non-intimate actions/tags.
        bool SceneIsCleanForAfterglow(const SceneData* scene, const ActionDatabase& actionDB) {
            if (!scene) return false;

            static const std::unordered_set<std::string> kForbiddenSceneTags = {
                "aggressive", "rough", "spanking", "choking", "humiliation",
                "bdsm", "bondage", "climax", "cumshot"
            };
            for (const auto& tag : scene->tags) {
                if (kForbiddenSceneTags.count(tag) > 0) return false;
            }

            static const std::unordered_set<std::string> kForbiddenActionTags = {
                "sexual", "oral", "intercourse", "cumshot", "climax",
                "penilestimulation", "fingering", "clitoralstimulation", "toying",
                "masturbation", "vaginalpenetration", "analpenetration",
                "fellatio", "cunnilingus", "anilingus"
            };
            static constexpr const char* kRawForbiddenActions[] = {
                "internalclimax", "facial", "spanking", "choking", "slapping", "breastslapping",
                "gropingbreast", "gropingbutt", "gropingpenis", "gropingtesticles", "gropingvagina",
                "3pp_gropingbreast", "3pp_gropingbutt", "3pp_gropingtesticles",
                "footjob", "handjob", "boobjob", "3pp_boobjob", "buttjob", "3pp_buttjob", "thighjob",
                "blowjob", "deepthroating", "3pp_kissfellatio1", "3pp_kissfellatio2",
                "vulvaleating", "3pp_cunnilingus", "rimjob", "anallicking",
                "vaginalsex", "analsex", "tribbing", "vaginaltailsex", "analtailsex", "vaginalfisting", "analfisting",
                "malemasturbation", "femalemasturbation",
                "suckingnipple", "lickingnipple", "vulvalrubbing", "vaginalfingering", "analfingering",
                "grindingpenis", "grindingthigh", "breastsmothering", "buttsmothering",
                "penilelicking", "3pp_lickingpenis", "testicularlicking",
                "suckingtesticles", "vulvallicking",
                "rubbingpenisagainstface", "tailjob", "vampirebiting",
                "reading", "bathing", "washing", "dancing", "spectating"
            };
            auto isForbiddenAction = [&](const std::string& resolvedAct) -> bool {
                if (actionDB.IsLoaded()) {
                    static const std::unordered_set<std::string> kCanonicalForbidden = [&]() {
                        std::unordered_set<std::string> s;
                        for (const char* name : kRawForbiddenActions) {
                            s.insert(actionDB.ResolveActionType(name));
                        }
                        return s;
                    }();
                    return kCanonicalForbidden.count(resolvedAct) > 0;
                }
                for (const char* name : kRawForbiddenActions) {
                    if (resolvedAct == name) return true;
                }
                return false;
            };

            for (const auto& act : scene->actions) {
                if (act.type.empty()) continue;
                const std::string t = ResolveActionKey(act.type, actionDB);
                if (t.rfind("undress_", 0) == 0 || t.rfind("cumon", 0) == 0 || t.rfind("ejaculation_on", 0) == 0) {
                    return false;
                }
                if (isForbiddenAction(t)) {
                    return false;
                }
                if (actionDB.IsLoaded()) {
                    for (const auto& ftag : kForbiddenActionTags) {
                        if (actionDB.ActionHasTag(t, ftag)) return false;
                    }
                }
            }
            return true;
        }

        // True for non-idle afterglow scenes containing at least one affectionate/cuddle/kiss/holding action.
        bool SceneHasAfterglowAffectionAction(const SceneData* scene, const ActionDatabase& actionDB) {
            if (!scene || scene->isIntroOrIdle || scene->actions.empty()) return false;
            if (!SceneIsCleanForAfterglow(scene, actionDB)) return false;

            static const std::unordered_set<std::string> kPassiveAmbient = {
                "default", "audiblebreathing", "sleepingsound"
            };
            for (const auto& act : scene->actions) {
                if (act.type.empty()) continue;
                const std::string t = actionDB.IsLoaded() ? actionDB.ResolveActionType(act.type) : act.type;
                if (kPassiveAmbient.count(t) == 0) {
                    return true;
                }
            }
            return false;
        }

        // True for OStim scenes marked as dancing via canonical action metadata or scene tags
        // (strictly non-linguistic OStim metadata).
        bool SceneIsDanceScene(const SceneData* scene, const ActionDatabase& actionDB) {
            if (!scene) return false;
            if (SceneMatchesActionBySlot(scene, "dancing", -1, actionDB)) return true;
            for (const auto& tag : scene->tags) {
                if (tag == "dance" || tag == "dancing") return true;
            }
            return false;
        }

        // True for OStim scenes that have no explicit sexual acts (intercourse, oral,
        // fisting, cumshots, climax, masturbation, sexual action tag, or undressing stubs).
        bool SceneIsNonSexualForDance(const SceneData* scene, const ActionDatabase& actionDB) {
            if (!scene) return false;
            if (SceneHasIntercourseOrFisting(scene, actionDB)) return false;
            if (SceneHasGenitalOrAnalOral(scene, actionDB)) return false;
            for (const auto& act : scene->actions) {
                if (act.type.empty()) continue;
                const std::string t = actionDB.IsLoaded() ? actionDB.ResolveActionType(act.type) : act.type;
                if (t.rfind("undress_", 0) == 0 || t == "internalclimax" ||
                    t == "facial" || t.rfind("cumon", 0) == 0 || t.rfind("ejaculation_on", 0) == 0 ||
                    t == "malemasturbation" || t == "femalemasturbation") {
                    return false;
                }
                if (actionDB.IsLoaded() &&
                    (actionDB.ActionHasTag(t, "cumshot") || actionDB.ActionHasTag(t, "climax") ||
                     actionDB.ActionHasTag(t, "sexual") || actionDB.ActionHasTag(t, "masturbation"))) {
                    return false;
                }
            }
            return true;
        }

        // Matches a single lowercase token against either scene->tags or canonical actions/action-tags.
        bool SceneMatchesSceneTagOrAction(const SceneData* scene, const std::string& tok, const ActionDatabase& actionDB) {
            if (!scene || tok.empty()) return false;
            for (const auto& tag : scene->tags) {
                if (StringUtils::ToLowerCopy(tag) == tok) return true;
            }
            return SceneMatchesActionOrTag(scene, tok, actionDB);
        }

        // True for dance scenes that do not contain explicit sexual acts.
        bool SceneIsNonSexualDanceScene(const SceneData* scene, const ActionDatabase& actionDB) {
            return SceneIsDanceScene(scene, actionDB) && SceneIsNonSexualForDance(scene, actionDB);
        }

        // True for OStim scenes carrying canonical "vampirebiting" action metadata (resolved via ActionDatabase, not dancing).
        bool SceneIsVampireBiteScene(const SceneData* scene, const ActionDatabase& actionDB) {
            return scene && !SceneIsDanceScene(scene, actionDB) &&
                   SceneMatchesActionBySlot(scene, "vampirebiting", -1, actionDB);
        }

        // True when `biterSlot` / `targetSlot` match the "vampirebiting" action (resolved via ActionDatabase) in `scene`.
        bool SceneHasVampireBiteBySlot(const SceneData* scene, int biterSlot, int targetSlot, const ActionDatabase& actionDB) {
            if (!scene || SceneIsDanceScene(scene, actionDB)) return false;
            return SceneMatchesActionBySlot(scene, "vampirebiting", biterSlot, actionDB, targetSlot);
        }

        enum class SlowStartFilter { None, ForeplayOnly, OralFallback };

        struct FilterTier {
            std::vector<std::string> anyAction;
            std::vector<std::string> actionBlacklist;
            std::unordered_set<std::string> sceneTagBlacklist;
            std::string requiredSceneTag;
            std::string requiredPosition;
            StanceMode stance = StanceMode::None;
            std::unordered_set<int> performerSlots;
            std::unordered_set<int> actorWhitelistSlots;
            bool allowRelaxedFurniture = false;
            const char* label = "";
            bool requireOpenPoolPlayable = false;
            bool afterglowCuddleOnly = false;
            bool afterglowCleanOnly = false;
            float maxPostureTierDiff = -1.0f;
            SlowStartFilter slowStartFilter = SlowStartFilter::None;
            bool danceOnly = false;
            bool danceNonSexualOnly = false;
            std::string danceRequiredTagsCsv;
            std::string danceExcludedTagsCsv;
            std::string requiredDanceType;
            bool vampireBiteOnly = false;
            bool vampireBiteSexualOnly = false;
            bool vampireBiteNonSexualOnly = false;
            int requiredBiterSlot = -1;
            int requiredTargetSlot = -1;
        };

        bool ScenePassesTier(
            const SceneData* scene,
            const FilterTier& tier,
            const ActionDatabase& actionDB,
            float currentAvgPostureTier = -1.0f) {
            if (tier.vampireBiteOnly) {
                if (!SceneIsVampireBiteScene(scene, actionDB)) return false;
                if ((tier.requiredBiterSlot >= 0 || tier.requiredTargetSlot >= 0) &&
                    !SceneHasVampireBiteBySlot(scene, tier.requiredBiterSlot, tier.requiredTargetSlot, actionDB)) {
                    return false;
                }
                const bool isNonSex = SceneIsNonSexualForDance(scene, actionDB);
                if (tier.vampireBiteNonSexualOnly && !isNonSex) return false;
                if (tier.vampireBiteSexualOnly && isNonSex) return false;
            }
            if (tier.danceNonSexualOnly &&
                !SceneRagDatabase::SceneMatchesDanceFilter(scene, tier.danceRequiredTagsCsv, tier.danceExcludedTagsCsv)) {
                return false;
            }
            if (!tier.requiredDanceType.empty() &&
                !SceneRagDatabase::SceneMatchesDanceType(scene, tier.requiredDanceType, tier.danceRequiredTagsCsv)) {
                return false;
            }
            if (tier.danceOnly && !SceneIsDanceScene(scene, actionDB)) {
                return false;
            }
            if (tier.requireOpenPoolPlayable && !SceneHasPlayableOpenPoolAction(scene, actionDB)) {
                return false;
            }
            if (tier.slowStartFilter == SlowStartFilter::ForeplayOnly) {
                if (!SceneIsSlowStartForeplay(scene, actionDB)) return false;
            } else if (tier.slowStartFilter == SlowStartFilter::OralFallback) {
                if (SceneHasIntercourseOrFisting(scene, actionDB) ||
                    !SceneHasGenitalOrAnalOral(scene, actionDB)) {
                    return false;
                }
            }
            if (tier.afterglowCuddleOnly && !SceneHasAfterglowAffectionAction(scene, actionDB)) {
                return false;
            }
            if (tier.afterglowCleanOnly && !SceneIsCleanForAfterglow(scene, actionDB)) {
                return false;
            }
            if (tier.maxPostureTierDiff >= 0.0f && currentAvgPostureTier >= 0.0f) {
                float candTier = ComputeSceneAvgPostureTier(scene);
                if (candTier >= 0.0f && std::abs(candTier - currentAvgPostureTier) > tier.maxPostureTierDiff) {
                    return false;
                }
            }
            if (!tier.requiredPosition.empty()) {
                bool hasPos = std::find(scene->positions.begin(), scene->positions.end(), tier.requiredPosition) != scene->positions.end() ||
                              std::find(scene->tags.begin(), scene->tags.end(), tier.requiredPosition) != scene->tags.end();
                if (!hasPos) return false;
            }
            if (!tier.requiredSceneTag.empty()) {
                if (std::find(scene->tags.begin(), scene->tags.end(), tier.requiredSceneTag) == scene->tags.end()) {
                    return false;
                }
            }
            if (!tier.sceneTagBlacklist.empty()) {
                for (const auto& t : scene->tags) {
                    if (tier.sceneTagBlacklist.count(t)) return false;
                }
            }
            if (!SceneMatchesStance(scene, tier.stance)) return false;
            if (!SceneMatchesAnyActionCsv(scene, tier.anyAction, actionDB)) return false;
            if (SceneViolatesActionBlacklist(scene, tier.actionBlacklist, actionDB)) return false;

            if (!tier.performerSlots.empty()) {
                bool ok = false;
                for (const auto& act : scene->actions) {
                    int perf = (act.performer >= 0) ? act.performer : act.actor;
                    if (tier.performerSlots.count(perf)) { ok = true; break; }
                }
                if (!ok) return false;
            }
            if (!tier.actorWhitelistSlots.empty()) {
                bool ok = false;
                for (const auto& act : scene->actions) {
                    if (tier.actorWhitelistSlots.count(act.actor)) { ok = true; break; }
                }
                if (!ok) return false;
            }
            return true;
        }

        bool SceneHasActorTag(const SceneData* scene, std::string_view tag) {
            if (!scene) return false;
            for (const auto& a : scene->actors) {
                for (const auto& t : a.tags) {
                    if (t == tag) return true;
                }
            }
            return false;
        }

        bool SceneHasSceneTagOrPos(const SceneData* scene, std::string_view tag) {
            if (!scene) return false;
            for (const auto& t : scene->tags) {
                if (t == tag) return true;
            }
            for (const auto& p : scene->positions) {
                if (p == tag) return true;
            }
            return false;
        }

        bool SceneIsFromBehind(const SceneData* scene) {
            if (!scene) return false;
            if (SceneHasActorTag(scene, "facingaway") ||
                SceneHasActorTag(scene, "allfours") ||
                SceneHasActorTag(scene, "bendover") ||
                SceneHasActorTag(scene, "lyingfront")) {
                return true;
            }
            return SceneHasSceneTagOrPos(scene, "doggystyle") ||
                   SceneHasSceneTagOrPos(scene, "spooning") ||
                   SceneHasSceneTagOrPos(scene, "reversecowgirl") ||
                   SceneHasSceneTagOrPos(scene, "prone");
        }

        // True if an OStim action represents a primary directed intimate interaction between
        // two actors (normalizes aliases via ActionDatabase and excludes only passive limb-holds,
        // hugs, undress/climax stages, and ambient actions).
        bool IsPrimaryDirectedPairAction(const std::string& actType, const ActionDatabase& actionDB) {
            if (actType.empty()) return false;
            const std::string t = actionDB.IsLoaded() ? actionDB.ResolveActionType(actType) : actType;
            static const std::unordered_set<std::string> kPassiveOrAmbient = {
                "pattinghead", "strokinghead", "strokingtail",
                "hugging", "cuddling", "spooning",
                "leglocking", "mounting", "spectating",
                "openmouth", "tongueout", "audiblebreathing", "sleepingsound",
                "reading", "bathing", "washing", "dancing", "default"
            };
            if (t.rfind("holding", 0) == 0 || t.rfind("undress_", 0) == 0 || kPassiveOrAmbient.count(t) > 0) {
                return false;
            }
            if (actionDB.IsLoaded() &&
                (actionDB.ActionHasTag(t, "cumshot") || actionDB.ActionHasTag(t, "climax"))) {
                return false;
            }
            return true;
        }

        // Purely structural, non-linguistic tie-breaker (zero English words/keywords):
        // - Performer slot preference (for dom/aggressive or 2P same-sex scenes)
        // - 3P+ clause-aware "actor i" <-> "actor j" slot-index proximity vs `scene->actions`
        float ComputeStructuralRoleBonus(
            const SceneData* scene,
            std::string_view queryLower,
            const std::unordered_set<int>& preferredDominantSlots,
            bool applyPerformerBonus,
            const ActionDatabase& actionDB,
            bool usingCenteredScale) {
            const float scale = usingCenteredScale ? 1.0f : 0.45f;
            float bonus = 0.0f;

            if (applyPerformerBonus && !preferredDominantSlots.empty()) {
                for (const auto& act : scene->actions) {
                    int perf = (act.performer >= 0) ? act.performer : act.actor;
                    if (preferredDominantSlots.count(perf)) {
                        bonus += 0.035f * scale;
                        break;
                    }
                }
            }

            const size_t actorCount = scene->actors.size();
            if (actorCount < 3 || queryLower.empty()) {
                return std::clamp(bonus, -0.06f * scale, 0.06f * scale);
            }

            // Collect all word-bounded occurrences of "actor <slot>" in `queryLower`.
            std::vector<std::vector<std::pair<size_t, size_t>>> mentions(actorCount);
            for (size_t slot = 0; slot < actorCount; ++slot) {
                std::string marker = "actor " + std::to_string(slot);
                size_t pos = queryLower.find(marker);
                while (pos != std::string_view::npos) {
                    size_t endPos = pos + marker.size();
                    const bool rightBoundary = (endPos >= queryLower.size()) ||
                                               !std::isdigit(static_cast<unsigned char>(queryLower[endPos]));
                    if (rightBoundary) {
                        mentions[slot].emplace_back(pos, endPos);
                    }
                    pos = queryLower.find(marker, endPos);
                }
            }

            // For 3+ participant group scenes, verify that directed intimate pairs `(act.actor, act.target)`
            // correspond to actor slots mentioned near each other rather than across separate clauses.
            auto computeMinEffGap = [&](size_t a, size_t b) -> size_t {
                if (a >= actorCount || b >= actorCount || a == b ||
                    mentions[a].empty() || mentions[b].empty()) {
                    return 9999;
                }
                size_t best = 9999;
                auto evalOrdered = [&](const auto& firstList, const auto& secondList) {
                    for (const auto& [s1, e1] : firstList) {
                        for (const auto& [s2, e2] : secondList) {
                            if (s2 < e1) continue;
                            std::string_view span = queryLower.substr(e1, s2 - e1);
                            size_t eff = span.size();
                            for (char c : span) {
                                if (c == '.' || c == ';') eff += 80;
                                else if (c == ',') eff += 30;
                            }
                            if (span.find("actor ") != std::string_view::npos) {
                                eff += 45;
                            }
                            if (eff < best) best = eff;
                        }
                    }
                };
                evalOrdered(mentions[a], mentions[b]);
                evalOrdered(mentions[b], mentions[a]);
                return best;
            };

            int matchedPairs = 0;
            int swappedPairs = 0;
            std::unordered_set<uint32_t> seenPairs;
            for (const auto& act : scene->actions) {
                if (act.actor < 0 || act.target < 0 || act.actor == act.target) continue;
                size_t u = static_cast<size_t>((std::min)(act.actor, act.target));
                size_t v = static_cast<size_t>((std::max)(act.actor, act.target));
                if (v >= actorCount) continue;
                if (!IsPrimaryDirectedPairAction(act.type, actionDB)) continue;

                uint32_t pairKey = static_cast<uint32_t>(u * 16 + v);
                if (!seenPairs.insert(pairKey).second) continue;

                size_t effGap = computeMinEffGap(u, v);
                if (effGap <= 45) {
                    ++matchedPairs;
                } else if (effGap >= 70 && effGap < 9999) {
                    ++swappedPairs;
                }
            }

            float pairDelta = (0.045f * scale) * static_cast<float>((std::min)(matchedPairs, 3))
                            - (0.055f * scale) * static_cast<float>((std::min)(swappedPairs, 3));
            bonus += std::clamp(pairDelta, -0.10f * scale, 0.08f * scale);
            return std::clamp(bonus, -0.14f * scale, 0.14f * scale);
        }

        // Extracts canonical OStim posture + orientation tags from an actor's tag list (pure OStim metadata).
        std::string ExtractActorPostureTag(const std::vector<std::string>& actorTags) {
            static constexpr std::string_view kPostureOrder[] = {
                "suspended", "standing", "bendover", "allfours",
                "kneeling", "squatting", "sitting",
                "lyingback", "lyingside", "lyingfront",
                "sleeping", "drowsy", "onbottom", "ontop"
            };
            std::unordered_set<std::string> lowerTags;
            lowerTags.reserve(actorTags.size());
            for (const auto& t : actorTags) {
                lowerTags.insert(StringUtils::ToLowerCopy(t));
            }
            std::string posture;
            for (std::string_view p : kPostureOrder) {
                if (lowerTags.count(std::string(p)) > 0) {
                    posture = std::string(p);
                    break;
                }
            }
            if (lowerTags.count("facingaway") > 0) {
                if (!posture.empty()) posture += " facingaway";
                else posture = "facingaway";
            }
            return posture;
        }

        // Extracts deduplicated canonical OStim action names for a scene (pure OStim metadata).
        std::vector<std::string> ExtractSceneCanonicalActions(
            const SceneData* scene,
            const ActionDatabase& actionDB) {
            std::vector<std::string> out;
            if (!scene) return out;
            std::unordered_set<std::string> seen;
            for (const auto& act : scene->actions) {
                if (act.type.empty()) continue;
                std::string t = actionDB.IsLoaded() ? actionDB.ResolveActionType(act.type) : act.type;
                if (t.empty() || t == "default" || t == "audiblebreathing" || t == "sleepingsound") {
                    continue;
                }
                if (seen.insert(t).second) {
                    out.push_back(std::move(t));
                }
            }
            return out;
        }
    }  // namespace

    std::string SceneRagDatabase::SearchScenes(
        const std::string& constraintsJson,
        const float* queryVector,
        uint32_t queryDim) {
        return SearchScenesImpl(constraintsJson, queryVector, queryDim, 0);
    }

    std::string SceneRagDatabase::SearchScenesTopK(
        const std::string& constraintsJson,
        const float* queryVector,
        uint32_t queryDim,
        uint32_t maxCandidates) {
        uint32_t clamped = std::clamp(maxCandidates, 1u, 25u);
        return SearchScenesImpl(constraintsJson, queryVector, queryDim, clamped);
    }

    std::string SceneRagDatabase::SearchScenesImpl(
        const std::string& constraintsJson,
        const float* queryVector,
        uint32_t queryDim,
        uint32_t topKCount) {
        if (!m_initialized.load(std::memory_order_acquire)) {
            InitializeIndex();
        }
        if (!m_syncedWithProducer.load(std::memory_order_acquire) &&
            !m_syncInProgress.load(std::memory_order_acquire)) {
            SyncWithSkyrimNet();
        }

        auto j = nlohmann::json::parse(constraintsJson, nullptr, /*allow_exceptions=*/false);
        if (j.is_discarded() || !j.is_object()) {
            SKSE::log::warn("SceneRagDatabase::SearchScenes: invalid constraintsJson");
            return {};
        }

        auto& sceneDB = SceneDatabase::GetSingleton();
        auto& actionDB = ActionDatabase::GetSingleton();
        auto& furnDB = FurnitureDatabase::GetSingleton();
        auto& propsDB = ActorPropertiesDatabase::GetSingleton();
        auto& ostim = OStimIntegration::GetSingleton();

        if (!sceneDB.IsLoaded()) return {};

        const std::string mode = StringUtils::ToLowerCopy(j.value("mode", "sex"));
        const int threadId = j.value("threadId", -1);
        const bool sortActors = j.value("sortActors", threadId < 0);
        const bool forceFurniture = j.value("forceFurniture", false);
        const bool useIntentRule = j.value("useIntentRule", true);
        const bool isFemDom = j.value("isFemDom", false);
        const bool excludeClimaxStages = j.value("excludeClimaxStages", true);
        const bool slowStart = j.value("slowStart", false);
        const bool allowSpawnedFurniture = j.contains("allowSpawnedFurniture")
            ? j.value("allowSpawnedFurniture", false)
            : SkyrimNetIntegration::GetSingleton().IsOStimNetSpawnedFurnitureAllowed();
        int initiatorSlot = j.value("initiatorSlot", -1);
        int biterSlot = j.value("biterSlot", -1);
        int targetSlot = j.value("targetSlot", -1);

        std::string furnType = StringUtils::ToLowerCopy(j.value("furnitureType", ""));
        if (furnType == "none" || furnType == "floor") furnType.clear();

        std::string intent = StringUtils::ToLowerCopy(j.value("intent", ""));
        if ((mode == "sex" || mode == "vampire_bite_sexual") &&
            intent != "romantic" && intent != "lustful" &&
            intent != "transactional" && intent != "dom" && intent != "aggressive") {
            intent.clear();
        }

        const std::string activityRaw = StringUtils::ToLowerCopy(j.value("activity", ""));
        const std::string actionFallbackRaw = StringUtils::ToLowerCopy(j.value("actionFallback", ""));
        const std::string queryTextLower = StringUtils::ToLowerCopy(j.value("queryText", ""));
        const std::string requiredTagsRaw = StringUtils::ToLowerCopy(j.value("requiredTags", ""));
        const std::string excludedTagsRaw = StringUtils::ToLowerCopy(j.value("excludedTags", ""));
        const std::string danceTypeRaw    = StringUtils::ToLowerCopy(j.value("danceType", ""));

        std::unordered_set<std::string> visitedIds;
        std::string currentSceneIdLower = StringUtils::ToLowerCopy(j.value("currentSceneId", ""));
        if (j.contains("excludeSceneIds") && j["excludeSceneIds"].is_array()) {
            for (const auto& item : j["excludeSceneIds"]) {
                if (item.is_string()) {
                    std::string id = StringUtils::ToLowerCopy(item.get<std::string>());
                    if (!id.empty()) visitedIds.insert(std::move(id));
                }
            }
        }
        if (!currentSceneIdLower.empty()) {
            visitedIds.insert(currentSceneIdLower);
        }

        std::unordered_set<int> dominantSlots;
        if (j.contains("dominantSlots") && j["dominantSlots"].is_array()) {
            for (const auto& item : j["dominantSlots"]) {
                if (item.is_number_integer()) dominantSlots.insert(item.get<int>());
            }
        }

        // Resolve actors in OStim slot order.
        std::vector<RE::Actor*> actors;
        if (j.contains("actorFormIds") && j["actorFormIds"].is_array()) {
            for (const auto& item : j["actorFormIds"]) {
                uint32_t fid = 0;
                if (item.is_number_unsigned()) fid = item.get<uint32_t>();
                else if (item.is_number_integer()) fid = static_cast<uint32_t>(item.get<int64_t>());
                if (fid != 0) {
                    if (auto* a = RE::TESForm::LookupByID<RE::Actor>(fid)) {
                        actors.push_back(a);
                    }
                }
            }
        }
        if (actors.empty() && threadId >= 0) {
            actors = ostim.GetActorsFromThread(static_cast<uint32_t>(threadId));
        }
        if (actors.empty()) {
            SKSE::log::warn("SceneRagDatabase::SearchScenes: no valid actors resolved");
            return {};
        }

        auto filterDefaults = SceneFilter::GetThreadDefaultSettings();
        const bool useIntendedSex = filterDefaults.useIntendedSex;
        const bool validateReqs = filterDefaults.validateRequirements;

        if (validateReqs && propsDB.IsLoaded()) {
            propsDB.ClearCache();
        }

        std::vector<SlotCompatInfo> slots(actors.size());
        for (size_t i = 0; i < actors.size(); ++i) {
            slots[i] = BuildActorSlotInfo(actors[i], true, propsDB);
            slots[i].origIndex = static_cast<int>(i);
        }
        if (sortActors && slots.size() > 1) {
            FormUtils::SortSlotsForOStim(slots);

            if (initiatorSlot >= 0) {
                int remappedInitiator = -1;
                for (size_t i = 0; i < slots.size(); ++i) {
                    if (slots[i].origIndex == initiatorSlot) {
                        remappedInitiator = static_cast<int>(i);
                        break;
                    }
                }
                initiatorSlot = remappedInitiator;
            }
            if (biterSlot >= 0) {
                int remappedBiter = -1;
                for (size_t i = 0; i < slots.size(); ++i) {
                    if (slots[i].origIndex == biterSlot) {
                        remappedBiter = static_cast<int>(i);
                        break;
                    }
                }
                biterSlot = remappedBiter;
            }
            if (targetSlot >= 0) {
                int remappedTarget = -1;
                for (size_t i = 0; i < slots.size(); ++i) {
                    if (slots[i].origIndex == targetSlot) {
                        remappedTarget = static_cast<int>(i);
                        break;
                    }
                }
                targetSlot = remappedTarget;
            }
            if (!dominantSlots.empty()) {
                std::unordered_set<int> remappedDom;
                for (size_t i = 0; i < slots.size(); ++i) {
                    if (dominantSlots.count(slots[i].origIndex)) {
                        remappedDom.insert(static_cast<int>(i));
                    }
                }
                dominantSlots = std::move(remappedDom);
            }
        }

        // Furniture sets: strict setup furniture vs floor fallback.
        std::unordered_set<std::string> strictFurnTypes;
        if (furnDB.IsLoaded()) {
            if (!furnType.empty()) {
                strictFurnTypes = furnDB.GetFurnitureTypesFromID(furnType);
            } else if (threadId >= 0 && slots[0].actor && j.value("inferThreadFurniture", false)) {
                strictFurnTypes = furnDB.GetFurnitureTypesFromActor(slots[0].actor);
            } else {
                strictFurnTypes = furnDB.GetFurnitureTypesFromID("none");
            }
        }
        std::unordered_set<std::string> floorFurnTypes = furnDB.IsLoaded()
            ? furnDB.GetFurnitureTypesFromID("none")
            : std::unordered_set<std::string>{"none"};

        // Pre-filter base actor-compatible non-transition scenes once.
        const uint32_t actorCount = static_cast<uint32_t>(slots.size());
        const auto& countBucket = sceneDB.GetScenesByActorCount(actorCount);
        const bool checkReqs = validateReqs && actionDB.IsLoaded() && propsDB.IsLoaded();
        const bool isVampireBiteMode =
            (mode == "vampire_bite_nonsexual" || mode == "vampire_bite_sexual");

        struct BaseCandidate {
            const SceneData* scene = nullptr;
            bool strictFurnOk = false;
            bool floorFurnOk = false;
        };
        std::vector<BaseCandidate> basePool;
        basePool.reserve(countBucket.size());

        {
            std::shared_lock ragLock(m_mutex);
            for (const auto* scene : countBucket) {
                if (!scene) continue;
                const bool blockedByNonRandom = scene->isSpawnedFurniture
                    ? !allowSpawnedFurniture
                    : scene->noRandomSelection;
                const bool allowIntroOrIdle = (mode == "afterglow") ||
                    (mode == "dance" && SceneRagDatabase::SceneMatchesDanceFilter(scene, requiredTagsRaw, excludedTagsRaw));
                if (scene->isTransition || blockedByNonRandom || (scene->isIntroOrIdle && !allowIntroOrIdle)) {
                    continue;
                }
                // Omit vampire bite scenes from all general RAG searches (sex, change scene, slow start,
                // GM advance, group join/invite, care, dance, afterglow) so vampire bites only occur via
                // deliberate StartVampireBite / ChangeToVampireBite actions.
                if (!isVampireBiteMode && SceneIsVampireBiteScene(scene, actionDB)) {
                    continue;
                }
                if (!CheckSceneActorCompat(scene, slots, useIntendedSex, checkReqs)) {
                    continue;
                }
                if (excludeClimaxStages) {
                    auto recIt = m_records.find(scene->id);
                    if (recIt != m_records.end() && recIt->second.isClimaxStage) {
                        continue;
                    }
                }

                bool strictOk = furnDB.IsLoaded()
                    ? furnDB.IsSceneCompatible(strictFurnTypes, scene->furnitureType)
                    : (scene->furnitureType == furnType);
                bool floorOk = furnDB.IsLoaded()
                    ? furnDB.IsSceneCompatible(floorFurnTypes, scene->furnitureType)
                    : scene->furnitureType.empty();

                if (!strictOk && (forceFurniture || furnType.empty() || !floorOk)) {
                    continue;
                }
                basePool.push_back(BaseCandidate{scene, strictOk, floorOk});
            }
        }

        if (basePool.empty()) {
            SKSE::log::warn("SceneRagDatabase::SearchScenes: 0 base-compatible scenes for {} actors (furn='{}')",
                            actorCount, furnType);
            return {};
        }

        // Compute reference posture tier from the active scene for posture-relative afterglow matching.
        float currentAvgPostureTier = -1.0f;
        if (mode == "afterglow" && !currentSceneIdLower.empty()) {
            if (const SceneData* curScene = sceneDB.GetSceneByID(currentSceneIdLower)) {
                currentAvgPostureTier = ComputeSceneAvgPostureTier(curScene);
            }
        }

        // Build ordered relaxation ladder.
        std::vector<FilterTier> ladder;
        ladder.reserve(16);
        std::unordered_set<int> domPerformerSlots = dominantSlots;

        if (mode == "afterglow") {
            const bool isBed = strictFurnTypes.count("bed") > 0 ||
                               furnType.find("bed") != std::string::npos;
            const StanceMode bedStance = isBed ? StanceMode::NotAllStanding : StanceMode::None;

            std::unordered_set<std::string> tagBlacklist;
            if (useIntentRule && (intent == "romantic" || intent == "lustful")) {
                tagBlacklist = {"dom", "aggressive", "transactional"};
            } else if (useIntentRule && intent == "transactional") {
                tagBlacklist = {"aggressive"};
            }

            if (currentAvgPostureTier >= 0.0f) {
                ladder.push_back({{}, {}, tagBlacklist, "", "", bedStance, {}, {}, false, "afterglow:cuddle+tightPosture+intent", false, true, false, 0.75f});
                ladder.push_back({{}, {}, tagBlacklist, "", "", bedStance, {}, {}, false, "afterglow:cuddle+nearPosture+intent", false, true, false, 1.25f});
                if (!tagBlacklist.empty()) {
                    ladder.push_back({{}, {}, {}, "", "", bedStance, {}, {}, false, "afterglow:cuddle+tightPosture", false, true, false, 0.75f});
                }
            }
            if (!tagBlacklist.empty()) {
                ladder.push_back({{}, {}, tagBlacklist, "", "", bedStance, {}, {}, false, "afterglow:cuddle+anyPosture+intent", false, true, false, -1.0f});
            }
            ladder.push_back({{}, {}, {}, "", "", bedStance, {}, {}, false, "afterglow:cuddle+anyPosture", false, true, false, -1.0f});
            if (currentAvgPostureTier >= 0.0f) {
                ladder.push_back({{}, {}, {}, "", "", bedStance, {}, {}, false, "afterglow:idle+nearPosture", false, false, true, 1.25f});
            }
            ladder.push_back({{}, {}, {}, "", "", bedStance, {}, {}, false, "afterglow:idle+anyPosture", false, false, true, -1.0f});
            if (bedStance != StanceMode::None) {
                ladder.push_back({{}, {}, {}, "", "", StanceMode::None, {}, {}, false, "afterglow:idle+anyStance", false, false, true, -1.0f});
            }
        } else if (mode == "dance") {
            // Dance mode is strictly non-sexual and enforces requiredTags / excludedTags on every tier.
            // Classic/ballroom dance packs often carry the "romantic" tag, so "romantic" is allowed
            // for platonic/lustful/transactional dances as well — only dom/aggressive are blacklisted.
            std::vector<std::string> danceActionBlacklist;
            if (intent == "platonic") {
                danceActionBlacklist = {"sexual"};
            }
            const std::unordered_set<std::string> tagBlacklist = {"dom", "aggressive"};

            if (!danceTypeRaw.empty()) {
                FilterTier tTypedIntent{};
                tTypedIntent.actionBlacklist      = danceActionBlacklist;
                tTypedIntent.sceneTagBlacklist    = tagBlacklist;
                tTypedIntent.label                = "dance:type+nonSexual+intent";
                tTypedIntent.danceNonSexualOnly   = true;
                tTypedIntent.danceRequiredTagsCsv = requiredTagsRaw;
                tTypedIntent.danceExcludedTagsCsv = excludedTagsRaw;
                tTypedIntent.requiredDanceType    = danceTypeRaw;
                ladder.push_back(tTypedIntent);

                FilterTier tTyped{};
                tTyped.label                = "dance:type+nonSexual";
                tTyped.danceNonSexualOnly   = true;
                tTyped.danceRequiredTagsCsv = requiredTagsRaw;
                tTyped.danceExcludedTagsCsv = excludedTagsRaw;
                tTyped.requiredDanceType    = danceTypeRaw;
                ladder.push_back(tTyped);

                if (!forceFurniture && !furnType.empty()) {
                    FilterTier tTypedRelaxFurn{};
                    tTypedRelaxFurn.allowRelaxedFurniture = true;
                    tTypedRelaxFurn.label                 = "dance:type+relaxFurnitureToFloor";
                    tTypedRelaxFurn.danceNonSexualOnly    = true;
                    tTypedRelaxFurn.danceRequiredTagsCsv  = requiredTagsRaw;
                    tTypedRelaxFurn.danceExcludedTagsCsv  = excludedTagsRaw;
                    tTypedRelaxFurn.requiredDanceType     = danceTypeRaw;
                    ladder.push_back(tTypedRelaxFurn);
                }
            }

            FilterTier tStrictNonSex{};
            tStrictNonSex.actionBlacklist      = danceActionBlacklist;
            tStrictNonSex.sceneTagBlacklist    = tagBlacklist;
            tStrictNonSex.label                = "dance:nonSexual+intent";
            tStrictNonSex.danceNonSexualOnly   = true;
            tStrictNonSex.danceRequiredTagsCsv = requiredTagsRaw;
            tStrictNonSex.danceExcludedTagsCsv = excludedTagsRaw;
            ladder.push_back(tStrictNonSex);

            FilterTier tNonSex{};
            tNonSex.label                = "dance:nonSexual";
            tNonSex.danceNonSexualOnly   = true;
            tNonSex.danceRequiredTagsCsv = requiredTagsRaw;
            tNonSex.danceExcludedTagsCsv = excludedTagsRaw;
            ladder.push_back(tNonSex);

            if (!forceFurniture && !furnType.empty()) {
                FilterTier tRelaxFurn{};
                tRelaxFurn.allowRelaxedFurniture = true;
                tRelaxFurn.label                 = "dance:relaxFurnitureToFloor";
                tRelaxFurn.danceNonSexualOnly    = true;
                tRelaxFurn.danceRequiredTagsCsv  = requiredTagsRaw;
                tRelaxFurn.danceExcludedTagsCsv  = excludedTagsRaw;
                ladder.push_back(tRelaxFurn);
            }
        } else if (mode == "vampire_bite_nonsexual") {
            // Strictly non-sexual vampire bite / feeding scenes (StartVampireBite or ChangeToVampireBite
            // during a Care/Dance thread). Never falls back to hugging or sexual scenes.
            std::unordered_set<std::string> tagBlacklist;
            if (useIntentRule && !intent.empty()) {
                if (intent == "transactional") {
                    tagBlacklist = {"platonic", "aggressive"};
                } else {
                    tagBlacklist = BlacklistOtherIntentsSet(intent);
                }
            }

            auto pushNonSexVampTier = [&](int reqBiter,
                                          int reqTarget,
                                          const std::unordered_set<std::string>& tagsBlocked,
                                          const std::string& reqTag,
                                          bool relaxFurn,
                                          const char* lbl) {
                FilterTier t{};
                t.sceneTagBlacklist        = tagsBlocked;
                t.requiredSceneTag         = reqTag;
                t.allowRelaxedFurniture    = relaxFurn;
                t.label                    = lbl;
                t.vampireBiteOnly          = true;
                t.vampireBiteNonSexualOnly = true;
                t.requiredBiterSlot        = reqBiter;
                t.requiredTargetSlot       = reqTarget;
                ladder.push_back(std::move(t));
            };

            auto pushNonSexPair = [&](int reqBiter, int reqTarget, const char* prefix) {
                if (!intent.empty()) {
                    pushNonSexVampTier(reqBiter, reqTarget, tagBlacklist, intent, false, prefix);
                }
                if (!tagBlacklist.empty()) {
                    pushNonSexVampTier(reqBiter, reqTarget, tagBlacklist, "", false, prefix);
                }
                pushNonSexVampTier(reqBiter, reqTarget, {}, "", false, prefix);
            };

            if (biterSlot >= 0) {
                if (targetSlot >= 0) {
                    pushNonSexPair(biterSlot, targetSlot, "vbite:nonsex:biter+target");
                }
                pushNonSexPair(biterSlot, -1, "vbite:nonsex:biter");
            } else {
                if (targetSlot >= 0) {
                    pushNonSexPair(-1, targetSlot, "vbite:nonsex:target");
                }
                pushNonSexPair(-1, -1, "vbite:nonsex:any");
            }
            if (!forceFurniture && !furnType.empty()) {
                if (biterSlot >= 0) {
                    if (targetSlot >= 0) {
                        pushNonSexVampTier(biterSlot, targetSlot, {}, "", true, "vbite:nonsex:biter+target+relaxFurnitureToFloor");
                    }
                    pushNonSexVampTier(biterSlot, -1, {}, "", true, "vbite:nonsex:biter+relaxFurnitureToFloor");
                } else {
                    if (targetSlot >= 0) {
                        pushNonSexVampTier(-1, targetSlot, {}, "", true, "vbite:nonsex:target+relaxFurnitureToFloor");
                    }
                    pushNonSexVampTier(-1, -1, {}, "", true, "vbite:nonsex:relaxFurnitureToFloor");
                }
            }
        } else if (mode == "vampire_bite_sexual") {
            // ChangeToVampireBite during an active Sexual thread: prefer sexual vampire bite scenes
            // (intercourse/oral/foreplay + vampirebiting), falling back to non-sexual/sensual vampire
            // bite scenes on the same furniture if no sexual bite exists for that setup/furniture.
            const bool isDomOrAgg = (intent == "dom" || intent == "aggressive");
            const bool isBed = strictFurnTypes.count("bed") > 0 ||
                               furnType.find("bed") != std::string::npos;
            const StanceMode initialStance = isBed ? StanceMode::NotAllStanding : StanceMode::None;

            std::unordered_set<std::string> tagBlacklist;
            std::string reqSceneTag;
            if (useIntentRule && !intent.empty()) {
                tagBlacklist = BlacklistOtherIntentsSet(intent);
                if (isDomOrAgg) {
                    if (isFemDom) reqSceneTag = "femdom";
                    else tagBlacklist.insert("femdom");
                }
            }
            std::unordered_set<std::string> tagBlacklistNoFemdom =
                (useIntentRule && !intent.empty()) ? BlacklistOtherIntentsSet(intent) : std::unordered_set<std::string>{};

            auto pushSexVampTier = [&](bool sexualOnly,
                                       bool nonSexualOnly,
                                       int reqBiter,
                                       int reqTarget,
                                       const std::unordered_set<std::string>& tagsBlocked,
                                       const std::string& reqTag,
                                       StanceMode stance,
                                       bool relaxFurn,
                                       const char* lbl) {
                FilterTier t{};
                t.sceneTagBlacklist        = tagsBlocked;
                t.requiredSceneTag         = reqTag;
                t.stance                   = stance;
                t.allowRelaxedFurniture    = relaxFurn;
                t.label                    = lbl;
                t.requireOpenPoolPlayable  = true;
                t.vampireBiteOnly          = true;
                t.vampireBiteSexualOnly    = sexualOnly;
                t.vampireBiteNonSexualOnly = nonSexualOnly;
                t.requiredBiterSlot        = reqBiter;
                t.requiredTargetSlot       = reqTarget;
                ladder.push_back(std::move(t));
            };

            auto pushSexVampPass = [&](int reqBiter, int reqTarget, const char* lblSexual, const char* lblSensual) {
                pushSexVampTier(true, false, reqBiter, reqTarget, tagBlacklist, reqSceneTag, initialStance, false, lblSexual);
                if (initialStance != StanceMode::None) {
                    pushSexVampTier(true, false, reqBiter, reqTarget, tagBlacklist, reqSceneTag, StanceMode::None, false, lblSexual);
                }
                pushSexVampTier(true, false, reqBiter, reqTarget, tagBlacklistNoFemdom, "", StanceMode::None, false, lblSexual);
                pushSexVampTier(true, false, reqBiter, reqTarget, {}, "", StanceMode::None, false, lblSexual);
                pushSexVampTier(false, true, reqBiter, reqTarget, tagBlacklistNoFemdom, "", StanceMode::None, false, lblSensual);
                pushSexVampTier(false, true, reqBiter, reqTarget, {}, "", StanceMode::None, false, lblSensual);
            };

            // Preserve exact (biterSlot, targetSlot) first across sexual + sensual vampire bites,
            // then biterSlot with any target. Never relax reqBiter to -1 when biterSlot >= 0 so
            // who-bites-whom is never inverted into victim-bites-vampire.
            if (biterSlot >= 0) {
                if (targetSlot >= 0) {
                    pushSexVampPass(biterSlot, targetSlot, "vbite:sex:sexual+biter+target", "vbite:sex:sensualFallback+biter+target");
                }
                pushSexVampPass(biterSlot, -1, "vbite:sex:sexual+biter", "vbite:sex:sensualFallback+biter");
            } else {
                if (targetSlot >= 0) {
                    pushSexVampPass(-1, targetSlot, "vbite:sex:sexual+target", "vbite:sex:sensualFallback+target");
                }
                pushSexVampPass(-1, -1, "vbite:sex:sexual+any", "vbite:sex:sensualFallback+any");
            }

            if (!forceFurniture && !furnType.empty()) {
                if (biterSlot >= 0) {
                    if (targetSlot >= 0) {
                        pushSexVampTier(true, false, biterSlot, targetSlot, {}, "", StanceMode::None, true, "vbite:sex:sexual+biter+target+relaxFurnitureToFloor");
                        pushSexVampTier(false, false, biterSlot, targetSlot, {}, "", StanceMode::None, true, "vbite:sex:any+biter+target+relaxFurnitureToFloor");
                    }
                    pushSexVampTier(true, false, biterSlot, -1, {}, "", StanceMode::None, true, "vbite:sex:sexual+biter+relaxFurnitureToFloor");
                    pushSexVampTier(false, false, biterSlot, -1, {}, "", StanceMode::None, true, "vbite:sex:any+biter+relaxFurnitureToFloor");
                } else {
                    if (targetSlot >= 0) {
                        pushSexVampTier(true, false, -1, targetSlot, {}, "", StanceMode::None, true, "vbite:sex:sexual+target+relaxFurnitureToFloor");
                        pushSexVampTier(false, false, -1, targetSlot, {}, "", StanceMode::None, true, "vbite:sex:any+target+relaxFurnitureToFloor");
                    }
                    pushSexVampTier(true, false, -1, -1, {}, "", StanceMode::None, true, "vbite:sex:sexual+relaxFurnitureToFloor");
                    pushSexVampTier(false, false, -1, -1, {}, "", StanceMode::None, true, "vbite:sex:any+relaxFurnitureToFloor");
                }
            }
        } else if (mode == "care") {
            std::vector<std::string> blacklist = {"sexual", "dancing"};
            if (intent == "platonic") blacklist.push_back("romantic");

            std::vector<std::string> actTokens = SplitCsvLower(activityRaw);
            if (activityRaw == "kissing") {
                actTokens = {"kissing", "frenchkissing"};
            } else if (activityRaw == "hugging") {
                actTokens = {"hugging", "cuddling"};
                blacklist.push_back("kissing");
                blacklist.push_back("frenchkissing");
            }

            std::unordered_set<std::string> tagBlacklist;
            if (intent == "transactional") {
                tagBlacklist = {"platonic", "dom", "aggressive"};
            } else if (!intent.empty()) {
                tagBlacklist = BlacklistOtherIntentsSet(intent);
            }

            std::unordered_set<int> initSet;
            if (initiatorSlot >= 0 && static_cast<size_t>(initiatorSlot) < slots.size()) {
                initSet.insert(initiatorSlot);
            }

            if (!intent.empty()) {
                ladder.push_back({actTokens, blacklist, tagBlacklist, intent, "", StanceMode::AllStanding, {}, initSet, false, "care:strict+intentTag"});
            }
            ladder.push_back({actTokens, blacklist, tagBlacklist, "", "", StanceMode::AllStanding, {}, initSet, false, "care:initiator+standing"});
            ladder.push_back({actTokens, blacklist, tagBlacklist, "", "", StanceMode::AllStanding, {}, {}, false, "care:anyActor+standing"});
            if (!actionFallbackRaw.empty()) {
                ladder.push_back({SplitCsvLower(actionFallbackRaw), blacklist, tagBlacklist, "", "", StanceMode::AllStanding, {}, {}, false, "care:fallbackAction"});
            }
            if (activityRaw != "hugging") {
                ladder.push_back({{"hugging", "cuddling"}, blacklist, tagBlacklist, "", "", StanceMode::AllStanding, {}, {}, false, "care:huggingFallback"});
            }
            ladder.push_back({actTokens, blacklist, {}, "", "", StanceMode::AnyStanding, {}, initSet, false, "care:anyStanding"});
            ladder.push_back({actTokens, blacklist, {}, "", "", StanceMode::None, {}, {}, false, "care:actionOnly"});
            ladder.push_back({{}, blacklist, {}, "", "", StanceMode::None, {}, {}, false, "care:nonSexual"});
        } else {
            const bool isDomOrAgg = (intent == "dom" || intent == "aggressive");
            if (isDomOrAgg && domPerformerSlots.empty()) {
                if (isFemDom) {
                    const bool hasExplicitMale = std::any_of(slots.begin(), slots.end(),
                        [](const SlotCompatInfo& s) { return s.effectiveSex == "male"; });
                    for (size_t i = 0; i < slots.size(); ++i) {
                        const bool qualifies = hasExplicitMale
                            ? (slots[i].effectiveSex != "male")
                            : !(slots[i].hasPenis && slots[i].effectiveSex == "agender");
                        if (qualifies) {
                            domPerformerSlots.insert(static_cast<int>(i));
                        }
                    }
                    // Fallback when all actors have effectiveSex == "male" (e.g. schlonged male + ungentified male)
                    if (domPerformerSlots.empty()) {
                        for (size_t i = 0; i < slots.size(); ++i) {
                            if (!slots[i].hasPenis) {
                                domPerformerSlots.insert(static_cast<int>(i));
                            }
                        }
                    }
                } else {
                    for (size_t i = 0; i < slots.size(); ++i) {
                        const bool actsAsMaleRole = slots[i].hasPenis &&
                            (slots[i].effectiveSex == "male" || slots[i].effectiveSex == "agender");
                        if (actsAsMaleRole) {
                            domPerformerSlots.insert(static_cast<int>(i));
                        }
                    }
                    // Fallback when no actor has a male-role schlong (e.g. ungentified male or female-only futa)
                    if (domPerformerSlots.empty()) {
                        for (size_t i = 0; i < slots.size(); ++i) {
                            if (slots[i].effectiveSex == "male" || slots[i].hasPenis) {
                                domPerformerSlots.insert(static_cast<int>(i));
                            }
                        }
                    }
                }
            }

            const bool isBed = strictFurnTypes.count("bed") > 0 ||
                               furnType.find("bed") != std::string::npos;
            const StanceMode initialStance = isBed ? StanceMode::NotAllStanding : StanceMode::None;

            std::unordered_set<std::string> tagBlacklist;
            std::string reqSceneTag;
            if (useIntentRule && !intent.empty()) {
                tagBlacklist = BlacklistOtherIntentsSet(intent);
                if (isDomOrAgg) {
                    if (isFemDom) reqSceneTag = "femdom";
                    else tagBlacklist.insert("femdom");
                }
            }
            std::unordered_set<std::string> tagBlacklistNoFemdom =
                (useIntentRule && !intent.empty()) ? BlacklistOtherIntentsSet(intent) : std::unordered_set<std::string>{};

            // Optional "Force slow start": prefer foreplay (no vaginal/anal intercourse, fisting, or
            // genital/anal oral), fall back to oral if zero foreplay scenes exist for the setup,
            // and only fall through to the full open pool if neither exists.
            if (slowStart) {
                auto appendSlowPass = [&](SlowStartFilter filterMode,
                                          const char* strictLbl,
                                          const char* relaxStanceLbl,
                                          const char* relaxFemdomLbl,
                                          const char* perfOnlyLbl,
                                          const char* relaxIntentLbl) {
                    ladder.push_back({{}, {}, tagBlacklist, reqSceneTag, "", initialStance, {}, {}, false, strictLbl, true, false, false, -1.0f, filterMode});
                    if (initialStance != StanceMode::None) {
                        ladder.push_back({{}, {}, tagBlacklist, reqSceneTag, "", StanceMode::None, {}, {}, false, relaxStanceLbl, true, false, false, -1.0f, filterMode});
                    }
                    ladder.push_back({{}, {}, tagBlacklistNoFemdom, "", "", StanceMode::None, domPerformerSlots, {}, false, relaxFemdomLbl, true, false, false, -1.0f, filterMode});
                    if (!domPerformerSlots.empty()) {
                        ladder.push_back({{}, {}, {}, "", "", StanceMode::None, domPerformerSlots, {}, false, perfOnlyLbl, true, false, false, -1.0f, filterMode});
                    }
                    ladder.push_back({{}, {}, {}, "", "", StanceMode::None, {}, {}, false, relaxIntentLbl, true, false, false, -1.0f, filterMode});
                };

                appendSlowPass(SlowStartFilter::ForeplayOnly,
                               "sex:slow:foreplay:strict",
                               "sex:slow:foreplay:relaxStance",
                               "sex:slow:foreplay:relaxFemdom",
                               "sex:slow:foreplay:performerOnly",
                               "sex:slow:foreplay:relaxIntent");
                appendSlowPass(SlowStartFilter::OralFallback,
                               "sex:slow:oral:strict",
                               "sex:slow:oral:relaxStance",
                               "sex:slow:oral:relaxFemdom",
                               "sex:slow:oral:performerOnly",
                               "sex:slow:oral:relaxIntent");
            }

            // Open-pool natural-language RAG: zero activity/phase hardlocks; include all playable
            // sexual, sensual, oral, group, and kink (e.g. spanking) scenes while respecting
            // furniture, stance on beds, and intent safety.
            ladder.push_back({{}, {}, tagBlacklist, reqSceneTag, "", initialStance, {}, {}, false, "sex:open:strict", true});
            if (initialStance != StanceMode::None) {
                ladder.push_back({{}, {}, tagBlacklist, reqSceneTag, "", StanceMode::None, {}, {}, false, "sex:open:relaxStance", true});
            }
            ladder.push_back({{}, {}, tagBlacklistNoFemdom, "", "", StanceMode::None, domPerformerSlots, {}, false, "sex:open:relaxFemdom", true});
            if (!domPerformerSlots.empty()) {
                ladder.push_back({{}, {}, {}, "", "", StanceMode::None, domPerformerSlots, {}, false, "sex:open:performerOnly", true});
            }
            ladder.push_back({{}, {}, {}, "", "", StanceMode::None, {}, {}, false, "sex:open:relaxIntent", true});
            if (!forceFurniture && !furnType.empty()) {
                ladder.push_back({{}, {}, {}, "", "", StanceMode::None, {}, {}, true, "sex:open:relaxFurnitureToFloor", true});
            }
        }

        const bool isOpenPoolRanking =
            (mode != "care" && mode != "afterglow" && mode != "dance" && mode != "vampire_bite_nonsexual");

        // Prepare normalized query vector if valid.
        std::vector<float> normQuery;
        if (queryVector && queryDim > 0) {
            normQuery.assign(queryVector, queryVector + queryDim);
            NormalizeL2(normQuery);
        }

        // Find the first tier with >= 1 matching candidate.
        std::vector<const SceneData*> tierMatches;
        const char* winningTierLabel = "";

        for (const auto& tier : ladder) {
            std::vector<const SceneData*> unvisited;
            std::vector<const SceneData*> fallbackVisited;
            std::vector<const SceneData*> fallbackCurrent;

            for (const auto& base : basePool) {
                if (!tier.allowRelaxedFurniture && !base.strictFurnOk) continue;
                if (tier.allowRelaxedFurniture && !base.strictFurnOk && !base.floorFurnOk) continue;
                if (!ScenePassesTier(base.scene, tier, actionDB, currentAvgPostureTier)) continue;

                if (isOpenPoolRanking) {
                    // In open-pool vector search, keep previously visited scenes in the pool
                    // (excluding only the scene currently playing) so visiting vaginal/spanking
                    // animations never forces a switch to an unvisited different sex act.
                    if (base.scene->id != currentSceneIdLower) {
                        unvisited.push_back(base.scene);
                    } else {
                        fallbackCurrent.push_back(base.scene);
                    }
                } else {
                    if (!visitedIds.count(base.scene->id)) {
                        unvisited.push_back(base.scene);
                    } else if (base.scene->id != currentSceneIdLower) {
                        fallbackVisited.push_back(base.scene);
                    }
                }
            }

            if (!unvisited.empty()) {
                tierMatches = std::move(unvisited);
                winningTierLabel = tier.label;
                break;
            }
            if (!fallbackVisited.empty() && tierMatches.empty()) {
                tierMatches = std::move(fallbackVisited);
                winningTierLabel = tier.label;
                break;
            }
            if (!fallbackCurrent.empty() && tierMatches.empty()) {
                tierMatches = std::move(fallbackCurrent);
                winningTierLabel = tier.label;
                break;
            }
        }

        if (tierMatches.empty()) {
            SKSE::log::warn("SceneRagDatabase::SearchScenes: 0 scenes matched after full relaxation ladder");
            return {};
        }

        // Rank surviving candidates strictly by ABTT-centered neural cosine + structural slot role - novelty.
        struct RankedScene {
            const SceneData* scene = nullptr;
            float semanticScore = 0.0f;
            float roleBonus = 0.0f;
            float rawScore = 0.0f;
            float noveltyPenalty = 0.0f;
            float finalScore = 0.0f;
            uint32_t orificeMask = 0u;
            bool inAnchorGroup = true;
        };
        std::vector<RankedScene> ranked;
        ranked.reserve(tierMatches.size());

        std::unordered_set<int> roleHintSlots = domPerformerSlots;
        if (initiatorSlot >= 0) roleHintSlots.insert(initiatorSlot);

        const bool applyPerformerBonus = (intent == "dom" || intent == "aggressive") ||
                                         (slots.size() == 2 &&
                                          (slots[0].effectiveSex == slots[1].effectiveSex ||
                                           slots[0].hasPenis == slots[1].hasPenis));

        bool usedVectors = false;
        bool usedCentered = false;
        int indexDim = 0;

        {
            std::shared_lock ragLock(m_mutex);
            indexDim = m_dimension;
            const bool canUseVectors = !normQuery.empty() &&
                                       static_cast<int>(normQuery.size()) == m_dimension;
            usedVectors = canUseVectors;
            usedCentered = canUseVectors && m_hasCentering &&
                           m_meanVec.size() == normQuery.size();

            std::vector<float> projQuery;
            if (usedCentered) {
                ProjectVectorLocked(normQuery.data(), normQuery.size(), projQuery);
            }

            const float afterglowPostureWeight = usedCentered ? 0.055f : 0.025f;
            const float openNovScale = usedCentered ? 0.85f : 0.45f;
            const float openVisitedNov = usedCentered ? 0.060f : 0.030f;
            const float openNovCap = usedCentered ? 0.110f : 0.055f;

            for (const auto* scene : tierMatches) {
                RankedScene item;
                item.scene = scene;

                auto recIt = m_records.find(scene->id);
                if (recIt != m_records.end()) {
                    const auto& rec = recIt->second;
                    if (usedCentered && rec.centeredEmbedding.size() == projQuery.size()) {
                        item.semanticScore = DotProduct(
                            projQuery.data(), rec.centeredEmbedding.data(), projQuery.size());
                    } else if (canUseVectors && rec.embedding.size() == normQuery.size()) {
                        item.semanticScore = DotProduct(
                            normQuery.data(), rec.embedding.data(), normQuery.size());
                    }
                }

                item.roleBonus = ComputeStructuralRoleBonus(
                    scene, queryTextLower, roleHintSlots, applyPerformerBonus, actionDB, usedCentered);
                if (mode == "afterglow" && currentAvgPostureTier >= 0.0f) {
                    float candTier = ComputeSceneAvgPostureTier(scene);
                    if (candTier >= 0.0f) {
                        float tierDiff = std::abs(candTier - currentAvgPostureTier);
                        item.roleBonus += afterglowPostureWeight * (std::max)(0.0f, 1.0f - (tierDiff / 3.0f));
                    }
                }

                item.rawScore = item.semanticScore + item.roleBonus;
                item.orificeMask = ComputeSceneOrificeMask(scene, actionDB);

                if (isOpenPoolRanking) {
                    float nov = openNovScale * ComputeSessionNoveltyPenalty(scene->id);
                    if (visitedIds.count(scene->id)) {
                        nov += openVisitedNov;
                    }
                    item.noveltyPenalty = (std::min)(nov, openNovCap);
                } else {
                    item.noveltyPenalty = ComputeSessionNoveltyPenalty(scene->id);
                    if (visitedIds.count(scene->id)) {
                        item.noveltyPenalty += 0.20f;
                    }
                }
                item.finalScore = item.rawScore - item.noveltyPenalty;
                ranked.push_back(item);
            }
        }

        // For Stage 2 reranking (topKCount > 0), build a shortlist ordered purely by finalScore
        // WITHOUT the single-stage anchorMask partition so all high-similarity acts/orifices
        // remain visible to the reranker, deduplicating identical normalized descriptions.
        nlohmann::json topKCandidatesJson = nlohmann::json::array();
        std::string topKLogPreview;
        if (topKCount > 0) {
            std::vector<size_t> pureOrder(ranked.size());
            for (size_t i = 0; i < ranked.size(); ++i) pureOrder[i] = i;
            std::sort(pureOrder.begin(), pureOrder.end(), [&ranked](size_t ia, size_t ib) {
                const auto& a = ranked[ia];
                const auto& b = ranked[ib];
                if (a.finalScore != b.finalScore) return a.finalScore > b.finalScore;
                return a.scene->id < b.scene->id;
            });

            std::unordered_set<std::string> seenDescs;
            std::shared_lock ragLock(m_mutex);
            for (size_t idx : pureOrder) {
                if (topKCandidatesJson.size() >= topKCount) break;
                const auto& item = ranked[idx];
                std::string desc;
                auto recIt = m_records.find(item.scene->id);
                if (recIt != m_records.end()) {
                    desc = recIt->second.normalizedDescription;
                }
                const std::string dedupKey = desc.empty() ? item.scene->id : desc;
                if (!seenDescs.insert(dedupKey).second) {
                    continue;
                }

                nlohmann::json cObj;
                cObj["id"]          = item.scene->id;
                cObj["description"] = desc;
                cObj["actions"]     = ExtractSceneCanonicalActions(item.scene, actionDB);

                nlohmann::json stances = nlohmann::json::array();
                for (const auto& a : item.scene->actors) {
                    stances.push_back(ExtractActorPostureTag(a.tags));
                }
                cObj["stances"] = std::move(stances);
                cObj["score"]   = item.finalScore;
                cObj["sem"]     = item.semanticScore;
                cObj["role"]    = item.roleBonus;
                cObj["nov"]     = item.noveltyPenalty;

                if (topKCandidatesJson.size() < 4) {
                    if (!topKLogPreview.empty()) topKLogPreview += " | ";
                    char itemBuf[192];
                    std::snprintf(itemBuf, sizeof(itemBuf), "#%zu '%s' (%.3f: sem=%.3f, role=%+.3f, nov=-%.3f)",
                                  topKCandidatesJson.size() + 1,
                                  item.scene->id.c_str(),
                                  item.finalScore,
                                  item.semanticScore,
                                  item.roleBonus,
                                  item.noveltyPenalty);
                    topKLogPreview += itemBuf;
                }

                topKCandidatesJson.push_back(std::move(cObj));
            }
        }

        if (isOpenPoolRanking && !ranked.empty()) {
            // Let pure neural similarity + structural slot role pick the #1 raw winner (`anchorMask`),
            // then rotate freshness/novelty strictly among scenes matching `anchorMask` within the anchor window
            // so novelty never flips vaginal -> anal or spanking -> intercourse.
            size_t bestRawIdx = 0;
            for (size_t i = 1; i < ranked.size(); ++i) {
                if (ranked[i].rawScore > ranked[bestRawIdx].rawScore) {
                    bestRawIdx = i;
                }
            }
            const float anchorRawScore = ranked[bestRawIdx].rawScore;
            const uint32_t anchorMask = ranked[bestRawIdx].orificeMask;
            const float anchorWindow = usedCentered ? 0.12f : 0.06f;
            for (auto& item : ranked) {
                item.inAnchorGroup = (item.orificeMask == anchorMask) &&
                                     (item.rawScore >= anchorRawScore - anchorWindow);
            }
        }

        std::sort(ranked.begin(), ranked.end(), [](const RankedScene& a, const RankedScene& b) {
            if (a.inAnchorGroup != b.inAnchorGroup) return a.inAnchorGroup > b.inAnchorGroup;
            if (a.finalScore != b.finalScore) return a.finalScore > b.finalScore;
            return a.scene->id < b.scene->id;
        });

        // Adaptive Top-K band rotation: sample among up to 4 candidates near #1 that share
        // #1's OStim orifice profile and posture/facing metadata so variety stays coherent.
        constexpr size_t kMaxBand = 4;
        const float bandMargin = isOpenPoolRanking
            ? (usedCentered ? 0.045f : 0.020f)
            : (usedCentered ? 0.075f : 0.040f);
        const double softmaxTemp = usedCentered ? 12.0 : 25.0;
        const float topScore = ranked[0].finalScore;
        const uint32_t topMask = ranked[0].orificeMask;
        const float topPostureTier = ComputeSceneAvgPostureTier(ranked[0].scene);
        const bool topFromBehind = SceneIsFromBehind(ranked[0].scene);

        std::vector<size_t> bandIndices;
        bandIndices.reserve(kMaxBand);
        for (size_t i = 0; i < ranked.size() && bandIndices.size() < kMaxBand; ++i) {
            if (ranked[i].finalScore < topScore - bandMargin) {
                break;
            }
            if (isOpenPoolRanking) {
                if (ranked[i].orificeMask != topMask) {
                    continue;
                }
                if (topPostureTier >= 0.0f) {
                    float candTier = ComputeSceneAvgPostureTier(ranked[i].scene);
                    if (candTier >= 0.0f && std::abs(candTier - topPostureTier) > 1.0f) {
                        continue;
                    }
                }
                if (actorCount == 2 && SceneIsFromBehind(ranked[i].scene) != topFromBehind) {
                    continue;
                }
            }
            bandIndices.push_back(i);
        }

        size_t chosenIdx = 0;
        if (bandIndices.size() > 1) {
            std::vector<double> weights(bandIndices.size());
            for (size_t i = 0; i < bandIndices.size(); ++i) {
                float delta = ranked[bandIndices[i]].finalScore - (topScore - bandMargin);
                weights[i] = std::exp(static_cast<double>(delta) * softmaxTemp);
            }
            thread_local std::mt19937 s_rng{std::random_device{}()};
            std::discrete_distribution<size_t> dist(weights.begin(), weights.end());
            chosenIdx = bandIndices[dist(s_rng)];
        }

        const std::string chosenId = ranked[chosenIdx].scene->id;
        const char* vecLabel = usedVectors ? (usedCentered ? "abtt" : "raw") : "none";

        if (topKCount > 0) {
            SKSE::log::info(
                "SceneRagSearch(TopK): returned {}/{} candidates (tier='{}', pool={}, visited={}, "
                "vec={}(dim={}), fallback='{}') | top: {}",
                topKCandidatesJson.size(), topKCount, winningTierLabel, ranked.size(),
                visitedIds.size(), vecLabel, indexDim, chosenId, topKLogPreview);

            nlohmann::json resp;
            resp["tier"]            = winningTierLabel;
            resp["pool"]            = ranked.size();
            resp["usedVectors"]     = usedVectors;
            resp["usedCentered"]    = usedCentered;
            resp["fallbackSceneId"] = chosenId;
            resp["candidates"]      = std::move(topKCandidatesJson);
            return resp.dump();
        }

        RecordSceneSelection(chosenId);

        std::string topSummary;
        const size_t previewCount = (std::min)(ranked.size(), size_t(4));
        for (size_t i = 0; i < previewCount; ++i) {
            if (!topSummary.empty()) topSummary += " | ";
            char itemBuf[192];
            std::snprintf(itemBuf, sizeof(itemBuf), "#%zu '%s'%s (%.3f: sem=%.3f, role=%+.3f, nov=-%.3f)",
                          i + 1,
                          ranked[i].scene->id.c_str(),
                          (i == chosenIdx) ? "*" : "",
                          ranked[i].finalScore,
                          ranked[i].semanticScore,
                          ranked[i].roleBonus,
                          ranked[i].noveltyPenalty);
            topSummary += itemBuf;
        }

        std::string chosenDesc;
        {
            std::shared_lock ragLock(m_mutex);
            auto recIt = m_records.find(chosenId);
            if (recIt != m_records.end()) {
                chosenDesc = recIt->second.normalizedDescription;
            }
        }

        SKSE::log::info(
            "SceneRagSearch: selected '{}' [band #{}/{}] (score={:.3f}, sem={:.3f}, role={:+.3f}, nov=-{:.3f}, "
            "tier='{}', pool={}, visited={}, vec={}(dim={})) | top: {}",
            chosenId, chosenIdx + 1, bandIndices.size(),
            ranked[chosenIdx].finalScore, ranked[chosenIdx].semanticScore,
            ranked[chosenIdx].roleBonus, ranked[chosenIdx].noveltyPenalty,
            winningTierLabel, ranked.size(), visitedIds.size(),
            vecLabel, indexDim, topSummary);
        SKSE::log::debug("SceneRagSearch: query='{}' -> chosenDesc='{}'", queryTextLower, chosenDesc);

        return chosenId;
    }

    bool SceneRagDatabase::SceneMatchesDanceFilter(
        const SceneData* scene,
        const std::string& requiredTagsCsv,
        const std::string& excludedTagsCsv) {
        if (!scene) return false;
        const auto& actionDB = ActionDatabase::GetSingleton();
        if (!SceneIsNonSexualForDance(scene, actionDB)) return false;

        const auto excluded = SplitCsvLower(excludedTagsCsv);
        for (const auto& tok : excluded) {
            if (SceneMatchesSceneTagOrAction(scene, tok, actionDB)) {
                return false;
            }
        }

        const auto required = SplitCsvLower(requiredTagsCsv);
        if (!required.empty()) {
            for (const auto& tok : required) {
                if (SceneMatchesSceneTagOrAction(scene, tok, actionDB)) {
                    return true;
                }
            }
            return false;
        }

        return SceneIsDanceScene(scene, actionDB);
    }

    namespace {
        std::string NormalizeDanceTypeToken(const std::string& raw) {
            std::string tok = StringUtils::ToLowerCopy(raw);
            size_t start = tok.find_first_not_of(" \t\r\n");
            if (start == std::string::npos) return {};
            size_t end = tok.find_last_not_of(" \t\r\n");
            tok = tok.substr(start, end - start + 1);
            auto it = OStimNavigatorAPI::kDanceTypeAliases.find(tok);
            if (it != OStimNavigatorAPI::kDanceTypeAliases.end()) {
                return it->second;
            }
            return tok;
        }

        const std::unordered_set<std::string>& GenericNonDanceStyleTags() {
            static const std::unordered_set<std::string> kGeneric = {
                "dance", "dancing", "ballroom",
                "mf", "fm", "ff", "mm", "fff", "mmm", "fmm", "ffm", "solo", "futa",
                "straight", "gay", "lesbian",
                "romantic", "platonic", "lustful", "transactional", "dom", "aggressive", "femdom",
                "idle", "intro", "standing", "sitting", "kneeling", "lying",
                "behind", "facing", "facingaway",
                "sex", "sexual", "sfw", "nsfw", "softcore",
            };
            return kGeneric;
        }
    }  // namespace

    std::vector<std::string> SceneRagDatabase::GetSceneDanceTypes(
        const SceneData* scene,
        const std::string& requiredTagsCsv) {
        std::vector<std::string> out;
        if (!scene) return out;

        std::unordered_set<std::string> seen;
        auto addType = [&](const std::string& raw) {
            std::string norm = NormalizeDanceTypeToken(raw);
            if (!norm.empty() && seen.insert(norm).second) {
                out.push_back(std::move(norm));
            }
        };

        // 1. Prefer curated danceTypes from OStimNetMetaData.json when present.
        if (const auto* meta = OStimNetMetaData::GetSingleton().GetSceneMeta(scene->id)) {
            if (!meta->danceTypes.empty()) {
                for (const auto& dt : meta->danceTypes) {
                    addType(dt);
                }
                return out;
            }
        }

        // 2. Fallback: extract distinctive non-generic tags from the scene's own OStim tags.
        const auto& genericTags = GenericNonDanceStyleTags();
        std::unordered_set<std::string> requiredSet;
        for (const auto& tok : SplitCsvLower(requiredTagsCsv)) {
            requiredSet.insert(tok);
        }

        for (const auto& rawTag : scene->tags) {
            const std::string low = StringUtils::ToLowerCopy(rawTag);
            if (low.empty() || genericTags.count(low) || requiredSet.count(low)) {
                continue;
            }
            addType(low);
        }
        return out;
    }

    bool SceneRagDatabase::SceneMatchesDanceType(
        const SceneData* scene,
        const std::string& danceTypeLower,
        const std::string& requiredTagsCsv) {
        if (!scene || danceTypeLower.empty()) return false;
        const std::string target = NormalizeDanceTypeToken(danceTypeLower);
        if (target.empty()) return false;

        const auto types = GetSceneDanceTypes(scene, requiredTagsCsv);
        for (const auto& t : types) {
            if (t == target) return true;
        }
        return false;
    }

    bool SceneRagDatabase::SceneIsVampireBite(const SceneData* scene, bool* outIsSexual) {
        if (outIsSexual) *outIsSexual = false;
        if (!scene) return false;
        const auto& actionDB = ActionDatabase::GetSingleton();
        if (!SceneIsVampireBiteScene(scene, actionDB)) return false;
        if (outIsSexual) {
            *outIsSexual = !SceneIsNonSexualForDance(scene, actionDB);
        }
        return true;
    }

    bool SceneRagDatabase::HasVampireBiteScenes(bool allowSexual, bool allowNonSexual) const {
        if (!allowSexual && !allowNonSexual) return false;
        auto& sceneDB = SceneDatabase::GetSingleton();
        auto& actionDB = ActionDatabase::GetSingleton();
        if (!sceneDB.IsLoaded()) return false;

        const bool allowSF = SkyrimNetIntegration::GetSingleton().IsOStimNetSpawnedFurnitureAllowed();
        std::shared_lock ragLock(m_mutex);
        for (const auto* scene : sceneDB.GetAllScenes()) {
            if (!scene) continue;
            const bool blockedByNonRandom = scene->isSpawnedFurniture
                ? !allowSF
                : scene->noRandomSelection;
            if (scene->isTransition || blockedByNonRandom || scene->isIntroOrIdle) continue;
            if (!SceneIsVampireBiteScene(scene, actionDB)) continue;
            if (!SceneHasPlayableOpenPoolAction(scene, actionDB)) continue;
            auto recIt = m_records.find(scene->id);
            if (recIt != m_records.end() && recIt->second.isClimaxStage) {
                continue;
            }
            const bool isNonSex = SceneIsNonSexualForDance(scene, actionDB);
            if ((isNonSex && allowNonSexual) || (!isNonSex && allowSexual)) {
                return true;
            }
        }
        return false;
    }

    bool SceneRagDatabase::HasCompatibleVampireBiteScene(
        const uint32_t* actorFormIDs,
        uint32_t actorCount,
        bool sortActorsForOStim,
        const char* furnitureType,
        bool inferThreadFurniture,
        bool allowSexual,
        bool allowNonSexual,
        bool allowSpawnedFurniture,
        const char* excludeSceneId,
        uint32_t requiredBiterFormID,
        uint32_t requiredTargetFormID) const {
        if (!actorFormIDs || actorCount == 0 || (!allowSexual && !allowNonSexual)) {
            return false;
        }
        if (requiredBiterFormID != 0 && requiredBiterFormID == requiredTargetFormID) {
            return false;
        }

        auto& sceneDB = SceneDatabase::GetSingleton();
        auto& actionDB = ActionDatabase::GetSingleton();
        auto& furnDB = FurnitureDatabase::GetSingleton();
        auto& propsDB = ActorPropertiesDatabase::GetSingleton();
        if (!sceneDB.IsLoaded()) return false;

        std::vector<RE::Actor*> actors;
        actors.reserve(actorCount);
        for (uint32_t i = 0; i < actorCount; ++i) {
            if (actorFormIDs[i] != 0) {
                if (auto* a = RE::TESForm::LookupByID<RE::Actor>(actorFormIDs[i])) {
                    actors.push_back(a);
                }
            }
        }
        if (actors.size() != actorCount) return false;

        auto filterDefaults = SceneFilter::GetThreadDefaultSettings();
        const bool useIntendedSex = filterDefaults.useIntendedSex;
        const bool validateReqs = filterDefaults.validateRequirements;

        if (validateReqs && propsDB.IsLoaded()) {
            propsDB.ClearCache();
        }

        std::vector<SlotCompatInfo> slots(actors.size());
        for (size_t i = 0; i < actors.size(); ++i) {
            slots[i] = BuildActorSlotInfo(actors[i], true, propsDB);
        }
        bool allowSamePenisSwap = false;
        if (sortActorsForOStim && slots.size() > 1) {
            FormUtils::SortSlotsForOStim(slots);
            if (slots.size() == 2 && slots[0].hasPenis == slots[1].hasPenis) {
                const bool hasPlayer = (slots[0].actor && slots[0].actor->IsPlayerRef()) ||
                                       (slots[1].actor && slots[1].actor->IsPlayerRef());
                if (!hasPlayer ||
                    (!FormUtils::IsGlobalEnabled(0xDF1, "OStim.esp") &&
                     !FormUtils::IsGlobalEnabled(0xDF2, "OStim.esp"))) {
                    // StartOStimVampireBite passes [biter, target] (with fallback to [target, biter]) before
                    // OActorUtil.Sort, so either ordering is reachable pre-start when both share schlong status.
                    allowSamePenisSwap = true;
                }
            }
        }

        std::string furnType = StringUtils::ToLowerCopy(furnitureType ? furnitureType : "");
        if (furnType == "none" || furnType == "floor") furnType.clear();

        std::unordered_set<std::string> strictFurnTypes;
        if (furnDB.IsLoaded()) {
            if (!furnType.empty()) {
                strictFurnTypes = furnDB.GetFurnitureTypesFromID(furnType);
            } else if (inferThreadFurniture && slots[0].actor) {
                strictFurnTypes = furnDB.GetFurnitureTypesFromActor(slots[0].actor);
            } else {
                strictFurnTypes = furnDB.GetFurnitureTypesFromID("none");
            }
        }

        std::string excludedLower = StringUtils::ToLowerCopy(excludeSceneId ? excludeSceneId : "");
        const bool checkReqs = validateReqs && actionDB.IsLoaded() && propsDB.IsLoaded();
        const auto& countBucket = sceneDB.GetScenesByActorCount(static_cast<uint32_t>(slots.size()));
        std::vector<SlotCompatInfo> swappedSlots;
        if (allowSamePenisSwap) {
            swappedSlots = {slots[1], slots[0]};
        }

        auto resolveSlotIndex = [](const std::vector<SlotCompatInfo>& vec, uint32_t fid) -> int {
            if (fid == 0) return -1;
            for (size_t i = 0; i < vec.size(); ++i) {
                if (vec[i].actor && vec[i].actor->GetFormID() == fid) {
                    return static_cast<int>(i);
                }
            }
            return -1;
        };

        const int biterIdx = resolveSlotIndex(slots, requiredBiterFormID);
        if (requiredBiterFormID != 0 && biterIdx < 0) return false;
        const int targetIdx = resolveSlotIndex(slots, requiredTargetFormID);
        if (requiredTargetFormID != 0 && targetIdx < 0) return false;

        const int swappedBiterIdx = allowSamePenisSwap ? resolveSlotIndex(swappedSlots, requiredBiterFormID) : -1;
        const int swappedTargetIdx = allowSamePenisSwap ? resolveSlotIndex(swappedSlots, requiredTargetFormID) : -1;
        const bool checkRoleSlots = (biterIdx >= 0 || targetIdx >= 0);

        std::shared_lock ragLock(m_mutex);
        for (const auto* scene : countBucket) {
            if (!scene) continue;
            const bool blockedByNonRandom = scene->isSpawnedFurniture
                ? !allowSpawnedFurniture
                : scene->noRandomSelection;
            if (scene->isTransition || blockedByNonRandom || scene->isIntroOrIdle) continue;
            if (!excludedLower.empty() && StringUtils::ToLowerCopy(scene->id) == excludedLower) continue;
            if (!SceneIsVampireBiteScene(scene, actionDB)) continue;
            if (!SceneHasPlayableOpenPoolAction(scene, actionDB)) continue;

            auto recIt = m_records.find(scene->id);
            if (recIt != m_records.end() && recIt->second.isClimaxStage) {
                continue;
            }

            const bool isNonSex = SceneIsNonSexualForDance(scene, actionDB);
            if (isNonSex && !allowNonSexual) continue;
            if (!isNonSex && !allowSexual) continue;

            const bool furnOk = furnDB.IsLoaded()
                ? furnDB.IsSceneCompatible(strictFurnTypes, scene->furnitureType)
                : (scene->furnitureType == furnType);
            if (!furnOk) continue;

            const bool primaryOk = CheckSceneActorCompat(scene, slots, useIntendedSex, checkReqs) &&
                (!checkRoleSlots || SceneHasVampireBiteBySlot(scene, biterIdx, targetIdx, actionDB));
            if (primaryOk) {
                return true;
            }

            if (allowSamePenisSwap) {
                const bool swappedOk = CheckSceneActorCompat(scene, swappedSlots, useIntendedSex, checkReqs) &&
                    (!checkRoleSlots || SceneHasVampireBiteBySlot(scene, swappedBiterIdx, swappedTargetIdx, actionDB));
                if (swappedOk) {
                    return true;
                }
            }
        }
        return false;
    }

}  // namespace OStimNavigator
