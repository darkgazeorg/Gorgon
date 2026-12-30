#pragma once
#include"EntityAllocator.h"
#include"ScriptPool.h"
#include"Pool.h"
#include<memory>
#include<tuple>
#include<iostream>
#include<climits>
#include<type_traits>


namespace Gorgon::Gaming::ECS{

    /// @brief this is for managing pool types with indices
    inline size_t __counter__=0;
    template<class T>
    size_t TypeId(){
        static size_t typeIndex=__counter__++;
        return typeIndex;
    }   



    /// @brief low level ecs class that manages entities and component pools 
    class World{
        public:
            /// Creates an empty world for the given layer, layer is passed to the scripts.
            World(WorldLayer& layer):scripts(layer){}
            /// Creates an entity without any components.
            Entity CreateEntity();
            /// Marks the entity to be destroyed in the next flush.
            void RemoveEntity(const Entity& e);
            /// Destroys the marked entities with their scripts and components.
            void FlushEntities();
            /// @brief whether the entity will be destroyed in the next flush
            bool IsDestroying(const Entity& e) const;


            /// Adds a script to the entity, one script of each type is allowed.
            template<class T>
            void AddScript(const Entity& e){
                //id of a destroyed entity is reused, script should not be left to the next owner
                if(!Has(e) || IsDestroying(e)) return;
                scripts.Add<T>(e);
            }
            /// Returns the script of the entity or nullptr.
            template<class T>
            T* GetScript(const Entity& e){
                if(!Has(e)) return nullptr;
                return scripts.Get<T>(e);
            }
            //Component Mechanics
            /// Creates the pool of the component type if it does not exist.
            template<class T>
            void RegisterPool(){
                size_t id=TypeId<Pool<T>>();
                if(id>=componentPools.size()) componentPools.resize(id+1);
                if(!componentPools[id]) componentPools[id]=std::make_unique<Pool<T>>();
            }
            
            /// Returns the pool of the component type or nullptr.
            template<class T>
            Pool<T>* GetPool(){
                size_t id=TypeId<Pool<T>>();
                if(id>=componentPools.size()) return nullptr;
                return static_cast<Pool<T>*>(componentPools[id].get());
            } 

            /// Copies the component to the entity, throws if it already has one.
            template<class T>
            void AddComponent(const Entity& e,const T& component){
                if(!entityAllocator.isValid(e)){
                    std::cerr<<"\nInvalid Entity : "<<e.id;
                    return;
                }
                //check whether our pool has T type of IPool or not here 
                if(!GetPool<T>()){
                    RegisterPool<T>();
                }
                //lets assume we have it for now
                Pool<T>* pool=GetPool<T>();
                if(!pool) return;
                pool->Add(e,component);
            }
            /// Moves the component to the entity, throws if it already has one.
            template<class T, class = std::enable_if_t<!std::is_lvalue_reference_v<T>>>
            void AddComponent(const Entity& e,T&& component){
                if(!entityAllocator.isValid(e)){
                    std::cerr<<"\nInvalid Entity : "<<e.id;
                    return;
                }
                //check whether our pool has T type of IPool or not here 
                if(!GetPool<T>()){
                    RegisterPool<T>();
                }
                //lets assume we have it for now
                Pool<T>* pool=GetPool<T>();
                if(!pool) return;
                pool->Add(e,std::forward<T>(component));
            }

            /// Returns the component or nullptr. Do not store the pointer, pools can move components.
            template<class T> 
            T* GetComponent(const Entity& e){
                if(!Has(e)) return nullptr;
                Pool<T>* pool=GetPool<T>();
                if(!pool) return nullptr;
                if(!pool->Has(e)) return nullptr;
                return pool->Get(e);
            }
            
            /// Returns whether the entity is alive.
            bool Has(const Entity& e);
            /// Calls the hook of the given stage on every script.
            void RunScriptStage(ScriptStage stage=ScriptStage::ACTIVE,unsigned int dt=0);

            /// Calls f for each entity that has all of the given components. f takes references to the
            /// components, optionally preceded by the entity. Do not add or remove these components in f.
            template<class... Ts, class F>
            void Each(F&& f) {
                static_assert(sizeof...(Ts) > 0, "Each wants at least one element!");

                auto pools = std::make_tuple(GetPool<std::remove_cv_t<Ts>>()...);

                if (std::apply([](auto*... p) { return ((p == nullptr) || ...); }, pools))
                    return;

                const std::vector<uint32_t>* lead = nullptr;
                size_t best = SIZE_MAX;
                std::apply([&](auto*... p) {
                    ((p->size() < best ? (best = p->size(), lead = &p->ownerIds) : lead), ...);
                }, pools);

                std::vector<uint32_t> list = *lead;

                for (uint32_t id : list) {
                    Entity e=entityAllocator.Get(id);

                    if (!std::apply([&](auto*... p) { return (p->Has(e) && ...); }, pools))
                        continue;

                    std::apply([&](auto*... p) {
                        if constexpr (std::is_invocable_v<F&, const Entity&, Ts&...>)
                            f(e, p->dense[p->sparse[id]]...);
                        else
                            f(p->dense[p->sparse[id]]...);
                    }, pools);
                }
            }
            /// Activates pending scripts, then destroys the marked entities.
            void Step(unsigned int delta);
            protected:
            /// Creates and validates entities.
            EntityAllocator entityAllocator;
            /// @brief indexed by TypeId. Type ids are shared between worlds, therefore it can contain
            /// nullptr for the component types that are not used in this world
            std::vector<std::unique_ptr<BasePool>> componentPools;
            /// Manages scripts of all types.
            ScriptManager scripts;
            /// Entities that will be destroyed in the next flush.
            std::vector<Entity> toDestroy;
            
    };
};