#pragma once

#include <cstdint>
#include <glm/mat4x4.hpp>
#include <span>
#include <stdexcept>
#include <unordered_map>
#include <vector>

namespace ForgeSim::Sandbox
{
    template<class Scene, class Id>
    [[nodiscard]] bool HasSceneAncestor(const Scene& scene, Id object, Id ancestor)
    {
        for (auto* current = scene.FindObject(object); current && current->parentId;)
        {
            if (*current->parentId == ancestor) return true;
            current = scene.FindObject(*current->parentId);
        }
        return false;
    }

    template<class Scene, class Id>
    [[nodiscard]] bool IsSceneParentCandidate(const Scene& scene, std::span<const Id> selected, Id parent)
    {
        for (const auto id : selected)
            if (id == parent || HasSceneAncestor(scene, parent, id)) return false;
        return true;
    }

    // Visit each object after its parent. Explicit traversal also bounds stack
    // usage when reading deeply nested or malformed scene files.
    template<class Object, class Visit>
    void VisitSceneParents(std::span<Object> objects, Visit visit)
    {
        std::unordered_map<std::uint64_t, std::size_t> indices;
        indices.reserve(objects.size());
        for (std::size_t i = 0; i < objects.size(); ++i)
            indices.emplace(objects[i].id, i);
        std::vector<unsigned char> state(objects.size());
        std::vector<std::size_t> chain;
        for (std::size_t start = 0; start < objects.size(); ++start)
        {
            if (state[start] == 2) continue;
            auto index = start;
            while (state[index] != 2)
            {
                if (state[index] == 1) throw std::invalid_argument("Scene object parenting contains a cycle.");
                state[index] = 1;
                chain.push_back(index);
                if (!objects[index].parentId) break;
                const auto parent = indices.find(*objects[index].parentId);
                if (parent == indices.end()) throw std::invalid_argument("Scene object references a missing parent.");
                index = parent->second;
            }
            for (auto it = chain.rbegin(); it != chain.rend(); ++it)
            {
                auto& object = objects[*it];
                visit(object, object.parentId ? &objects[indices.at(*object.parentId)] : nullptr);
                state[*it] = 2;
            }
            chain.clear();
        }
    }

    template<class Object>
    void RefreshSceneObjectTransforms(std::span<Object> objects)
    {
        VisitSceneParents(objects, [](auto& object, const auto* parent)
        {
            object.parentWorld = parent ? parent->WorldMatrix() : glm::mat4{1.0f};
        });
    }
}
