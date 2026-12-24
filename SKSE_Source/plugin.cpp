#include <Windows.h>
#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/spdlog.h>
#include <map>

#include "PCH.h"
#include "src/OStimIntegration.h"
#include "src/ActionDatabase.h"
#include "src/SceneDescriptionBuilder.h"
#include "src/SceneDescriptionData.h"
#include "src/ActorPropertiesDatabase.h"
#include "src/FurnitureDatabase.h"
#include "src/OStimNetMetaData.h"
#include "src/SceneDatabase.h"
#include "src/UI.h"
#include "src/PrismaUIManager.h"
#include "src/Papyrus.h"
#include "src/SkyrimNetIntegration.h"
#include "src/OStimNetIntegration.h"
#include "src/Settings.h"
#include "src/PulloutSceneSearch.h"
#include "src/SceneFilter.h"
#include "src/SceneRagDatabase.h"
#include "src/StringUtils.h"

using namespace SKSE;

namespace {
    void SetupLogging() {
        auto logDir = SKSE::log::log_directory();
        if (!logDir) {
            if (auto* console = RE::ConsoleLog::GetSingleton()) {
                console->Print("OstimNavigator: log directory unavailable");
            }
            return;
        }

        std::filesystem::path logPath = *logDir;
        if (!std::filesystem::is_directory(logPath)) {
            logPath = logPath.parent_path();
        }
        logPath /= "OstimNavigator.log";

        std::error_code ec;
        std::filesystem::create_directories(logPath.parent_path(), ec);
        if (ec) {
            if (auto* console = RE::ConsoleLog::GetSingleton()) {
                console->Print("OstimNavigator: failed to create log folder (%s)", ec.message().c_str());
            }
            return;
        }

        auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(logPath.string(), true);
        auto logger = std::make_shared<spdlog::logger>("OstimNavigator", std::move(sink));
        logger->set_level(spdlog::level::trace);
        logger->flush_on(spdlog::level::info);
        logger->set_pattern("[%H:%M:%S] [%l] %v");

        spdlog::set_default_logger(std::move(logger));
    }

    void PrintToConsole(std::string_view message) {
        SKSE::log::info("{}", message);
        if (auto* console = RE::ConsoleLog::GetSingleton()) {
            console->Print("%s", message.data());
        }
    }
}

