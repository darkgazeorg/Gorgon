#include"ScriptPool.h"
namespace Gorgon::Gaming::ECS{

    // Scripts can add new script types while running, which may reallocate pools. Therefore,
    // loops use indices and no reference to an entry is kept during a call. Pools that are added
    // during the loop only have pending scripts.

    void ScriptManager::Remove(const Entity& e){
        for(size_t i=0;i<pools.size();i++){
            pools[i].remove(pools[i].pool.get(),e);
        }
    }
    void ScriptManager::RunStage(ScriptStage stage,unsigned int dt){
        for(size_t i=0;i<pools.size();i++){
            pools[i].runStage(pools[i].pool.get(),stage,dt);
        }
    }
    void ScriptManager::Step(){
        //pools that are created by active() should wait for the next step like other pending scripts
        size_t count=pools.size();
        for(size_t i=0;i<count;i++){
            pools[i].step(pools[i].pool.get());
        }
    }
};
