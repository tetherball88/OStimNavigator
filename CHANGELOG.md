# Changelog

## v2.7.0

### Added

- **Vampire Bite RAG Search Modes & Directional Compatibility Exports** — Added dedicated non-sexual (`vampire_bite_nonsexual`) and sexual (`vampire_bite_sexual`) vampire bite RAG search modes and Public API exports (`ONavHasVampireBiteScenes` and `ONavHasCompatibleVampireBiteScene` with directional `biter -> target` slot validation) for **OStimNet**, while excluding vampire bite animations from general scene and pullout searches so bites only occur when deliberately triggered.

### Fixed

- **Futanari (`TNG` / `SoS`), Pre-Start Slot Sorting & Dominance Role Accuracy** — Fixed `TheNewGentleman.esp` gentified/ungentified `FormList` lookups and `SoS` female pubic-hair addon exclusions, aligned pre-start slot sorting with OStim's `ActorUtil::sort` (including 2P `PlayerAlwaysDom` / `Sub` overrides and slot remapping), and improved dominance performer inference across futanari and ungentified setups.
- **Thread-Safe Public C API & Lock-Free Actor Property Checks** — Converted exported C API return buffers to `thread_local`, synchronized `SceneFilter` caches across UI and background threads, and made `ActorPropertiesDatabase` requirement checks stateless to prevent cross-thread races during concurrent SkyrimNet decorator calls.

---

## v2.6.0

### Added

- **Dance Scene RAG Search & Detection Exports** — Added a dedicated Dance search mode to semantic scene search along with Public API exports (`ONavIsDanceScene`, `ONavHasDanceScenes`, `ONavSceneMatchesDanceFilter`, `ONavHasMatchingDanceScenes`, and `ONavGetMatchingDanceTypes`) to power dance threads in **OStimNet v2.11.0+**.
- **Dance Styles (`danceTypes`) Metadata, UI Editor & RAG Filtering** — Added `danceTypes` metadata support in `OStimNetMetaData.json`, an in-game editor section in the *OStimNet* tab for tagging animations with dance styles, Public API queries for available dance types, and RAG search filtering by dance style.

### Fixed

- **Magelight UI Focus, Escape Close & Menu Layering** — Fixed Magelight overlay focus handoff, Escape key closing behavior, key forwarding scope, and menu layering issues.

---

## v2.5.1

### Changed

- **SKSE Runtime & Compatibility** — Rebuilt `OStimNavigator.dll` against MIT-licensed `FatelessAI/CommonLibVR` with Address Library v5 support (covering Skyrim SE `1.5.97`, AE `1.6.x` / `1.7.x`, and VR).

---

## v2.5.0

### Added

- **Semantic Scene Search Engine for OStimNet (`v2.10.0+`)** — OStim Navigator now builds and caches a local search index of all your installed animation descriptions (synced in the background via SkyrimNet's text embeddings), powering natural-language scene selection in OStimNet:
  - Matches animations directly by meaning—posture, facing direction, sexual acts, and tone—while respecting actor anatomy/requirements, furniture compatibility, scene intents, and your OStim MCM settings.
  - Supports multi-candidate ranking, calm post-climax afterglow matching, optional slow-start openings (foreplay first, falling back to oral if no foreplay exists for the setup), and smarter pose-matched pullout searches.
  - Automatically refreshes the search index live whenever you edit or save a scene description in-game.
- **Spawned Furniture Hub Detection** — Automatically identifies animations under *Spawned Furniture* hubs (scenes that conjure prop tables, beds, thrones, or stools on open floor) so companion mods like OStimNet can exclude them unless explicitly enabled.

### Changed

- **Major Auto-Generated Scene Description Overhaul** — Substantially improved how OStim Navigator describes animations that don't have custom descriptions, producing clearer, more natural phrasing for body stances, facing directions, multi-actor (3P+) scenes, and simultaneous actions.
- **More Accurate Actor, Action-Tag, Furniture & Pullout Filtering** — Now reads OStim's full action-tag requirement rules, perk- and faction-based actor properties (including temporary strap-on/schlongified states and custom actor types), and parent/child furniture hierarchies so scene filtering and pullout searches only pick animations your actors can actually play.

### Fixed

- **No Unwanted OStimNet Files When Running Standalone** — OStim Navigator no longer creates or writes OStimNet metadata/cache files when OStimNet is not installed.

---

## v2.4.0

### Changed

- **Migrated from PrismaUI to Magelight UI** — OStim Navigator now runs on Magelight UI for smoother rendering, zero performance cost when hidden, and cleaner keyboard/mouse focus handling:
  - **Seamless Focus Switching with OStim Prism** — When both OStim Navigator and **OStim Prism** are open, you can click directly between the two panels to switch keyboard focus back and forth without closing either overlay.
  - **Offline JSON Editor** — Bundled local editor assets so the in-game Scene JSON editor works reliably without external network access.
- **SkyrimNet External Package Manifest** — Added `manifest.json` metadata for the bundled SkyrimNet prompt integration.

---

## v2.3.0

### Added

- **Context-aware positions & activities for active and upcoming scenes (OStimNet integration)** — OStim Navigator can now check which sexual positions and activities are actually available in your installed animation packs for a specific group of characters and piece of furniture—both *before* a scene begins and *while* a scene is playing:
  - Ensures companion mods like **OStimNet** only offer the AI positions and actions that genuinely work for the current participants, their gender/body requirements, and the furniture being used.
  - Supports filtering available activities by intimacy stage (**Foreplay**, **Oral**, and **Intercourse/Sex**) so scenes progress naturally through stages using animations you actually have installed.
  - Pre-scene checks automatically match OStim's actor slot sorting (including support for female strap-on / futanari setups when **Intended Sex Only** is disabled).

### Changed

- **Significantly faster scene filtering & browsing** — Added background caching for compatible animations, positions, and actions, along with actor-count scene indexing:
  - Filtering scenes in the UI, querying available actions/positions, and searching for pull-out animations is now much faster and smoother, even with large animation load orders.
  - Automatically refreshes the cache whenever a scene is edited or hot-reloaded in-game.
- **Automatic OStim MCM settings support** — Scene filtering and the in-game Thread Explorer now automatically read and respect your OStim MCM settings for **Unrestricted Navigation** and **Intended Sex Only**.
- **Smarter nearby furniture & bed detection**:
  - Standing/floor sexual animations (which OStim also allows on beds) are now counted when checking if nearby beds have enough animations to use.
  - Nearby furniture scans now properly recognize parent furniture categories (for example, single beds and double beds counting toward general bed animations).
- **Improved scene phase classification** — Scene and action intimacy stages (**Foreplay**, **Oral**, **Sex**) are now pre-calculated at startup, and breast/butt smothering animations are now properly recognized as **Foreplay** activities.
- **Larger dropdown menus in the OStimNet tab** — Increased the height of the tag and position suggestion dropdowns in the in-game editor so more options are visible at once without scrolling.

### Fixed

- **Copy/paste text truncation in in-game editors** — Fixed an issue in the Scene JSON and Description editors where copying long blocks of text (over 500 characters) would cut off the copied text and insert `…` characters.
- **Keyboard word-navigation shortcuts in editors** — Restored standard word navigation and deletion shortcuts (`Ctrl+Left`, `Ctrl+Right`, `Ctrl+Shift+Left`, `Ctrl+Shift+Right`, `Ctrl+Backspace`, and `Ctrl+Delete`) inside the in-game JSON and Description text editors.
- **Keyboard focus stuck after saving JSON** — Saving changes in the Scene JSON editor now automatically unfocuses the text box so your normal in-game hotkeys and movement controls work immediately.

