#pragma once
#include"Entity.h"
#include<algorithm>
#include<vector>
#include<memory>
#include<cstdint>
#include<type_traits>

namespace Gorgon::Gaming{
    class Scene;
}

namespace Gorgon::Gaming::ECS{

    template<class Derived>
    class Script;

    /// Hooks that can be run on all scripts.
    enum class ScriptStage{
        /// Script::active
        ACTIVE=0,
        /// Script::frame
        FRAME,
        /// Script::render
        RENDER,
        /// Script::destroyed
        DESTROYED
    };

    /// @brief Holds every script of a single type. Since the type is known, hooks are called
    /// directly and can be inlined.
    /// @tparam T is a script class derived from Script<T>
    template<class T>
    class ScriptPool{
        static_assert(std::is_base_of_v<Script<T>,T>,"T should be derived from Script<T>");
        public:
            /// Scene that is passed to the scripts.
            Gorgon::Gaming::Scene& scene;
            /// @brief has 1 to 1 relation with ownerIds. Scripts are allocated separately so that
            /// pointers to them stay valid while other scripts are added or removed
            std::vector<std::unique_ptr<T>> dense;
            /// @brief has 1 to 1 relation with dense
            std::vector<uint32_t> ownerIds;
            /// @brief maps entity id to index inside of dense/ownerIds pair , otherwise UINT32_MAX
            std::vector<uint32_t> sparse;
            /// @brief scripts that will be activated in the next Step
            std::vector<std::pair<std::unique_ptr<T>,Entity>> pending;

            /// Creates an empty pool for the given scene.
            ScriptPool(Gorgon::Gaming::Scene& scene):scene(scene){}

            /// Creates a script for the entity, ignored if it already has one. Activated in the next Step.
            void Add(const Entity& e){
                if(Has(e) || IsPending(e)) return;
                auto script=std::make_unique<T>(scene,e);
                pending.emplace_back(std::move(script),e);
            }
            /// Returns the active script of the entity or nullptr.
            T* Get(const Entity& e){
                if(!Has(e)) return nullptr;
                return dense[sparse[e.id]].get();
            }
            /// Returns whether the entity has an active script.
            bool Has(const Entity& e) const{
                return e.id<sparse.size() && sparse[e.id]!=UINT32_MAX;
            }
            /// Returns whether the entity has a script waiting for activation.
            bool IsPending(const Entity& e) const{
                return std::any_of(pending.begin(),pending.end(),[&](const auto& p){return p.second.id==e.id;});
            }
            /// Calls destroyed and removes the script. Pending scripts are dropped silently.
            void Remove(const Entity& e){
                pending.erase(
                    std::remove_if(pending.begin(),pending.end(),[&](const auto& p){return p.second.id==e.id;}),
                    pending.end()
                );
                if(!Has(e)) return;
                dense[sparse[e.id]]->destroyed();

                uint32_t idx=sparse[e.id];
                uint32_t lastIdx=static_cast<uint32_t>(dense.size()-1);
                if(idx!=lastIdx){
                    uint32_t movedId=ownerIds[lastIdx];
                    dense[idx]=std::move(dense[lastIdx]);
                    ownerIds[idx]=movedId;
                    sparse[movedId]=idx;
                }
                dense.pop_back();
                ownerIds.pop_back();
                sparse[e.id]=UINT32_MAX;
            }
            /// Calls the hook of the given stage on every active script.
            void RunStage(ScriptStage stage,unsigned int dt){
                switch(stage){
                    case ScriptStage::ACTIVE:      for(auto& s:dense) s->active();      break;
                    case ScriptStage::FRAME:       for(auto& s:dense) s->frame(dt);     break;
                    case ScriptStage::RENDER:      for(auto& s:dense) s->render();      break;
                    case ScriptStage::DESTROYED:   for(auto& s:dense) s->destroyed();   break;
                }
            }
            /// @brief Moves pending scripts to the pool and activates them
            void Step(){
                size_t first=dense.size();
                for(auto& [script,e]: pending){
                    if(sparse.size()<=e.id){
                        sparse.resize(e.id+1,UINT32_MAX);
                    }
                    sparse[e.id]=static_cast<uint32_t>(dense.size());
                    dense.push_back(std::move(script));
                    ownerIds.push_back(e.id);
                }
                pending.clear();
                //scripts that are added by active() go to pending, they will be activated in the next step
                for(size_t i=first;i<dense.size();i++){
                    dense[i]->active();
                }
            }
    };

    /// @brief Manages one ScriptPool for each script type. Pool types are erased using plain function
    /// pointers, so there is one indirect call for each pool, not for each script.
    class ScriptManager{
        private:
            /// Type erased pool along with its operations.
            struct PoolEntry{
                const void* type;
                std::unique_ptr<void,void(*)(void*)> pool;
                void (*remove)(void*,const Entity&);
                void (*runStage)(void*,ScriptStage,unsigned int);
                void (*step)(void*);
            };

            /// Scene that is passed to the pools.
            Gorgon::Gaming::Scene& scene;
            /// Pools in creation order.
            std::vector<PoolEntry> pools;

            /// Address of the tag is unique for each script type
            template<class T>
            static const void* typeTag(){
                static char tag;
                return &tag;
            }

            /// Returns the pool of the script type, creates it if necessary.
            template<class T>
            ScriptPool<T>& getOrCreatePool(){
                if(auto* pool=GetPool<T>()) return *pool;
                auto* pool=new ScriptPool<T>(scene);
                std::unique_ptr<void,void(*)(void*)> owner(pool,[](void* p){delete static_cast<ScriptPool<T>*>(p);});
                pools.push_back(PoolEntry{
                    typeTag<T>(),
                    std::move(owner),
                    [](void* p,const Entity& e){static_cast<ScriptPool<T>*>(p)->Remove(e);},
                    [](void* p,ScriptStage stage,unsigned int dt){static_cast<ScriptPool<T>*>(p)->RunStage(stage,dt);},
                    [](void* p){static_cast<ScriptPool<T>*>(p)->Step();}
                });
                return *pool;
            }
        public:
            /// Creates a manager without any pools.
            ScriptManager(Gorgon::Gaming::Scene& scene):scene(scene){}

            /// @brief Returns the pool of the given script type, nullptr if it is never added
            template<class T>
            ScriptPool<T>* GetPool(){
                for(auto& entry:pools){
                    if(entry.type==typeTag<T>()) return static_cast<ScriptPool<T>*>(entry.pool.get());
                }
                return nullptr;
            }
            /// Adds a script of the given type to the entity.
            template<class T>
            void Add(const Entity& e){
                getOrCreatePool<T>().Add(e);
            }
            /// @brief Returns the script of the entity, nullptr if it does not exist or not activated yet
            template<class T>
            T* Get(const Entity& e){
                auto* pool=GetPool<T>();
                return pool ? pool->Get(e) : nullptr;
            }

            /// @brief Removes all scripts of the entity
            void Remove(const Entity& e);
            /// @brief Pools run in the order their script type is first added
            void RunStage(ScriptStage stage,unsigned int dt);
            /// Activates the pending scripts of all pools.
            void Step();
    };
};
