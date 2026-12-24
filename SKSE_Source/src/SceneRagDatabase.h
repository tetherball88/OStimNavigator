#pragma once

#include "PCH.h"
#include "SceneDatabase.h"
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <shared_mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace OStimNavigator {

    struct RagSceneRecord {
        std::string sceneId;                  // Lowercase canonical scene ID
        std::string normalizedDescription;    // Gender-agnostic ("Actor 0", "Actor 1", ...) prose
        uint64_t textHash = 0;                // FNV-1a 64-bit hash of normalizedDescription
        bool isClimaxStage = false;           // True if climax/cumshot stage (-5 / climaxing / facial / cumon*)
        bool hasCustomDescription = false;    // True if backed by custom or inherited description JSON
        std::vector<float> embedding;         // Raw L2-normalized embedding vector (persisted in binary cache)
        std::vector<float> centeredEmbedding; // ABTT-projected (mean + top-K PCs removed) L2-normalized vector
    };

    class SceneRagDatabase {
    public:
        static SceneRagDatabase& GetSingleton() {
            static SceneRagDatabase instance;
            return instance;
        }

        // Builds in-memory RAG records for all non-transition scenes and loads
        // Data/SKSE/Plugins/OStimNet/scene_embeddings.bin if present.
        // Call on kDataLoaded after SceneDatabase::LoadScenes() and AutoPopulatePositions().
        void InitializeIndex();

        // Verifies cached producer fingerprint/dimension against SkyrimNet v16+ and
        // asynchronously embeds any missing or modified scene descriptions in batches.
        // Safe to call from any thread; no-ops if a sync is already running.
        void SyncWithSkyrimNet();

        // Rebuilds the RAG record for a single scene (and any scene inheriting its
        // animation description) and live-re-embeds it if the normalized text changed.
        void RefreshScene(const std::string& sceneId);

        // Rebuilds RAG records for all scenes (e.g., after ReloadDescriptions in UI)
        // and embeds any changed descriptions.
        void RefreshAllDescriptions();

        // Resets cross-thread session selection history (call on kPostLoadGame / kNewGame).
        void ResetSessionHistory();

        // Executes hard-filtered + relaxation-ladder RAG scene search.
        // Must be called on the SKSE game thread when resolving live RE::Actor* / thread state.
        // Returns the selected scene ID, or "" if no compatible scene exists.
        std::string SearchScenes(
            const std::string& constraintsJson,
            const float* queryVector,
            uint32_t queryDim);

        // Executes Stage 1 hard-filtered + relaxation-ladder RAG retrieval and returns up to
        // `maxCandidates` (1..25) distinct top-ranked candidates as a JSON object for Stage 2
        // reranking (along with `fallbackSceneId`). Does not record a selection in session history;
        // callers should invoke RecordSceneSelection() once the final winner is chosen.
        std::string SearchScenesTopK(
            const std::string& constraintsJson,
            const float* queryVector,
            uint32_t queryDim,
            uint32_t maxCandidates);

        // Metadata / vector accessors (thread-safe via shared_mutex)
        bool IsInitialized() const { return m_initialized.load(std::memory_order_acquire); }
        bool IsReady() const;
        size_t GetIndexedSceneCount() const;
        size_t GetEmbeddedSceneCount() const;
        int GetEmbeddingDimension() const;

        bool IsClimaxStage(const std::string& sceneId) const;
        std::string GetNormalizedDescription(const std::string& sceneId) const;
        bool CopySceneEmbedding(const std::string& sceneId, std::vector<float>& outVec) const;
        bool CopyCenteredSceneEmbedding(const std::string& sceneId, std::vector<float>& outVec) const;
        bool ProjectQueryVector(const float* rawVec, size_t dim, std::vector<float>& outProjected) const;

        // Session variety tracking helpers (shared by SearchScenes and PulloutSceneSearch)
        float ComputeSessionNoveltyPenalty(const std::string& sceneId) const;
        void RecordSceneSelection(const std::string& sceneId);

        // Static utility helpers exposed for unit testing / PulloutSceneSearch / SceneRagSearch
        static uint64_t HashTextFNV1a(std::string_view text);
        static bool DetectClimaxStage(const SceneData& scene, std::string_view normalizedDesc);
        static void NormalizeL2(std::vector<float>& vec);
        static float DotProduct(const float* a, const float* b, size_t dim);

        // Non-linguistic OStim metadata check for dance scenes with optional CSV tag/action filters.
        static bool SceneMatchesDanceFilter(
            const SceneData* scene,
            const std::string& requiredTagsCsv,
            const std::string& excludedTagsCsv);

        // Resolve canonical dance type tags for a scene: prefers curated OStimNetMetaData::danceTypes
        // when present, otherwise extracts distinctive non-generic scene->tags normalized via kDanceTypeAliases.
        static std::vector<std::string> GetSceneDanceTypes(
            const SceneData* scene,
            const std::string& requiredTagsCsv = "");

        // True if any resolved dance type for `scene` equals `danceTypeLower` (or its canonical alias).
        static bool SceneMatchesDanceType(
            const SceneData* scene,
            const std::string& danceTypeLower,
            const std::string& requiredTagsCsv = "");

        // Non-linguistic OStim action-metadata check for vampire bite scenes ("vampirebiting").
        // Sets *outIsSexual = true when the scene also contains explicit sexual actions.
        static bool SceneIsVampireBite(
            const SceneData* scene,
            bool* outIsSexual = nullptr);

        // True if at least one playable non-transition, non-climax vampire bite scene is loaded
        // matching the requested sexual/non-sexual filter.
        bool HasVampireBiteScenes(bool allowSexual, bool allowNonSexual) const;

        // True if at least one playable non-climax vampire bite scene is compatible with the given
        // actors (honoring OStim intendedSex, actor requirements including "vampire", furniture,
        // spawned-furniture setting, sexual/non-sexual filter, optional excluded current scene,
        // and optional directional requiredBiterFormID / requiredTargetFormID).
        bool HasCompatibleVampireBiteScene(
            const uint32_t* actorFormIDs,
            uint32_t actorCount,
            bool sortActorsForOStim,
            const char* furnitureType,
            bool inferThreadFurniture,
            bool allowSexual,
            bool allowNonSexual,
            bool allowSpawnedFurniture,
            const char* excludeSceneId,
            uint32_t requiredBiterFormID = 0,
            uint32_t requiredTargetFormID = 0) const;

    private:
        SceneRagDatabase() = default;
        ~SceneRagDatabase() = default;
        SceneRagDatabase(const SceneRagDatabase&) = delete;
        SceneRagDatabase& operator=(const SceneRagDatabase&) = delete;

        struct SessionUseInfo {
            uint64_t lastTick = 0;
            uint32_t count = 0;
        };

        RagSceneRecord BuildRecordForScene(const SceneData& scene) const;
        bool LoadBinaryCache(const std::filesystem::path& cachePath);
        bool SaveBinaryCache(const std::filesystem::path& cachePath) const;
        void StartSyncWorker(uint64_t generation);
        void EmbedSingleSceneAsync(const std::string& sceneId, const std::string& text, uint64_t textHash);
        void RebuildCenteringLocked();
        void ProjectVectorLocked(const float* rawVec, size_t dim, std::vector<float>& outProjected) const;
        std::string SearchScenesImpl(
            const std::string& constraintsJson,
            const float* queryVector,
            uint32_t queryDim,
            uint32_t topKCount);

        static constexpr const char* kCacheFilePath = "Data/SKSE/Plugins/OStimNet/scene_embeddings.bin";
        static constexpr uint32_t kCacheMagic = 0x56414E4Fu;  // "ONAV"
        static constexpr uint32_t kCacheVersion = 1u;
        static constexpr size_t kEmbedBatchSize = 64;
        static constexpr size_t kAbttComponents = 2;
        static constexpr size_t kMinVectorsForCentering = 64;

        mutable std::shared_mutex m_mutex;
        std::unordered_map<std::string, RagSceneRecord> m_records;
        std::string m_producerFingerprint;
        int m_dimension = 0;
        std::vector<float> m_meanVec;
        std::vector<std::vector<float>> m_topPCs;
        bool m_hasCentering = false;

        mutable std::shared_mutex m_historyMutex;
        std::unordered_map<std::string, SessionUseInfo> m_sessionHistory;
        uint64_t m_selectionTick = 0;

        std::atomic<bool> m_initialized{false};
        std::atomic<bool> m_syncedWithProducer{false};
        std::atomic<bool> m_syncInProgress{false};
        std::atomic<uint64_t> m_syncGeneration{0};
    };

}  // namespace OStimNavigator
