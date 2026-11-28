#include "SkyrimNetIntegration.h"

namespace OStimNavigator {

    void SkyrimNetIntegration::Initialize()
    {
        m_hDLL = ::LoadLibraryA("SkyrimNet");
        if (!m_hDLL) {
            SKSE::log::info("SkyrimNetIntegration: SkyrimNet.dll not found — LLM generation unavailable.");
            return;
        }

        m_getVersion = reinterpret_cast<FnGetVersion>(
            ::GetProcAddress(m_hDLL, "PublicGetVersion"));
        const int apiVersion = m_getVersion ? m_getVersion() : 0;

        m_getPluginConfigValue = reinterpret_cast<FnGetPluginConfigValue>(
            ::GetProcAddress(m_hDLL, "PublicGetPluginConfigValue"));

        m_sendPrompt = reinterpret_cast<FnSendPrompt>(
            ::GetProcAddress(m_hDLL, "PublicSendCustomPromptToLLM"));

        if (m_sendPrompt) {
            SKSE::log::info("SkyrimNetIntegration: PublicSendCustomPromptToLLM resolved (API v{}).", apiVersion);
        } else {
            SKSE::log::warn("SkyrimNetIntegration: PublicSendCustomPromptToLLM not found — "
                            "SkyrimNet API v8+ required.");
        }

        if (apiVersion >= 16) {
            m_getEmbeddingProducerInfo = reinterpret_cast<FnGetEmbeddingProducerInfo>(
                ::GetProcAddress(m_hDLL, "PublicGetEmbeddingProducerInfo"));
            m_embedTextsAsync = reinterpret_cast<FnEmbedTextsAsync>(
                ::GetProcAddress(m_hDLL, "PublicEmbedTextsAsync"));
            if (IsEmbeddingsAvailable()) {
                SKSE::log::info("SkyrimNetIntegration: PublicGetEmbeddingProducerInfo & PublicEmbedTextsAsync resolved (API v{}).",
                                apiVersion);
            }
        }
    }

    bool SkyrimNetIntegration::SendGenerateDescription(
        const std::string& contextJson,
        std::function<void(std::string response, bool success)> callback)
    {
        if (!m_sendPrompt) {
            SKSE::log::warn("SkyrimNetIntegration: SendGenerateDescription called but API unavailable.");
            return false;
        }

        return m_sendPrompt(
            "ostimnet_generate_scene_description",
            "default",
            contextJson.c_str(),
            [callback](const char* response, int success) {
                callback(response ? std::string(response) : "", success != 0);
            });
    }

    bool SkyrimNetIntegration::GetEmbeddingProducerInfo(std::string& outFingerprint, int& outDimension) const
    {
        outFingerprint.clear();
        outDimension = 0;
        if (!m_getEmbeddingProducerInfo) {
            return false;
        }

        char buf[512]{};
        int dim = 0;
        if (!m_getEmbeddingProducerInfo(buf, sizeof(buf), &dim) || dim <= 0 || buf[0] == '\0') {
            return false;
        }
        outFingerprint = buf;
        outDimension = dim;
        return true;
    }

    bool SkyrimNetIntegration::EmbedTextsAsync(
        const char* const* texts,
        size_t count,
        bool isQuery,
        EmbedTextsCallback callback) const
    {
        if (!m_embedTextsAsync) {
            SKSE::log::warn("SkyrimNetIntegration: EmbedTextsAsync called but SkyrimNet v16+ API unavailable.");
            return false;
        }
        return m_embedTextsAsync(texts, count, isQuery, std::move(callback));
    }

    bool SkyrimNetIntegration::IsOStimNetSpawnedFurnitureAllowed() const
    {
        if (!m_getPluginConfigValue) {
            return false;
        }
        std::string val = m_getPluginConfigValue("OStimNet", "tton.settings.allowSpawnedFurniture", "false");
        return val == "true" || val == "1";
    }
}
