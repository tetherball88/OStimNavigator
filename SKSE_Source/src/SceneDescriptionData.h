#pragma once

// kPositions is the authoritative canonical list — external consumers access it
// via ONavGetCanonicalPositions(). The remaining tables are internal-only.
#include "OStimNavigator_PublicAPI.h"

namespace OStimNavigatorAPI {

// ─── Canonical scene position names ─────────────────────────────────────────

inline const std::vector<std::string> kPositions = {
    // missionary family — receiver on back, giver on top/front
    "missionary",       // giver on top, face-to-face
    "butterfly",        // receiver on back, hips tilted up and legs spread, giver kneeling — body stays grounded, angle deepened
    "matingpress",      // receiver on back, legs folded back and pinned to chest/shoulders, giver lying on top pressing full weight down
    "piledriver",       // receiver on back, legs folded all the way over head (near-vertical), giver crouching above
    "anvil",            // receiver on back, legs raised straight up (~90°), giver kneeling upright between them
    "bridge",           // receiver arches back off ground (weight on shoulders and feet), giver kneeling in the gap
    "seashell",         // receiver on back, shoulders grounded, entire lower body lifted and held by kneeling giver who controls thrusting
    // cowgirl family — receiver on top, facing forward or back
    "cowgirl",          // receiver on top, facing giver
    "reversecowgirl",   // receiver on top, facing away
    "amazon",           // receiver on top, giver's legs raised
    // doggy family — receiver facing away, from behind
    "doggystyle",       // receiver on all fours, giver behind
    "prone",            // receiver lying flat, giver on top from behind
    // standing
    "standing",         // both partners upright
    "bodyguard",        // both standing, giver behind receiver
    "nelson",           // giver behind receiver, arms hooked under receiver's armpits and behind neck
    "carry",            // receiver carried, face-to-face, both standing
    // side-lying
    "spooning",         // both on side, giver behind receiver
    "scissors",         // partners at an angle, legs interlinked
    "pretzel",          // side-lying, one leg raised, partners intertwined
    // seated / lap
    "lap",              // receiver seated in giver's lap
    "lotus",            // seated face-to-face, receiver's legs wrapped around giver
    "reverselotus",     // seated with receiver's back to giver, giver's legs wrapped around receiver
    // oral / face
    "facesitting",      // receiver sitting on giver's face
    "sixtynine",        // mutual oral, partners inverted head-to-toe
    // multi-partner
    "spitroast",        // receiver between two partners, oral + rear penetration
    // special
    "wheelbarrow",      // receiver's legs held up by giver, hands on ground
    "idle",             // non-sexual / resting pose
};

// ─── Alias → canonical position name ───────────────────────────────────────────
// External consumers use ONavGetPositionAliases(); this table is the internal authority.

inline const std::unordered_map<std::string, std::string> kPositionAliases = {
    // missionary family
    { "mating-press",     "matingpress"    },
    { "mating press",     "matingpress"    },
    { "pile-driver",      "piledriver"     },
    { "pile driver",      "piledriver"     },
    // cowgirl family
    { "reverse-cowgirl",  "reversecowgirl" },
    { "reverse cowgirl",  "reversecowgirl" },
    { "rcg",              "reversecowgirl" },
    { "girl on top",      "cowgirl"        },
    // doggy family
    { "doggy",            "doggystyle"     },
    { "doggy-style",      "doggystyle"     },
    { "doggy style",      "doggystyle"     },
    { "prone bone",       "prone"          },
    { "prone-bone",       "prone"          },
    // standing
    { "full nelson",      "nelson"          },
    { "fullnelson",       "nelson"          },
    // side-lying
    { "spoon",            "spooning"       },
    { "scissoring",       "scissors"       },
    // seated / lap
    { "lap dance",        "lap"            },
    { "lapdance",         "lap"            },
    { "lotus position",   "lotus"          },
    { "reverse lotus",    "reverselotus"   },
    // oral / face
    { "face-sitting",     "facesitting"    },
    { "face sitting",     "facesitting"    },
    { "queening",         "facesitting"    },
    { "69",               "sixtynine"      },
    { "sixty-nine",       "sixtynine"      },
    { "sixty nine",       "sixtynine"      },
    // multi-partner
    { "spit-roast",       "spitroast"      },
    { "spit roast",       "spitroast"      },
    { "spitroasting",     "spitroast"      },
    // special
    { "wheel barrow",     "wheelbarrow"    },
    { "wheel-barrow",     "wheelbarrow"    },
    { "rest",             "idle"           },
    { "resting",          "idle"           },
};

// ─── Position canonical ID → display name ───────────────────────────────────────────
// External consumers use ONavGetPositionDisplayNames(); this table is the internal authority.

inline const std::unordered_map<std::string, std::string> kPositionDisplayNames = {
    {"missionary",     ""},
    {"butterfly",      "(missionary, receiver's hips raised)"},
    {"matingpress",    "(missionary, receiver's legs pinned back)"},
    {"piledriver",     "(receiver on back, legs over head)"},
    {"anvil",          "(receiver on back, legs raised up)"},
    {"bridge",         "(receiver arched back off ground)"},
    {"seashell",       "(receiver on back, lower body lifted and held by kneeling giver)"},
    {"cowgirl",        ""},
    {"reversecowgirl", ""},
    {"amazon",         "(cowgirl, giver's legs raised)"},
    {"doggystyle",     ""},
    {"prone",          "(receiver lying flat, giver on top from behind)"},
    {"standing",       ""},
    {"bodyguard",      "(both standing, giver behind receiver)"},
    {"nelson",         "(giver behind receiver, arms hooked under receiver's armpits and behind neck)"},
    {"carry",          "(receiver carried face-to-face)"},
    {"spooning",       ""},
    {"scissors",       ""},
    {"pretzel",        "(side-lying, one leg raised, partners intertwined)"},
    {"lap",            "(receiver seated in giver's lap)"},
    {"lotus",          ""},
    {"reverselotus",   "(receiver seated with receiver's back to giver)"},
    {"facesitting",    ""},
    {"sixtynine",      ""},
    {"spitroast",      ""},
    {"wheelbarrow",    "(receiver's legs held up by giver, hands on ground)"},
    {"idle",           "idle"},
};

// ─── Canonical dance type suggestions & tag aliases ───────────────────────────
// Used for OStimNetMetaData suggestions and normalizing raw third-party dance pack tags.

inline const std::vector<std::string> kDanceTypes = {
    "waltz",
    "foxtrot",
    "tango",
    "salsa",
    "bachata",
    "ballet",
    "slowdance",
    "swing",
    "flamenco",
    "tavern",
    "folk",
    "bellydance",
    "lapdance",
    "pole",
    "strip",
    "twerk",
    "grinding",
    "shuffle",
};

inline const std::unordered_map<std::string, std::string> kDanceTypeAliases = {
    { "slowfox",        "foxtrot"    },
    { "slow foxtrot",   "foxtrot"    },
    { "slow-foxtrot",   "foxtrot"    },
    { "slowwaltz",      "waltz"      },
    { "slow waltz",     "waltz"      },
    { "slow-waltz",     "waltz"      },
    { "vienese",        "waltz"      },
    { "viennese",       "waltz"      },
    { "viennesewaltz",  "waltz"      },
    { "viennese waltz", "waltz"      },
    { "lap dance",      "lapdance"   },
    { "lap-dance",      "lapdance"   },
    { "lap",            "lapdance"   },
    { "belly dance",    "bellydance" },
    { "belly-dance",    "bellydance" },
    { "pole dance",     "pole"       },
    { "poledance",      "pole"       },
    { "slow dance",     "slowdance"  },
    { "slow-dance",     "slowdance"  },
    { "twerking",       "twerk"      },
};

// ─── Position canonical ID → common (pretty) name ──────────────────────────────
// Only needed for positions whose well-known colloquial name differs from the
// canonical key. PositionSentence uses this as the displayed label; the value in
// kPositionDisplayNames is then appended as a parenthetical description suffix.

inline const std::unordered_map<std::string, std::string> kPositionCommonNames = {
    {"prone",          "prone bone"},
    {"reversecowgirl", "reverse cowgirl"},
    {"matingpress",    "mating press"},
    {"piledriver",     "pile driver"},
    {"reverselotus",   "reverse lotus"},
    {"sixtynine",      "sixty-nine"},
    {"spitroast",      "spit roast"},
};

// ─── Position canonical ID → natural prose geometry ──────────────────────────
// Used by SceneDescriptionBuilder to emit plain body-geometry clauses aligned
// with RAG search queries.
//   geometry      : natural physical description (omitting OStim jargon labels)
//   isColloquial  : true if the position's common name (e.g. "missionary",
//                   "cowgirl", "doggystyle") is natural English safe to include
//                   alongside geometry; false for OStim jargon ("bodyguard",
//                   "butterfly", "anvil", "lotus", etc.) which should be
//                   expressed solely through plain body geometry in RAG text.

struct PositionGeometryInfo {
    const char* geometry;
    bool isColloquial;
};

inline const std::unordered_map<std::string, PositionGeometryInfo> kPositionGeometry = {
    // missionary family
    {"missionary",     {"in missionary position, face-to-face with one partner on top between the other's spread legs", true}},
    {"butterfly",      {"with hips tilted up and legs lifted toward the partner", false}},
    {"matingpress",    {"with knees folded back toward the chest while pressed down from directly above", false}},
    {"piledriver",     {"inverted on upper back and shoulders with hips raised vertically while penetrated from above", false}},
    {"anvil",          {"on the back with legs raised high overhead while penetrated from above", false}},
    {"bridge",         {"with back arched off the ground supported on shoulders and feet", false}},
    {"seashell",       {"on the back with legs folded back and lower body lifted and held by the kneeling partner", false}},
    // cowgirl family
    {"cowgirl",        {"in cowgirl position, straddling and riding on top face-to-face", true}},
    {"reversecowgirl", {"in reverse cowgirl position, straddling and riding on top facing away", true}},
    {"amazon",         {"squatting on top over the lying partner whose legs are raised", false}},
    // doggy family
    {"doggystyle",     {"in doggystyle from behind", true}},
    {"prone",          {"in prone bone position, lying flat face-down while penetrated from behind on top", true}},
    // standing
    {"standing",       {"", true}},
    {"bodyguard",      {"standing upright from behind while both face the same direction", false}},
    {"nelson",         {"held from behind with arms hooked under the armpits and legs lifted and spread", false}},
    {"carry",          {"lifted and held suspended off the ground face-to-face", false}},
    // side-lying
    {"spooning",       {"in a spooning position, lying on their sides curled front-to-back", true}},
    {"scissors",       {"angled side-by-side with legs intertwined", false}},
    {"pretzel",        {"lying on the side with one leg hooked high over the partner's hip", false}},
    // seated / lap
    {"lap",            {"seated on the partner's lap", false}},
    {"lotus",          {"seated face-to-face with legs wrapped around the partner's waist", false}},
    {"reverselotus",   {"seated on the partner's lap facing away with back against their chest", false}},
    // oral / face
    {"facesitting",    {"in a facesitting position, sitting over the partner's face", true}},
    {"sixtynine",      {"in a sixty-nine position, bodies inverted head-to-hip", true}},
    // multi-partner
    {"spitroast",      {"in a spitroast between two partners, taking oral in front and penetration from behind", true}},
    // special
    {"wheelbarrow",    {"bracing hands on the ground while the standing partner behind holds their legs lifted", false}},
    {"idle",           {"", false}},
};

// ─── Internal-only tables ────────────────────────────────────────────────────

inline const std::unordered_map<std::string, std::string> kActorTagLabels = {
    {"allfours",     "on all fours"},
    {"bendover",     "bent over"},
    {"drowsy",       "drowsy"},
    {"facingaway",   "facing away"},
    {"handstanding", "handstanding"},
    {"kneeling",     "kneeling"},
    {"lyingback",    "lying on their back"},
    {"lyingbottom",  "lying on the bottom"},
    {"lyingfront",   "lying face-down"},
    {"lyingside",    "lying on their side"},
    {"onbottom",     "on the bottom"},
    {"ontop",        "on top"},
    {"sitting",      "sitting"},
    {"sleeping",     "sleeping"},
    {"legsover",     "legs over"},
    {"legsup",       "legs up"},
    {"legswrapped",  "legs wrapped"},
    {"levitated",    "levitated"},
    {"restrained",   "restrained"},
    {"spreadlegs",   "legs spread"},
    {"squatting",    "squatting"},
    {"standing",     "standing"},
    {"suspended",    "suspended"},
    {"upsidedown",   "upside-down"},
    {"climaxing",    "climaxing"},
};

inline const std::vector<std::string> kActorTagSuggestions = {
    // upright
    "standing", "squatting", "kneeling",
    // seated
    "sitting",
    // on all fours / bent
    "allfours", "bendover",
    // lying down
    "lyingback", "lyingfront", "lyingside", "sleeping", "drowsy",
    // relative position
    "ontop", "onbottom",
    // leg positions
    "spreadlegs", "legsup", "legsover", "legswrapped",
    // orientation modifiers
    "facingaway", "upsidedown",
    // exotic / special
    "handstanding", "suspended", "levitated", "restrained", "climaxing"
};

// ─── Role-aware action phrase descriptor ──────────────────────────────────────
// Template tokens substituted by SceneDescriptionBuilder:
//   {A}        : actor reference ("{{scenedata.actors.N}}")
//   {A_poss}   : actor's own sex-resolved possessive ("his" / "her" / "their")
//   {A_refl}   : actor's own reflexive ("himself" / "herself" / "themselves")
//   {A_of}     : explicit actor possessive ("{{scenedata.actors.N}}'s")
//   {A_organ}  : actor's resolved organ ("cock" / "strapon" / "balls")
//   {A_shaft}  : actor's resolved shaft ("shaft" / "strapon")
//   {T}        : target reference ("{{scenedata.actors.M}}")
//   {T_poss}   : target's own sex-resolved possessive ("his" / "her" / "their")
//   {T_of}     : explicit target possessive ("{{scenedata.actors.M}}'s")
//   {T_mod_of} : target possessive inside an attached modifier ("his"/"her" only in
//                unambiguous 2P mixed-sex scenes, otherwise explicit "{T}'s")
//   {T_organ}  : target's resolved organ ("cock" / "strapon" / "balls")
//   {T_shaft}  : target's resolved shaft ("shaft" / "strapon")
//
// Roles in OStim:
//   actorDrives      : default (performer == actor or omitted)
//   targetDrives     : performer == target (e.g. cowgirl riding, facefucking, facesitting)
//   thirdPartyDrives : neutral core when a 3rd actor is performer (empty => use actorDrives)
//   modifierPhrase   : participial modifier when folded into another clause of the same subject
//   selfPhrase       : self-directed / solo override (actor == target or solo scene)
//   mutualPhrase     : predicate after "{A} and {T} " for two-sided or collapsed reciprocal acts

enum class ActionRoleTier : uint8_t {
    Primary    = 1, // Intercourse, oral, manual stim, fingering/toying, grinding, masturbation, climax
    Secondary  = 2, // Sensual, romantic, groping, kink (spanking/choking/nipple/kissing/hugging)
    Supporting = 3, // Holds, grips, mounting, ambient (folded into primary/secondary clauses)
    Silent     = 4, // Omitted from prose (e.g. "default")
};

struct ActionPhrase {
    std::string actorDrives;
    std::string targetDrives;
    std::string thirdPartyDrives;
    std::string modifierPhrase;
    std::string selfPhrase;
    std::string mutualPhrase;
    std::string actorOrgan;
    std::string targetOrgan;
    ActionRoleTier tier = ActionRoleTier::Supporting;
    bool isTwoSided = false;          // Single OStim entry already means mutual
    bool isCollapsibleMutual = false; // Collapse reciprocal (A->B)+(B->A) pairs into mutualPhrase
};

// ─── Action type → role-aware ActionPhrase ───────────────────────────────────
// Keyed by canonical OStim action names (with third-party pack actions and
// common scene typos included so ActionDatabase::FindActionPhrase always hits).

inline const std::unordered_map<std::string, ActionPhrase> kActionPhrases = {
    // ── Intercourse ──────────────────────────────────────────────────────────
    {"vaginalsex", {
        "{A} thrusts {A_poss} {A_organ} into {T_of} pussy",
        "{T} rides {A_of} {A_organ} in {T_poss} pussy",
        "{T} takes {A_of} {A_organ} into {T_poss} pussy",
        "", "", "",
        "penis", "", ActionRoleTier::Primary
    }},
    {"analsex", {
        "{A} thrusts {A_poss} {A_organ} into {T_of} ass",
        "{T} rides {A_of} {A_organ} in {T_poss} ass",
        "{T} takes {A_of} {A_organ} into {T_poss} ass",
        "", "", "",
        "penis", "", ActionRoleTier::Primary
    }},
    {"tribbing", {
        "{A} grinds {A_poss} pussy against {T_of} pussy",
        "{T} grinds {T_poss} pussy against {A_of} pussy",
        "", "", "",
        "grind their pussies together",
        "", "", ActionRoleTier::Primary, true, false
    }},
    {"vaginaltailsex", {
        "{A} thrusts {A_poss} tail into {T_of} pussy",
        "{T} rides {A_of} tail in {T_poss} pussy",
        "{T} takes {A_of} tail into {T_poss} pussy",
        "", "", "",
        "", "", ActionRoleTier::Primary
    }},
    {"analtailsex", {
        "{A} thrusts {A_poss} tail into {T_of} ass",
        "{T} rides {A_of} tail in {T_poss} ass",
        "{T} takes {A_of} tail into {T_poss} ass",
        "", "", "",
        "", "", ActionRoleTier::Primary
    }},

    // ── Oral ─────────────────────────────────────────────────────────────────
    {"blowjob", {
        "{A} takes {T_of} {T_organ} into {A_poss} mouth and sucks {T_mod_of} {T_shaft}",
        "{T} thrusts {T_poss} {T_organ} into {A_of} mouth",
        "{A} takes {T_of} {T_organ} into {A_poss} mouth",
        "sucking {T_mod_of} {T_organ}", "", "",
        "", "penis", ActionRoleTier::Primary
    }},
    {"deepthroating", {
        "{A} takes {T_of} {T_organ} deep into {A_poss} throat",
        "{T} thrusts {T_poss} {T_organ} deep into {A_of} throat",
        "{A} takes {T_of} {T_organ} deep into {A_poss} throat",
        "taking {T_mod_of} {T_organ} deep into {A_poss} throat", "", "",
        "", "penis", ActionRoleTier::Primary
    }},
    {"penilelicking", {
        "{A} licks along {T_of} {T_organ} with {A_poss} tongue",
        "{T} rubs {T_poss} {T_organ} against {A_of} tongue and mouth",
        "{A} licks {T_of} {T_organ} with {A_poss} tongue",
        "licking {T_mod_of} {T_organ}", "", "",
        "", "penis", ActionRoleTier::Primary
    }},
    {"testicularlicking", {
        "{A} licks and sucks {T_of} {T_organ}",
        "{T} presses {T_poss} {T_organ} against {A_of} mouth and tongue",
        "{A} licks {T_of} {T_organ}",
        "licking {T_mod_of} {T_organ}", "", "",
        "", "testicles", ActionRoleTier::Primary
    }},
    {"vulvallicking", {
        "{A} licks {T_of} pussy with {A_poss} tongue",
        "{T} grinds {T_poss} pussy against {A_of} tongue",
        "{A} licks {T_of} pussy with {A_poss} tongue",
        "licking {T_mod_of} pussy", "", "",
        "", "", ActionRoleTier::Primary
    }},
    {"vulvaleating", {
        "{A} eats {T_of} pussy with {A_poss} mouth",
        "{T} grinds {T_poss} pussy against {A_of} mouth",
        "{A} presses {A_poss} mouth against {T_of} pussy",
        "eating {T_mod_of} pussy", "", "",
        "", "", ActionRoleTier::Primary
    }},
    {"anallicking", {
        "{A} licks {T_of} ass with {A_poss} tongue",
        "{T} presses {T_poss} ass onto {A_of} tongue",
        "{A} licks {T_of} ass with {A_poss} tongue",
        "licking {T_mod_of} ass", "", "",
        "", "", ActionRoleTier::Primary
    }},
    {"rimjob", {
        "{A} presses {A_poss} mouth against {T_of} ass",
        "{T} presses {T_poss} ass down onto {A_of} mouth",
        "{A} presses {A_poss} mouth against {T_of} ass",
        "pressing {A_poss} mouth to {T_mod_of} ass", "", "",
        "", "", ActionRoleTier::Primary
    }},
    {"suckingnipple", {
        "{A} sucks on {T_of} nipple",
        "{T} presses {T_poss} nipple into {A_of} mouth",
        "",
        "sucking {T_mod_of} nipple",
        "{A} sucks on {A_poss} own nipple", "",
        "", "", ActionRoleTier::Secondary
    }},
    {"lickingnipple", {
        "{A} licks {T_of} nipple with {A_poss} tongue",
        "{T} presses {T_poss} nipple against {A_of} tongue",
        "",
        "licking {T_mod_of} nipple",
        "{A} licks {A_poss} own nipple", "",
        "", "", ActionRoleTier::Secondary
    }},

    // ── Manual / body stimulation ────────────────────────────────────────────
    {"handjob", {
        "{A} wraps {A_poss} hand around {T_of} {T_organ} and strokes {T_mod_of} {T_shaft}",
        "{T} thrusts {T_poss} {T_organ} through {A_of} hand",
        "{A} strokes {T_of} {T_organ} with {A_poss} hand",
        "stroking {T_mod_of} {T_organ} with {A_poss} hand",
        "{A} strokes {A_poss} own {T_organ} with {A_poss} hand", "",
        "", "penis", ActionRoleTier::Primary
    }},
    {"boobjob", {
        "{A} presses {A_poss} breasts around {T_of} {T_organ} and slides them along {T_mod_of} {T_shaft}",
        "{T} thrusts {T_poss} {T_organ} between {A_of} breasts",
        "{A} presses {A_poss} breasts around {T_of} {T_organ}",
        "pressing {A_poss} breasts around {T_mod_of} {T_organ}", "", "",
        "", "penis", ActionRoleTier::Primary
    }},
    {"footjob", {
        "{A} strokes {T_of} {T_organ} with {A_poss} feet",
        "{T} thrusts {T_poss} {T_organ} between {A_of} feet",
        "{A} rubs {A_poss} feet along {T_of} {T_organ}",
        "stroking {T_mod_of} {T_organ} with {A_poss} feet", "", "",
        "", "penis", ActionRoleTier::Primary
    }},
    {"thighjob", {
        "{A} squeezes {T_of} {T_organ} between {A_poss} thighs",
        "{T} thrusts {T_poss} {T_organ} between {A_of} thighs",
        "{A} holds {T_of} {T_organ} between {A_poss} thighs",
        "", "", "",
        "", "penis", ActionRoleTier::Primary
    }},
    {"buttjob", {
        "{A} grinds {A_poss} ass against {T_of} {T_organ}",
        "{T} thrusts {T_poss} {T_organ} between {A_of} butt cheeks",
        "{A} presses {A_poss} ass against {T_of} {T_organ}",
        "", "", "",
        "", "penis", ActionRoleTier::Primary
    }},
    {"tailjob", {
        "{A} wraps {A_poss} tail around {T_of} {T_organ} and strokes it",
        "{T} thrusts {T_poss} {T_organ} against {A_of} tail",
        "", "", "", "",
        "", "penis", ActionRoleTier::Primary
    }},

    // ── Fingering / fisting / toying ─────────────────────────────────────────
    {"vaginalfingering", {
        "{A} works {A_poss} fingers into {T_of} pussy",
        "{T} grinds {T_poss} pussy onto {A_of} fingers",
        "{A} pushes {A_poss} fingers into {T_of} pussy",
        "fingering {T_mod_of} pussy",
        "{A} fingers {A_poss} own pussy", "",
        "", "", ActionRoleTier::Primary
    }},
    {"vaginalfisting", {
        "{A} pushes {A_poss} fist into {T_of} pussy",
        "{T} rides {A_of} fist in {T_poss} pussy",
        "", "",
        "{A} fists {A_poss} own pussy", "",
        "", "", ActionRoleTier::Primary
    }},
    {"vaginaltoying", {
        "{A} works a sex toy into {T_of} pussy",
        "{T} rides a sex toy held by {A} in {T_poss} pussy",
        "",
        "working a sex toy into {T_mod_of} pussy",
        "{A} works a sex toy into {A_poss} own pussy", "",
        "", "", ActionRoleTier::Primary
    }},
    {"analfingering", {
        "{A} works {A_poss} fingers into {T_of} ass",
        "{T} presses {T_poss} ass onto {A_of} fingers",
        "{A} pushes {A_poss} fingers into {T_of} ass",
        "fingering {T_mod_of} ass",
        "{A} fingers {A_poss} own ass", "",
        "", "", ActionRoleTier::Primary
    }},
    {"analfisting", {
        "{A} pushes {A_poss} fist into {T_of} ass",
        "{T} rides {A_of} fist in {T_poss} ass",
        "", "",
        "{A} fists {A_poss} own ass", "",
        "", "", ActionRoleTier::Primary
    }},
    {"analtoying", {
        "{A} works a sex toy into {T_of} ass",
        "{T} rides a sex toy held by {A} in {T_poss} ass",
        "",
        "working a sex toy into {T_mod_of} ass",
        "{A} works a sex toy into {A_poss} own ass", "",
        "", "", ActionRoleTier::Primary
    }},
    {"oraltoying", {
        "{A} pushes a sex toy into {T_of} mouth",
        "{T} sucks on a sex toy held by {A}",
        "", "",
        "{A} sucks on a sex toy", "",
        "", "", ActionRoleTier::Primary
    }},

    // ── Rubbing / grinding ───────────────────────────────────────────────────
    {"grindingpenis", {
        "{A} grinds {A_poss} pussy against {T_of} {T_organ}",
        "{T} rubs {T_poss} {T_organ} against {A_of} pussy",
        "", "", "", "",
        "", "penis", ActionRoleTier::Primary
    }},
    {"grindingthigh", {
        "{A} grinds {A_poss} pussy against {T_of} thigh",
        "{T} presses {T_poss} thigh against {A_of} pussy",
        "", "", "", "",
        "", "", ActionRoleTier::Primary
    }},
    {"grindingfoot", {
        "{A} grinds {A_poss} pussy against {T_of} foot",
        "{T} rubs {T_poss} foot against {A_of} pussy",
        "", "", "", "",
        "", "", ActionRoleTier::Primary
    }},
    {"grindingobject", {
        "{A} grinds {A_poss} pussy against an object",
        "", "", "",
        "{A} grinds {A_poss} pussy against an object", "",
        "", "", ActionRoleTier::Primary
    }},
    {"vulvalrubbing", {
        "{A} rubs {T_of} clit with {A_poss} fingers",
        "{T} grinds {T_poss} clit against {A_of} hand",
        "",
        "rubbing {T_mod_of} clit with {A_poss} fingers",
        "{A} rubs {A_poss} own clit with {A_poss} fingers", "",
        "", "", ActionRoleTier::Primary
    }},
    {"rubbingpenisagainstface", {
        "{A} rubs {A_poss} {A_organ} across {T_of} face",
        "{T} rubs {T_poss} face against {A_of} {A_organ}",
        "", "", "", "",
        "penis", "", ActionRoleTier::Primary
    }},

    // ── Groping / kink ───────────────────────────────────────────────────────
    {"gropingbreast", {
        "{A} gropes and squeezes {T_of} breasts",
        "", "",
        "groping {T_mod_of} breasts",
        "{A} gropes {A_poss} own breasts", "",
        "", "", ActionRoleTier::Secondary
    }},
    {"gropingchest", {
        "{A} runs {A_poss} hand{s} over {T_of} chest",
        "", "",
        "running {A_poss} hand{s} over {T_mod_of} chest",
        "{A} runs {A_poss} hand{s} over {A_poss} own chest", "",
        "", "", ActionRoleTier::Secondary
    }},
    {"gropingbutt", {
        "{A} grips and squeezes {T_of} ass",
        "", "",
        "gripping {T_mod_of} ass",
        "{A} grips {A_poss} own ass", "",
        "", "", ActionRoleTier::Secondary
    }},
    {"gropingtesticles", {
        "{A} fondles {T_of} {T_organ}",
        "", "",
        "fondling {T_mod_of} {T_organ}",
        "{A} fondles {A_poss} own {T_organ}", "",
        "", "testicles", ActionRoleTier::Secondary
    }},
    {"oralfingering", {
        "{A} pushes {A_poss} fingers into {T_of} mouth",
        "", "",
        "pushing {A_poss} fingers into {T_mod_of} mouth",
        "{A} sucks on {A_poss} own fingers", "",
        "", "", ActionRoleTier::Secondary
    }},
    {"choking", {
        "{A} grips {T_of} throat, choking {T}",
        "", "",
        "gripping {T_mod_of} throat",
        "", "",
        "", "", ActionRoleTier::Secondary
    }},
    {"spanking", {
        "{A} spanks {T_of} ass with {A_poss} hand",
        "", "",
        "spanking {T_mod_of} ass",
        "{A} spanks {A_poss} own ass", "",
        "", "", ActionRoleTier::Secondary
    }},
    {"breastslapping", {
        "{A} slaps {T_of} breasts with {A_poss} hand",
        "", "",
        "slapping {T_mod_of} breasts",
        "{A} slaps {A_poss} own breasts", "",
        "", "", ActionRoleTier::Secondary
    }},
    {"breastsmothering", {
        "{A} presses {A_poss} breasts over {T_of} face",
        "{T} buries {T_poss} face between {A_of} breasts",
        "",
        "pressing {A_poss} breasts over {T_mod_of} face", "", "",
        "", "", ActionRoleTier::Primary
    }},
    {"buttsmothering", {
        "{A} sits over {T_of} face, pressing {A_poss} ass down onto {T}",
        "{T} buries {T_poss} face against {A_of} ass",
        "",
        "pressing {A_poss} ass onto {T_mod_of} face", "", "",
        "", "", ActionRoleTier::Primary
    }},

    // ── Climax / ejaculation ─────────────────────────────────────────────────
    {"facial", {
        "{A} ejaculates across {T_of} face",
        "", "", "", "{A} ejaculates", "",
        "penis", "", ActionRoleTier::Primary
    }},
    {"cumonbutt", {
        "{A} ejaculates onto {T_of} ass",
        "", "", "", "{A} ejaculates", "",
        "penis", "", ActionRoleTier::Primary
    }},
    {"cumonchest", {
        "{A} ejaculates onto {T_of} chest",
        "", "", "", "{A} ejaculates", "",
        "penis", "", ActionRoleTier::Primary
    }},
    {"cumonvulva", {
        "{A} ejaculates onto {T_of} pussy",
        "", "", "", "{A} ejaculates", "",
        "penis", "", ActionRoleTier::Primary
    }},

    // ── Masturbation (self) ──────────────────────────────────────────────────
    {"malemasturbation", {
        "{A} strokes {A_poss} own {A_organ} with {A_poss} hand",
        "", "",
        "stroking {A_poss} own {A_organ}",
        "{A} strokes {A_poss} own {A_organ} with {A_poss} hand", "",
        "penis", "", ActionRoleTier::Primary
    }},
    {"femalemasturbation", {
        "{A} fingers and rubs {A_poss} own pussy",
        "", "",
        "fingering {A_poss} own pussy",
        "{A} fingers and rubs {A_poss} own pussy", "",
        "", "", ActionRoleTier::Primary
    }},

    // ── Sensual / romantic ───────────────────────────────────────────────────
    {"kissing", {
        "{A} kisses {T} on the lips",
        "", "",
        "kissing {T} on the lips",
        "", "kiss on the lips",
        "", "", ActionRoleTier::Secondary, true, false
    }},
    {"frenchkissing", {
        "{A} kisses {T} deeply with tongues",
        "", "",
        "deeply kissing {T}",
        "", "kiss deeply with tongues",
        "", "", ActionRoleTier::Secondary, true, false
    }},
    {"kissingcheek", {
        "{A} kisses {T_of} cheek",
        "", "",
        "kissing {T_mod_of} cheek", "", "",
        "", "", ActionRoleTier::Secondary
    }},
    {"kissingneck", {
        "{A} kisses {T_of} neck",
        "", "",
        "kissing {T_mod_of} neck", "", "",
        "", "", ActionRoleTier::Secondary
    }},
    {"kissingfoot", {
        "{A} kisses {T_of} foot",
        "", "",
        "kissing {T_mod_of} foot", "", "",
        "", "", ActionRoleTier::Secondary
    }},
    {"kissinghand", {
        "{A} kisses {T_of} hand",
        "", "",
        "kissing {T_mod_of} hand", "", "",
        "", "", ActionRoleTier::Secondary
    }},
    {"hugging", {
        "{A} wraps {A_poss} arm{s} around {T} in a hug",
        "", "",
        "wrapping {A_poss} arm{s} around {T}",
        "", "hold each other in a close embrace",
        "", "", ActionRoleTier::Secondary, false, true
    }},
    {"cuddling", {
        "{A} cuddles close against {T}",
        "", "",
        "cuddling close against {T}",
        "", "cuddle close together",
        "", "", ActionRoleTier::Secondary, false, true
    }},
    {"spooning", {
        "{A} spoons {T} from behind",
        "", "",
        "pressed close behind {T}",
        "", "",
        "", "", ActionRoleTier::Secondary
    }},
    {"vampirebiting", {
        "{A} sinks {A_poss} fangs into {T_of} neck",
        "", "",
        "sinking {A_poss} fangs into {T_mod_of} neck", "", "",
        "", "", ActionRoleTier::Secondary
    }},
    {"pullinghair", {
        "{A} grips and pulls {T_of} hair",
        "", "",
        "pulling {T_mod_of} hair", "", "",
        "", "", ActionRoleTier::Secondary
    }},
    {"pullingtail", {
        "{A} grips and pulls {T_of} tail",
        "", "",
        "pulling {T_mod_of} tail", "", "",
        "", "", ActionRoleTier::Secondary
    }},
    {"massaging", {
        "{A} massages {T}",
        "", "",
        "massaging {T}", "", "",
        "", "", ActionRoleTier::Secondary
    }},
    {"massagingtail", {
        "{A} massages {T_of} tail",
        "", "",
        "massaging {T_mod_of} tail", "", "",
        "", "", ActionRoleTier::Secondary
    }},
    {"breastsliding", {
        "{A} slides {A_poss} breasts across {T_of} body",
        "", "",
        "sliding {A_poss} breasts across {T_mod_of} body", "", "",
        "", "", ActionRoleTier::Secondary
    }},

    // ── Supporting / positional ──────────────────────────────────────────────
    {"holdingarm", {
        "{A} grips {T_of} arm{s}",
        "", "",
        "gripping {T_mod_of} arm{s}", "", "",
        "", "", ActionRoleTier::Supporting
    }},
    {"holdingbody", {
        "{A} holds {T} close",
        "", "",
        "holding {T} tightly",
        "", "hold each other close",
        "", "", ActionRoleTier::Supporting, false, true
    }},
    {"holdingchin", {
        "{A} holds {T_of} chin",
        "", "",
        "holding {T_mod_of} chin", "", "",
        "", "", ActionRoleTier::Supporting
    }},
    {"holdingfoot", {
        "{A} holds {T_of} foot",
        "", "",
        "holding {T_mod_of} foot", "", "",
        "", "", ActionRoleTier::Supporting
    }},
    {"holdinghand", {
        "{A} holds {T_of} hand",
        "", "",
        "holding {T_mod_of} hand",
        "", "hold hands",
        "", "", ActionRoleTier::Supporting, true, false
    }},
    {"holdinghip", {
        "{A} grips {T_of} hip{s}",
        "", "",
        "gripping {T_mod_of} hip{s}", "", "",
        "", "", ActionRoleTier::Supporting
    }},
    {"holdingleg", {
        "{A} holds {T_of} leg{s}",
        "", "",
        "holding {T_mod_of} leg{s}", "", "",
        "", "", ActionRoleTier::Supporting
    }},
    {"holdingneck", {
        "{A} holds {T_of} neck",
        "", "",
        "holding {T_mod_of} neck", "", "",
        "", "", ActionRoleTier::Supporting
    }},
    {"holdinghead", {
        "{A} grips {T_of} head",
        "", "",
        "gripping {T_mod_of} head", "", "",
        "", "", ActionRoleTier::Supporting
    }},
    {"holdingthigh", {
        "{A} grips {T_of} thigh{s}",
        "", "",
        "gripping {T_mod_of} thigh{s}", "", "",
        "", "", ActionRoleTier::Supporting
    }},
    {"pattinghead", {
        "{A} pats {T_of} head",
        "", "",
        "patting {T_mod_of} head", "", "",
        "", "", ActionRoleTier::Supporting
    }},
    {"strokinghead", {
        "{A} strokes {T_of} head",
        "", "",
        "stroking {T_mod_of} head", "", "",
        "", "", ActionRoleTier::Supporting
    }},
    {"strokingtail", {
        "{A} strokes {T_of} tail",
        "", "",
        "stroking {T_mod_of} tail", "", "",
        "", "", ActionRoleTier::Supporting
    }},
    {"leglocking", {
        "{A} wraps {A_poss} legs around {T}",
        "", "",
        "wrapping {A_poss} legs around {T}",
        "", "lock their legs around each other",
        "", "", ActionRoleTier::Supporting, false, true
    }},
    {"mounting", {
        "{A} straddles {T}",
        "", "",
        "straddling {T}", "", "",
        "", "", ActionRoleTier::Supporting
    }},
    {"spectating", {
        "{A} watches {T}",
        "", "",
        "watching {T}", "", "",
        "", "", ActionRoleTier::Supporting
    }},
    {"bathing", {
        "{A} bathes {T}",
        "", "", "",
        "{A} bathes", "",
        "", "", ActionRoleTier::Supporting
    }},
    {"washing", {
        "{A} washes {T}",
        "", "", "",
        "{A} washes {A_refl}", "",
        "", "", ActionRoleTier::Supporting
    }},
    {"dancing", {
        "{A} dances with {T}",
        "", "", "",
        "{A} dances", "",
        "", "", ActionRoleTier::Supporting
    }},
    {"reading", {
        "{A} reads",
        "", "", "",
        "{A} reads", "",
        "", "", ActionRoleTier::Supporting
    }},
    {"ticklingfoot", {
        "{A} tickles {T_of} foot",
        "", "",
        "tickling {T_mod_of} foot", "", "",
        "", "", ActionRoleTier::Supporting
    }},
    {"default", {
        "", "", "", "", "", "", "", "", ActionRoleTier::Silent
    }},

    // ── Common third-party pack actions & known pack typos ───────────────────
    {"teasing", {
        "{A} teases {T}",
        "", "",
        "teasing {T}",
        "{A} poses teasingly", "",
        "", "", ActionRoleTier::Secondary
    }},
    {"sleeping", {
        "{A} sleeps beside {T}",
        "", "", "",
        "{A} sleeps", "",
        "", "", ActionRoleTier::Supporting
    }},
    {"fingerinmouthmasturbation", {
        "{A} sucks {A_poss} fingers while masturbating",
        "", "", "",
        "{A} sucks {A_poss} fingers while masturbating", "",
        "", "", ActionRoleTier::Primary
    }},
    {"3pp_kissfellatio1", {
        "{A} takes {T_of} {T_organ} into {A_poss} mouth and sucks {T_mod_of} {T_shaft}",
        "{T} thrusts {T_poss} {T_organ} into {A_of} mouth",
        "", "", "", "",
        "", "penis", ActionRoleTier::Primary
    }},
    {"3pp_kissfellatio2", {
        "{A} takes {T_of} {T_organ} into {A_poss} mouth and sucks {T_mod_of} {T_shaft}",
        "{T} thrusts {T_poss} {T_organ} into {A_of} mouth",
        "", "", "", "",
        "", "penis", ActionRoleTier::Primary
    }},
    {"3pp_lickingpenis", {
        "{A} licks along {T_of} {T_organ} with {A_poss} tongue",
        "{T} rubs {T_poss} {T_organ} against {A_of} tongue and mouth",
        "", "", "", "",
        "", "penis", ActionRoleTier::Primary
    }},
    {"3pp_cunnilingus", {
        "{A} licks {T_of} pussy with {A_poss} tongue",
        "{T} grinds {T_poss} pussy against {A_of} tongue",
        "", "", "", "",
        "", "", ActionRoleTier::Primary
    }},
    {"3pp_boobjob", {
        "{A} presses {A_poss} breasts around {T_of} {T_organ} and slides them along {T_mod_of} {T_shaft}",
        "{T} thrusts {T_poss} {T_organ} between {A_of} breasts",
        "", "", "", "",
        "", "penis", ActionRoleTier::Primary
    }},
    {"3pp_buttjob", {
        "{A} grinds {A_poss} ass against {T_of} {T_organ}",
        "{T} thrusts {T_poss} {T_organ} between {A_of} butt cheeks",
        "", "", "", "",
        "", "penis", ActionRoleTier::Primary
    }},
    {"3pp_gropingbreast", {
        "{A} gropes and squeezes {T_of} breasts",
        "", "",
        "groping {T_mod_of} breasts", "", "",
        "", "", ActionRoleTier::Secondary
    }},
    {"3pp_gropingbutt", {
        "{A} grips and squeezes {T_of} ass",
        "", "",
        "gripping {T_mod_of} ass", "", "",
        "", "", ActionRoleTier::Secondary
    }},
};

// ─── Pack typo → canonical action type fallback ──────────────────────────────
inline const std::unordered_map<std::string, std::string> kActionTypoAliases = {
    {"holdinleg",      "holdingleg"},
    {"holdinghigh",    "holdingthigh"},
    {"fingeringmouth", "oralfingering"},
};

// ─── Self-directed action set ────────────────────────────────────────────────

inline const std::unordered_set<std::string> kSelfActionTypes = {
    "malemasturbation",
    "femalemasturbation",
    "fingerinmouthmasturbation",
};

// ─── Body part → readable label ──────────────────────────────────────────────

inline const std::unordered_map<std::string, std::string> kBodyPartLabels = {
    {"penis",     "cock"},
    {"vagina",    "pussy"},
    {"anus",      "ass"},
    {"mouth",     "mouth"},
    {"hand",      "hand"},
    {"foot",      "foot"},
    {"breast",    "breasts"},
    {"nipple",    "nipple"},
    {"testicles", "balls"},
    {"inwater",   "water"},
    {"vampire",   "fangs"},
    {"tail",      "tail"},
};

// Priority order used when picking the most descriptive body part from a requirements set.
inline const std::vector<std::string> kBodyPartPriority = {
    "penis", "vagina", "anus", "mouth", "breast", "nipple", "testicles", "hand", "foot", "tail"
};

// ─── Furniture type → { preposition, display name } ──────────────────────────
// Prepositions: "on" for surfaces you sit/lie on, "at" for workstations,
//               "against" for vertical supports.

struct FurniturePhrase { const char* prep; const char* display; };

inline const std::unordered_map<std::string, FurniturePhrase> kFurniturePhrases = {
    {"alchemytable",        {"at",      "an alchemy table"}},
    {"bench",               {"on",      "a bench"}},
    {"chair",               {"on",      "a chair"}},
    {"cookingpot",          {"at",      "a cooking pot"}},
    {"enchantingtable",     {"at",      "an enchanting table"}},
    {"shelf",               {"against", "a shelf"}},
    {"table",               {"on",      "a table"}},
    {"tableleanmarker",     {"against", "a table"}},
    {"tableleanmarkerbbls", {"against", "a table"}},
    {"wall",                {"against", "a wall"}},
    {"wardrobe",            {"against", "a wardrobe"}},
    {"wardrobethick",       {"against", "a wardrobe"}},
    {"wardrobethin",        {"against", "a wardrobe"}},
    {"bed",                 {"on",      "a bed"}},
    {"singlebed",           {"on",      "a bed"}},
    {"doublebed",           {"on",      "a bed"}},
    {"bedroll",             {"on",      "a bedroll"}},
};

// ─── OStimNet intent values ─────────────────────────────────────────────────
// Internal-only: used by PrismaUIManager to populate UI suggestion lists.
inline const std::vector<std::string> kOStimNetIntents = {
    "platonic", "romantic", "lustful", "transactional", "dom", "aggressive"
};

// ─── Sexual action types ─────────────────────────────────────────────────────
// Subset of action types (canonical + aliases) that represent explicitly sexual acts.
// Used by SceneDatabase and ONavGetAllActions to filter sex-relevant actions.
inline const std::unordered_set<std::string> kSexualActionTypes = {
    // intercourse
    "vaginalsex", "analsex", "tribbing", "vaginaltailsex", "analtailsex",
    // oral (canonical + aliases)
    "blowjob", "deepthroating", "deepthroat", "vulvaleating", "cunnilingus",
    "vulvallicking", "lickingvagina", "anallicking", "anilingus", "rimjob",
    "penilelicking", "lickingpenis", "testicularlicking", "lickingtesticles",
    "lickingnipple", "suckingnipple",
    "3pp_kissfellatio1", "3pp_kissfellatio2", "3pp_lickingpenis", "3pp_cunnilingus",
    // manual stimulation
    "handjob", "footjob", "boobjob", "thighjob", "buttjob", "tailjob",
    "3pp_boobjob", "3pp_buttjob",
    // fingering / fisting / toying
    "vaginalfingering", "vaginalfisting", "vaginaltoying",
    "analfingering", "analfisting", "analtoying", "oraltoying",
    // rubbing / grinding
    "grindingpenis", "grindingthigh", "grindingfoot", "grindingobject",
    "vulvalrubbing", "rubbingclitoris", "rubbingpenisagainstface",
    // groping / kink
    "gropingbreast", "gropingbutt", "gropingtesticles", "oralfingering",
    "breastslapping", "3pp_gropingbreast", "3pp_gropingbutt",
    // climax / ejaculation
    "facial", "cumonbutt", "cumonchest", "cumonvulva",
    // masturbation
    "malemasturbation", "femalemasturbation", "fingerinmouthmasturbation",
};

} // namespace OStimNavigatorAPI

namespace OStimNavigator {
    using namespace ::OStimNavigatorAPI;
} // namespace OStimNavigator
