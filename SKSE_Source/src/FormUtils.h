#pragma once

#include <algorithm>
#include <string>
#include <string_view>
#include <utility>

namespace OStimNavigator {
    namespace FormUtils {
        // Lookup a form by FormID and plugin name
        // Returns nullptr if form not found
        template<typename T = RE::TESForm>
        T* LookupForm(RE::FormID formID, const std::string& pluginName) {
            auto* dataHandler = RE::TESDataHandler::GetSingleton();
            if (!dataHandler) {
                return nullptr;
            }

            // Try standard lookup first
            RE::TESForm* form = dataHandler->LookupForm(formID, pluginName);
            if (form) {
                return form->As<T>();
            }

            // Fallback: try with compile index
            auto* file = dataHandler->LookupModByName(pluginName);
            if (file && file->compileIndex != 0xFF) {
                RE::FormID maskedFormID = formID & 0x00FFFFFF;
                RE::FormID fullFormID = (static_cast<RE::FormID>(file->compileIndex) << 24) | maskedFormID;
                return RE::TESForm::LookupByID<T>(fullFormID);
            }

            return nullptr;
        }

        // Returns true if the given plugin is active as either a regular ESP/ESM or light ESL/ESPFE
        inline bool IsPluginLoaded(std::string_view pluginName) {
            auto* dataHandler = RE::TESDataHandler::GetSingleton();
            if (!dataHandler) {
                return false;
            }
            return dataHandler->GetLoadedModIndex(pluginName).has_value() ||
                   dataHandler->GetLoadedLightModIndex(pluginName).has_value();
        }

        // Returns true if a TESGlobal exists and has a non-zero value
        inline bool IsGlobalEnabled(RE::FormID formID, const std::string& pluginName) {
            auto* global = LookupForm<RE::TESGlobal>(formID, pluginName);
            return global && global->value != 0.0f;
        }

        // Mirrors OStim ActorUtil::sort(..., dominantActors={}, playerIndex=-1):
        // 1. Stable-sort schlonged actors (males & futas) ahead of non-schlonged actors.
        // 2. Apply OStim's 2P PlayerAlwaysDom/Sub MCM overrides (0xDEF..0xDF2).
        template<typename SlotVec>
        void SortSlotsForOStim(SlotVec& slots) {
            if (slots.size() <= 1) {
                return;
            }
            std::stable_sort(slots.begin(), slots.end(),
                [](const auto& a, const auto& b) {
                    return a.hasPenis && !b.hasPenis;
                });

            if (slots.size() == 2) {
                const bool p0 = slots[0].actor && slots[0].actor->IsPlayerRef();
                const bool p1 = slots[1].actor && slots[1].actor->IsPlayerRef();
                if (p0 || p1) {
                    if (slots[0].hasPenis == slots[1].hasPenis) {
                        if (IsGlobalEnabled(0xDF1, "OStim.esp")) {         // PlayerAlwaysDomGay
                            if (p1) std::swap(slots[0], slots[1]);
                        } else if (IsGlobalEnabled(0xDF2, "OStim.esp")) {  // PlayerAlwaysSubGay
                            if (p0) std::swap(slots[0], slots[1]);
                        }
                    } else {
                        if (IsGlobalEnabled(0xDEF, "OStim.esp")) {         // PlayerAlwaysDomStraight
                            if (p1) std::swap(slots[0], slots[1]);
                        } else if (IsGlobalEnabled(0xDF0, "OStim.esp")) {  // PlayerAlwaysSubStraight
                            if (p0) std::swap(slots[0], slots[1]);
                        }
                    }
                }
            }
        }
        
        // Parse a hex FormID string (supports "0x" prefix)
        inline RE::FormID ParseFormID(const std::string& formIDStr) {
            try {
                std::string cleanStr = formIDStr;
                if (cleanStr.size() >= 2 && cleanStr.substr(0, 2) == "0x") {
                    cleanStr = cleanStr.substr(2);
                }
                return std::stoul(cleanStr, nullptr, 16);
            } catch (...) {
                return 0;
            }
        }
        
        // Parse "Plugin.esp|0xFormID" format into plugin name and FormID
        // Returns true if successful, false otherwise
        inline bool ParsePluginFormID(const std::string& str, std::string& outPlugin, RE::FormID& outFormID) {
            size_t pipePos = str.find('|');
            if (pipePos == std::string::npos) {
                return false;
            }
            
            outPlugin = str.substr(0, pipePos);
            std::string formIDPart = str.substr(pipePos + 1);
            outFormID = ParseFormID(formIDPart);
            
            return outFormID != 0;
        }
    }
}