SKSEPluginLoad(const LoadInterface* skse) {
    SKSE::Init(skse);

    SetupLogging();
    SKSE::log::info("OstimNavigator plugin loading...");

    // Check if OStim is loaded (it should load before us alphabetically)
    if (const auto* ostimInfo = skse->GetPluginInfo("OStim")) {
        SKSE::log::info("Found OStim plugin version {}.{}.{}",
            ostimInfo->version >> 24,
            (ostimInfo->version >> 16) & 0xFF,
            (ostimInfo->version >> 8) & 0xFF);
    }

    if (const auto* messaging = SKSE::GetMessagingInterface()) {
        if (!messaging->RegisterListener([](SKSE::MessagingInterface::Message* message) {
                switch (message->type) {
                    case SKSE::MessagingInterface::kPreLoadGame:
                        SKSE::log::debug("PreLoadGame...");
                        OStimNavigator::PrismaUIManager::GetSingleton().Hide();
                        break;

                    case SKSE::MessagingInterface::kPostLoadGame:
                    case SKSE::MessagingInterface::kNewGame:
                        SKSE::log::debug("New game/Load...");
                        if (!OStimNavigator::OStimIntegration::GetSingleton().IsOStimAvailable()) {
                            SKSE::log::warn("Retrying OStim integration...");
                            OStimNavigator::OStimIntegration::GetSingleton().Initialize(
                                SKSE::PluginDeclaration::GetSingleton()->GetName().data(),
                                SKSE::PluginDeclaration::GetSingleton()->GetVersion());
                        }
                        OStimNavigator::SceneRagDatabase::GetSingleton().ResetSessionHistory();
                        OStimNavigator::SceneRagDatabase::GetSingleton().SyncWithSkyrimNet();
                        // OStimNavigator::PrismaUIManager::GetSingleton().Show();
                        break;

                    case SKSE::MessagingInterface::kDataLoaded: {
                        SKSE::log::info("Data loaded successfully.");

                        // Load settings from OStimNavigator.ini
                        Settings::GetSingleton().Load();
                        Settings::GetSingleton().ApplyLogLevel();

                        // Initialize OStim integration
                        OStimNavigator::OStimIntegration::GetSingleton().Initialize(
                            SKSE::PluginDeclaration::GetSingleton()->GetName().data(),
                            SKSE::PluginDeclaration::GetSingleton()->GetVersion());

                        // Load furniture database (must be loaded before scenes for furniture validation)
                        OStimNavigator::FurnitureDatabase::GetSingleton().LoadFurnitureTypes();

                        // Load action database (must be loaded before scenes)
                        OStimNavigator::ActionDatabase::GetSingleton().LoadActions();

                        // Load actor properties database
                        OStimNavigator::ActorPropertiesDatabase::GetSingleton().LoadActorProperties();

                        const bool ostimNetInstalled = OStimNavigator::OStimNetIntegration::IsOStimNetAvailable();
                        if (ostimNetInstalled) {
                            // Load animation description database
                            OStimNavigator::OStimNetMetaData::GetSingleton().LoadDescriptions();

                            // Load scene meta database
                            OStimNavigator::OStimNetMetaData::GetSingleton().LoadSceneMeta();
                        } else {
                            SKSE::log::info("OStimNet not installed — skipping OStimNet descriptions and metadata.");
                        }

                        // Load scene database
                        OStimNavigator::SceneDatabase::GetSingleton().LoadScenes();

                        if (ostimNetInstalled) {
                            // Auto-populate positions in scene meta from scene tags (skips scenes that already have positions)
                            OStimNavigator::OStimNetMetaData::GetSingleton().AutoPopulatePositions();
                        }

                        // Initialize PrismaUI (acquire API handle once at data load time)
                        OStimNavigator::PrismaUIManager::GetSingleton().Initialize();

                        // Initialize SkyrimNet integration (optional — graceful if absent)
                        OStimNavigator::SkyrimNetIntegration::GetSingleton().Initialize();

                        // Build RAG scene description index + load cached embeddings from disk
                        OStimNavigator::SceneRagDatabase::GetSingleton().InitializeIndex();
                        OStimNavigator::SceneRagDatabase::GetSingleton().SyncWithSkyrimNet();

                        // Register UI elements
                        OStimNavigator::UI::Register();

                        if (auto* console = RE::ConsoleLog::GetSingleton()) {
                            console->Print("OstimNavigator: Ready");
                        }
                        break;
                    }

                    default:
                        break;
                }
            })) {
            SKSE::log::critical("Failed to register messaging listener.");
            return false;
        }
    } else {
        SKSE::log::critical("Messaging interface unavailable.");
        return false;
    }

    if (const auto* papyrus = SKSE::GetPapyrusInterface()) {
        if (!papyrus->Register(OStimNavigator::Papyrus::Register)) {
            SKSE::log::critical("Failed to register Papyrus functions.");
            return false;
        }
    } else {
        SKSE::log::critical("Papyrus interface unavailable.");
        return false;
    }

    return true;
}

// =============================================================================
// Public API exports
// =============================================================================

extern "C" __declspec(dllexport)
const char* ONavBuildSceneDescription(const char* sceneId, uint32_t threadID) {
    if (!sceneId) return "";
    auto* scene = OStimNavigator::SceneDatabase::GetSingleton().GetSceneByID(sceneId);
    if (!scene) return "";
    thread_local std::string s_result;
    s_result = OStimNavigator::BuildSceneDescription(*scene, threadID);
    return s_result.c_str();
}

extern "C" __declspec(dllexport)
const char* ONavGetAnimationDescription(const char* sceneId) {
    if (!sceneId) return "";
    if (!OStimNavigator::OStimNetIntegration::IsOStimNetAvailable()) return "";
    OStimNavigator::OStimNetIntegration::LoadAnimationDescriptions();
    const auto* descEntry = OStimNavigator::OStimNetMetaData::GetSingleton().GetEffectiveDescription(sceneId);
    if (!descEntry || descEntry->description.empty()) return "";
    thread_local std::string s_result;
    s_result = descEntry->description;
    return s_result.c_str();
}

