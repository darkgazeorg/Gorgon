#pragma once

#include "../Event.h"
#include "../Layer.h"
#include "../Animation.h"



namespace Gorgon {

    namespace Input {
        class Shortcuts;
    }

    /// Can be used to identify scenes
    using SceneID = int;

    /// Used to denote there is no explicit scene id given to a
    /// scene.
    static constexpr SceneID NoSceneID = -1;
    
    class SceneManager;

    /**
    * This class represents a scene in the game like menu screen
    * in game, post game, pause or different game modes. Scenes
    * can be swapped on the fly and some scenes can be linked to
    * others. Scene class is abstract, it must be derived by
    * other classes in order to work. There are various Scene classes
    * that can be used to base your own scene on.
    */
    class SceneBase : public Animation::Governor {
        friend class SceneManager;
        friend class Input::Shortcuts;
    public:

        /// Empty constructor. After this constructor, the scene
        /// cannot be activated.
        explicit SceneBase(SceneID id = NoSceneID);

        /// Sets the parent layer so that the scene can be activated.
        explicit SceneBase(SceneManager &parent, SceneID id = NoSceneID);

        virtual ~SceneBase() = default;

        /// Whether this scene requires keyboard input.
        virtual bool RequiresKeyInput() const = 0;
        
        /// Activates the current scene
        virtual void Activate() override;

        /// Returns the ID of the current scene
        SceneID GetID() const {
            return id;
        }

        /// Called when the scene receives a key. Can be called from outside
        /// however, when called from outside, the key will not be forwarded
        /// to internal layer system.
        virtual void KeyEvent(Gorgon::Input::Key, float) { }

        /// Returns the parent SceneManager if attached, or nullptr
        SceneManager *GetManager() const {
            return parent;
        }

        /// Returns whether this scene is currently active
        bool IsActive() const {
            return isactive;
        }

        /// Fires whenever activation of this layer is completed.
        /// Will not be fired if the layer is already active and
        /// Activate function is called.
        Gorgon::Event<SceneBase> ActivatedEvent{*this};

        /// Fires whenever deactivation of this layer is completed.
        /// Will not be fired if the layer is already inactive and
        /// Deactivate function is called.
        Gorgon::Event<SceneBase> DeactivatedEvent{*this};

    protected:
        /// Called only for the first time this scene is activated.
        /// Allocate your resources here.
        virtual void first_activation() { }
        
        /// Called after every activation. first_activation will be called
        /// before activate. **Always call the base class implementation at 
        /// the start of your override.**
        virtual void activate() { }

        /// Called *before* deactivation. **Always call the base class implementation at 
        /// the end of your override**.
        virtual void deactivate() { }

        /// Scene should perform its frame based operations in this
        /// function
        virtual void doframe(unsigned int delta) = 0;

        /// Called after the window is resized.
        virtual void resized(const Geometry::Size &newsize) { }
        
        /// This is called after doframe to perform rendering operation.
        /// It is possible to receive render without receiving doframe,
        /// thus they should not be co-dependent.
        virtual void render() = 0;
        
        /// Changes the boundaries of the main layer. You do not need to
        /// call this function directly. Layers are autosized by default.
        void setlayerbounds(const Geometry::Bounds &bounds) {
            main.SetBounds(bounds);
        }


        /// ID of the current scene
        SceneID id;

        /// The parent window for the scene. Unless you are explicitly
        /// requesting a parent, this member could be nullptr.
        SceneManager *parent = nullptr;
        
        /// This is the main layer that will be managed by the scene. It will
        /// be automatically added to the parent layer when the scene is activated.
        /// Any layers that are needed for the scene should be added to this layer.
        Gorgon::Layer  main;


        /// This is intended to be used by different Scene types to manage their own
        /// activation. To get informed about getting activated, override activate
        /// function instead.
        virtual void on_activate() { }

        /// This is intended to be used by different Scene types to manage their own
        /// activation. To get informed about getting activated, override deactivate
        /// function instead.
        virtual void on_deactivate() { }

        /// This is intended to be used by different Scene types to manage their own
        /// sizing. To get informed about getting resized, override resize
        /// function instead.
        virtual void on_resize(const Geometry::Size &newsize) { }


        /// This is intended to be used by different Scene types to manage their 
        /// keyboard handling. To get informed about getting key events, override
        /// KeyEvent instead. This will be called before regular KeyEvent is called
        /// and if returns true, key will not be forwarded to KeyEvent.
        virtual bool key_preview(Gorgon::Input::Key, float) { return false; }


    private:

        void activate_scene();

        void deactivate_scene();
        
        bool isactive = false;
        bool first    = true;
    };

}
