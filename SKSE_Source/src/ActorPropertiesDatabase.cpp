#include "ActorPropertiesDatabase.h"
#include "FormUtils.h"
#include "StringUtils.h"
#include "JsonUtils.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <filesystem>
#include <fstream>

namespace OStimNavigator {

    void ActorPropertiesDatabase::LoadActorProperties() {
        m_properties.clear();
        m_cache.clear();
        m_loaded = false;

        std::filesystem::path basePath = "Data/SKSE/Plugins/OStim/actor properties";
        
        int loadedCount = 0;
        JsonUtils::LoadJsonFilesFromDirectory(basePath,
            [this, &loadedCount](const std::filesystem::path& path) {
                ParsePropertyFile(path);
                loadedCount++;
            },
            true);  // recursive

        m_loaded = true;
        std::stable_sort(m_properties.begin(), m_properties.end(),
            [](const ActorPropertyData& a, const ActorPropertyData& b) {
                return a.priority > b.priority;
            });
        SKSE::log::info("Loaded {} actor property files ({} valid properties)", loadedCount, m_properties.size());
    }

    void ActorPropertiesDatabase::ParsePropertyFile(const std::filesystem::path& filePath) {
        try {
            std::ifstream file(filePath);
            if (!file.is_open()) {
                SKSE::log::warn("Failed to open actor property file: {}", filePath.string());
                return;
            }

            nlohmann::json json;
            file >> json;

            ActorPropertyData data;
            ParseCondition(json, data);
            if (data.conditionFormID != 0) {
                RE::FormID maskedFormID = data.conditionFormID & 0x00FFFFFF;
                data.conditionPerk = FormUtils::LookupForm<RE::BGSPerk>(maskedFormID, data.conditionPlugin);
                if (!data.conditionPerk) {
                    SKSE::log::debug("Skipping actor property {} - condition perk {}|{:08X} not found",
                                     filePath.string(), data.conditionPlugin, maskedFormID);
                    return;
                }
                data.priority = static_cast<int>(data.conditionPerk->data.level);
            }
            ParseActorType(json, data);
            ParseSex(json, data);
            ParseRequirements(json, data);

            if (IsValidPropertyData(data)) {
                m_properties.push_back(data);
            }

        } catch (const std::exception& e) {
            SKSE::log::error("Error parsing actor property file {}: {}", filePath.string(), e.what());
        }
    }

    void ActorPropertiesDatabase::ParseCondition(const nlohmann::json& json, ActorPropertyData& data) {
        if (!json.contains("condition")) return;
        
        auto& condition = json["condition"];
        if (condition.contains("mod") && condition.contains("formid")) {
            data.conditionPlugin = condition["mod"].get<std::string>();
            data.conditionFormID = FormUtils::ParseFormID(condition["formid"].get<std::string>());
        }
    }

    void ActorPropertiesDatabase::ParseActorType(const nlohmann::json& json, ActorPropertyData& data) {
        if (!json.contains("type")) return;
        
        data.actorType = json["type"].get<std::string>();
        StringUtils::ToLower(data.actorType);
    }

    void ActorPropertiesDatabase::ParseRequirements(const nlohmann::json& json, ActorPropertyData& data) {
        if (!json.contains("requirements")) return;
        
        auto& requirements = json["requirements"];
        if (!requirements.is_object()) return;

        for (auto& [key, value] : requirements.items()) {
            std::string requirement = key;
            StringUtils::ToLower(requirement);
            
            if (value.get<bool>()) {
                data.requirements.insert(requirement);
            } else {
                data.missingRequirements.insert(requirement);
            }
        }
    }

    bool ActorPropertiesDatabase::IsValidPropertyData(const ActorPropertyData& data) const {
        return data.conditionFormID != 0 || !data.requirements.empty() || !data.missingRequirements.empty()
            || !data.actorType.empty() || !data.sex.empty();
    }