extern "C" __declspec(dllexport)
bool ONavIsIdle(const char* sceneId) {
    if (!sceneId) {
        SKSE::log::debug("ONavIsIdle: called with null sceneId -> false");
        return false;
    }
    const auto* scene = OStimNavigator::SceneDatabase::GetSingleton().GetSceneByID(sceneId);
    if (!scene) {
        SKSE::log::debug("ONavIsIdle: scene '{}' not found -> false", sceneId);
        return false;
    }
    for (const auto& tag : scene->tags) {
        if (tag == "idle") {
            SKSE::log::debug("ONavIsIdle: scene '{}' has tag 'idle' -> true", sceneId);
            return true;
        }
    }
    SKSE::log::debug("ONavIsIdle: scene '{}' -> false", sceneId);
    return false;
}

extern "C" __declspec(dllexport)
bool ONavIsIntro(const char* sceneId) {
    if (!sceneId) {
        SKSE::log::debug("ONavIsIntro: called with null sceneId -> false");
        return false;
    }
    const auto* scene = OStimNavigator::SceneDatabase::GetSingleton().GetSceneByID(sceneId);
    if (!scene) {
        SKSE::log::debug("ONavIsIntro: scene '{}' not found -> false", sceneId);
        return false;
    }
    for (const auto& tag : scene->tags) {
        if (tag == "intro") {
            SKSE::log::debug("ONavIsIntro: scene '{}' has tag 'intro' -> true", sceneId);
            return true;
        }
    }
    SKSE::log::debug("ONavIsIntro: scene '{}' -> false", sceneId);
    return false;
}

extern "C" __declspec(dllexport)
bool ONavIsTransit(const char* sceneId) {
    if (!sceneId) {
        SKSE::log::debug("ONavIsTransit: called with null sceneId -> false");
        return false;
    }
    const auto* scene = OStimNavigator::SceneDatabase::GetSingleton().GetSceneByID(sceneId);
    if (!scene) {
        SKSE::log::debug("ONavIsTransit: scene '{}' not found -> false", sceneId);
        return false;
    }
    if (scene->isTransition) {
        SKSE::log::debug("ONavIsTransit: scene '{}' isTransition -> true", sceneId);
        return true;
    }
    SKSE::log::debug("ONavIsTransit: scene '{}' -> false", sceneId);
    return false;
}

// Shared helper: priority order for body parts that receive cum
namespace {
    static const char* kCumPartPriority[] = {
        "vagina", "anus", "mouth", "breast", "nipple", "hand", "foot"
    };

    std::string BestCumPart(const std::unordered_set<std::string>& reqs) {
        for (const auto* p : kCumPartPriority) {
            if (reqs.count(p)) return p;
        }
        return "";
    }

    // Returns a map of counterpartIndex -> set<area> covering all penis-based actions
    // where the given actorPosition is the penetrating party.
    std::map<int, std::vector<std::string>> CollectCumTargets(
        const OStimNavigator::SceneData& scene,
        OStimNavigator::ActionDatabase& actionDB,
        int actorPosition)
    {
        std::map<int, std::vector<std::string>> results; // counterpartIdx -> areas (ordered, deduped)

        for (const auto& sceneAction : scene.actions) {
            const OStimNavigator::ActionData* data = actionDB.GetAction(sceneAction.type);
            if (!data) continue;

            int counterpart = -1;
            std::string part;

            // Case A: actorPosition is "actor" role with penis
            if (sceneAction.actor == actorPosition
                    && data->actorRequirements.count("penis")
                    && sceneAction.target >= 0) {
                counterpart = sceneAction.target;
                part = BestCumPart(data->targetRequirements);
            }
            // Case B: actorPosition is "target" role with penis
            else if (sceneAction.target == actorPosition
                    && data->targetRequirements.count("penis")
                    && sceneAction.actor >= 0) {
                counterpart = sceneAction.actor;
                part = BestCumPart(data->actorRequirements);
            }

            if (counterpart >= 0 && !part.empty()) {
                auto& areas = results[counterpart];
                if (std::find(areas.begin(), areas.end(), part) == areas.end()) {
                    areas.push_back(part);
                }
            }
        }

        return results;
    }
}

