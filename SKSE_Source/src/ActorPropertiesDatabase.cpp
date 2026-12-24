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

        // Match OStim Condition.cpp: outside an active thread OSchlongifiedFaction (0xE9C) is only
        // applied transiently while evaluating OStimSchlongified.json ("testicles": true).
        if (HasSchlongifiedFaction(actor) && decidedKeys.find("testicles") == decidedKeys.end()) {
            requirements.insert("testicles");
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
        // 1. Active OStim thread temporary faction
        if (auto* schlongFaction = FormUtils::LookupForm<RE::TESFaction>(0xE9C, "OStim.esp")) {
            if (actor->IsInFaction(schlongFaction)) {
                return true;
            }
        }

        // 2. Explicit actor property sex override (mirrors OStim CompatibilityTable::hasSchlong)
        for (const auto& property : m_properties) {
            if (!property.sex.empty() && EvaluateCondition(property, actor)) {
                if (property.sex != "agender") {
                    return property.sex == "male";
                }
                break;
            }
        }

        auto* base = actor->GetActorBase();
        const bool isMale = base && base->GetSex() == RE::SEX::kMale;
        auto* dataHandler = RE::TESDataHandler::GetSingleton();

        // 3. Schlongs of Skyrim check when OStim useSoSSex (0xE04) is enabled
        auto* useSoSSexGlobal = FormUtils::LookupForm<RE::TESGlobal>(0xE04, "OStim.esp");
        if (dataHandler && dataHandler->GetLoadedModIndex("Schlongs of Skyrim.esp") &&
            useSoSSexGlobal && useSoSSexGlobal->value != 0.0f) {
            auto* sosFaction = FormUtils::LookupForm<RE::TESFaction>(0x00AFF8, "Schlongs of Skyrim.esp");
            if (!sosFaction || !actor->IsInFaction(sosFaction)) {
                return false;
            }
            if (auto* noFuta = FormUtils::LookupForm<RE::TESFaction>(0x000D63, "SOS - No Futanari Schlong - Addon.esp")) {
                if (actor->IsInFaction(noFuta)) return false;
            }
            if (auto* noFutaEsl = FormUtils::LookupForm<RE::TESFaction>(0x000801, "SOS - No Futanari Schlong - Addon ESL.esp")) {
                if (actor->IsInFaction(noFutaEsl)) return false;
            }
            if (dataHandler->GetLoadedModIndex("SOS - Pubic Hair for Females Addon.esp")) {
                static constexpr RE::FormID kPubicHairFactions[] = {
                    0x000836, 0x00087D, 0x0008C4, 0x000954, 0x000959, 0x0009A1,
                    0x0009EA, 0x000A1F, 0x000A20, 0x000A63, 0x000AA0, 0x000D63
                };
                for (RE::FormID fid : kPubicHairFactions) {
                    if (auto* f = FormUtils::LookupForm<RE::TESFaction>(fid, "SOS - Pubic Hair for Females Addon.esp")) {
                        if (actor->IsInFaction(f)) return false;
                    }
                }
            }
            if (dataHandler->GetLoadedLightModIndex("SOS - Female Pubics.esp")) {
                static constexpr RE::FormID kFemalePubicsFactions[] = {
                    0x000802, 0x000849, 0x000890, 0x0008D7, 0x00091E, 0x000965,
                    0x0009AC, 0x0009F3, 0x000A3A, 0x000A83, 0x000B02, 0x000D63
                };
                for (RE::FormID fid : kFemalePubicsFactions) {
                    if (auto* f = FormUtils::LookupForm<RE::TESFaction>(fid, "SOS - Female Pubics.esp")) {
                        if (actor->IsInFaction(f)) return false;
                    }
                }
            }
            return true;
        }

        // 4. The New Gentleman check when OStim useTNGSex (0xECC) is enabled
        // Note: TNG_Gentified (0xE00) and TNG_Ungentified (0xE01) are RE::BGSListForm (formlists),
        // matching OStim's CompatibilityTable (GameList::contains checks actor, actorBase, and race).
        auto* useTNGSexGlobal = FormUtils::LookupForm<RE::TESGlobal>(0xECC, "OStim.esp");
        const bool tngLoaded = dataHandler &&
            (dataHandler->GetLoadedLightModIndex("TheNewGentleman.esp").has_value() ||
             dataHandler->GetLoadedModIndex("TheNewGentleman.esp").has_value());
        if (tngLoaded && useTNGSexGlobal && useTNGSexGlobal->value != 0.0f) {
            auto* race = actor->GetRace();
            auto listContainsActor = [actor, base, race](RE::BGSListForm* list) -> bool {
                if (!list) return false;
                return list->HasForm(actor) ||
                       (base && list->HasForm(base)) ||
                       (race && list->HasForm(race));
            };
            if (isMale) {
                auto* ungentified = FormUtils::LookupForm<RE::BGSListForm>(0xE01, "TheNewGentleman.esp");
                return !listContainsActor(ungentified);
            } else {
                auto* gentified = FormUtils::LookupForm<RE::BGSListForm>(0xE00, "TheNewGentleman.esp");
                return listContainsActor(gentified);
            }
        }

        return isMale;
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

        // Mirrors OStim's intended futa male role rule (OSexIntegrationMCM.psc + Condition.cpp):
        // Female actors with a real schlong become "agender" (matching both male & female slots)
        // when either SoS sex (0xE04) or TNG sex (0xECC) is active AND futaUseMaleRole (0xE48) is enabled.
        if (isFemale) {
            bool hasSchlong = hasSchlongOverride || HasSchlongifiedFaction(actor);
            if (hasSchlong) {
                auto* dataHandler       = RE::TESDataHandler::GetSingleton();
                auto* useSoSSexGlobal   = FormUtils::LookupForm<RE::TESGlobal>(0xE04, "OStim.esp");
                auto* useTNGSexGlobal   = FormUtils::LookupForm<RE::TESGlobal>(0xECC, "OStim.esp");
                auto* futaUseMaleGlobal = FormUtils::LookupForm<RE::TESGlobal>(0xE48, "OStim.esp");

                const bool sosActive = dataHandler &&
                    dataHandler->GetLoadedModIndex("Schlongs of Skyrim.esp").has_value() &&
                    useSoSSexGlobal && useSoSSexGlobal->value != 0.0f;
                const bool tngActive = dataHandler &&
                    (dataHandler->GetLoadedLightModIndex("TheNewGentleman.esp").has_value() ||
                     dataHandler->GetLoadedModIndex("TheNewGentleman.esp").has_value()) &&
                    useTNGSexGlobal && useTNGSexGlobal->value != 0.0f;

                if ((sosActive || tngActive) &&
                    futaUseMaleGlobal && futaUseMaleGlobal->value != 0.0f) {
                    return "agender";
                }
            }
            return "female";
        }

        return "male";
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
