#include "SceneRagDatabase.h"
#include "ActionDatabase.h"
#include "OStimNetMetaData.h"
#include "SceneDescriptionBuilder.h"
#include "SkyrimNetIntegration.h"
#include "StringUtils.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <mutex>
#include <thread>

namespace OStimNavigator {

    namespace {
        bool IsWordChar(char c) {
            unsigned char uc = static_cast<unsigned char>(c);
            return std::isalnum(uc) || uc == '_';
        }

        bool ContainsWordBoundedPhrase(std::string_view haystackLower, std::string_view needleLower) {
            if (needleLower.empty() || haystackLower.size() < needleLower.size()) {
                return false;
            }
            size_t pos = 0;
            while ((pos = haystackLower.find(needleLower, pos)) != std::string_view::npos) {
                bool leftOk = (pos == 0) || !IsWordChar(haystackLower[pos - 1]);
                size_t endPos = pos + needleLower.size();
                bool rightOk = !IsWordChar(needleLower.back()) ||
                               (endPos >= haystackLower.size()) ||
                               !IsWordChar(haystackLower[endPos]);
                if (leftOk && rightOk) {
                    return true;
                }
                pos += 1;
            }
            return false;
        }
    }  // namespace

    uint64_t SceneRagDatabase::HashTextFNV1a(std::string_view text) {
        uint64_t hash = 14695981039346656037ull;
        for (unsigned char c : text) {
            hash ^= static_cast<uint64_t>(c);
            hash *= 1099511628211ull;
        }
        return hash;
    }

    void SceneRagDatabase::NormalizeL2(std::vector<float>& vec) {
        double sumSq = 0.0;
        for (float v : vec) {
            sumSq += static_cast<double>(v) * static_cast<double>(v);
        }
        if (sumSq <= 1e-20) return;
        float invNorm = static_cast<float>(1.0 / std::sqrt(sumSq));
        for (float& v : vec) {
            v *= invNorm;
        }
    }

    float SceneRagDatabase::DotProduct(const float* a, const float* b, size_t dim) {
        if (!a || !b || dim == 0) return 0.0f;
        float acc0 = 0.0f, acc1 = 0.0f, acc2 = 0.0f, acc3 = 0.0f;
        size_t i = 0;
        for (; i + 3 < dim; i += 4) {
            acc0 += a[i] * b[i];
            acc1 += a[i + 1] * b[i + 1];
            acc2 += a[i + 2] * b[i + 2];
            acc3 += a[i + 3] * b[i + 3];
        }
        float total = (acc0 + acc1) + (acc2 + acc3);
        for (; i < dim; ++i) {
            total += a[i] * b[i];
        }
        return total;
    }

    void SceneRagDatabase::ProjectVectorLocked(
        const float* rawVec,
        size_t dim,
        std::vector<float>& outProjected) const {
        outProjected.assign(rawVec, rawVec + dim);
        NormalizeL2(outProjected);
        if (!m_hasCentering || m_meanVec.size() != dim) {
            return;
        }
        for (size_t j = 0; j < dim; ++j) {
            outProjected[j] -= m_meanVec[j];
        }
        for (const auto& pc : m_topPCs) {
            if (pc.size() != dim) continue;
            float proj = DotProduct(outProjected.data(), pc.data(), dim);
            for (size_t j = 0; j < dim; ++j) {
                outProjected[j] -= proj * pc[j];
            }
        }
        NormalizeL2(outProjected);
    }