extern "C" __declspec(dllexport)
const char* ONavGetCumTargets(const char* sceneId, int actorPosition) {
    if (!sceneId) return "[]";
    const auto* scene = OStimNavigator::SceneDatabase::GetSingleton().GetSceneByID(sceneId);
    if (!scene) return "[]";

    auto targets = CollectCumTargets(*scene, OStimNavigator::ActionDatabase::GetSingleton(), actorPosition);
    if (targets.empty()) return "[]";

    // Build JSON: [{"counterpartIndex":1,"areas":["vagina","anus"]}, ...]
    std::string json = "[";
    bool firstEntry = true;
    for (const auto& [counterpart, areas] : targets) {
        if (!firstEntry) json += ",";
        firstEntry = false;
        json += "{\"counterpartIndex\":" + std::to_string(counterpart) + ",\"areas\":[";
        for (size_t i = 0; i < areas.size(); ++i) {
            if (i > 0) json += ",";
            json += "\"" + areas[i] + "\"";
        }
        json += "]}";
    }
    json += "]";

    thread_local std::string s_result;
    s_result = std::move(json);
    return s_result.c_str();
}

extern "C" __declspec(dllexport)
const char* ONavGetPositionDisplayNames() {
    std::string json = "{";
    bool first = true;
    for (const auto& [id, display] : OStimNavigatorAPI::kPositionDisplayNames) {
        if (!first) json += ",";
        first = false;
        // Escape quotes inside display strings
        std::string escaped;
        for (char c : display) { if (c == '"') escaped += "\\\""; else escaped += c; }
        json += "\"" + id + "\":\"" + escaped + "\"";
    }
    json += "}";
    thread_local std::string s_result;
    s_result = std::move(json);
    return s_result.c_str();
}

extern "C" __declspec(dllexport)
const char* ONavGetPositionAliases() {
    std::string json = "{";
    bool first = true;
    for (const auto& [alias, canonical] : OStimNavigatorAPI::kPositionAliases) {
        if (!first) json += ",";
        first = false;
        json += "\"" + alias + "\":\"" + canonical + "\"";
    }
    json += "}";
    thread_local std::string s_result;
    s_result = std::move(json);
    return s_result.c_str();
}

extern "C" __declspec(dllexport)
const char* ONavGetCanonicalPositions() {
    const auto& positions = OStimNavigator::OStimNetMetaData::GetSingleton().GetPositionSuggestions();
    std::string json = "[";
    for (size_t i = 0; i < positions.size(); ++i) {
        if (i > 0) json += ",";
        json += "\"" + positions[i] + "\"";
    }
    json += "]";
    thread_local std::string s_result;
    s_result = std::move(json);
    return s_result.c_str();
}

extern "C" __declspec(dllexport)
const char* ONavGetAllPositions() {
    auto positions = OStimNavigator::SceneDatabase::GetSingleton().GetAllPositions();
    std::string json = "[";
    for (size_t i = 0; i < positions.size(); ++i) {
        if (i > 0) json += ",";
        json += "\"" + positions[i] + "\"";
    }
    json += "]";
    thread_local std::string s_result;
    s_result = std::move(json);
    return s_result.c_str();
}

extern "C" __declspec(dllexport)
const char* ONavGetThreadPositions(uint32_t threadID) {
    thread_local std::string s_result;
    s_result = OStimNavigator::SceneFilter::GetThreadPositionsJson(threadID);
    return s_result.c_str();
}

extern "C" __declspec(dllexport)
const char* ONavGetSetupPositions(const uint32_t* actorFormIDs, uint32_t actorCount, const char* furnitureType) {
    thread_local std::string s_result;
    s_result = OStimNavigator::SceneFilter::GetSetupPositionsJson(actorFormIDs, actorCount, furnitureType);
    return s_result.c_str();
}

extern "C" __declspec(dllexport)
const char* ONavGetAllActions(const char* tag) {
    std::vector<std::string> actions;
    if (tag && tag[0] != '\0') {
        auto withTag = OStimNavigator::ActionDatabase::GetSingleton().GetActionsWithTag(tag);
        for (const auto& a : OStimNavigator::ActionDatabase::GetSingleton().GetAvailableActionTypes()) {
            if (withTag.count(a)) actions.push_back(a);
        }
    } else {
        actions = OStimNavigator::ActionDatabase::GetSingleton().GetAvailableActionTypes();
    }
    std::string json = "[";
    for (size_t i = 0; i < actions.size(); ++i) {
        if (i > 0) json += ",";
        json += "\"" + actions[i] + "\"";
    }
    json += "]";
    thread_local std::string s_result;
    s_result = std::move(json);
    return s_result.c_str();
}

