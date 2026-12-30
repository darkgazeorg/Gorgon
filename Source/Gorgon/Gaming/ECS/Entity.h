#pragma once
#include<cstdint>

namespace Gorgon::Gaming::ECS{

    /// Lightweight handle that identifies an entity.
    /// - same <entity_id-generation_id> combination cannot be used again ,
    /// - generation id important for not using same entity after destoying entity         
    class Entity{
        public:
        /// Index of the entity, reused after the entity is destroyed.
        uint32_t id;
    
        /// Incremented when the entity is destroyed, detects outdated handles.
        /// - EntityAllocator allocates destroyed entity id with a different generation id each time, so we can use same id over and over again with different generation ids  
        uint32_t generation;
    };
    
};