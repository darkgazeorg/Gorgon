#include"EntityAllocator.h"
namespace Gorgon::Gaming::ECS{

    Entity EntityAllocator::Create(){
        //reuse the last freed id
        if(freeIds.size()>0){
            size_t entityId=freeIds.back();
            freeIds.pop_back();
            Entity e=Entity{static_cast<uint32_t>(entityId),generations[entityId]};
            return e;
        }
        Entity e=Entity{static_cast<uint32_t>(generations.size()),0};
        generations.resize(generations.size()+1);
        return e;
    }
    void EntityAllocator::Remove(const Entity& e){
        if(!isValid(e)) return;
        //outdates the existing handles
        ++generations[e.id];
        freeIds.push_back(e.id);
    }
    bool EntityAllocator::isValid(const Entity& e) const{
        return e.id<generations.size() && generations[e.id] == e.generation; 
    } 
};