extern "C" __declspec(dllexport)
const char* ONavGetThreadActions(uint32_t threadID, const char* tag) {
    thread_local std::string s_result;
    s_result = OStimNavigator::SceneFilter::GetThreadActionsJson(threadID, tag);
    return s_result.c_str();
}

extern "C" __declspec(dllexport)
const char* ONavGetSetupActions(const uint32_t* actorFormIDs, uint32_t actorCount, const char* furnitureType, const char* tag) {
    thread_local std::string s_result;
    s_result = OStimNavigator::SceneFilter::GetSetupActionsJson(actorFormIDs, actorCount, furnitureType, tag);
    return s_result.c_str();
}

extern "C" __declspec(dllexport)
const char* ONavGetFurnitureTypesWithSexScenes(uint32_t minSceneCount, uint32_t centerRefID, float radius) {
    if (minSceneCount == 0) minSceneCount = 1;

    // id -> minimum distance to a matching nearby ref (-1.0 when no scan)
    std::unordered_map<std::string, float> nearbyTypeDistances;
    if (centerRefID != 0) {
        auto* centerRef = RE::TESForm::LookupByID<RE::TESObjectREFR>(centerRefID);
        if (centerRef) {
            RE::NiPoint3 centerPos = centerRef->GetPosition();
            RE::TES::GetSingleton()->ForEachReferenceInRange(centerRef, radius, [&](RE::TESObjectREFR* ref) {
                if (!ref || ref->IsDisabled() || ref->IsDeleted()) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                const auto* ft = OStimNavigator::FurnitureDatabase::GetSingleton().GetFurnitureType(ref);
                float dist = -1.0f;
                while (ft) {
                    if (ft->sceneCount >= minSceneCount) {
                        if (dist < 0.0f) {
                            dist = (centerPos - ref->GetPosition()).Length();
                        }
                        auto it = nearbyTypeDistances.find(ft->id);
                        if (it == nearbyTypeDistances.end() || dist < it->second) {
                            nearbyTypeDistances[ft->id] = dist;
                        }
                    }
                    ft = ft->supertype;
                }
                return RE::BSContainer::ForEachResult::kContinue;
            });
        }
    }

    auto ids = OStimNavigator::FurnitureDatabase::GetSingleton().GetAllFurnitureTypeIDs();
    std::string json = "[";
    bool first = true;
    for (const auto& id : ids) {
        if (centerRefID != 0 && nearbyTypeDistances.find(id) == nearbyTypeDistances.end()) {
            continue;
        }
        const auto* ft = OStimNavigator::FurnitureDatabase::GetSingleton().GetFurnitureType(id);
        if (ft && ft->sceneCount >= minSceneCount) {
            if (!first) json += ",";
            first = false;
            float dist = (centerRefID != 0) ? nearbyTypeDistances.at(id) : -1.0f;
            json += "{\"id\":\"" + id + "\",\"distance\":" + std::to_string(dist) + "}";
        }
    }
    json += "]";
    thread_local std::string s_result;
    s_result = std::move(json);
    return s_result.c_str();
}

// Returns the scene-level tags for a scene as a JSON array of strings.
// Tags include position names (e.g. "missionary", "cowgirl") and any other
// metadata tags authored in the scene JSON. Returns "[]" if the scene is unknown.
extern "C" __declspec(dllexport)
const char* ONavGetSceneTags(const char* sceneId) {
    if (!sceneId || sceneId[0] == '\0') return "[]";
    const auto* scene = OStimNavigator::SceneDatabase::GetSingleton().GetSceneByID(sceneId);
    if (!scene || scene->tags.empty()) return "[]";
    std::string json = "[";
    for (size_t i = 0; i < scene->tags.size(); ++i) {
        if (i > 0) json += ",";
        json += "\"" + scene->tags[i] + "\"";
    }
    json += "]";
    thread_local std::string s_result;
    s_result = std::move(json);
    return s_result.c_str();
}

