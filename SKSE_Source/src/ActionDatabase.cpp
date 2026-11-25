#include "ActionDatabase.h"
#include "SceneDatabase.h"
#include "SceneDescriptionData.h"
#include "StringUtils.h"
#include "JsonUtils.h"
#include <nlohmann/json.hpp>
#include <fstream>
#include <functional>
#include <algorithm>

using json = nlohmann::json;

namespace OStimNavigator {

    void ActionDatabase::LoadActions() {
        if (m_loaded) {
            return;
        }

        m_actions.clear();
        m_actionTags.clear();
        m_aliases.clear();
        m_allTags.clear();
        m_tagBuckets.clear();
        m_availableInScenes.clear();

        // Load action tag definitions before actions so action role requirements can merge tag requirements
        LoadActionTags();

        // Path to OStim actions directory
        std::filesystem::path actionsPath = "Data/SKSE/Plugins/OStim/actions";
        
        JsonUtils::LoadJsonFilesFromDirectory(actionsPath, 
            [this](const std::filesystem::path& path) {
                ParseActionFile(path);
            });

        for (const auto& [type, _] : m_actions) {
            if (!FindActionPhrase(type)) {
                SKSE::log::warn("Action '{}' has no phrase in kActionPhrases (and no alias matches either)", type);
            }
        }

        SKSE::log::info("Loaded {} actions with {} aliases ({} action tags)", m_actions.size(), m_aliases.size(), m_actionTags.size());
        m_loaded = true;
    }

    void ActionDatabase::LoadActionTags() {
        std::filesystem::path tagsPath = "Data/SKSE/Plugins/OStim/action tags";
        JsonUtils::LoadJsonFilesFromDirectory(tagsPath,
            [this](const std::filesystem::path& path) {
                ParseActionTagFile(path);
            });
    }

    void ActionDatabase::ParseActionTagFile(const std::filesystem::path& filePath) {
        try {
            std::ifstream file(filePath);
            if (!file.is_open()) {
                SKSE::log::warn("Failed to open action tag file: {}", filePath.string());
                return;
            }

            json j;
            file >> j;

            std::string tag = filePath.stem().string();
            StringUtils::ToLower(tag);

            ActionTagData tagData;
            ParseRoleRequirements(j, tagData.actorRequirements, tagData.targetRequirements, tagData.performerRequirements);
            m_actionTags[tag] = tagData;

            // OStim also registers a role-inverted "-<tag>" variant (swapping actor and target)
            ActionTagData invertedData;
            invertedData.actorRequirements = tagData.targetRequirements;
            invertedData.targetRequirements = tagData.actorRequirements;
            invertedData.performerRequirements = tagData.performerRequirements;
            m_actionTags["-" + tag] = std::move(invertedData);
        } catch (const std::exception& e) {
            SKSE::log::error("Error parsing action tag file {}: {}", filePath.string(), e.what());
        }
    }

    void ActionDatabase::ParseActionFile(const std::filesystem::path& filePath) {
        try {
            std::ifstream file(filePath);
            if (!file.is_open()) {
                SKSE::log::warn("Failed to open action file: {}", filePath.string());
                return;
            }

            json j;
            file >> j;

            ActionData action;
            action.type = filePath.stem().string();
            StringUtils::ToLower(action.type);

            ParseAliases(j, action);
            ParseTags(j, action);
            ParseRoleRequirements(j, action.actorRequirements, action.targetRequirements, action.performerRequirements);

            // Merge role requirements contributed by action tags (per OStim mergeTags)
            for (const auto& tag : action.tags) {
                auto tagIt = m_actionTags.find(tag);
                if (tagIt != m_actionTags.end()) {
                    action.actorRequirements.insert(tagIt->second.actorRequirements.begin(), tagIt->second.actorRequirements.end());
                    action.targetRequirements.insert(tagIt->second.targetRequirements.begin(), tagIt->second.targetRequirements.end());
                    action.performerRequirements.insert(tagIt->second.performerRequirements.begin(), tagIt->second.performerRequirements.end());
                }
            }

            m_actions[action.type] = action;

        } catch (const std::exception& e) {
            SKSE::log::error("Error parsing action file {}: {}", filePath.string(), e.what());
        }
    }

    void ActionDatabase::ParseAliases(const nlohmann::json& j, ActionData& action) {
        ParseJsonStringArray(j, "aliases", [&](const std::string& alias) {
            action.aliases.push_back(alias);
            m_aliases[alias] = action.type;
        });
    }

    void ActionDatabase::ParseTags(const nlohmann::json& j, ActionData& action) {
        ParseJsonStringArray(j, "tags", [&](const std::string& tag) {
            action.tags.push_back(tag);
            m_allTags.insert(tag);
            m_tagBuckets[tag].insert(action.type);
        });
    }

