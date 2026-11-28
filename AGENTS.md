# AGENTS.md

## RAG & Natural-Language Search Policy

- **NEVER Use Hardcoded Words, Keywords, Phrase Lists, or Synonym Tables in RAG Search:** Natural-language RAG search (`SceneRagSearch`, `SceneRagDatabase`, `PulloutSceneSearch`, and any future RAG/embedding pipeline) MUST rely strictly on neural embeddings / vector math (e.g. cosine similarity, ABTT/PCA centering, re-rankers) and non-linguistic OStim structural metadata (actor count, sex/anatomy requirements, furniture compatibility, structured intent/scene tags, slot indices, and OStim action/posture metadata on scenes).
- **Zero String-Matching on Natural-Language Queries:** Do NOT parse, regex-match, or score natural-language RAG query text using hardcoded English words, keyword lists, phrase matchers, or hardcoded word-canonicalization/synonym maps (`kCanon`, `kCues`, `QueryContainsAny`, etc.).
- **Fix Retrieval Architecture, Not Keyword Hacks:** If semantic retrieval misses a nuance, address the retrieval architecture (embedding model, centering/whitening, cross-encoder reranker, indexed document structure, structured OStim constraints, or prompt quality) — NEVER bolt on hardcoded English keyword bonuses or penalties.