extern "C" __declspec(dllexport)
const char* ONavGetSceneActions(const char* sceneId) {
    if (!sceneId || sceneId[0] == '\0') {
        static const char* s_empty = "[]";
        return s_empty;
    }
    auto* scene = OStimNavigator::SceneDatabase::GetSingleton().GetSceneByID(sceneId);
    if (!scene) {
        static const char* s_empty = "[]";
        return s_empty;
    }
    // Collect unique resolved action types for this scene, preserving order of first appearance.
    std::vector<std::string> actions;
    std::unordered_set<std::string> seen;
    for (const auto& action : scene->actions) {
        if (!action.type.empty() && seen.insert(action.type).second) {
            actions.push_back(action.type);
        }
    }
    std::string json = "[";
    for (size_t i = 0; i < actions.size(); ++i) {
        if (i > 0) json += ",";
        json += "\"" + actions[i] + "\"";
    }
    json += "]";
    thread_local std::string s_result;
    s_result = std::move(json);
    return s_result.c_str();
}

extern "C" __declspec(dllexport)
const char* ONavGetSceneActionsDetailed(const char* sceneId) {
    if (!sceneId || sceneId[0] == '\0') {
        static const char* s_empty = "[]";
        return s_empty;
    }
    auto* scene = OStimNavigator::SceneDatabase::GetSingleton().GetSceneByID(sceneId);
    if (!scene) {
        static const char* s_empty = "[]";
        return s_empty;
    }
    nlohmann::json j = nlohmann::json::array();
    for (const auto& action : scene->actions) {
        if (!action.type.empty()) {
            nlohmann::json item;
            item["type"] = action.type;
            item["actor"] = action.actor;
            item["target"] = action.target;
            item["performer"] = action.performer;
            j.push_back(item);
        }
    }
    thread_local std::string s_result;
    s_result = j.dump();
    return s_result.c_str();
}

// Returns true if the scene requires furniture (i.e. its furnitureType field is non-empty).
// @param sceneId  Scene ID string (e.g. "SomeModpack|SomeScene"). Must not be null.
// @return true if the scene has a non-empty furnitureType; false if no furniture or scene unknown.
extern "C" __declspec(dllexport)
bool ONavSceneHasFurniture(const char* sceneId) {
    if (!sceneId || sceneId[0] == '\0') return false;
    const auto* scene = OStimNavigator::SceneDatabase::GetSingleton().GetSceneByID(sceneId);
    if (!scene) return false;
    return !scene->furnitureType.empty();
}

// Returns true if any actor position in the scene has the given tag.
// @param sceneId  Scene ID string (e.g. "SomeModpack|SomeScene"). Must not be null.
// @param tag      Actor-position tag to check for (e.g. "climaxing"). Must not be null.
// @return true if at least one actor position in the scene carries this tag; false otherwise.
extern "C" __declspec(dllexport)
bool ONavSceneHasActorWithTag(const char* sceneId, const char* tag) {
    if (!sceneId || !tag || sceneId[0] == '\0' || tag[0] == '\0') return false;
    const auto* scene = OStimNavigator::SceneDatabase::GetSingleton().GetSceneByID(sceneId);
    if (!scene) return false;
    for (const auto& actor : scene->actors) {
        if (std::find(actor.tags.begin(), actor.tags.end(), tag) != actor.tags.end())
            return true;
    }
    return false;
}

// Returns the highest sexual activity tier (phase rank) present in the scene's actions.
//
// Ranks:
//   1 = Foreplay  — actions tagged "penilestimulation", "fingering", "toying", or "clitoralstimulation",
//                   plus nipple actions ("lickingnipple"/"suckingnipple") and breast/butt smothering
//   2 = Oral      — actions tagged "oral" (excluding the nipple reclassifications above)
//   3 = Sex       — actions tagged "intercourse"
//  -1 = No ranked sexual actions found (or scene unknown)
//
// Tag checks use the ActionDatabase so aliases are transparently resolved at scene load time.
// The scene itself stores canonical action types, so no alias resolution is needed at query time.
//
// @param sceneId  Scene ID string. Must not be null.
// @return Highest rank (1/2/3) found in the scene, or -1.
// @note Not thread-safe. Call only from the SKSE game thread.
extern "C" __declspec(dllexport)
int ONavGetScenePhaseRank(const char* sceneId) {
    if (!sceneId || sceneId[0] == '\0') return -1;
    const auto* scene = OStimNavigator::SceneDatabase::GetSingleton().GetSceneByID(sceneId);
    if (!scene) return -1;
    return scene->phaseRank;
}

