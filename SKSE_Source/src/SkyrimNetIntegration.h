#pragma once
#include "PCH.h"
#include <functional>
#include <string>

namespace OStimNavigator {

    /**
     * Minimal wrapper around the SkyrimNet Public API.
     * Resolves PublicSendCustomPromptToLLM (v8+) and text embedding APIs (v16+) at runtime
     * via LoadLibraryA/GetProcAddress. Call Initialize() once during kDataLoaded.
     */
    class SkyrimNetIntegration {
    public:
        using EmbedTextsCallback =
            std::function<void(const float* flatVectors, size_t outCount, size_t dim, const char* fingerprint,
                               int success)>;

        static SkyrimNetIntegration& GetSingleton() {
            static SkyrimNetIntegration instance;
            return instance;
        }

        // Resolve function pointers from SkyrimNet.dll.
        // Safe to call even when SkyrimNet is absent — IsAvailable() will return false.
        void Initialize();

        bool IsAvailable() const { return m_sendPrompt != nullptr; }
        bool IsEmbeddingsAvailable() const {
            return m_getEmbeddingProducerInfo != nullptr && m_embedTextsAsync != nullptr;
        }

        // Sends a prompt named "ostimnet_generate_scene_description" to the LLM with the
        // provided contextJson and calls callback(response, success) on completion.
        // The callback fires on a SkyrimNet ThreadPool worker — do NOT call RE::
        // functions from it. Use SKSE::GetTaskInterface()->AddTask() if needed.
        // Returns false immediately if the API is unavailable or queueing failed.
        bool SendGenerateDescription(
            const std::string& contextJson,
            std::function<void(std::string response, bool success)> callback);

        // Queries SkyrimNet's active embedding model fingerprint and dimension (v16+).
        // Returns false if SkyrimNet v16+ is unavailable or the embedding service is not ready yet.
        bool GetEmbeddingProducerInfo(std::string& outFingerprint, int& outDimension) const;

        // Asynchronously embeds `count` UTF-8 strings on a SkyrimNet worker thread (v16+).
        // Pass isQuery = false when indexing scene descriptions, isQuery = true for search queries.
        bool EmbedTextsAsync(const char* const* texts, size_t count, bool isQuery,
                             EmbedTextsCallback callback) const;

        // Reads OStimNet's live `tton.settings.allowSpawnedFurniture` config flag via SkyrimNet (default false).
        bool IsOStimNetSpawnedFurnitureAllowed() const;

    private:
        SkyrimNetIntegration() = default;
        SkyrimNetIntegration(const SkyrimNetIntegration&) = delete;
        SkyrimNetIntegration& operator=(const SkyrimNetIntegration&) = delete;

        using FnGetVersion = int(*)();

        using FnGetPluginConfigValue = std::string(*)(
            const char* pluginName,
            const char* path,
            const char* defaultValue);

        // Matches the ABI declared in SkyrimNet_PublicAPI.h (v8+).
        using FnSendPrompt = bool(*)(
            const char* promptName,
            const char* variant,
            const char* contextJson,
            std::function<void(const char* response, int success)> callback);

        // Matches the ABI declared in SkyrimNet_PublicAPI.h (v16+).
        using FnGetEmbeddingProducerInfo = bool(*)(
            char* outFingerprint,
            size_t fingerprintBufSize,
            int* outDimension);

        using FnEmbedTextsAsync = bool(*)(
            const char* const* texts,
            size_t count,
            bool isQuery,
            EmbedTextsCallback callback);

        FnGetVersion               m_getVersion               = nullptr;
        FnGetPluginConfigValue     m_getPluginConfigValue     = nullptr;
        FnSendPrompt               m_sendPrompt               = nullptr;
        FnGetEmbeddingProducerInfo m_getEmbeddingProducerInfo = nullptr;
        FnEmbedTextsAsync          m_embedTextsAsync          = nullptr;
        HMODULE                    m_hDLL                     = nullptr;
    };
}