    void ActionDatabase::ParseRoleRequirements(const nlohmann::json& j,
                                               std::unordered_set<std::string>& actorReqs,
                                               std::unordered_set<std::string>& targetReqs,
                                               std::unordered_set<std::string>& performerReqs) {
        if (j.contains("actor") && j["actor"].is_object()) {
            actorReqs = ParseActorRequirements(j["actor"]);
        }
        if (j.contains("target") && j["target"].is_object()) {
            targetReqs = ParseActorRequirements(j["target"]);
        }
        if (j.contains("performer") && j["performer"].is_object()) {
            performerReqs = ParseActorRequirements(j["performer"]);
        }
    }

    void ActionDatabase::ParseJsonStringArray(const nlohmann::json& j, const char* key, 
                                               std::function<void(const std::string&)> callback) {
        if (j.contains(key) && j[key].is_array()) {
            for (const auto& item : j[key]) {
                if (item.is_string()) {
                    std::string value = item.get<std::string>();
                    StringUtils::ToLower(value);
                    callback(value);
                }
            }
        }
    }

    std::unordered_set<std::string> ActionDatabase::ParseActorRequirements(const nlohmann::json& actorJson) {
        std::unordered_set<std::string> requirements;
        ParseJsonStringArray(actorJson, "requirements", [&](const std::string& req) {
            requirements.insert(req);
        });
        return requirements;
    }

    std::string ActionDatabase::ResolveActionType(const std::string& typeOrAlias) const {
        std::string lower = StringUtils::ToLowerCopy(typeOrAlias);
        
        // Check if it's an alias
        auto aliasIt = m_aliases.find(lower);
        if (aliasIt != m_aliases.end()) {
            return aliasIt->second;
        }
        
        // Otherwise return as-is (assume it's already the main type)
        return lower;
    }

    ActionData* ActionDatabase::GetAction(const std::string& type) {
        std::string resolved = ResolveActionType(type);
        
        auto it = m_actions.find(resolved);
        if (it != m_actions.end()) {
            return &it->second;
        }
        auto defaultIt = m_actions.find("default");
        if (defaultIt != m_actions.end()) {
            return &defaultIt->second;
        }
        return nullptr;
    }

    const ActionData* ActionDatabase::FindAction(const std::string& typeOrAlias) const {
        std::string resolved = ResolveActionType(typeOrAlias);
        auto it = m_actions.find(resolved);
        if (it != m_actions.end()) {
            return &it->second;
        }
        auto defaultIt = m_actions.find("default");
        return (defaultIt != m_actions.end()) ? &defaultIt->second : nullptr;
    }

    bool ActionDatabase::ActionHasTag(const std::string& type, const std::string& tag) const {
        const ActionData* action = FindAction(type);
        if (!action) return false;

        std::string lowerTag = StringUtils::ToLowerCopy(tag);
        return std::find(action->tags.begin(), action->tags.end(), lowerTag) != action->tags.end();
    }
    
    std::vector<std::string> ActionDatabase::GetActionTags(const std::string& typeOrAlias) const {
        const ActionData* action = FindAction(typeOrAlias);
        return action ? action->tags : std::vector<std::string>{};
    }
    
    std::unordered_set<std::string> ActionDatabase::GetTagsFromActions(const std::vector<SceneActionData>& actions) const {
        std::unordered_set<std::string> allTags;
        
        for (const auto& action : actions) {
            auto actionTags = GetActionTags(action.type);
            for (const auto& tag : actionTags) {
                allTags.insert(tag);
            }
        }
        
        return allTags;
    }

    std::vector<std::string> ActionDatabase::GetAllTags() const {
        return StringUtils::SetToSortedVector(m_allTags);
    }

    std::unordered_set<std::string> ActionDatabase::GetActionsWithTag(const std::string& tag) const {
        std::string lower = StringUtils::ToLowerCopy(tag);
        auto it = m_tagBuckets.find(lower);
        if (it != m_tagBuckets.end()) {
            return it->second;
        }
        return {};
    }

    std::vector<std::string> ActionDatabase::GetAllActionTypes() const {
        std::vector<std::string> types;
        types.reserve(m_actions.size());
        for (const auto& [type, _] : m_actions) {
            types.push_back(type);
        }
        std::sort(types.begin(), types.end());
        return types;
    }

    std::vector<std::string> ActionDatabase::GetAvailableActionTypes() const {
        std::vector<std::string> types(m_availableInScenes.begin(), m_availableInScenes.end());
        std::sort(types.begin(), types.end());
        return types;
    }

    void ActionDatabase::MarkUsedInScene(const std::string& type) {
        m_availableInScenes.insert(type);
    }

    bool ActionDatabase::IsAvailableInScene(const std::string& type) const {
        std::string resolved = ResolveActionType(type);
        return m_availableInScenes.count(resolved) > 0;
    }

    const OStimNavigatorAPI::ActionPhrase* ActionDatabase::FindActionPhrase(const std::string& type) const {
        auto it = kActionPhrases.find(type);
        if (it != kActionPhrases.end()) return &it->second;

        const ActionData* data = FindAction(type);
        if (data) {
            for (const auto& alias : data->aliases) {
                auto aliasIt = kActionPhrases.find(alias);
                if (aliasIt != kActionPhrases.end()) return &aliasIt->second;
            }
        }
        return nullptr;
    }
}
