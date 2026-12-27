#pragma once
#include"../Object.h"
namespace Gorgon::Gaming::ECS{

    /// @brief CRTP base for scripts. There are no virtual functions: ScriptPool<Derived> calls the
    /// hooks directly on Derived. To implement a hook, declare a public function with the same name
    /// and parameters in your script; hooks you do not declare fall back to the empty ones here.
    ///
    /// @code
    /// class Player : public Gorgon::ECS::Script<Player>{
    ///     public:
    ///     using Script::Script;
    ///     void active(){ ... }
    ///     void frame(unsigned int dt){ ... }
    /// };
    ///
    /// object.AddScript<Player>();
    /// @endcode
    ///
    /// @warning Do not mark hooks as override. A misspelled hook name will silently not be called.
    template<class Derived>
    class Script{
    protected:
        /// Object that this script is attached to.
        Gorgon::Gaming::Object object; 
        /// Scene that contains the object.
        Gorgon::Gaming::Scene& scene;

        /// Not virtual, therefore scripts cannot be deleted through their base
        ~Script()=default;
    public:
        /// Called by the pool, use Object::AddScript to create scripts.
        Script(Gorgon::Gaming::Scene& scene,Entity e):object(&scene,e),scene(scene){}

        /// Scripts cannot be copied.
        Script(const Script&)=delete;
        Script& operator=(const Script&)=delete;

        /// Called once, at the end of the frame that the script is added
        void active(){}
        /// Called every frame
        void frame(unsigned int dt){}
        /// Called every render, after the components are drawn
        void render(){}
        /// Called before the script is removed along with its entity
        void destroyed(){}
    };
};
