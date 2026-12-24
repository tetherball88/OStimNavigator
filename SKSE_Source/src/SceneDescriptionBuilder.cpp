#include "SceneDescriptionBuilder.h"
#include "SceneDescriptionData.h"
#include "ActionDatabase.h"
#include "ActorPropertiesDatabase.h"
#include "FurnitureDatabase.h"
#include "FormUtils.h"
#include "OStimIntegration.h"
#include "OStimNetMetaData.h"
#include <algorithm>
#include <cctype>
#include <sstream>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace OStimNavigator {

namespace {

// ─── Actor template reference & sex/anatomy profile ─────────────────────────

std::string ActorRef(int idx) {
    return "{{scenedata.actors." + std::to_string(idx) + "}}";
}

enum class ActorSex : uint8_t {
    Unknown = 0,
    Male    = 1,
    Female  = 2,
};

struct ActorProfile {
    int index = 0;
    std::string ref;
    ActorSex sex = ActorSex::Unknown;
    bool hasStrapon = false;  // live non-schlongified actor
    bool isClimaxing = false;

    const char* poss() const {
        if (sex == ActorSex::Male)   return "his";
        if (sex == ActorSex::Female) return "her";
        return "their";
    }

    const char* refl() const {
        if (sex == ActorSex::Male)   return "himself";
        if (sex == ActorSex::Female) return "herself";
        return "themselves";
    }

