#pragma once

#include "SandboxObject.hpp"

#include <algorithm>

namespace ForgeSim::Sandbox
{
    enum class ModelLinkStatus { Local, Linked, Overridden, Detached, Missing, Incompatible };

    [[nodiscard]] inline ModelLinkStatus GetModelLinkStatus(const SandboxObject& object, bool sourceAvailable)
    {
        if (object.modelPath.empty() || object.modelPath == BuiltinCubeReference ||
            object.modelPath == EmptyGroupReference) return ModelLinkStatus::Local;
        if (!sourceAvailable) return ModelLinkStatus::Missing;
        if (object.unresolvedSourceOverrides) return ModelLinkStatus::Incompatible;
        if (object.detachedModel) return ModelLinkStatus::Detached;
        const bool nodeAdjusted = std::ranges::any_of(object.nodeOverrides, [](const auto& entry) {
            return !IsIdentityNodeAdjustment(entry.second);
        });
        const bool displaced = std::ranges::any_of(object.displacement, [](const auto& entry) {
            return entry.second.enabled && entry.second.scale != 0.0f;
        });
        return nodeAdjusted || displaced || !object.nodeOverrides.SuppressedNodes().empty() ? ModelLinkStatus::Overridden : ModelLinkStatus::Linked;
    }

    [[nodiscard]] inline const char* ModelLinkLabel(ModelLinkStatus status)
    {
        switch (status)
        {
        case ModelLinkStatus::Linked: return "Linked";
        case ModelLinkStatus::Overridden: return "Linked + overrides";
        case ModelLinkStatus::Detached: return "Detached";
        case ModelLinkStatus::Missing: return "Missing source";
        case ModelLinkStatus::Incompatible: return "Incompatible overrides";
        default: return "Local";
        }
    }
}
