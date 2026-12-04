#pragma once

#include "ModelNodeQuery.hpp"
#include "SandboxObject.hpp"

#include <algorithm>
#include <utility>

namespace ForgeSim::Sandbox
{
    // Called while staging model resources, before any subsystem sees overrides.
    // Local built-in geometry has no external source revision.
    inline bool ValidateSourceOverrides(SandboxObject& object, const Assets::SceneAsset& asset,
        const ModelNodeQuery& nodes)
    {
        if (!asset.sourceRevision || object.unresolvedSourceOverrides) return false;
        if (object.nodeOverrides.empty() && object.displacement.empty())
        {
            object.sourceRevision = asset.sourceRevision;
            return false;
        }

        const bool verified = object.sourceRevision == asset.sourceRevision &&
            std::ranges::all_of(object.nodeOverrides, [&](const auto& entry) {
                return nodes.Find(entry.first) != nullptr;
            }) &&
            std::ranges::all_of(object.displacement, [&](const auto& entry) {
                return entry.first < asset.materials.size() &&
                    (!entry.second.imageIndex || *entry.second.imageIndex < asset.textureResources.imageSources.size());
            });
        if (verified) return false;

        object.unresolvedSourceOverrides.emplace(UnresolvedSourceOverrides{
            std::exchange(object.nodeOverrides, {}), std::exchange(object.displacement, {})});
        return true;
    }
}