// Searches and returns the best matching pullout scene for the given active scene.
// Algorithm v2: excludes penetrative intercourse, strictly matches furniture,
// scores based on combined position tier distance and action tiers (A-D) for giver & receiver.
// Returns "" if no suitable pullout scene is found.
extern "C" __declspec(dllexport)
const char* ONavFindPulloutScene(const char* sceneId, uint32_t threadId, int giverPos, int receiverPos) {
    if (!sceneId || sceneId[0] == '\0') {
        static const char* s_empty = "";
        return s_empty;
    }
    std::string found = OStimNavigator::PulloutSceneSearch::FindPulloutScene(sceneId, threadId, giverPos, receiverPos);
    thread_local std::string s_result;
    s_result = std::move(found);
    return s_result.c_str();
}

extern "C" __declspec(dllexport)
const char* ONavFindPulloutSceneRAG(
    const char* sceneId,
    uint32_t threadId,
    int giverPos,
    int receiverPos,
    const float* queryVector,
    uint32_t queryDim) {
    if (!sceneId || sceneId[0] == '\0') {
        static const char* s_empty = "";
        return s_empty;
    }
    std::string found = OStimNavigator::PulloutSceneSearch::FindPulloutSceneRAG(
        sceneId, threadId, giverPos, receiverPos, queryVector, queryDim);
    thread_local std::string s_result;
    s_result = std::move(found);
    return s_result.c_str();
}

extern "C" __declspec(dllexport)
const char* ONavSearchSceneRAG(const char* constraintsJson, const float* queryVector, uint32_t queryDim) {
    if (!constraintsJson || constraintsJson[0] == '\0') {
        static const char* s_empty = "";
        return s_empty;
    }
    std::string found = OStimNavigator::SceneRagDatabase::GetSingleton().SearchScenes(
        constraintsJson, queryVector, queryDim);
    thread_local std::string s_result;
    s_result = std::move(found);
    return s_result.c_str();
}

extern "C" __declspec(dllexport)
const char* ONavSearchScenesTopKRAG(
    const char* constraintsJson,
    const float* queryVector,
    uint32_t queryDim,
    uint32_t maxCandidates) {
    if (!constraintsJson || constraintsJson[0] == '\0') {
        static const char* s_empty = "";
        return s_empty;
    }
    std::string resultJson = OStimNavigator::SceneRagDatabase::GetSingleton().SearchScenesTopK(
        constraintsJson, queryVector, queryDim, maxCandidates);
    thread_local std::string s_result;
    s_result = std::move(resultJson);
    return s_result.c_str();
}

extern "C" __declspec(dllexport)
void ONavRecordRagSelection(const char* sceneId) {
    if (!sceneId || sceneId[0] == '\0') return;
    OStimNavigator::SceneRagDatabase::GetSingleton().RecordSceneSelection(sceneId);
}

extern "C" __declspec(dllexport)
bool ONavIsSceneClimaxStage(const char* sceneId) {
    if (!sceneId || sceneId[0] == '\0') return false;
    return OStimNavigator::SceneRagDatabase::GetSingleton().IsClimaxStage(sceneId);
}

extern "C" __declspec(dllexport)
bool ONavIsRagReady() {
    return OStimNavigator::SceneRagDatabase::GetSingleton().IsReady();
}

extern "C" __declspec(dllexport)
void ONavTriggerRagSync() {
    OStimNavigator::SceneRagDatabase::GetSingleton().SyncWithSkyrimNet();
}

namespace {
    bool IsSceneDanceMetadata(const OStimNavigator::SceneData* scene) {
        if (!scene) return false;
        auto& actionDB = OStimNavigator::ActionDatabase::GetSingleton();
        for (const auto& act : scene->actions) {
            if (act.type.empty()) continue;
            const std::string t = actionDB.IsLoaded() ? actionDB.ResolveActionType(act.type) : act.type;
            if (t == "dancing") return true;
        }
        for (const auto& tag : scene->tags) {
            if (tag == "dance" || tag == "dancing") return true;
        }
        return false;
    }
}

extern "C" __declspec(dllexport)
bool ONavIsDanceScene(const char* sceneId) {
    if (!sceneId || sceneId[0] == '\0') return false;
    const auto* scene = OStimNavigator::SceneDatabase::GetSingleton().GetSceneByID(sceneId);
    return IsSceneDanceMetadata(scene);
}