    std::string of() const {
        return ref + "'s";
    }
};

// Returns true if the actor has a real penis (OStim schlongified faction, SoS, or TNG).
bool IsSchlongified(RE::Actor* actor) {
    if (!actor) return false;
    auto& propsDB = ActorPropertiesDatabase::GetSingleton();
    if (propsDB.IsLoaded()) {
        return propsDB.HasSchlongifiedFaction(actor);
    }
    static RE::TESFaction* s_faction = FormUtils::LookupForm<RE::TESFaction>(0xE9C, "OStim.esp");
    if (!s_faction) return false;
    return actor->IsInFaction(s_faction);
}

ActorSex ParseIntendedSex(const std::string& s) {
    if (s == "male")   return ActorSex::Male;
    if (s == "female") return ActorSex::Female;
    return ActorSex::Unknown;
}

std::vector<ActorProfile> BuildActorProfiles(const SceneData& scene, uint32_t threadID) {
    std::vector<ActorProfile> profiles;
    profiles.reserve(scene.actors.size());

    for (int i = 0; i < static_cast<int>(scene.actors.size()); ++i) {
        const auto& a = scene.actors[i];
        ActorProfile p;
        p.index = i;
        p.ref   = ActorRef(i);

        RE::Actor* reActor = (threadID != UINT32_MAX)
            ? OStimIntegration::GetSingleton().GetActorFromThread(threadID, static_cast<uint32_t>(i))
            : nullptr;

        if (reActor && reActor->GetActorBase()) {
            auto s = reActor->GetActorBase()->GetSex();
            if (s == RE::SEXES::kMale) {
                p.sex = ActorSex::Male;
                p.hasStrapon = !IsSchlongified(reActor);
            } else if (s == RE::SEXES::kFemale) {
                p.sex = ActorSex::Female;
                p.hasStrapon = !IsSchlongified(reActor);
            }
        } else {
            p.sex = ParseIntendedSex(a.intendedSex);
        }

        for (const auto& tag : a.tags) {
            if (tag == "climaxing") {
                p.isClimaxing = true;
                break;
            }
        }
        profiles.push_back(std::move(p));
    }
    return profiles;
}

// Target possessive inside an attached modifier of the same (subject, target) pair:
// uses "his"/"her" ONLY in unambiguous 2P mixed-sex scenes; always uses explicit
// "{{T}}'s" in 3P+, same-sex scenes, or when sex is unknown.
std::string TargetModifierPoss(
    const std::vector<ActorProfile>& profiles,
    int subjIdx,
    int targetIdx) {
    if (targetIdx < 0 || targetIdx >= static_cast<int>(profiles.size())) return "their";
    const auto& target = profiles[targetIdx];
    if (profiles.size() == 2 &&
        subjIdx >= 0 && subjIdx < static_cast<int>(profiles.size()) &&
        subjIdx != targetIdx &&
        profiles[subjIdx].sex != target.sex &&
        target.sex != ActorSex::Unknown) {
        return target.poss();
    }
    return target.of();
}

std::string ResolveOrganWord(const std::string& organ, const ActorProfile& owner) {
    if (organ == "penis") {
        return owner.hasStrapon ? "strapon" : "cock";
    }
    if (organ == "testicles") {
        return owner.hasStrapon ? "strapon" : "balls";
    }
    if (!organ.empty()) {
        auto it = kBodyPartLabels.find(organ);
        if (it != kBodyPartLabels.end()) return it->second;
    }
    return organ;
}

std::string ResolveShaftWord(const std::string& organ, const ActorProfile& owner) {
    if (organ == "penis" && owner.hasStrapon) {
        return "strapon";
    }
    return "shaft";
}

// ─── String utilities ───────────────────────────────────────────────────────

std::string ToLowerCopyLocal(std::string_view sv) {
    std::string out(sv);
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

std::string HumanizeUnknownAction(const std::string& raw) {
    std::string out;
    out.reserve(raw.size() + 4);
    for (char c : raw) {
        if (c == '_' || c == '-') {
            if (!out.empty() && out.back() != ' ') out.push_back(' ');
        } else {
            out.push_back(c);
        }
    }
    return out;
}

std::string ReplaceAllTokens(std::string text, const std::vector<std::pair<std::string_view, std::string>>& reps) {
    for (const auto& [needle, val] : reps) {
        if (needle.empty()) continue;
        size_t pos = 0;
        while ((pos = text.find(needle, pos)) != std::string::npos) {
            text.replace(pos, needle.size(), val);
            pos += val.size();
        }
    }
    return text;
}

std::string JoinCommaAnd(const std::vector<std::string>& items) {
    if (items.empty()) return {};
    if (items.size() == 1) return items[0];
    if (items.size() == 2) return items[0] + " and " + items[1];
    std::string out;
    for (size_t i = 0; i < items.size(); ++i) {
        if (i > 0) out += (i + 1 == items.size()) ? ", and " : ", ";
        out += items[i];
    }
    return out;
}

// Collapses repeated leading "<verb> <poss> " prefixes when combining holding/groping modifiers
// on the same target (e.g. ["gripping Actor 2's arm", "gripping Actor 2's head"]
// -> "gripping Actor 2's arm and head").
std::string JoinModifiersNatural(const std::vector<std::string>& mods) {
    if (mods.empty()) return {};
    if (mods.size() == 1) return mods[0];

    // Find prefix ending after the second space (e.g. "gripping her ", "gripping {{scenedata.actors.2}}'s ")
    auto extractPrefix = [](const std::string& s) -> std::pair<std::string, std::string> {
        size_t sp1 = s.find(' ');
        if (sp1 == std::string::npos) return {"", s};
        size_t sp2 = s.find(' ', sp1 + 1);
        if (sp2 == std::string::npos) return {"", s};
        return {s.substr(0, sp2 + 1), s.substr(sp2 + 1)};
    };

    std::vector<std::string> collapsed;
    collapsed.reserve(mods.size());

    size_t i = 0;
    while (i < mods.size()) {
        auto [pref, tail] = extractPrefix(mods[i]);
        if (!pref.empty() && !tail.empty()) {
            std::vector<std::string> groupTails = {tail};
            size_t j = i + 1;
            while (j < mods.size()) {
                auto [pref2, tail2] = extractPrefix(mods[j]);
                if (pref2 == pref && !tail2.empty()) {
                    groupTails.push_back(tail2);
                    ++j;
                } else {
                    break;
                }
            }
            if (groupTails.size() > 1) {
                collapsed.push_back(pref + JoinCommaAnd(groupTails));
                i = j;
                continue;
            }
        }
        collapsed.push_back(mods[i]);
        ++i;
    }

    return JoinCommaAnd(collapsed);
}

// ─── Action lookup with fallback aliases ────────────────────────────────────

std::string ResolveCanonicalAction(const std::string& rawType, const ActionDatabase& db) {
    std::string resolved = db.ResolveActionType(rawType);
    if (auto it = kActionTypoAliases.find(resolved); it != kActionTypoAliases.end()) {
        resolved = db.ResolveActionType(it->second);
    }

    // Fallback alias map when ActionDatabase JSONs aren't loaded (e.g. unit tests)
    static const std::unordered_map<std::string, std::string> kFallbackAliases = {
        {"sex",              "vaginalsex"},
        {"anal",             "analsex"},
        {"bj",               "blowjob"},
        {"deepthroat",       "deepthroating"},
        {"cunnilingus",      "vulvaleating"},
        {"lickingvagina",    "vulvallicking"},
        {"lickingpussy",     "vulvallicking"},
        {"lickingpenis",     "penilelicking"},
        {"lickingtesticles", "testicularlicking"},
        {"anilingus",        "rimjob"},
        {"lickinganus",      "anallicking"},
        {"rubbingclitoris",  "vulvalrubbing"},
        {"fingering",        "vaginalfingering"},
        {"fisting",          "vaginalfisting"},
        {"toying",           "vaginaltoying"},
        {"hug",              "hugging"},
        {"cuddle",           "cuddling"},
        {"kiss",             "kissing"},
        {"frenchkiss",       "frenchkissing"},
        {"massage",          "massaging"},
        {"vampirebite",      "vampirebiting"},
        {"breastslide",      "breastsliding"},
        {"spank",            "spanking"},
        {"choke",            "choking"},
        {"mount",            "mounting"},
        {"spoon",            "spooning"},
    };
    if (kActionPhrases.find(resolved) == kActionPhrases.end()) {
        if (auto it = kFallbackAliases.find(resolved); it != kFallbackAliases.end()) {
            resolved = it->second;
        }
    }
    return resolved;
}

const ActionPhrase* LookupActionPhrase(const std::string& canonicalType, const ActionDatabase& db) {
    if (auto it = kActionPhrases.find(canonicalType); it != kActionPhrases.end()) {
        return &it->second;
    }
    return db.FindActionPhrase(canonicalType);
}

// ─── Furniture phrase ("on a bed", "against a wall", ...) ───────────────────

std::string ResolveFurniturePhrase(const SceneData& scene, uint32_t threadID) {
    std::string typeId;
    if (threadID != UINT32_MAX) {
        if (RE::Actor* actor = OStimIntegration::GetSingleton().GetActorFromThread(threadID, 0)) {
            typeId = FurnitureDatabase::GetSingleton().GetFurnitureTypeFromActor(actor);
        }
    }
    if (typeId.empty()) {
        typeId = scene.furnitureType;
    }
    if (typeId.empty()) return {};

    std::string lower = ToLowerCopyLocal(typeId);
    if (lower == "none" || lower == "floor") return {};

    if (auto it = kFurniturePhrases.find(lower); it != kFurniturePhrases.end()) {
        return std::string(it->second.prep) + " " + it->second.display;
    }

    static constexpr std::string_view kVowels = "aeiou";
    std::string article = (!lower.empty() && kVowels.find(lower[0]) != std::string_view::npos) ? "an" : "a";
    return "on " + article + " " + HumanizeUnknownAction(lower);
}

// ─── Natural actor posture composition ──────────────────────────────────────

struct ActorPostureInfo {
    std::string verbSingular;
    std::string verbPlural;
    std::string modifiers;
    bool hasStance = false;
    bool prefersFurniture = false;      // lying / sitting / kneeling / allfours naturally anchor to furniture
    bool isLyingBack = false;           // lyingback / lyingbottom / onbottom (supine underneath)
    bool isLyingBackOrSitting = false;  // lyingback / lyingbottom / sitting / onbottom (cowgirl bottom)
    bool isLyingBackOrSide = false;     // lyingback / lyingside / lyingbottom / onbottom
    bool isFacingAway = false;
    bool isRearEntryPosture = false;    // allfours, bendover, lyingfront
};

ActorPostureInfo BuildActorPosture(const ActorData& actor, const ActorProfile& profile) {
    std::unordered_set<std::string> tags;
    for (const auto& rawTag : actor.tags) {
        std::string t = ToLowerCopyLocal(rawTag);
        if (t == "acingaway") t = "facingaway";
        if (t == "laying")    t = "lyingback";
        tags.insert(std::move(t));
    }

    ActorPostureInfo info;
    info.isFacingAway = tags.count("facingaway") > 0;
    info.isRearEntryPosture = tags.count("allfours") > 0 || tags.count("bendover") > 0 || tags.count("lyingfront") > 0;
    info.isLyingBack = tags.count("lyingback") > 0 || tags.count("lyingbottom") > 0 || tags.count("onbottom") > 0;
    info.isLyingBackOrSitting = info.isLyingBack || tags.count("sitting") > 0;
    info.isLyingBackOrSide = info.isLyingBack || tags.count("lyingside") > 0;

    std::string primaryUsed;
    const std::string poss = profile.poss();

    if (tags.count("allfours")) {
        info.verbSingular = "is on all fours";
        info.verbPlural   = "are on all fours";
        primaryUsed = "allfours";
        info.prefersFurniture = true;
    } else if (tags.count("bendover") && tags.count("standing")) {
        info.verbSingular = "stands bent over";
        info.verbPlural   = "stand bent over";
        primaryUsed = "bendover_standing";
    } else if (tags.count("bendover") && tags.count("kneeling")) {
        info.verbSingular = "kneels bent over";
        info.verbPlural   = "kneel bent over";
        primaryUsed = "bendover_kneeling";
        info.prefersFurniture = true;
    } else if (tags.count("bendover")) {
        info.verbSingular = "bends over";
        info.verbPlural   = "bend over";
        primaryUsed = "bendover";
    } else if (tags.count("handstanding")) {
        info.verbSingular = "does a handstand";
        info.verbPlural   = "do handstands";
        primaryUsed = "handstanding";
    } else if (tags.count("lyingback")) {
        info.verbSingular = "lies on " + poss + " back";
        info.verbPlural   = "lie on their backs";
        primaryUsed = "lyingback";
        info.prefersFurniture = true;
    } else if (tags.count("lyingfront")) {
        info.verbSingular = "lies face-down";
        info.verbPlural   = "lie face-down";
        primaryUsed = "lyingfront";
        info.prefersFurniture = true;
    } else if (tags.count("lyingside")) {
        info.verbSingular = "lies on " + poss + " side";
        info.verbPlural   = "lie on their sides";
        primaryUsed = "lyingside";
        info.prefersFurniture = true;
    } else if (tags.count("lyingbottom")) {
        info.verbSingular = "lies on the bottom";
        info.verbPlural   = "lie on the bottom";
        primaryUsed = "lyingbottom";
        info.prefersFurniture = true;
    } else if (tags.count("squatting")) {
        info.verbSingular = "squats";
        info.verbPlural   = "squat";
        primaryUsed = "squatting";
    } else if (tags.count("kneeling")) {
        info.verbSingular = "kneels";
        info.verbPlural   = "kneel";
        primaryUsed = "kneeling";
        info.prefersFurniture = true;
    } else if (tags.count("sitting")) {
        info.verbSingular = "sits";
        info.verbPlural   = "sit";
        primaryUsed = "sitting";
        info.prefersFurniture = true;
    } else if (tags.count("standing")) {
        info.verbSingular = "stands";
        info.verbPlural   = "stand";
        primaryUsed = "standing";
    } else if (tags.count("suspended")) {
        info.verbSingular = "hangs suspended";
        info.verbPlural   = "hang suspended";
        primaryUsed = "suspended";
    } else if (tags.count("upsidedown")) {
        info.verbSingular = "is upside-down";
        info.verbPlural   = "are upside-down";
        primaryUsed = "upsidedown";
    } else if (tags.count("levitated")) {
        info.verbSingular = "floats levitated";
        info.verbPlural   = "float levitated";
        primaryUsed = "levitated";
    } else if (tags.count("ontop")) {
        info.verbSingular = "is on top";
        info.verbPlural   = "are on top";
        primaryUsed = "ontop";
    } else if (tags.count("onbottom")) {
        info.verbSingular = "is underneath";
        info.verbPlural   = "are underneath";
        primaryUsed = "onbottom";
        info.prefersFurniture = true;
    }

    info.hasStance = !primaryUsed.empty();

    std::vector<std::string> mods;
    if (tags.count("facingaway")) {
        mods.push_back("facing away");
    }
    if (tags.count("ontop") && primaryUsed != "ontop") {
        mods.push_back("on top");
    } else if (tags.count("onbottom") && primaryUsed != "onbottom" && primaryUsed != "lyingbottom") {
        mods.push_back("underneath");
    }

    // Leg modifiers combined into one clean "with <poss> legs ..." phrase
    std::vector<std::string> legParts;
    if (tags.count("legsover")) {
        legParts.push_back("raised overhead");
    } else if (tags.count("legsup")) {
        legParts.push_back("raised");
    }
    if (tags.count("spreadlegs")) {
        legParts.push_back("spread");
    }
    if (tags.count("legswrapped")) {
        legParts.push_back("wrapped");
    }
    if (!legParts.empty()) {
        mods.push_back("with " + poss + " legs " + JoinCommaAnd(legParts));
    }

    if (tags.count("suspended") && primaryUsed != "suspended") {
        mods.push_back("suspended off the ground");
    }
    if (tags.count("upsidedown") && primaryUsed != "upsidedown") {
        mods.push_back("upside-down");
    }
    if (tags.count("restrained")) {
        mods.push_back("restrained");
    }
    if (tags.count("sleeping")) {
        mods.push_back("asleep");
    } else if (tags.count("drowsy")) {
        mods.push_back("drowsy");
    }

    for (size_t i = 0; i < mods.size(); ++i) {
        if (i > 0) info.modifiers += " ";
        info.modifiers += mods[i];
    }

    return info;
}

void ApplyMountingToPosture(ActorPostureInfo& p, const std::string& targetRef) {
    // Strip redundant/conflicting relative-position modifiers when replacing with "straddling <T>"
    if (!p.modifiers.empty()) {
        for (const std::string_view tok : {std::string_view("on top"), std::string_view("underneath")}) {
            size_t pos = p.modifiers.find(tok);
            if (pos != std::string::npos) {
                p.modifiers.erase(pos, tok.size());
                while (!p.modifiers.empty() && p.modifiers.front() == ' ') p.modifiers.erase(p.modifiers.begin());
                while (!p.modifiers.empty() && p.modifiers.back() == ' ') p.modifiers.pop_back();
                size_t dbl = p.modifiers.find("  ");
                while (dbl != std::string::npos) {
                    p.modifiers.erase(dbl, 1);
                    dbl = p.modifiers.find("  ");
                }
            }
        }
    }

    if (!p.hasStance || p.verbSingular == "sits" || p.verbSingular == "is on top") {
        p.verbSingular = "straddles " + targetRef;
        p.verbPlural   = "straddle " + targetRef;
        p.hasStance    = true;
        return;
    }

    std::string phrase = (p.verbSingular == "kneels" || p.verbSingular == "squats")
        ? ("straddling " + targetRef)
        : (", straddling " + targetRef);

    if (p.modifiers.empty()) {
        p.modifiers = std::move(phrase);
    } else if (phrase[0] == ',') {
        p.modifiers += phrase;
    } else {
        p.modifiers = phrase + " " + p.modifiers;
    }
}

std::string BuildPostureSentence(
    const std::vector<ActorProfile>& profiles,
    const std::vector<ActorPostureInfo>& postures,
    const std::string& furnPhrase) {
    const size_t n = profiles.size();
    if (n == 0) return {};

    bool anyStance = false;
    for (const auto& p : postures) {
        if (p.hasStance) { anyStance = true; break; }
    }

    if (!anyStance) {
        if (!furnPhrase.empty()) {
            std::vector<std::string> refs;
            refs.reserve(n);
            for (const auto& p : profiles) refs.push_back(p.ref);
            return JoinCommaAnd(refs) + (n == 1 ? " is " : " are ") + furnPhrase + ".";
        }
        return {};
    }

    // Pick which actor clause receives the furniture phrase (prefer lying/sitting/kneeling actor)
    size_t furnOwner = 0;
    if (!furnPhrase.empty()) {
        bool found = false;
        for (size_t i = 0; i < n; ++i) {
            if (postures[i].hasStance && postures[i].prefersFurniture) {
                furnOwner = i;
                found = true;
                break;
            }
        }
        if (!found) {
            for (size_t i = 0; i < n; ++i) {
                if (postures[i].hasStance) { furnOwner = i; break; }
            }
        }
    }

    // Group actors that share the exact same bare posture (same verbPlural & empty modifiers)
    // so 4P/5P scenes read "Actor 0, Actor 1, and Actor 2 stand while Actor 3 kneels."
    // instead of repeating "Actor 0 stands, Actor 1 stands, Actor 2 stands..."
    struct PostureGroup {
        std::vector<size_t> members;
        bool hasFurn = false;
    };
    std::vector<PostureGroup> groups;
    for (size_t i = 0; i < n; ++i) {
        if (!postures[i].hasStance) continue;
        bool merged = false;
        if (postures[i].modifiers.empty()) {
            for (auto& g : groups) {
                size_t rep = g.members[0];
                if (postures[rep].modifiers.empty() &&
                    postures[rep].verbPlural == postures[i].verbPlural) {
                    g.members.push_back(i);
                    if (!furnPhrase.empty() && i == furnOwner) g.hasFurn = true;
                    merged = true;
                    break;
                }
            }
        }
        if (!merged) {
            PostureGroup g;
            g.members.push_back(i);
            g.hasFurn = (!furnPhrase.empty() && i == furnOwner);
            groups.push_back(std::move(g));
        }
    }

    std::vector<std::string> clauses;
    clauses.reserve(groups.size());
    for (const auto& g : groups) {
        const size_t rep = g.members[0];
        std::string c;
        if (g.members.size() == 1) {
            c = profiles[rep].ref + " " + postures[rep].verbSingular;
        } else {
            std::vector<std::string> refs;
            refs.reserve(g.members.size());
            for (size_t idx : g.members) refs.push_back(profiles[idx].ref);
            c = JoinCommaAnd(refs) + " " + postures[rep].verbPlural;
        }
        if (g.hasFurn && !furnPhrase.empty()) {
            c += " " + furnPhrase;
        }
        if (!postures[rep].modifiers.empty()) {
            if (postures[rep].modifiers.front() != ',') c += ' ';
            c += postures[rep].modifiers;
        }
        clauses.push_back(std::move(c));
    }

    if (clauses.empty()) return {};
    if (clauses.size() == 1) return clauses[0] + ".";
    if (clauses.size() == 2) return clauses[0] + " while " + clauses[1] + ".";

    std::string out;
    for (size_t i = 0; i < clauses.size(); ++i) {
        if (i > 0) out += (i + 1 == clauses.size()) ? ", and " : ", ";
        out += clauses[i];
    }
    return out + ".";
}

// ─── Hand-action inference helpers ──────────────────────────────────────────

bool ActionUsesActorHand(const std::string& canonicalType, ActionDatabase& db) {
    if (const ActionData* data = db.GetAction(canonicalType)) {
        if (data->actorRequirements.count("hand") > 0) return true;
    }
    static const std::unordered_set<std::string> kHandActions = {
        "holdingarm", "holdingbody", "holdingchin", "holdingfoot", "holdinghand",
        "holdinghead", "holdinghip", "holdingleg", "holdingneck", "holdingthigh",
        "handjob", "vaginalfingering", "vaginalfisting", "analfingering", "analfisting",
        "vulvalrubbing", "malemasturbation", "femalemasturbation", "fingerinmouthmasturbation",
        "vaginaltoying", "analtoying", "oraltoying",
        "gropingbreast", "gropingchest", "gropingbutt", "gropingtesticles",
        "3pp_gropingbreast", "3pp_gropingbutt",
        "oralfingering", "choking", "spanking", "breastslapping",
        "pullinghair", "pullingtail", "massaging", "pattinghead",
        "strokinghead", "strokingtail", "ticklingfoot", "reading", "hugging"
    };
    return kHandActions.count(canonicalType) > 0;
}

bool ActionSupportsHandQualifier(const std::string& canonicalType) {
    // Exclude torso-wrap/broad-body actions where "with one hand" sounds awkward.
    static const std::unordered_set<std::string> kSkipQualifier = {
        "holdingbody", "hugging", "cuddling", "massaging", "massagingtail", "reading"
    };
    return kSkipQualifier.count(canonicalType) == 0;
}

std::string StripTrailingWithHand(std::string s) {
    static constexpr std::string_view kSuffixes[] = {
        " with his hand",
        " with her hand",
        " with their hand",
    };
    for (std::string_view suf : kSuffixes) {
        if (s.size() > suf.size() &&
            s.compare(s.size() - suf.size(), suf.size(), suf) == 0) {
            s.erase(s.size() - suf.size());
            break;
        }
    }
    return s;
}

bool CanAppendHandQualifier(const std::string& phrase) {
    return phrase.find("hand") == std::string::npos &&
           phrase.find("fingers") == std::string::npos &&
           phrase.find("fist") == std::string::npos &&
           phrase.find(" with ") == std::string::npos &&
           phrase.find("wrapping ") == std::string::npos;
}

struct ModifierPiece {
    std::string text;
    bool usesHand = false;
    bool canQualifyHand = false;
};

// Joins participial modifiers or finite predicates. When an actor has exactly 2 hand
// actions combined together, phrases them naturally as "<A> with one hand and <B> with the other".
std::string JoinHandAwarePieces(const std::vector<ModifierPiece>& pieces, int actorHandCount) {
    if (pieces.empty()) return {};

    if (pieces.size() == 2 && actorHandCount == 2 &&
        pieces[0].usesHand && pieces[1].usesHand &&
        pieces[0].canQualifyHand && pieces[1].canQualifyHand) {
        std::string p0 = StripTrailingWithHand(pieces[0].text);
        std::string p1 = StripTrailingWithHand(pieces[1].text);
        if (CanAppendHandQualifier(p0) && CanAppendHandQualifier(p1)) {
            // If both phrases start with the exact same verb (e.g. "grips ..."), omit the
            // repeated verb on the second phrase: "grips X's arm with one hand and X's head with the other".
            size_t sp0 = p0.find(' ');
            size_t sp1 = p1.find(' ');
            if (sp0 != std::string::npos && sp0 == sp1 && p0.compare(0, sp0, p1, 0, sp1) == 0) {
                p1 = p1.substr(sp1 + 1);
            }
            return p0 + " with one hand and " + p1 + " with the other";
        }
    }

    std::vector<std::string> texts;
    texts.reserve(pieces.size());
    for (const auto& p : pieces) texts.push_back(p.text);
    return JoinModifiersNatural(texts);
}

// ─── Role-aware action representation & rendering ───────────────────────────

struct ResolvedAction {
    std::string type;
    int actor = -1;
    int target = -1;      // equals actor when self-directed
    int performer = -1;   // equals actor if omitted/invalid
    bool isSelf = false;
    bool isMutual = false;
    bool usesHand = false;
    bool canQualifyHand = false;
    const ActionPhrase* phrase = nullptr;
    ActionRoleTier tier = ActionRoleTier::Supporting;

    // Derived grammatical roles when anchored
    bool isTargetDriven = false;
    bool isThirdPartyDriven = false;
    int gramSubj = -1;
    int gramObj = -1;

    bool consumed = false;
    std::vector<ModifierPiece> subjModifiers;
    std::vector<ModifierPiece> thirdPartyClauses;
    std::string positionSuffix;
    bool rearEntryCue = false;
};

bool IsIntercourseAction(const std::string& type) {
    return type == "vaginalsex" || type == "analsex" || type == "tribbing" ||
           type == "vaginaltailsex" || type == "analtailsex";
}

bool IsOralAction(const std::string& type) {
    return type == "blowjob" || type == "deepthroating" || type == "penilelicking" ||
           type == "testicularlicking" || type == "vulvallicking" || type == "vulvaleating" ||
           type == "anallicking" || type == "rimjob" ||
           type == "3pp_kissfellatio1" || type == "3pp_kissfellatio2" ||
           type == "3pp_lickingpenis" || type == "3pp_cunnilingus";
}

bool IsCumshotAction(const std::string& type) {
    return type == "facial" || type == "cumonbutt" || type == "cumonchest" || type == "cumonvulva";
}

bool IsFromBehindForeplayOrOral(const std::string& type) {
    return type == "vaginalfingering" || type == "vaginalfisting" || type == "vaginaltoying" ||
           type == "analfingering" || type == "analfisting" || type == "analtoying" ||
           type == "vulvalrubbing" || type == "vulvallicking" || type == "vulvaleating" ||
           type == "anallicking" || type == "rimjob" || type == "3pp_cunnilingus" ||
           type == "gropingbreast" || type == "gropingbutt" ||
           type == "3pp_gropingbreast" || type == "3pp_gropingbutt" ||
           type == "hugging";
}

ActionRoleTier DetermineActionTier(const std::string& type, const ActionPhrase* phrase, const ActionDatabase& db) {
    if (phrase) return phrase->tier;
    if (db.ActionHasTag(type, "sexual"))   return ActionRoleTier::Primary;
    if (db.ActionHasTag(type, "sensual") || db.ActionHasTag(type, "romantic")) return ActionRoleTier::Secondary;
    return ActionRoleTier::Supporting;
}

std::string RenderTemplate(
    const std::string& tmpl,
    const std::vector<ActorProfile>& profiles,
    int actorIdx,
    int targetIdx,
    const ActionPhrase* phrase,
    bool pluralizePairedLimb = true) {
    const auto& aProf = profiles[actorIdx];
    const auto& tProf = profiles[targetIdx];

    std::string aOrgan = phrase ? ResolveOrganWord(phrase->actorOrgan, aProf) : "";
    std::string aShaft = phrase ? ResolveShaftWord(phrase->actorOrgan, aProf) : "shaft";
    std::string tOrgan = phrase ? ResolveOrganWord(phrase->targetOrgan, tProf) : "";
    std::string tShaft = phrase ? ResolveShaftWord(phrase->targetOrgan, tProf) : "shaft";

    // In targetDrives templates, target is grammatical subject and actor is grammatical object,
    // so compute T_mod_of with subject=actorIdx, object=targetIdx (for actorDrives / modifierPhrase).
    std::string tModOf = TargetModifierPoss(profiles, actorIdx, targetIdx);

    std::vector<std::pair<std::string_view, std::string>> reps = {
        {"{A_poss}",  aProf.poss()},
        {"{A_refl}",  aProf.refl()},
        {"{A_of}",    aProf.of()},
        {"{A_organ}", aOrgan},
        {"{A_shaft}", aShaft},
        {"{A}",       aProf.ref},
        {"{T_mod_of}",tModOf},
        {"{T_poss}",  tProf.poss()},
        {"{T_of}",    tProf.of()},
        {"{T_organ}", tOrgan},
        {"{T_shaft}", tShaft},
        {"{T}",       tProf.ref},
        {"{s}",       pluralizePairedLimb ? "s" : ""},
    };
    return ReplaceAllTokens(tmpl, reps);
}

std::string RenderActionCore(
    const ResolvedAction& act,
    const std::vector<ActorProfile>& profiles,
    const std::vector<int>& actorHandCounts) {
    const auto& aProf = profiles[act.actor];
    const auto& tProf = profiles[act.target];
    const bool pluralLimb = (act.actor >= 0 && act.actor < static_cast<int>(actorHandCounts.size()))
        ? (actorHandCounts[act.actor] <= 1)
        : true;

    if (!act.phrase) {
        std::string label = HumanizeUnknownAction(act.type);
        if (act.isSelf) {
            return aProf.ref + " performs " + label;
        }
        return aProf.ref + " performs " + label + " on " + tProf.ref;
    }

    const ActionPhrase& ph = *act.phrase;

    if (act.isMutual && !ph.mutualPhrase.empty()) {
        return aProf.ref + " and " + tProf.ref + " " + ph.mutualPhrase;
    }

    if (act.isSelf) {
        if (!ph.selfPhrase.empty()) {
            return RenderTemplate(ph.selfPhrase, profiles, act.actor, act.actor, act.phrase, pluralLimb);
        }
        return RenderTemplate(ph.actorDrives, profiles, act.actor, act.actor, act.phrase, pluralLimb);
    }

    if (act.isTargetDriven && !ph.targetDrives.empty()) {
        return RenderTemplate(ph.targetDrives, profiles, act.actor, act.target, act.phrase, pluralLimb);
    }

    if (act.isThirdPartyDriven && !ph.thirdPartyDrives.empty()) {
        return RenderTemplate(ph.thirdPartyDrives, profiles, act.actor, act.target, act.phrase, pluralLimb);
    }

    return RenderTemplate(ph.actorDrives, profiles, act.actor, act.target, act.phrase, pluralLimb);
}

// Renders a finite predicate (without leading subject ref) for combining a 3rd-party
// performer's holds/grips: e.g. "grips {{T}}'s arm" + "grips {{T}}'s head"
std::string RenderModifierFinitePredicate(
    const ResolvedAction& mod,
    const std::vector<ActorProfile>& profiles,
    const std::vector<int>& actorHandCounts) {
    if (!mod.phrase || mod.phrase->actorDrives.empty()) return {};
    const bool pluralLimb = (mod.actor >= 0 && mod.actor < static_cast<int>(actorHandCounts.size()))
        ? (actorHandCounts[mod.actor] <= 1)
        : true;
    std::string full = RenderTemplate(mod.phrase->actorDrives, profiles, mod.actor, mod.target, mod.phrase, pluralLimb);
    const std::string prefix = profiles[mod.actor].ref + " ";
    if (full.rfind(prefix, 0) == 0) {
        return full.substr(prefix.size());
    }
    return full;
}

// ─── Position normalization & geometry selection ────────────────────────────

std::vector<std::string> CollectCanonicalPositions(const SceneData& scene) {
    std::vector<std::string> raw = scene.positions;
    if (raw.empty()) {
        if (const SceneMeta* meta = OStimNetMetaData::GetSingleton().GetSceneMeta(scene.id)) {
            raw = meta->positions;
        }
    }

    std::vector<std::string> out;
    std::unordered_set<std::string> seen;
    for (const auto& r : raw) {
        std::string key = ToLowerCopyLocal(r);
        if (auto it = kPositionAliases.find(key); it != kPositionAliases.end()) {
            key = it->second;
        }
        if (key == "idle" || key == "standing") continue;
        if (seen.insert(key).second) {
            out.push_back(std::move(key));
        }
    }
    // Order positions so more specific variants (e.g. seashell, butterfly, matingpress,
    // anvil, piledriver, amazon, reversecowgirl, prone) take precedence over broad family
    // tags (missionary, cowgirl, doggystyle) when a scene carries both.
    auto posSpecificity = [](const std::string& p) -> int {
        if (p == "missionary" || p == "cowgirl" || p == "doggystyle") return 0;
        return 1;
    };
    std::stable_sort(out.begin(), out.end(), [&](const std::string& a, const std::string& b) {
        return posSpecificity(a) > posSpecificity(b);
    });
    return out;
}

bool PositionImpliesFromBehind(const std::string& pos) {
    return pos == "doggystyle" || pos == "prone" || pos == "bodyguard" ||
           pos == "spooning" || pos == "reversecowgirl" || pos == "reverselotus" ||
           pos == "nelson" || pos == "wheelbarrow";
}

bool PositionMatchesAction(const std::string& pos, const ResolvedAction& act) {
    if (pos == "facesitting") {
        return act.type == "vulvallicking" || act.type == "vulvaleating" ||
               act.type == "anallicking" || act.type == "rimjob" ||
               act.type == "buttsmothering" || act.type == "3pp_cunnilingus";
    }
    if (pos == "sixtynine") {
        return IsOralAction(act.type);
    }
    if (pos == "spitroast") {
        return IsIntercourseAction(act.type) || act.type == "blowjob" || act.type == "deepthroating";
    }
    return IsIntercourseAction(act.type);
}

// Renders natural, actor-bound position geometry with proper leading punctuation
// (" in ..." or ", with ...") so modifiers never dangle off the wrong grammatical subject.
std::string FormatGeometryForClause(
    const std::string& pos,
    const ResolvedAction& act,
    const std::vector<ActorProfile>& profiles) {
    auto it = kPositionGeometry.find(pos);
    if (it == kPositionGeometry.end() || it->second.geometry[0] == '\0') return {};

    const int n = static_cast<int>(profiles.size());
    const bool validPair = !act.isSelf && !act.isMutual &&
                           act.actor >= 0 && act.actor < n &&
                           act.target >= 0 && act.target < n &&
                           act.actor != act.target;

    if (!validPair) {
        std::string g = it->second.geometry;
        return (g.rfind("in ", 0) == 0) ? (" " + g) : (", " + g);
    }

    const auto& aProf = profiles[act.actor];
    const auto& tProf = profiles[act.target];
    const bool targetIsSubj = (act.gramSubj == act.target);
    const std::string tModPoss = TargetModifierPoss(profiles, act.actor, act.target);

    if (pos == "missionary") {
        return " in missionary position, face-to-face between " + tModPoss + " spread legs";
    }
    if (pos == "cowgirl") {
        return targetIsSubj
            ? " in cowgirl position"
            : " in cowgirl position, with " + tProf.ref + " straddling and riding on top face-to-face";
    }
    if (pos == "reversecowgirl") {
        return targetIsSubj
            ? " in reverse cowgirl position"
            : " in reverse cowgirl position, with " + tProf.ref + " straddling and riding on top facing away";
    }
    if (pos == "amazon") {
        return targetIsSubj
            ? ", squatting on top over " + aProf.of() + " raised legs"
            : ", with " + tProf.ref + " squatting on top over " + aProf.poss() + " raised legs";
    }
    if (pos == "doggystyle") {
        return " in doggystyle from behind";
    }
    if (pos == "prone") {
        return " in prone bone position from behind while " + tProf.ref + " lies face-down";
    }
    if (pos == "bodyguard") {
        return " standing upright from behind";
    }
    if (pos == "spooning") {
        return " in a spooning position from behind";
    }
    if (pos == "facesitting") {
        return " in a facesitting position";
    }
    if (pos == "sixtynine") {
        return " in a sixty-nine position";
    }
    if (pos == "spitroast") {
        return " in a spitroast between partners";
    }
    if (pos == "butterfly") {
        return ", with " + tModPoss + " hips tilted up and legs lifted";
    }
    if (pos == "matingpress") {
        return ", pressing down from above with " + tModPoss + " knees folded back toward " + tProf.poss() + " chest";
    }
    if (pos == "anvil") {
        return ", with " + tModPoss + " legs raised high overhead";
    }
    if (pos == "piledriver") {
        return ", from above while " + tProf.ref + " is inverted on " + tProf.poss() + " shoulders with hips raised";
    }
    if (pos == "seashell") {
        return ", holding " + tModPoss + " lower body lifted with legs folded back";
    }
    if (pos == "bridge") {
        return ", while " + tProf.ref + " arches " + tProf.poss() + " back off the ground";
    }
    if (pos == "nelson") {
        return std::string(" from behind, hooking ") + aProf.poss() + " arms under " + tModPoss + " armpits with legs lifted and spread";
    }
    if (pos == "carry") {
        return targetIsSubj
            ? ", lifted and held off the ground face-to-face"
            : ", holding " + tProf.ref + " lifted off the ground face-to-face";
    }
    if (pos == "wheelbarrow") {
        return " from behind, holding " + tModPoss + " legs lifted while " + tProf.ref + " braces on the ground";
    }
    if (pos == "lap") {
        return targetIsSubj
            ? ", seated on " + aProf.of() + " lap"
            : ", with " + tProf.ref + " seated on " + aProf.poss() + " lap";
    }
    if (pos == "lotus") {
        return targetIsSubj
            ? std::string(", seated face-to-face with ") + tProf.poss() + " legs wrapped around " + aProf.of() + " waist"
            : ", seated face-to-face with " + tModPoss + " legs wrapped around " + aProf.poss() + " waist";
    }
    if (pos == "reverselotus") {
        return targetIsSubj
            ? ", seated on " + aProf.of() + " lap facing away"
            : ", with " + tProf.ref + " seated on " + aProf.poss() + " lap facing away";
    }
    if (pos == "pretzel") {
        return ", lying side-angled with " + tModPoss + " leg hooked over " + aProf.poss() + " hip";
    }
    if (pos == "scissors") {
        return ", angled side-by-side with legs intertwined";
    }

    std::string g = it->second.geometry;
    return (g.rfind("in ", 0) == 0) ? (" " + g) : (", " + g);
}

// ─── Unified natural scene description composer ─────────────────────────────

std::string ComposeSceneDescription(const SceneData& scene, uint32_t threadID) {
    auto& db = ActionDatabase::GetSingleton();
    const int actorCount = static_cast<int>(scene.actors.size());
    if (actorCount == 0) return {};

    const auto profiles = BuildActorProfiles(scene, threadID);

    std::vector<ActorPostureInfo> postures;
    postures.reserve(actorCount);
    for (int i = 0; i < actorCount; ++i) {
        postures.push_back(BuildActorPosture(scene.actors[i], profiles[i]));
    }

    const std::string furnPhrase = ResolveFurniturePhrase(scene, threadID);
    const std::vector<std::string> positions = CollectCanonicalPositions(scene);

    std::unordered_set<std::string> sceneTags;
    for (const auto& t : scene.tags) {
        sceneTags.insert(ToLowerCopyLocal(t));
    }

    // 1. Normalize, resolve, and deduplicate actions
    std::vector<ResolvedAction> actions;
    actions.reserve(scene.actions.size());

    struct DedupKey {
        std::string type;
        int a, t, p;
        bool operator==(const DedupKey&) const = default;
    };
    struct DedupHash {
        size_t operator()(const DedupKey& k) const {
            size_t h = std::hash<std::string>{}(k.type);
            h ^= static_cast<size_t>(k.a + 17) * 2654435761ull;
            h ^= static_cast<size_t>(k.t + 31) * 40503ull;
            h ^= static_cast<size_t>(k.p + 53) * 11400714819323198485ull;
            return h;
        }
    };
    std::unordered_set<DedupKey, DedupHash> seenExact;
    std::unordered_set<std::string> seenTwoSided;

    for (const auto& raw : scene.actions) {
        if (raw.actor < 0 || raw.actor >= actorCount) continue;
        if (raw.type.empty()) continue;

        std::string canonical = ResolveCanonicalAction(raw.type, db);
        if (canonical.empty()) continue;

        const ActionPhrase* phrase = LookupActionPhrase(canonical, db);
        ActionRoleTier tier = DetermineActionTier(canonical, phrase, db);
        if (tier == ActionRoleTier::Silent) continue;

        bool isSelf = (kSelfActionTypes.count(canonical) > 0) ||
                      raw.target < 0 || raw.target >= actorCount ||
                      raw.target == raw.actor || actorCount <= 1;
        int effTarget = isSelf ? raw.actor : raw.target;
        int effPerformer = (raw.performer >= 0 && raw.performer < actorCount) ? raw.performer : raw.actor;

        if (!isSelf && phrase && phrase->isTwoSided) {
            int lo = (std::min)(raw.actor, effTarget);
            int hi = (std::max)(raw.actor, effTarget);
            std::string key = canonical + "|" + std::to_string(lo) + "|" + std::to_string(hi);
            if (!seenTwoSided.insert(key).second) continue;

            ResolvedAction ra;
            ra.type      = std::move(canonical);
            ra.actor     = lo;
            ra.target    = hi;
            ra.performer = lo;
            ra.isSelf    = false;
            ra.isMutual  = true;
            ra.phrase    = phrase;
            ra.tier      = tier;
            actions.push_back(std::move(ra));
            continue;
        }

        if (!seenExact.insert(DedupKey{canonical, raw.actor, effTarget, effPerformer}).second) {
            continue;
        }

        ResolvedAction ra;
        ra.type      = std::move(canonical);
        ra.actor     = raw.actor;
        ra.target    = effTarget;
        ra.performer = effPerformer;
        ra.isSelf    = isSelf;
        ra.isMutual  = false;
        ra.phrase    = phrase;
        ra.tier      = tier;
        actions.push_back(std::move(ra));
    }

    // 2. Collapse reciprocal one-sided pairs (e.g., hugging(0->1) + hugging(1->0))
    for (size_t i = 0; i < actions.size(); ++i) {
        if (actions[i].consumed || actions[i].isSelf || actions[i].isMutual) continue;
        if (!actions[i].phrase || !actions[i].phrase->isCollapsibleMutual) continue;

        for (size_t j = i + 1; j < actions.size(); ++j) {
            if (actions[j].consumed || actions[j].isSelf || actions[j].isMutual) continue;
            if (actions[j].type == actions[i].type &&
                actions[j].actor == actions[i].target &&
                actions[j].target == actions[i].actor) {
                int lo = (std::min)(actions[i].actor, actions[i].target);
                int hi = (std::max)(actions[i].actor, actions[i].target);
                actions[i].actor    = lo;
                actions[i].target   = hi;
                actions[i].isMutual = true;
                actions[j].consumed = true;
                break;
            }
        }
    }

    // 2b. Tag hand-requiring actions and count distinct hand actions per actor so
    //     holding* phrases choose plural (1 hand action) vs singular + "one hand / other" (2+ hand actions).
    std::vector<int> actorHandCounts(actorCount, 0);
    for (auto& a : actions) {
        if (a.consumed) continue;
        a.usesHand = ActionUsesActorHand(a.type, db);
        a.canQualifyHand = a.usesHand && ActionSupportsHandQualifier(a.type);
        if (!a.usesHand) continue;

        if (a.actor >= 0 && a.actor < actorCount) {
            ++actorHandCounts[a.actor];
        }
        // Two-sided/mutual hand actions (holdinghand, mutual hugging/holdingbody) occupy both actors' hands.
        if (a.isMutual && a.target >= 0 && a.target < actorCount && a.target != a.actor) {
            ++actorHandCounts[a.target];
        }
    }

    // 3. Decide anchor tier (Primary -> Secondary -> Supporting)
    ActionRoleTier anchorTier = ActionRoleTier::Supporting;
    for (const auto& a : actions) {
        if (a.consumed) continue;
        if (static_cast<uint8_t>(a.tier) < static_cast<uint8_t>(anchorTier)) {
            anchorTier = a.tier;
        }
    }

    std::vector<size_t> anchorIndices;
    bool hasCumshotAction = false;
    for (size_t i = 0; i < actions.size(); ++i) {
        if (actions[i].consumed) continue;
        if (IsCumshotAction(actions[i].type)) hasCumshotAction = true;

        if (actions[i].tier == anchorTier) {
            auto& a = actions[i];
            a.isTargetDriven = (!a.isSelf && !a.isMutual &&
                                a.performer == a.target && a.performer != a.actor &&
                                a.phrase && !a.phrase->targetDrives.empty());
            a.isThirdPartyDriven = (!a.isSelf && !a.isMutual &&
                                    a.performer != a.actor && a.performer != a.target);
            bool thirdPartyUsesTargetSubj = a.isThirdPartyDriven && a.phrase &&
                                            !a.phrase->thirdPartyDrives.empty() &&
                                            a.phrase->thirdPartyDrives.rfind("{T}", 0) == 0;
            a.gramSubj = (a.isTargetDriven || thirdPartyUsesTargetSubj) ? a.target : a.actor;
            a.gramObj  = (a.isTargetDriven || thirdPartyUsesTargetSubj) ? a.actor  : a.target;
            anchorIndices.push_back(i);
        }
    }

    // Order anchors so partner intercourse/oral/manual acts headline the scene,
    // followed by cumshot actions, and solo masturbation acts last (enabling clean
    // same-actor merging and multi-actor masturbation grouping in 4P/5P scenes).
    auto anchorPriority = [&](size_t idx) -> int {
        const auto& a = actions[idx];
        if (IsIntercourseAction(a.type)) return 0;
        if (IsOralAction(a.type))        return 1;
        if (IsCumshotAction(a.type))     return 4;
        if (a.isSelf)                    return 3;
        return 2;
    };
    std::stable_sort(anchorIndices.begin(), anchorIndices.end(), [&](size_t a, size_t b) {
        return anchorPriority(a) < anchorPriority(b);
    });

    // 4. Attach 3rd-party performer holds/actions directly to the anchor they drive
    for (size_t ai : anchorIndices) {
        auto& anchor = actions[ai];
        if (!anchor.isThirdPartyDriven) continue;

        for (size_t mi = 0; mi < actions.size(); ++mi) {
            auto& m = actions[mi];
            if (m.consumed || m.tier == anchorTier || m.isSelf || m.isMutual) continue;
            if (m.actor == anchor.performer && (m.target == anchor.actor || m.target == anchor.target)) {
                std::string pred = RenderModifierFinitePredicate(m, profiles, actorHandCounts);
                if (!pred.empty()) {
                    anchor.thirdPartyClauses.push_back(ModifierPiece{std::move(pred), m.usesHand, m.canQualifyHand});
                    m.consumed = true;
                }
            }
        }
    }

    // 5. Check whether positions already express "straddling" / "from behind"
    bool anyPositionImpliesBehind = false;
    bool anyPositionImpliesStraddle = false;
    for (const auto& pos : positions) {
        if (PositionImpliesFromBehind(pos)) anyPositionImpliesBehind = true;
        if (pos == "cowgirl" || pos == "reversecowgirl" || pos == "amazon" ||
            pos == "facesitting" || pos == "lap" || pos == "lotus" || pos == "reverselotus") {
            anyPositionImpliesStraddle = true;
        }
    }

    // 5b. Leverage `mounting(A->B)` spatially:
    //     - In untagged 2P intercourse where B lies/sits, infer cowgirl / reverse cowgirl geometry.
    //     - Otherwise (3P+/4P/5P or non-intercourse lap poses), fold "straddling B" directly
    //       into A's opening posture clause so geometry is stated upfront rather than tacked on at the end.
    //     - Suppress when a straddling position tag or target-driven riding already covers it.
    for (size_t mi = 0; mi < actions.size(); ++mi) {
        auto& m = actions[mi];
        if (m.consumed || m.type != "mounting" || m.isSelf || m.isMutual) continue;

        bool inferred2pCowgirl = false;
        if (positions.empty() && actorCount == 2 &&
            m.target >= 0 && m.target < actorCount &&
            postures[m.target].isLyingBackOrSitting) {
            for (size_t ai : anchorIndices) {
                auto& anchor = actions[ai];
                if ((anchor.type == "vaginalsex" || anchor.type == "analsex") &&
                    anchor.actor == m.target && anchor.target == m.actor &&
                    anchor.positionSuffix.empty()) {
                    const std::string inferredPos = postures[m.actor].isFacingAway ? "reversecowgirl" : "cowgirl";
                    anchor.positionSuffix = FormatGeometryForClause(inferredPos, anchor, profiles);
                    anyPositionImpliesStraddle = true;
                    if (inferredPos == "reversecowgirl") anyPositionImpliesBehind = true;
                    m.consumed = true;
                    inferred2pCowgirl = true;
                    break;
                }
            }
        }
        if (inferred2pCowgirl) continue;

        bool coveredByTargetRide = false;
        for (size_t ai : anchorIndices) {
            const auto& anchor = actions[ai];
            if (anchor.isTargetDriven && anchor.gramSubj == m.actor && anchor.gramObj == m.target) {
                coveredByTargetRide = true;
                break;
            }
        }

        if (anyPositionImpliesStraddle || coveredByTargetRide) {
            m.consumed = true;
        } else if (m.actor >= 0 && m.actor < actorCount && m.target >= 0 && m.target < actorCount) {
            ApplyMountingToPosture(postures[m.actor], profiles[m.target].ref);
            m.consumed = true;
        }
    }

    // 6. Attach supporting/secondary modifiers to matching anchors (same subject & object)
    for (size_t mi = 0; mi < actions.size(); ++mi) {
        auto& m = actions[mi];
        if (m.consumed || m.tier == anchorTier || m.isSelf || m.isMutual) continue;
        if (!m.phrase || m.phrase->modifierPhrase.empty()) continue;

        for (size_t ai : anchorIndices) {
            auto& anchor = actions[ai];
            if (anchor.isMutual || anchor.subjModifiers.size() >= 3) continue;
            if (m.actor == anchor.gramSubj && m.target == anchor.gramObj) {
                const bool pluralLimb = (m.actor >= 0 && m.actor < actorCount) ? (actorHandCounts[m.actor] <= 1) : true;
                std::string modText = RenderTemplate(m.phrase->modifierPhrase, profiles, m.actor, m.target, m.phrase, pluralLimb);
                if (!modText.empty()) {
                    anchor.subjModifiers.push_back(ModifierPiece{std::move(modText), m.usesHand, m.canQualifyHand});
                    m.consumed = true;
                }
                break;
            }
        }
    }

    // 7. Attach canonical position geometry strictly to matching anchors
    //    (never leak an intercourse position like seashell/missionary onto a handjob/cumshot!).
    std::vector<std::string> unattachedPositions;
    for (const auto& pos : positions) {
        bool attached = false;
        for (size_t ai : anchorIndices) {
            auto& anchor = actions[ai];
            if (anchor.positionSuffix.empty() && PositionMatchesAction(pos, anchor)) {
                std::string g = FormatGeometryForClause(pos, anchor, profiles);
                if (!g.empty()) {
                    anchor.positionSuffix = std::move(g);
                    attached = true;
                    break;
                }
            }
        }
        // Only fall back to unattachedPositions if there are NO primary anchors at all
        // (e.g. an idle/pose scene with a position tag) — otherwise a second broad tag
        // like "missionary" alongside already-attached "seashell" is intentionally dropped.
        if (!attached && anchorIndices.empty()) {
            auto it = kPositionGeometry.find(pos);
            if (it != kPositionGeometry.end() && it->second.geometry[0] != '\0') {
                unattachedPositions.push_back(it->second.geometry);
            }
        }
    }

    // 7b. Infer cowgirl / reverse cowgirl on target-driven intercourse (performer == target)
    //     when no position tag is present, the penis-owner lies on their back or sits, and
    //     the riding partner is upright/kneeling/squatting (not on all fours or lying).
    if (positions.empty()) {
        for (size_t ai : anchorIndices) {
            auto& anchor = actions[ai];
            if (!anchor.isTargetDriven || !anchor.positionSuffix.empty()) continue;
            if (anchor.type != "vaginalsex" && anchor.type != "analsex") continue;
            if (anchor.actor < 0 || anchor.actor >= actorCount ||
                anchor.target < 0 || anchor.target >= actorCount) continue;

            if (postures[anchor.actor].isLyingBackOrSitting &&
                !postures[anchor.target].isRearEntryPosture &&
                !postures[anchor.target].isLyingBackOrSide) {
                const std::string inferredPos = postures[anchor.target].isFacingAway ? "reversecowgirl" : "cowgirl";
                anchor.positionSuffix = FormatGeometryForClause(inferredPos, anchor, profiles);
                anyPositionImpliesStraddle = true;
                if (inferredPos == "reversecowgirl") anyPositionImpliesBehind = true;
            }
        }
    }

    // Implicit "from behind" cue for untagged rear-entry intercourse, foreplay, and rear oral
    // (skip when actor is supine underneath — e.g. facesitting/69 from below — or when a position
    // tag already describes the orientation).
    if (!anyPositionImpliesBehind) {
        for (size_t ai : anchorIndices) {
            auto& anchor = actions[ai];
            if (anchor.isTargetDriven || anchor.isSelf || anchor.isMutual || !anchor.positionSuffix.empty()) continue;
            if (anchor.actor < 0 || anchor.actor >= actorCount ||
                anchor.target < 0 || anchor.target >= actorCount) continue;
            if (postures[anchor.actor].isLyingBack) continue;

            const bool isRearIntercourse =
                (anchor.type == "vaginalsex" || anchor.type == "analsex" ||
                 anchor.type == "vaginaltailsex" || anchor.type == "analtailsex") &&
                (postures[anchor.target].isFacingAway || postures[anchor.target].isRearEntryPosture);

            const bool isRearForeplay =
                IsFromBehindForeplayOrOral(anchor.type) &&
                (postures[anchor.target].isFacingAway ||
                 (postures[anchor.target].isRearEntryPosture && anchor.type != "gropingbreast" && anchor.type != "hugging"));

            if (isRearIntercourse || isRearForeplay) {
                anchor.rearEntryCue = true;
            }
        }
    }

    // Implicit double penetration / spitroast / 69 when positions metadata is absent:
    // attach directly to the specific participating anchor rather than clauses.back()!
    if (positions.empty()) {
        // Double penetration: same target receives both vaginal and anal (or tagged "dp")
        size_t dpAnchorIdx = SIZE_MAX;
        if (actorCount >= 3) {
            for (int t = 0; t < actorCount && dpAnchorIdx == SIZE_MAX; ++t) {
                int penCount = 0;
                size_t lastPen = SIZE_MAX;
                for (size_t ai : anchorIndices) {
                    const auto& a = actions[ai];
                    if ((a.type == "vaginalsex" || a.type == "analsex") && a.target == t) {
                        ++penCount;
                        lastPen = ai;
                    }
                }
                if (penCount >= 2) dpAnchorIdx = lastPen;
            }
        }
        if (dpAnchorIdx == SIZE_MAX && sceneTags.count("dp") > 0) {
            for (size_t ai : anchorIndices) {
                if (IsIntercourseAction(actions[ai].type)) dpAnchorIdx = ai;
            }
        }

        // Spitroast: same actor penetrated AND giving oral to another actor
        size_t spitroastAnchorIdx = SIZE_MAX;
        if (dpAnchorIdx == SIZE_MAX && actorCount >= 3) {
            for (int m = 0; m < actorCount && spitroastAnchorIdx == SIZE_MAX; ++m) {
                bool penetrated = false;
                size_t oralIdx = SIZE_MAX;
                for (size_t ai : anchorIndices) {
                    const auto& a = actions[ai];
                    if ((a.type == "vaginalsex" || a.type == "analsex") && a.target == m) penetrated = true;
                    if ((a.type == "blowjob" || a.type == "deepthroating" || a.type == "penilelicking") && a.actor == m) oralIdx = ai;
                }
                if (penetrated && oralIdx != SIZE_MAX) spitroastAnchorIdx = oralIdx;
            }
        }

        // Mutual oral (69)
        size_t sixtyNineAnchorIdx = SIZE_MAX;
        if (dpAnchorIdx == SIZE_MAX && spitroastAnchorIdx == SIZE_MAX) {
            for (size_t i = 0; i < anchorIndices.size() && sixtyNineAnchorIdx == SIZE_MAX; ++i) {
                const auto& a1 = actions[anchorIndices[i]];
                if (!IsOralAction(a1.type) || a1.isSelf) continue;
                for (size_t j = i + 1; j < anchorIndices.size(); ++j) {
                    const auto& a2 = actions[anchorIndices[j]];
                    if (IsOralAction(a2.type) && !a2.isSelf && a2.actor == a1.target && a2.target == a1.actor) {
                        sixtyNineAnchorIdx = anchorIndices[i];
                        break;
                    }
                }
            }
        }

        if (dpAnchorIdx != SIZE_MAX && actions[dpAnchorIdx].positionSuffix.empty()) {
            actions[dpAnchorIdx].positionSuffix = " in double penetration";
        } else if (spitroastAnchorIdx != SIZE_MAX && actions[spitroastAnchorIdx].positionSuffix.empty()) {
            actions[spitroastAnchorIdx].positionSuffix = " in a spitroast between partners";
        } else if (sixtyNineAnchorIdx != SIZE_MAX && actions[sixtyNineAnchorIdx].positionSuffix.empty()) {
            actions[sixtyNineAnchorIdx].positionSuffix = " in a sixty-nine position";
        }
    }

    // 8. Render anchor clauses (with 4P/5P collapsing for double handjobs and multi-actor masturbation)
    struct RenderedClause {
        int subj = -1;
        bool isMutual = false;
        bool usesHand = false;
        std::string text;
        std::string predicateOnly;  // text without leading "<subj.ref> "
    };

    std::vector<RenderedClause> clauses;
    clauses.reserve(anchorIndices.size());
    std::vector<bool> anchorDone(anchorIndices.size(), false);

    // Pre-pass: group bare solo masturbators (malemasturbation / femalemasturbation with no modifiers
    // and no other anchor by that same actor) so 4P/5P gangbangs emit "Actor 1, Actor 2, and Actor 3 stroke their own cocks."
    auto actorHasOtherAnchor = [&](size_t skipPos, int actorIdx) {
        for (size_t k = 0; k < anchorIndices.size(); ++k) {
            if (k == skipPos) continue;
            const auto& other = actions[anchorIndices[k]];
            if (other.gramSubj == actorIdx || other.actor == actorIdx) return true;
        }
        return false;
    };

    std::vector<int> groupedMaleMast;
    std::vector<int> groupedFemaleMast;
    for (size_t pos = 0; pos < anchorIndices.size(); ++pos) {
        const auto& a = actions[anchorIndices[pos]];
        if (!a.isSelf || !a.subjModifiers.empty() || !a.positionSuffix.empty()) continue;
        if (actorHasOtherAnchor(pos, a.actor)) continue;
        if (a.type == "malemasturbation" && !profiles[a.actor].hasStrapon) {
            groupedMaleMast.push_back(a.actor);
        } else if (a.type == "femalemasturbation") {
            groupedFemaleMast.push_back(a.actor);
        }
    }
    if (groupedMaleMast.size() >= 2) {
        for (size_t pos = 0; pos < anchorIndices.size(); ++pos) {
            const auto& a = actions[anchorIndices[pos]];
            if (a.isSelf && a.type == "malemasturbation" && !profiles[a.actor].hasStrapon &&
                a.subjModifiers.empty() && a.positionSuffix.empty() && !actorHasOtherAnchor(pos, a.actor)) {
                anchorDone[pos] = true;
            }
        }
    } else {
        groupedMaleMast.clear();
    }
    if (groupedFemaleMast.size() >= 2) {
        for (size_t pos = 0; pos < anchorIndices.size(); ++pos) {
            const auto& a = actions[anchorIndices[pos]];
            if (a.isSelf && a.type == "femalemasturbation" &&
                a.subjModifiers.empty() && a.positionSuffix.empty() && !actorHasOtherAnchor(pos, a.actor)) {
                anchorDone[pos] = true;
            }
        }
    } else {
        groupedFemaleMast.clear();
    }

    for (size_t pos = 0; pos < anchorIndices.size(); ++pos) {
        if (anchorDone[pos]) continue;
        const auto& a = actions[anchorIndices[pos]];
        if (a.consumed) continue;

        // Double handjob by the same actor on two different targets (e.g. Actor 3 jerking Actor 0 & Actor 1):
        // -> "Actor 3 strokes Actor 0's cock with one hand and Actor 1's cock with the other."
        if (a.type == "handjob" && !a.isSelf && !a.isTargetDriven && !a.isThirdPartyDriven &&
            a.subjModifiers.empty() && a.positionSuffix.empty()) {
            size_t secondPos = SIZE_MAX;
            for (size_t k = pos + 1; k < anchorIndices.size(); ++k) {
                if (anchorDone[k]) continue;
                const auto& b = actions[anchorIndices[k]];
                if (b.type == "handjob" && !b.isSelf && !b.isTargetDriven && !b.isThirdPartyDriven &&
                    b.actor == a.actor && b.target != a.target &&
                    b.subjModifiers.empty() && b.positionSuffix.empty()) {
                    secondPos = k;
                    break;
                }
            }
            if (secondPos != SIZE_MAX) {
                const auto& b = actions[anchorIndices[secondPos]];
                std::string orgA = ResolveOrganWord("penis", profiles[a.target]);
                std::string orgB = ResolveOrganWord("penis", profiles[b.target]);
                RenderedClause rc;
                rc.subj     = a.actor;
                rc.isMutual = false;
                rc.usesHand = true;
                rc.text     = profiles[a.actor].ref + " strokes " + profiles[a.target].of() + " " + orgA +
                              " with one hand and " + profiles[b.target].of() + " " + orgB + " with the other";
                anchorDone[pos]       = true;
                anchorDone[secondPos] = true;
                clauses.push_back(std::move(rc));
                continue;
            }
        }

        std::string text = RenderActionCore(a, profiles, actorHandCounts);
        if (text.empty()) continue;

        if (a.rearEntryCue) {
            static constexpr std::string_view kInAHug = " in a hug";
            if (a.type == "hugging" && text.size() > kInAHug.size() &&
                text.compare(text.size() - kInAHug.size(), kInAHug.size(), kInAHug) == 0) {
                text.erase(text.size() - kInAHug.size());
            }
            text += " from behind";
        }
        if (!a.positionSuffix.empty()) {
            text += a.positionSuffix;
        }
        if (!a.subjModifiers.empty()) {
            const int subjHands = (a.gramSubj >= 0 && a.gramSubj < actorCount) ? actorHandCounts[a.gramSubj] : 0;
            // If the anchor itself uses the subject's hand (e.g. handjob / clit rubbing) and
            // there is 1 attached hand modifier (e.g. holding arm/chin), clarify "with his/her other hand".
            if (a.usesHand && a.gramSubj == a.actor && subjHands == 2 &&
                a.subjModifiers.size() == 1 &&
                a.subjModifiers[0].usesHand && a.subjModifiers[0].canQualifyHand) {
                std::string mText = StripTrailingWithHand(a.subjModifiers[0].text);
                if (CanAppendHandQualifier(mText)) {
                    text += ", " + mText + " with " + profiles[a.gramSubj].poss() + " other hand";
                } else {
                    text += ", " + a.subjModifiers[0].text;
                }
            } else {
                text += ", " + JoinHandAwarePieces(a.subjModifiers, subjHands);
            }
        }

        if (a.isThirdPartyDriven) {
            const std::string& pRef = profiles[a.performer].ref;
            if (!a.thirdPartyClauses.empty()) {
                const int perfHands = (a.performer >= 0 && a.performer < actorCount) ? actorHandCounts[a.performer] : 0;
                text += " while " + pRef + " " + JoinHandAwarePieces(a.thirdPartyClauses, perfHands) +
                        " to guide the rhythm and pace";
            } else {
                text += " while " + pRef + " guides the rhythm and pace";
            }
        } else if (!a.isSelf && !a.isMutual && a.performer != a.actor && !a.isTargetDriven) {
            // Action had performer == target but no custom targetDrives template
            text += ", with " + profiles[a.performer].ref + " setting the pace";
        }

        RenderedClause rc;
        rc.subj     = a.gramSubj;
        rc.isMutual = a.isMutual;
        rc.usesHand = a.usesHand && (a.gramSubj == a.actor);
        rc.text     = text;
        if (!a.isMutual && a.gramSubj >= 0 && a.gramSubj < actorCount) {
            const std::string pref = profiles[a.gramSubj].ref + " ";
            if (text.rfind(pref, 0) == 0) {
                rc.predicateOnly = text.substr(pref.size());
            }
        }

        // Merge with an earlier clause by the same subject if this is a self-action
        // (e.g. "Actor 0 works his fingers into Actor 2's pussy and strokes his own cock with his other hand").
        if (a.isSelf && !rc.isMutual && rc.subj >= 0 && !rc.predicateOnly.empty()) {
            bool mergedIntoPrev = false;
            for (auto it = clauses.rbegin(); it != clauses.rend(); ++it) {
                if (!it->isMutual && it->subj == rc.subj) {
                    std::string pred = rc.predicateOnly;
                    const int subjHands = (rc.subj < actorCount) ? actorHandCounts[rc.subj] : 0;
                    if (it->usesHand && rc.usesHand && subjHands == 2) {
                        std::string stripped = StripTrailingWithHand(pred);
                        if (CanAppendHandQualifier(stripped)) {
                            pred = stripped + " with " + profiles[rc.subj].poss() + " other hand";
                        }
                    }
                    it->text += " and " + pred;
                    mergedIntoPrev = true;
                    break;
                }
            }
            if (mergedIntoPrev) continue;
        }

        clauses.push_back(std::move(rc));
    }

    // Emit grouped multi-actor solo masturbation clauses cleanly at the end of primary clauses
    if (!groupedMaleMast.empty()) {
        std::vector<std::string> refs;
        refs.reserve(groupedMaleMast.size());
        for (int idx : groupedMaleMast) refs.push_back(profiles[idx].ref);
        clauses.push_back(RenderedClause{-1, true, false, JoinCommaAnd(refs) + " stroke their own cocks", ""});
    }
    if (!groupedFemaleMast.empty()) {
        std::vector<std::string> refs;
        refs.reserve(groupedFemaleMast.size());
        for (int idx : groupedFemaleMast) refs.push_back(profiles[idx].ref);
        clauses.push_back(RenderedClause{-1, true, false, JoinCommaAnd(refs) + " finger and rub their own pussies", ""});
    }

    // 9. Render remaining unconsumed secondary/supporting actions grouped by actor
    std::vector<std::string> extraSentences;
    {
        // First emit unconsumed mutual actions
        for (size_t mi = 0; mi < actions.size(); ++mi) {
            auto& m = actions[mi];
            if (m.consumed || m.tier == anchorTier || !m.isMutual) continue;
            std::string t = RenderActionCore(m, profiles, actorHandCounts);
            if (!t.empty()) extraSentences.push_back(t + ".");
            m.consumed = true;
        }

        // Group remaining directed actions by actor
        for (int actorIdx = 0; actorIdx < actorCount; ++actorIdx) {
            std::vector<ModifierPiece> preds;
            for (size_t mi = 0; mi < actions.size(); ++mi) {
                auto& m = actions[mi];
                if (m.consumed || m.tier == anchorTier || m.actor != actorIdx) continue;
                std::string full = RenderActionCore(m, profiles, actorHandCounts);
                const std::string pref = profiles[actorIdx].ref + " ";
                if (full.rfind(pref, 0) == 0) {
                    preds.push_back(ModifierPiece{full.substr(pref.size()), m.usesHand, m.canQualifyHand});
                } else if (!full.empty()) {
                    extraSentences.push_back(full + ".");
                }
                m.consumed = true;
            }
            if (!preds.empty()) {
                extraSentences.push_back(profiles[actorIdx].ref + " " +
                    JoinHandAwarePieces(preds, actorHandCounts[actorIdx]) + ".");
            }
        }
    }

    // 10. Assemble final single-paragraph natural prose
    std::vector<std::string> sentences;

    std::string postureSent = BuildPostureSentence(profiles, postures, furnPhrase);
    if (!postureSent.empty()) {
        // If there are no actions at all, attach any unattached position geometry directly to posture
        if (clauses.empty() && extraSentences.empty() && !unattachedPositions.empty()) {
            postureSent.pop_back();  // remove trailing '.'
            postureSent += ", " + JoinCommaAnd(unattachedPositions) + ".";
            unattachedPositions.clear();
        }
        sentences.push_back(std::move(postureSent));
    }

    // Emit primary action clauses (pair two short clauses with "while", otherwise separate crisp sentences)
    for (size_t i = 0; i < clauses.size(); ++i) {
        if (i + 1 < clauses.size() &&
            clauses[i].text.size() <= 95 &&
            clauses[i + 1].text.size() <= 95 &&
            clauses[i].text.find(" while ") == std::string::npos &&
            clauses[i + 1].text.find(" while ") == std::string::npos) {
            sentences.push_back(clauses[i].text + ", while " + clauses[i + 1].text + ".");
            ++i;
        } else {
            sentences.push_back(clauses[i].text + ".");
        }
    }

    // Emit any remaining secondary/supporting sentences
    for (auto& s : extraSentences) {
        sentences.push_back(std::move(s));
    }

    // Any leftover multi-position geometry not already folded into a clause
    if (!unattachedPositions.empty() && !sentences.empty()) {
        sentences.back().pop_back();
        sentences.back() += ", " + JoinCommaAnd(unattachedPositions) + ".";
    }

    // Climaxing tag sentence (unless explicit cumshot action already describes ejaculation)
    if (!hasCumshotAction) {
        std::vector<std::string> climaxRefs;
        for (const auto& p : profiles) {
            if (p.isClimaxing) climaxRefs.push_back(p.ref);
        }
        if (!climaxRefs.empty()) {
            sentences.push_back(JoinCommaAnd(climaxRefs) + (climaxRefs.size() == 1 ? " is climaxing." : " are climaxing."));
        }
    }

    // Absolute fallback for completely untagged, empty scenes
    if (sentences.empty()) {
        std::vector<std::string> refs;
        refs.reserve(actorCount);
        for (const auto& p : profiles) refs.push_back(p.ref);
        sentences.push_back(JoinCommaAnd(refs) + (actorCount == 1 ? " is idle." : " are together."));
    }

    std::ostringstream out;
    for (size_t i = 0; i < sentences.size(); ++i) {
        if (i > 0) out << " ";
        out << sentences[i];
    }
    return out.str();
}

} // anonymous namespace

// ─── Public entry points ────────────────────────────────────────────────────

std::string BuildSceneDescription(const SceneData& scene, uint32_t threadID) {
    return ComposeSceneDescription(scene, threadID);
}

std::string NormalizeActorPlaceholders(const std::string& text) {
    if (text.empty()) return {};

    static constexpr std::string_view kPrefix = "{{scenedata.actors.";
    static constexpr std::string_view kSuffix = "}}";

    std::string replaced;
    replaced.reserve(text.size());

    size_t pos = 0;
    while (pos < text.size()) {
        size_t match = text.find(kPrefix, pos);
        if (match == std::string::npos) {
            replaced.append(text, pos, std::string::npos);
            break;
        }
        replaced.append(text, pos, match - pos);

        size_t numStart = match + kPrefix.size();
        size_t numEnd = numStart;
        while (numEnd < text.size() && std::isdigit(static_cast<unsigned char>(text[numEnd]))) {
            ++numEnd;
        }

        if (numEnd > numStart &&
            text.compare(numEnd, kSuffix.size(), kSuffix) == 0) {
            replaced += "Actor ";
            replaced.append(text, numStart, numEnd - numStart);
            pos = numEnd + kSuffix.size();
        } else {
            replaced.append(text, match, kPrefix.size());
            pos = numStart;
        }
    }

    // Normalize newlines and consecutive spaces into clean single-paragraph prose.
    std::string cleaned;
    cleaned.reserve(replaced.size() + 8);
    bool prevSpace = true;  // trims leading whitespace

    for (size_t i = 0; i < replaced.size(); ++i) {
        char c = replaced[i];
        if (c == '\r') continue;
        if (c == '\n') {
            if (!cleaned.empty() && !prevSpace) {
                char back = cleaned.back();
                if (back != '.' && back != '!' && back != '?' && back != ':' && back != ';') {
                    cleaned.push_back('.');
                }
            }
            if (!prevSpace) {
                cleaned.push_back(' ');
                prevSpace = true;
            }
            continue;
        }
        if (c == ' ' || c == '\t') {
            if (!prevSpace) {
                cleaned.push_back(' ');
                prevSpace = true;
            }
        } else {
            cleaned.push_back(c);
            prevSpace = false;
        }
    }

    while (!cleaned.empty() && cleaned.back() == ' ') {
        cleaned.pop_back();
    }
    return cleaned;
}

std::string BuildIndexableSceneDescription(const SceneData& scene) {
    return NormalizeActorPlaceholders(ComposeSceneDescription(scene, UINT32_MAX));
}

} // namespace OStimNavigator
