#pragma once

#include "PCH.h"
#include "SceneDatabase.h"
#include <string>

namespace OStimNavigator {

    // Builds a natural-language scene description from a SceneData.
    // Actor references use the template form {{scenedata.actors.N}}.
    //
    // threadID: the OStim thread to fetch live actors from for sex/pronoun,
    //           strapon/futa organ resolution, and active furniture detection
    //           (pass UINT32_MAX for offline generation).
    std::string BuildSceneDescription(const SceneData& scene, uint32_t threadID);

    // Replaces {{scenedata.actors.N}} placeholders with "Actor N" and normalizes
    // line breaks and redundant whitespace into clean prose suitable for embeddings.
    std::string NormalizeActorPlaceholders(const std::string& text);

    // Builds an offline natural-language scene description for RAG indexing when no
    // custom animation description exists. Uses scene.furnitureType, plain body
    // geometry (no OStim position jargon), actor postures, role-aware actions
    // (actor/target/performer), and "Actor N" slot labels.
    std::string BuildIndexableSceneDescription(const SceneData& scene);

}