    void SceneRagDatabase::RebuildCenteringLocked() {
        m_meanVec.clear();
        m_topPCs.clear();
        m_hasCentering = false;

        if (m_dimension <= 0) {
            for (auto& [_, rec] : m_records) rec.centeredEmbedding.clear();
            return;
        }

        const size_t dim = static_cast<size_t>(m_dimension);
        std::vector<RagSceneRecord*> embedded;
        embedded.reserve(m_records.size());
        for (auto& [_, rec] : m_records) {
            if (rec.embedding.size() == dim) {
                embedded.push_back(&rec);
            } else {
                rec.centeredEmbedding.clear();
            }
        }

        const size_t n = embedded.size();
        if (n < kMinVectorsForCentering) {
            for (auto* rec : embedded) rec->centeredEmbedding.clear();
            return;
        }

        auto t0 = std::chrono::steady_clock::now();

        // 1. Compute corpus mean vector across L2-normalized scene embeddings.
        m_meanVec.assign(dim, 0.0f);
        for (const auto* rec : embedded) {
            const float* v = rec->embedding.data();
            for (size_t j = 0; j < dim; ++j) {
                m_meanVec[j] += v[j];
            }
        }
        const float invN = 1.0f / static_cast<float>(n);
        double meanSumSq = 0.0;
        for (size_t j = 0; j < dim; ++j) {
            m_meanVec[j] *= invN;
            meanSumSq += static_cast<double>(m_meanVec[j]) * static_cast<double>(m_meanVec[j]);
        }
        const float meanNorm = static_cast<float>(std::sqrt(meanSumSq));

        // 2. Center all vectors into contiguous workspace for top-K PCA via power iteration.
        std::vector<float> work(n * dim);
        for (size_t i = 0; i < n; ++i) {
            const float* src = embedded[i]->embedding.data();
            float* dst = work.data() + i * dim;
            for (size_t j = 0; j < dim; ++j) {
                dst[j] = src[j] - m_meanVec[j];
            }
        }

        m_topPCs.reserve(kAbttComponents);
        std::vector<float> u(dim);
        std::vector<float> w(dim);
        constexpr int kPowerIters = 20;

        for (size_t k = 0; k < kAbttComponents; ++k) {
            for (size_t j = 0; j < dim; ++j) {
                u[j] = std::sin(static_cast<float>((j + 1) * (k + 1)) * 1.37f);
            }
            NormalizeL2(u);

            for (int iter = 0; iter < kPowerIters; ++iter) {
                std::fill(w.begin(), w.end(), 0.0f);
                for (size_t i = 0; i < n; ++i) {
                    const float* row = work.data() + i * dim;
                    float proj = DotProduct(row, u.data(), dim);
                    for (size_t j = 0; j < dim; ++j) {
                        w[j] += proj * row[j];
                    }
                }
                for (const auto& prev : m_topPCs) {
                    float p = DotProduct(w.data(), prev.data(), dim);
                    for (size_t j = 0; j < dim; ++j) {
                        w[j] -= p * prev[j];
                    }
                }
                NormalizeL2(w);
                u.swap(w);
            }

            m_topPCs.push_back(u);

            // Deflate workspace along PC k before extracting PC k+1.
            for (size_t i = 0; i < n; ++i) {
                float* row = work.data() + i * dim;
                float proj = DotProduct(row, u.data(), dim);
                for (size_t j = 0; j < dim; ++j) {
                    row[j] -= proj * u[j];
                }
            }
        }

        // 3. Store L2-normalized ABTT-projected vectors directly from the deflated workspace.
        for (size_t i = 0; i < n; ++i) {
            const float* row = work.data() + i * dim;
            embedded[i]->centeredEmbedding.assign(row, row + dim);
            NormalizeL2(embedded[i]->centeredEmbedding);
        }

        m_hasCentering = true;
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - t0).count();
        SKSE::log::info(
            "SceneRagDatabase: built ABTT projection (k={}, n={}, dim={}, meanNorm={:.3f}) in {} ms",
            kAbttComponents, n, dim, meanNorm, ms);
    }

    bool SceneRagDatabase::DetectClimaxStage(const SceneData& scene, std::string_view normalizedDesc) {
        for (const auto& actor : scene.actors) {
            for (const auto& tag : actor.tags) {
                if (tag == "climaxing") return true;
            }
        }

        for (const auto& tag : scene.tags) {
            if (tag == "climax" || tag == "climaxing" || tag == "cumshot") {
                return true;
            }
        }

        auto& actionDB = ActionDatabase::GetSingleton();
        for (const auto& action : scene.actions) {
            if (action.type == "facial" || action.type == "cumonbutt" ||
                action.type == "cumonchest" || action.type == "cumonvulva") {
                return true;
            }
            if (actionDB.IsLoaded() &&
                (actionDB.ActionHasTag(action.type, "climax") ||
                 actionDB.ActionHasTag(action.type, "ejaculation"))) {
                return true;
            }
        }

        if (normalizedDesc.empty()) return false;

        std::string lower(normalizedDesc);
        StringUtils::ToLower(lower);

        static constexpr std::string_view kClimaxPhrases[] = {
            "climax",
            "climaxes",
            "climaxing",
            "mid-climax",
            "ejaculate",
            "ejaculates",
            "ejaculating",
            "ejaculation",
            "cums",
            "cumming",
            "cum across",
            "cum onto",
            "cum on ",
            "cum over",
            "cum inside",
            "shoots his load",
            "shooting his load",
            "shoots their load",
            "shooting their load",
            "blows his load",
            "orgasm",
            "orgasms",
            "orgasming"
        };

        for (std::string_view phrase : kClimaxPhrases) {
            if (ContainsWordBoundedPhrase(lower, phrase)) {
                return true;
            }
        }
        return false;
    }

    RagSceneRecord SceneRagDatabase::BuildRecordForScene(const SceneData& scene) const {
        RagSceneRecord rec;
        rec.sceneId = scene.id;

        const auto* effectiveDesc = OStimNetMetaData::GetSingleton().GetEffectiveDescription(scene.id);
        if (effectiveDesc && !effectiveDesc->description.empty()) {
            rec.normalizedDescription = NormalizeActorPlaceholders(effectiveDesc->description);
            rec.hasCustomDescription = true;
        }
        if (rec.normalizedDescription.empty()) {
            rec.normalizedDescription = BuildIndexableSceneDescription(scene);
            rec.hasCustomDescription = false;
        }

        rec.textHash = HashTextFNV1a(rec.normalizedDescription);
        rec.isClimaxStage = DetectClimaxStage(scene, rec.normalizedDescription);
        return rec;
    }

    void SceneRagDatabase::InitializeIndex() {
        auto t0 = std::chrono::steady_clock::now();
        auto& sceneDB = SceneDatabase::GetSingleton();
        if (!sceneDB.IsLoaded()) {
            SKSE::log::warn("SceneRagDatabase::InitializeIndex: SceneDatabase not loaded yet");
            return;
        }

        auto allScenes = sceneDB.GetAllScenes();
        std::unordered_map<std::string, RagSceneRecord> built;
        built.reserve(allScenes.size());

        size_t customCount = 0;
        size_t climaxCount = 0;

        for (const auto* scene : allScenes) {
            if (!scene || scene->isTransition) {
                continue;
            }
            RagSceneRecord rec = BuildRecordForScene(*scene);
            if (rec.hasCustomDescription) ++customCount;
            if (rec.isClimaxStage) ++climaxCount;
            built.emplace(rec.sceneId, std::move(rec));
        }

        {
            std::unique_lock lock(m_mutex);
            m_records = std::move(built);
            m_producerFingerprint.clear();
            m_dimension = 0;
            m_meanVec.clear();
            m_topPCs.clear();
            m_hasCentering = false;
        }

        bool loadedCache = LoadBinaryCache(kCacheFilePath);
        if (loadedCache) {
            std::unique_lock lock(m_mutex);
            RebuildCenteringLocked();
        }
        m_initialized.store(true, std::memory_order_release);
        m_syncedWithProducer.store(false, std::memory_order_release);

        auto t1 = std::chrono::steady_clock::now();
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count();
        SKSE::log::info(
            "SceneRagDatabase: indexed {} non-transition scenes ({} custom/inherited, {} auto-generated, {} climax-stage) "
            "in {} ms (cacheLoaded={}, cachedVectors={})",
            GetIndexedSceneCount(), customCount, GetIndexedSceneCount() - customCount, climaxCount,
            ms, loadedCache, GetEmbeddedSceneCount());
    }

    bool SceneRagDatabase::LoadBinaryCache(const std::filesystem::path& cachePath) {
        std::error_code ec;
        if (!std::filesystem::exists(cachePath, ec)) {
            return false;
        }

        std::ifstream in(cachePath, std::ios::binary);
        if (!in.is_open()) {
            SKSE::log::warn("SceneRagDatabase: failed to open vector cache {}", cachePath.string());
            return false;
        }

        uint32_t magic = 0;
        uint32_t version = 0;
        uint32_t dim = 0;
        uint32_t fpLen = 0;

        in.read(reinterpret_cast<char*>(&magic), sizeof(magic));
        in.read(reinterpret_cast<char*>(&version), sizeof(version));
        in.read(reinterpret_cast<char*>(&dim), sizeof(dim));
        in.read(reinterpret_cast<char*>(&fpLen), sizeof(fpLen));

        if (!in.good() || magic != kCacheMagic || version != kCacheVersion ||
            dim == 0 || dim > 8192 || fpLen == 0 || fpLen > 1024) {
            SKSE::log::warn("SceneRagDatabase: invalid or incompatible header in {}", cachePath.string());
            return false;
        }

        std::string fingerprint(fpLen, '\0');
        in.read(fingerprint.data(), fpLen);

        uint32_t entryCount = 0;
        in.read(reinterpret_cast<char*>(&entryCount), sizeof(entryCount));
        if (!in.good() || entryCount > 250000) {
            return false;
        }

        std::unique_lock lock(m_mutex);
        m_producerFingerprint = std::move(fingerprint);
        m_dimension = static_cast<int>(dim);

        size_t hits = 0;
        std::vector<float> tmpVec(dim);

        for (uint32_t i = 0; i < entryCount; ++i) {
            uint16_t idLen = 0;
            in.read(reinterpret_cast<char*>(&idLen), sizeof(idLen));
            if (!in.good() || idLen == 0 || idLen > 512) break;

            std::string sceneId(idLen, '\0');
            in.read(sceneId.data(), idLen);

            uint64_t textHash = 0;
            in.read(reinterpret_cast<char*>(&textHash), sizeof(textHash));
            in.read(reinterpret_cast<char*>(tmpVec.data()), static_cast<std::streamsize>(dim * sizeof(float)));
            if (!in.good()) break;

            auto it = m_records.find(sceneId);
            if (it != m_records.end() && it->second.textHash == textHash) {
                NormalizeL2(tmpVec);
                it->second.embedding = tmpVec;
                ++hits;
            }
        }

        SKSE::log::info("SceneRagDatabase: loaded {}/{} matching vectors from cache (dim={}, producer='{}')",
                        hits, entryCount, dim, m_producerFingerprint);
        return true;
    }

    bool SceneRagDatabase::SaveBinaryCache(const std::filesystem::path& cachePath) const {
        std::string fingerprint;
        uint32_t dim = 0;

        struct EntrySnapshot {
            std::string sceneId;
            uint64_t textHash = 0;
            std::vector<float> vec;
        };
        std::vector<EntrySnapshot> snapshot;

        {
            std::shared_lock lock(m_mutex);
            if (m_producerFingerprint.empty() || m_dimension <= 0) {
                return false;
            }
            fingerprint = m_producerFingerprint;
            dim = static_cast<uint32_t>(m_dimension);
            snapshot.reserve(m_records.size());
            for (const auto& [id, rec] : m_records) {
                if (rec.embedding.size() == dim && id.size() <= 512) {
                    snapshot.push_back(EntrySnapshot{id, rec.textHash, rec.embedding});
                }
            }
        }

        if (snapshot.empty()) return false;

        std::sort(snapshot.begin(), snapshot.end(),
                  [](const EntrySnapshot& a, const EntrySnapshot& b) { return a.sceneId < b.sceneId; });

        std::error_code ec;
        std::filesystem::create_directories(cachePath.parent_path(), ec);
        if (ec) {
            SKSE::log::error("SceneRagDatabase: failed to create directory {}: {}",
                             cachePath.parent_path().string(), ec.message());
            return false;
        }

        std::filesystem::path tmpPath = cachePath;
        tmpPath += ".tmp";

        {
            std::ofstream out(tmpPath, std::ios::binary | std::ios::trunc);
            if (!out.is_open()) {
                SKSE::log::error("SceneRagDatabase: failed to open {} for writing", tmpPath.string());
                return false;
            }

            const uint32_t magic = kCacheMagic;
            const uint32_t version = kCacheVersion;
            const uint32_t fpLen = static_cast<uint32_t>(fingerprint.size());
            const uint32_t count = static_cast<uint32_t>(snapshot.size());

            out.write(reinterpret_cast<const char*>(&magic), sizeof(magic));
            out.write(reinterpret_cast<const char*>(&version), sizeof(version));
            out.write(reinterpret_cast<const char*>(&dim), sizeof(dim));
            out.write(reinterpret_cast<const char*>(&fpLen), sizeof(fpLen));
            out.write(fingerprint.data(), fpLen);
            out.write(reinterpret_cast<const char*>(&count), sizeof(count));

            for (const auto& item : snapshot) {
                uint16_t idLen = static_cast<uint16_t>(item.sceneId.size());
                out.write(reinterpret_cast<const char*>(&idLen), sizeof(idLen));
                out.write(item.sceneId.data(), idLen);
                out.write(reinterpret_cast<const char*>(&item.textHash), sizeof(item.textHash));
                out.write(reinterpret_cast<const char*>(item.vec.data()),
                          static_cast<std::streamsize>(dim * sizeof(float)));
            }
            out.flush();
            if (!out.good()) {
                SKSE::log::error("SceneRagDatabase: failed while writing {}", tmpPath.string());
                return false;
            }
        }

        std::filesystem::rename(tmpPath, cachePath, ec);
        if (ec) {
            std::filesystem::remove(cachePath, ec);
            ec.clear();
            std::filesystem::rename(tmpPath, cachePath, ec);
            if (ec) {
                SKSE::log::error("SceneRagDatabase: failed to rename {} -> {}: {}",
                                 tmpPath.string(), cachePath.string(), ec.message());
                return false;
            }
        }

        SKSE::log::info("SceneRagDatabase: saved {} scene embeddings to {}", snapshot.size(), cachePath.string());
        return true;
    }

    void SceneRagDatabase::SyncWithSkyrimNet() {
        if (!m_initialized.load(std::memory_order_acquire)) {
            return;
        }
        if (!SkyrimNetIntegration::GetSingleton().IsEmbeddingsAvailable()) {
            return;
        }

        bool expected = false;
        if (!m_syncInProgress.compare_exchange_strong(expected, true, std::memory_order_acq_rel)) {
            return;
        }

        uint64_t gen = m_syncGeneration.fetch_add(1, std::memory_order_acq_rel) + 1;
        std::thread([this, gen]() { StartSyncWorker(gen); }).detach();
    }

    void SceneRagDatabase::StartSyncWorker(uint64_t generation) {
        auto& skyrimNet = SkyrimNetIntegration::GetSingleton();

        // SkyrimNet initializes MemoryManager asynchronously on save load; poll gently up to ~30s.
        std::string liveFp;
        int liveDim = 0;
        bool ready = false;
        for (int attempt = 0; attempt < 30; ++attempt) {
            if (m_syncGeneration.load(std::memory_order_acquire) != generation) {
                m_syncInProgress.store(false, std::memory_order_release);
                return;
            }
            if (skyrimNet.GetEmbeddingProducerInfo(liveFp, liveDim) && !liveFp.empty() && liveDim > 0) {
                ready = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1000));
        }

        if (!ready) {
            SKSE::log::warn("SceneRagDatabase: SkyrimNet embedding producer not ready after 30s — will retry on next load/search");
            m_syncInProgress.store(false, std::memory_order_release);
            return;
        }

        struct PendingItem {
            std::string sceneId;
            std::string text;
            uint64_t textHash = 0;
        };
        auto pending = std::make_shared<std::vector<PendingItem>>();

        {
            std::unique_lock lock(m_mutex);
            if (m_producerFingerprint != liveFp || m_dimension != liveDim) {
                if (!m_producerFingerprint.empty()) {
                    SKSE::log::info(
                        "SceneRagDatabase: embedding producer changed ('{}' dim={} -> '{}' dim={}) — re-embedding scenes",
                        m_producerFingerprint, m_dimension, liveFp, liveDim);
                }
                for (auto& [_, rec] : m_records) {
                    rec.embedding.clear();
                    rec.centeredEmbedding.clear();
                }
                m_meanVec.clear();
                m_topPCs.clear();
                m_hasCentering = false;
                m_producerFingerprint = liveFp;
                m_dimension = liveDim;
            }

            pending->reserve(m_records.size());
            for (const auto& [id, rec] : m_records) {
                if (rec.embedding.size() != static_cast<size_t>(liveDim) && !rec.normalizedDescription.empty()) {
                    pending->push_back(PendingItem{id, rec.normalizedDescription, rec.textHash});
                }
            }
        }

        if (pending->empty()) {
            m_syncedWithProducer.store(true, std::memory_order_release);
            m_syncInProgress.store(false, std::memory_order_release);
            SKSE::log::info("SceneRagDatabase: all {} scenes already embedded and up to date (producer='{}', dim={})",
                            GetEmbeddedSceneCount(), liveFp, liveDim);
            return;
        }

        SKSE::log::info("SceneRagDatabase: background-embedding {} uncached/updated scenes (batchSize={}, dim={})...",
                        pending->size(), kEmbedBatchSize, liveDim);

        struct BatchRunner : std::enable_shared_from_this<BatchRunner> {
            SceneRagDatabase* self = nullptr;
            std::shared_ptr<std::vector<PendingItem>> items;
            size_t offset = 0;
            size_t embeddedSoFar = 0;
            size_t lastSavedAt = 0;
            std::string expectedFp;
            int expectedDim = 0;
            uint64_t gen = 0;

            void RunNext() {
                if (self->m_syncGeneration.load(std::memory_order_acquire) != gen) {
                    self->m_syncInProgress.store(false, std::memory_order_release);
                    return;
                }
                if (offset >= items->size()) {
                    {
                        std::unique_lock lock(self->m_mutex);
                        self->RebuildCenteringLocked();
                    }
                    self->SaveBinaryCache(kCacheFilePath);
                    self->m_syncedWithProducer.store(true, std::memory_order_release);
                    self->m_syncInProgress.store(false, std::memory_order_release);
                    SKSE::log::info("SceneRagDatabase: finished background embedding ({} scenes ready)",
                                    self->GetEmbeddedSceneCount());
                    return;
                }

                size_t count = (std::min)(kEmbedBatchSize, items->size() - offset);
                std::vector<const char*> ptrs(count);
                for (size_t i = 0; i < count; ++i) {
                    ptrs[i] = (*items)[offset + i].text.c_str();
                }

                auto keepAlive = shared_from_this();
                bool queued = SkyrimNetIntegration::GetSingleton().EmbedTextsAsync(
                    ptrs.data(), count, /*isQuery=*/false,
                    [keepAlive, count](const float* flatVecs, size_t outCount, size_t dim, const char* fingerprint,
                                       int success) {
                        const bool fpMatches = fingerprint && keepAlive->expectedFp == fingerprint;
                        if (!success || !flatVecs || outCount != count ||
                            static_cast<int>(dim) != keepAlive->expectedDim || !fpMatches) {
                            SKSE::log::warn(
                                "SceneRagDatabase: batch embedding failed at offset {}/{} (success={}, outCount={}, dim={}, fpMatch={})",
                                keepAlive->offset, keepAlive->items->size(), success, outCount, dim, fpMatches);
                            if (keepAlive->embeddedSoFar > keepAlive->lastSavedAt) {
                                keepAlive->self->SaveBinaryCache(kCacheFilePath);
                            }
                            keepAlive->self->m_syncInProgress.store(false, std::memory_order_release);
                            return;
                        }

                        {
                            std::unique_lock lock(keepAlive->self->m_mutex);
                            if (keepAlive->self->m_dimension == static_cast<int>(dim) &&
                                keepAlive->self->m_producerFingerprint == fingerprint) {
                                for (size_t i = 0; i < count; ++i) {
                                    const auto& pendingItem = (*keepAlive->items)[keepAlive->offset + i];
                                    auto it = keepAlive->self->m_records.find(pendingItem.sceneId);
                                    if (it != keepAlive->self->m_records.end() &&
                                        it->second.textHash == pendingItem.textHash) {
                                        const float* src = flatVecs + (i * dim);
                                        it->second.embedding.assign(src, src + dim);
                                        SceneRagDatabase::NormalizeL2(it->second.embedding);
                                    }
                                }
                            }
                        }

                        keepAlive->offset += count;
                        keepAlive->embeddedSoFar += count;

                        if (keepAlive->embeddedSoFar % 256 == 0 || keepAlive->offset >= keepAlive->items->size()) {
                            SKSE::log::info("SceneRagDatabase: background embedding progress {}/{}",
                                            keepAlive->offset, keepAlive->items->size());
                        }
                        if (keepAlive->embeddedSoFar - keepAlive->lastSavedAt >= 512) {
                            keepAlive->self->SaveBinaryCache(kCacheFilePath);
                            keepAlive->lastSavedAt = keepAlive->embeddedSoFar;
                        }

                        keepAlive->RunNext();
                    });

                if (!queued) {
                    SKSE::log::warn("SceneRagDatabase: failed to enqueue embedding batch at offset {}", offset);
                    if (embeddedSoFar > lastSavedAt) {
                        self->SaveBinaryCache(kCacheFilePath);
                    }
                    self->m_syncInProgress.store(false, std::memory_order_release);
                }
            }
        };

        auto runner = std::make_shared<BatchRunner>();
        runner->self = this;
        runner->items = pending;
        runner->expectedFp = liveFp;
        runner->expectedDim = liveDim;
        runner->gen = generation;
        runner->RunNext();
    }

    void SceneRagDatabase::EmbedSingleSceneAsync(
        const std::string& sceneId,
        const std::string& text,
        uint64_t textHash) {
        if (!SkyrimNetIntegration::GetSingleton().IsEmbeddingsAvailable() || text.empty()) {
            return;
        }
        const char* ptr = text.c_str();
        SkyrimNetIntegration::GetSingleton().EmbedTextsAsync(
            &ptr, 1, /*isQuery=*/false,
            [this, sceneId, textHash](const float* flatVecs, size_t outCount, size_t dim, const char* fingerprint,
                                      int success) {
                if (!success || !flatVecs || outCount != 1 || dim == 0 || !fingerprint || fingerprint[0] == '\0') {
                    return;
                }
                bool updated = false;
                {
                    std::unique_lock lock(m_mutex);
                    const bool fpCompatible = m_producerFingerprint.empty() || m_producerFingerprint == fingerprint;
                    if (fpCompatible && (m_dimension == 0 || m_dimension == static_cast<int>(dim))) {
                        if (m_producerFingerprint.empty()) m_producerFingerprint = fingerprint;
                        if (m_dimension == 0) m_dimension = static_cast<int>(dim);
                        auto it = m_records.find(sceneId);
                        if (it != m_records.end() && it->second.textHash == textHash) {
                            it->second.embedding.assign(flatVecs, flatVecs + dim);
                            NormalizeL2(it->second.embedding);
                            if (m_hasCentering && m_meanVec.size() == dim) {
                                ProjectVectorLocked(it->second.embedding.data(), dim, it->second.centeredEmbedding);
                            }
                            updated = true;
                        }
                    }
                }
                if (updated) {
                    SKSE::log::info("SceneRagDatabase: re-embedded updated scene '{}' (dim={})", sceneId, dim);
                    SaveBinaryCache(kCacheFilePath);
                }
            });
    }

    void SceneRagDatabase::RefreshScene(const std::string& sceneId) {
        if (!m_initialized.load(std::memory_order_acquire)) return;

        std::string lowerId = StringUtils::ToLowerCopy(sceneId);
        auto& sceneDB = SceneDatabase::GetSingleton();

        std::vector<const SceneData*> toRefresh;
        if (const auto* target = sceneDB.GetSceneByID(lowerId)) {
            toRefresh.push_back(target);
            // If an OStim core scene description changed, also refresh scenes inheriting its animation.
            if (lowerId.starts_with("ostim") && !target->firstSpeedAnimation.empty()) {
                for (const auto* s : sceneDB.GetAllScenes()) {
                    if (s && s->id != lowerId && !s->isTransition &&
                        _stricmp(s->firstSpeedAnimation.c_str(), target->firstSpeedAnimation.c_str()) == 0) {
                        toRefresh.push_back(s);
                    }
                }
            }
        }

        for (const auto* scene : toRefresh) {
            if (!scene) continue;
            if (scene->isTransition) {
                std::unique_lock lock(m_mutex);
                m_records.erase(scene->id);
                continue;
            }

            RagSceneRecord newRec = BuildRecordForScene(*scene);
            std::string descCopy;
            uint64_t hashCopy = 0;
            bool needEmbed = false;
            {
                std::unique_lock lock(m_mutex);
                auto it = m_records.find(scene->id);
                if (it != m_records.end() && it->second.textHash == newRec.textHash) {
                    it->second.isClimaxStage = newRec.isClimaxStage;
                    it->second.hasCustomDescription = newRec.hasCustomDescription;
                } else {
                    descCopy = newRec.normalizedDescription;
                    hashCopy = newRec.textHash;
                    m_records[scene->id] = std::move(newRec);
                    needEmbed = true;
                }
            }

            if (needEmbed) {
                EmbedSingleSceneAsync(scene->id, descCopy, hashCopy);
            }
        }
    }

    void SceneRagDatabase::RefreshAllDescriptions() {
        if (!m_initialized.load(std::memory_order_acquire)) return;
        auto& sceneDB = SceneDatabase::GetSingleton();
        auto allScenes = sceneDB.GetAllScenes();
        bool anyChanged = false;

        {
            std::unique_lock lock(m_mutex);
            for (const auto* scene : allScenes) {
                if (!scene || scene->isTransition) continue;
                RagSceneRecord updated = BuildRecordForScene(*scene);
                auto it = m_records.find(scene->id);
                if (it == m_records.end() || it->second.textHash != updated.textHash) {
                    m_records[scene->id] = std::move(updated);
                    anyChanged = true;
                } else {
                    it->second.isClimaxStage = updated.isClimaxStage;
                    it->second.hasCustomDescription = updated.hasCustomDescription;
                }
            }
        }

        if (anyChanged) {
            m_syncedWithProducer.store(false, std::memory_order_release);
            SyncWithSkyrimNet();
        }
    }

    void SceneRagDatabase::ResetSessionHistory() {
        std::unique_lock lock(m_historyMutex);
        m_sessionHistory.clear();
        m_selectionTick = 0;
    }

    float SceneRagDatabase::ComputeSessionNoveltyPenalty(const std::string& sceneId) const {
        std::string lower = StringUtils::ToLowerCopy(sceneId);
        std::shared_lock lock(m_historyMutex);
        auto it = m_sessionHistory.find(lower);
        if (it == m_sessionHistory.end()) return 0.0f;

        float freqPenalty = 0.015f * static_cast<float>((std::min)(it->second.count, 4u));
        uint64_t age = (m_selectionTick >= it->second.lastTick) ? (m_selectionTick - it->second.lastTick) : 999ull;
        float recencyPenalty = (age < 20ull)
            ? (0.045f * static_cast<float>(20ull - age) / 20.0f)
            : 0.0f;
        return freqPenalty + recencyPenalty;
    }

    void SceneRagDatabase::RecordSceneSelection(const std::string& sceneId) {
        if (sceneId.empty()) return;
        std::string lower = StringUtils::ToLowerCopy(sceneId);
        std::unique_lock lock(m_historyMutex);
        ++m_selectionTick;
        auto& info = m_sessionHistory[lower];
        info.lastTick = m_selectionTick;
        info.count += 1;
    }

    bool SceneRagDatabase::IsReady() const {
        std::shared_lock lock(m_mutex);
        if (m_dimension <= 0 || m_records.empty()) return false;
        for (const auto& [_, rec] : m_records) {
            if (rec.embedding.size() == static_cast<size_t>(m_dimension)) {
                return true;
            }
        }
        return false;
    }

    size_t SceneRagDatabase::GetIndexedSceneCount() const {
        std::shared_lock lock(m_mutex);
        return m_records.size();
    }

    size_t SceneRagDatabase::GetEmbeddedSceneCount() const {
        std::shared_lock lock(m_mutex);
        if (m_dimension <= 0) return 0;
        size_t count = 0;
        for (const auto& [_, rec] : m_records) {
            if (rec.embedding.size() == static_cast<size_t>(m_dimension)) {
                ++count;
            }
        }
        return count;
    }

    int SceneRagDatabase::GetEmbeddingDimension() const {
        std::shared_lock lock(m_mutex);
        return m_dimension;
    }

    bool SceneRagDatabase::IsClimaxStage(const std::string& sceneId) const {
        std::string lower = StringUtils::ToLowerCopy(sceneId);
        std::shared_lock lock(m_mutex);
        auto it = m_records.find(lower);
        if (it != m_records.end()) {
            return it->second.isClimaxStage;
        }
        if (auto* scene = SceneDatabase::GetSingleton().GetSceneByID(lower)) {
            return DetectClimaxStage(*scene, "");
        }
        return false;
    }

    std::string SceneRagDatabase::GetNormalizedDescription(const std::string& sceneId) const {
        std::string lower = StringUtils::ToLowerCopy(sceneId);
        std::shared_lock lock(m_mutex);
        auto it = m_records.find(lower);
        return (it != m_records.end()) ? it->second.normalizedDescription : std::string{};
    }

    bool SceneRagDatabase::CopySceneEmbedding(const std::string& sceneId, std::vector<float>& outVec) const {
        std::string lower = StringUtils::ToLowerCopy(sceneId);
        std::shared_lock lock(m_mutex);
        if (m_dimension <= 0) return false;
        auto it = m_records.find(lower);
        if (it == m_records.end() || it->second.embedding.size() != static_cast<size_t>(m_dimension)) {
            return false;
        }
        outVec = it->second.embedding;
        return true;
    }

    bool SceneRagDatabase::CopyCenteredSceneEmbedding(const std::string& sceneId, std::vector<float>& outVec) const {
        std::string lower = StringUtils::ToLowerCopy(sceneId);
        std::shared_lock lock(m_mutex);
        if (m_dimension <= 0) return false;
        auto it = m_records.find(lower);
        if (it == m_records.end()) return false;
        if (m_hasCentering && it->second.centeredEmbedding.size() == static_cast<size_t>(m_dimension)) {
            outVec = it->second.centeredEmbedding;
            return true;
        }
        if (it->second.embedding.size() == static_cast<size_t>(m_dimension)) {
            outVec = it->second.embedding;
            return true;
        }
        return false;
    }

    bool SceneRagDatabase::ProjectQueryVector(const float* rawVec, size_t dim, std::vector<float>& outProjected) const {
        if (!rawVec || dim == 0) return false;
        std::shared_lock lock(m_mutex);
        if (m_dimension <= 0 || static_cast<int>(dim) != m_dimension) return false;
        ProjectVectorLocked(rawVec, dim, outProjected);
        return m_hasCentering;
    }

}  // namespace OStimNavigator
