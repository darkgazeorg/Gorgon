#pragma once

#include<vector>
#include<cstdint>
#include"Entity.h"

namespace Gorgon::Gaming::ECS{

    /// Creates entities and recycles the ids of the removed ones.
    class EntityAllocator
    {
        protected:
            std::vector<uint32_t> generations;// id -> generation
            std::vector<uint32_t> freeIds;//ids that are freed before

        public:
            /// Creates a new entity, reuses a free id if there is any.
            Entity Create();
            /// Invalidates the entity and frees its id.
            void Remove(const Entity& e);
            /// Returns whether the entity is still alive.
            bool isValid(const Entity& e) const;
            /// @brief Returns the entity that currently owns the given id
            Entity Get(uint32_t id) const{return Entity{id,generations[id]};}
    };
};