    std::unordered_set<std::string> ActorPropertiesDatabase::GetActorRequirements(RE::Actor* actor) const {
        std::unordered_set<std::string> requirements;

        if (!actor) {
            // nullptr actors meet all requirements (for validation purposes)
            return requirements;
        }
        
        // Check cache first
        RE::FormID actorFormID = actor->GetFormID();
        auto cacheIt = m_cache.find(actorFormID);
        if (cacheIt != m_cache.end()) {
            return cacheIt->second;
        }

        SKSE::log::trace("Evaluating actor properties for: {}", actor->GetName() ? actor->GetName() : "Unknown");

        std::unordered_set<std::string> decidedKeys;
        for (const auto& property : m_properties) {
            if (EvaluateCondition(property, actor)) {
                ApplyPropertyRequirements(property, requirements, decidedKeys);
            }
        }

        if (!requirements.empty()) {
            SKSE::log::trace("Final requirements for {}: {}", actor->GetName() ? actor->GetName() : "Unknown", requirements.size());
        }
        
        m_cache[actorFormID] = requirements;
        return requirements;
    }

    std::string ActorPropertiesDatabase::GetActorType(RE::Actor* actor) const {
        if (!actor) {
            return "npc";
        }
        for (const auto& property : m_properties) {
            if (!property.actorType.empty() && EvaluateCondition(property, actor)) {
                return property.actorType;
            }
        }
        return "npc";
    }

    bool ActorPropertiesDatabase::HasSchlongifiedFaction(RE::Actor* actor) const {
        if (!actor) {
            return false;
        }
        auto* schlongFaction = FormUtils::LookupForm<RE::TESFaction>(0xE9C, "OStim.esp");
        return schlongFaction && actor->IsInFaction(schlongFaction);
    }

    std::string ActorPropertiesDatabase::GetEffectiveActorSex(RE::Actor* actor, bool hasSchlongOverride) const {
        if (!actor) {
            return "";
        }

        // First check explicit sex overrides from actor properties (priority order)
        for (const auto& property : m_properties) {
            if (!property.sex.empty() && EvaluateCondition(property, actor)) {
                return property.sex;
            }
        }

        auto* base = actor->GetActorBase();
        bool isFemale = base && base->GetSex() == RE::SEX::kFemale;

        auto* useSoSSexGlobal = FormUtils::LookupForm<RE::TESGlobal>(0xE04, "OStim.esp");
        auto* futaUseMaleGlobal = FormUtils::LookupForm<RE::TESGlobal>(0xE48, "OStim.esp");

        bool hasSchlong = hasSchlongOverride || HasSchlongifiedFaction(actor);
        bool useSoSSex = useSoSSexGlobal && useSoSSexGlobal->value != 0.0f;
        bool futaUseMaleRole = futaUseMaleGlobal && futaUseMaleGlobal->value != 0.0f;

        if (isFemale && hasSchlong) {
            if (useSoSSex) {
                return "male";
            }
            if (futaUseMaleRole) {
                return "agender";
            }
            return "female";
        }

        return isFemale ? "female" : "male";
    }

    void ActorPropertiesDatabase::ParseSex(const nlohmann::json& json, ActorPropertyData& data) {
        if (json.contains("sex") && json["sex"].is_string()) {
            data.sex = json["sex"].get<std::string>();
            StringUtils::ToLower(data.sex);
        }
    }

    bool ActorPropertiesDatabase::EvaluateCondition(const ActorPropertyData& property, RE::Actor* actor) const {
        if (property.conditionFormID == 0) {
            return true;  // No condition means always true
        }

        auto* perk = property.conditionPerk;
        if (!perk) {
            RE::FormID maskedFormID = property.conditionFormID & 0x00FFFFFF;
            perk = FormUtils::LookupForm<RE::BGSPerk>(maskedFormID, property.conditionPlugin);
            if (!perk) {
                return false;
            }
        }

        if (!perk->perkConditions) {
            return true;
        }

        bool result = perk->perkConditions.IsTrue(actor, actor);
        return result;
    }

    void ActorPropertiesDatabase::ApplyPropertyRequirements(const ActorPropertyData& property,
                                                            std::unordered_set<std::string>& requirements,
                                                            std::unordered_set<std::string>& decidedKeys) const {
        // Properties are evaluated in descending priority order; first matching rule wins per key.
        for (const auto& req : property.requirements) {
            if (decidedKeys.insert(req).second) {
                requirements.insert(req);
                SKSE::log::trace("  Adding requirement: {}", req);
            }
        }
        for (const auto& req : property.missingRequirements) {
            if (decidedKeys.insert(req).second) {
                SKSE::log::trace("  Locking missing requirement: {}", req);
            }
        }
    }

}