extern "C" __declspec(dllexport)
bool ONavHasDanceScenes() {
    auto& sceneDB = OStimNavigator::SceneDatabase::GetSingleton();
    if (!sceneDB.IsLoaded()) return false;
    for (const auto* scene : sceneDB.GetAllScenes()) {
        if (!scene || scene->isTransition) continue;
        if (IsSceneDanceMetadata(scene)) return true;
    }
    return false;
}

extern "C" __declspec(dllexport)
bool ONavSceneMatchesDanceFilter(const char* sceneId, const char* requiredTagsCsv, const char* excludedTagsCsv) {
    if (!sceneId || sceneId[0] == '\0') return false;
    const auto* scene = OStimNavigator::SceneDatabase::GetSingleton().GetSceneByID(sceneId);
    return OStimNavigator::SceneRagDatabase::SceneMatchesDanceFilter(
        scene,
        requiredTagsCsv ? requiredTagsCsv : "",
        excludedTagsCsv ? excludedTagsCsv : "");
}

extern "C" __declspec(dllexport)
bool ONavHasMatchingDanceScenes(const char* requiredTagsCsv, const char* excludedTagsCsv) {
    auto& sceneDB = OStimNavigator::SceneDatabase::GetSingleton();
    if (!sceneDB.IsLoaded()) return false;
    const std::string req = requiredTagsCsv ? requiredTagsCsv : "";
    const std::string exc = excludedTagsCsv ? excludedTagsCsv : "";
    for (const auto* scene : sceneDB.GetAllScenes()) {
        if (!scene || scene->isTransition) continue;
        if (OStimNavigator::SceneRagDatabase::SceneMatchesDanceFilter(scene, req, exc)) return true;
    }
    return false;
}

extern "C" __declspec(dllexport)
const char* ONavGetMatchingDanceTypes(
    const char* requiredTagsCsv,
    const char* excludedTagsCsv,
    uint32_t actorCount,
    const char* excludeSceneId) {
    thread_local std::string result;
    result = "[]";
    auto& sceneDB = OStimNavigator::SceneDatabase::GetSingleton();
    if (!sceneDB.IsLoaded()) return result.c_str();

    const std::string req = requiredTagsCsv ? requiredTagsCsv : "";
    const std::string exc = excludedTagsCsv ? excludedTagsCsv : "";
    std::string exclScene = excludeSceneId ? excludeSceneId : "";
    OStimNavigator::StringUtils::ToLower(exclScene);

    std::set<std::string> danceTypes;
    for (const auto* scene : sceneDB.GetAllScenes()) {
        if (!scene || scene->isTransition) continue;
        if (actorCount > 0 && scene->actorCount != actorCount) continue;
        if (!exclScene.empty() && OStimNavigator::StringUtils::ToLowerCopy(scene->id) == exclScene) continue;
        if (!OStimNavigator::SceneRagDatabase::SceneMatchesDanceFilter(scene, req, exc)) continue;

        const auto types = OStimNavigator::SceneRagDatabase::GetSceneDanceTypes(scene, req);
        for (const auto& t : types) {
            if (!t.empty()) danceTypes.insert(t);
        }
    }

    nlohmann::json arr = nlohmann::json::array();
    for (const auto& t : danceTypes) {
        arr.push_back(t);
    }
    result = arr.dump();
    return result.c_str();
}

extern "C" __declspec(dllexport)
bool ONavHasVampireBiteScenes(bool allowSexual, bool allowNonSexual) {
    return OStimNavigator::SceneRagDatabase::GetSingleton().HasVampireBiteScenes(allowSexual, allowNonSexual);
}

extern "C" __declspec(dllexport)
bool ONavHasCompatibleVampireBiteScene(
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
    uint32_t requiredTargetFormID) {
    return OStimNavigator::SceneRagDatabase::GetSingleton().HasCompatibleVampireBiteScene(
        actorFormIDs,
        actorCount,
        sortActorsForOStim,
        furnitureType,
        inferThreadFurniture,
        allowSexual,
        allowNonSexual,
        allowSpawnedFurniture,
        excludeSceneId,
        requiredBiterFormID,
        requiredTargetFormID);
}
