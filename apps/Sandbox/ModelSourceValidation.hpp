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
        const bool hasOverrides = !object.nodeOverrides.empty() || !object.displacement.empty();
        const bool compatible = object.sourceRevision == asset.sourceRevision ||
            (object.sourceRevision && object.sourceBindingRevision &&
                object.sourceBindingRevision == asset.sourceBindingRevision);
        const bool verified = compatible &&
            std::ranges::all_of(object.nodeOverrides, [&](const auto& entry) {
                return nodes.Find(entry.first) != nullptr;
            }) &&
            std::ranges::all_of(object.nodeOverrides.SuppressedNodes(), [&](const auto index) {
                return nodes.Find(index) != nullptr;
            }) &&
            std::ranges::all_of(object.displacement, [&](const auto& entry) {
                return entry.first < asset.materials.size() &&
                    (!entry.second.imageIndex || *entry.second.imageIndex < asset.textureResources.imageSources.size());
            });
        if (!hasOverrides || verified)
        {
            object.sourceRevision = asset.sourceRevision;
            object.sourceBindingRevision = asset.sourceBindingRevision;
            return false;
        }

        object.unresolvedSourceOverrides.emplace(UnresolvedSourceOverrides{
            std::exchange(object.nodeOverrides, {}), std::exchange(object.displacement, {})});
        return true;
    }
}
