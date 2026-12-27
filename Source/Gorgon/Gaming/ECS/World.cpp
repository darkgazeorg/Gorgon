#include"World.h"
namespace Gorgon::Gaming::ECS{

    void World::FlushEntities(){
        for (size_t i=0; i<toDestroy.size();i++)
        {
            Entity e=toDestroy[i];//copied, scripts can destroy other entities in destroyed()
            if(!entityAllocator.isValid(e))continue;
            //scripts are removed first so that destroyed() can still use the components
            scripts.Remove(e);
            for (auto& pool:componentPools)
            {
                if(pool) pool->Remove(e);
            }
            //should be the last, after this point id can be reused
            entityAllocator.Remove(e);
        }
        toDestroy.clear();
    }
    void World::RemoveEntity(const Entity& e){
        toDestroy.push_back(e);
    }
    bool World::IsDestroying(const Entity& e) const{
        for(auto& d:toDestroy){
            if(d.id==e.id && d.generation==e.generation) return true;
        }
        return false;
    }
    Entity World::CreateEntity(){
        return entityAllocator.Create();
    }
    void World::Step(unsigned int delta){
        scripts.Step();
        FlushEntities();
    }
    bool World::Has(const Entity& e){
        if(!entityAllocator.isValid(e)) return false;
        return true;
    }
    void World::RunScriptStage(ScriptStage stage,unsigned int dt){
        scripts.RunStage(stage,dt);
    }
};