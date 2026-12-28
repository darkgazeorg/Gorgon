#pragma once
#include"ECS/Entity.h"
#include"WorldLayer.h"
#include<forward_list>
#include<iterator>
#include<string>
#include<stdexcept>
#include<type_traits>

namespace Gorgon::Gaming{

    /// Easy to use handle for an entity in a scene. Copies refer to the same entity.
    class Object
    {
        private:
        /// Entity that this object refers to.
        ECS::Entity e;
        /// Scene that contains the entity.
        WorldLayer* layer;
        /// User defined tag, stored only in this handle.
        std::string tag;
        /// Active state, stored only in this handle and not used yet.
        bool isActive=true;
        public:
        
        WorldLayer* GetLayer(){return layer;}

        /// Destroys the entity at the end of the frame.
        void Destroy(){layer->RemoveEntity(e);}
        /// Sets the active state. It has no effect on the entity yet.
        void SetActive(bool active){isActive=active;}
        /// Sets the tag of this handle.
        void SetTag(const std::string& tag){this->tag=tag;}
        /// Returns the tag of this handle.
        std::string GetTag() const{return tag;}
        
        /// Wraps an existing entity. Throws if the scene or the entity is invalid.
        Object(Gorgon::Gaming::WorldLayer* layer, ECS::Entity e):e(e),layer(layer){
            if(!layer) throw std::runtime_error("Invalid layer reference to object!");
            if(!layer->Has(e)) throw std::runtime_error("Invalid entity to object!");
        }
        /// Creates a new entity in the scene. Throws if the scene is nullptr.
        Object(Gorgon::Gaming::WorldLayer* layer):layer(layer){
            if(!layer) throw std::runtime_error("Invalid layer reference to object!");
            e=layer->CreateEntity();
        }
        /// Adds a script, it is activated at the end of the frame.
        template<class T>
        void AddScript(){
            if(layer->GetScript<T>(e)!=nullptr) return;
            layer->AddScript<T>(e);
        }
        /// Returns the script, nullptr if it does not exist or not activated yet.
        template<class T>
        T* GetScript(){
            return layer->GetScript<T>(e);
        }
        
        /// Returns the component or nullptr. Do not store the pointer, components can be moved.
        template<class T>
        T* GetComponent(){
            if(!layer->Has(e)) return nullptr;
            return layer->GetComponent<T>(e);
        }
        /// Returns whether the object has the component.
        template<class T>
        bool HasComponent(){
            return GetComponent<T>()!=nullptr;
        }
        /// Adds a copy of the component, throws if the object already has one.
        template<class T>
        void AddComponent(const T& component){
            if(!layer->Has(e)) return;
            layer->AddComponent<T>(e,component);
        }
        /// Adds the component by moving, throws if the object already has one.
        template<class T, class = std::enable_if_t<!std::is_lvalue_reference_v<T>>>
        void AddComponent(T&& component){
            if(!layer->Has(e)) return;
            layer->AddComponent<T>(e,std::forward<T>(component));
        }
    };
    
};