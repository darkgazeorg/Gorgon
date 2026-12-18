#pragma once

#include "../Event.h"
#include "../ConsumableEvent.h"
#include "../Layer.h"
#include "../Animation.h"
#include "../Input/MouseBlocker.h"
#include <vector>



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

        virtual ~SceneBase();

        /// Whether this scene requires keyboard input.
        virtual bool RequiresKeyInput() const = 0;
        
        /// Activates the current scene
        virtual void Activate() override;

        /// Returns the ID of the current scene
        SceneID GetID() const {
            return id;
        }

        /// Returns the parent SceneManager if attached, or nullptr
        SceneManager *GetManager() const {
            return parent;
        }

        /// Returns whether this scene is currently active
        bool IsActive() const {
            return isactive;
        }

        /// Dispatches a key event to the scene.
        bool DispatchKey(Gorgon::Input::Key key, float pressed);

        /// Dispatches a character event to the scene.
        bool DispatchChar(Char c);

        /// Fires whenever activation of this layer is completed.
        /// Will not be fired if the layer is already active and
        /// Activate function is called.
        Gorgon::Event<SceneBase> ActivatedEvent{*this};

        /// Fires whenever deactivation of this layer is completed.
        /// Will not be fired if the layer is already inactive and
        /// Deactivate function is called.
        Gorgon::Event<SceneBase> DeactivatedEvent{*this};

    protected:

        /// Stores underlying scene information. Use RegisterUnderlyingScene
        /// to register a scene to be displayed under this scene. This is useful
        /// for displaying a menu over a game scene, or a pause screen over a game scene.
        struct UnderlyingScene {
            /// The ID of the underlying scene.
            SceneID id;

            /// If true, the underlying scene will be rendered every frame. 
            /// If false, the underlying scene will be frozen and its contents from the
            /// last frame will be displayed.
            bool render = false;

            /// If true, when the scene is resized, underlying scene will also receive
            /// resize event. After resize event, it will also receive a single render
            /// event, even if render is false.
            bool resize = true;
        };

        /// Called only for the first time this scene is activated.
        /// Allocate your resources here. First activation is called before activate.
        virtual void first_activation() { }
        
        /// Called after every activation. first_activation will be called
        /// before activate.
        virtual void activate() { }

        /// Called *before* deactivation.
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
        
        /// Called when the scene receives a key. Override this function to handle
        /// keyboard input. To dispatch a key event from outside the scene through
        /// internal layers (such as UI), call DispatchKey instead.
        virtual void keyevent(Gorgon::Input::Key, float) { }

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
        /// activation mechanism. To get informed about getting activated, override activate
        /// function instead.
        virtual void on_activate() { }

        /// This is intended to be used by different Scene types to manage their own
        /// activation mechanism. To get informed about getting deactivated, override deactivate
        /// function instead.
        virtual void on_deactivate() { }

        /// This is intended to be used by different Scene types to manage their own
        /// sizing. To get informed about getting resized, override resized
        /// function instead.
        virtual void on_resized(const Geometry::Size &newsize) { }

        /// This is intended to be used by different Scene types to manage their 
        /// keyboard handling. To get informed about getting key events, override
        /// keyevent instead. This will be called before regular keyevent is called
        /// and if returns true, key will not be forwarded to keyevent.
        virtual bool key_preview(Gorgon::Input::Key, float) { return false; }

        /// This is intended to be used by different Scene types to handle character
        /// input (e.g., forwarding to UI widgets).
        virtual bool char_preview(Char) { return false; }

        /// Registers an underlying scene that will be displayed under this scene.
        /// Can be called at any time; if the scene is currently active, the underlying
        /// scene will be displayed immediately. If the scene is already registered, its
        /// render and resize flags will be updated. You can promote this function to
        /// public if you want to register underlying scenes from outside the scene.
        void RegisterUnderlyingScene(SceneID id, bool render = false, bool resize = true);

        /// Removes an underlying scene that is displayed under this scene. Takes effect
        /// immediately if the scene is active. You can promote this function to public
        /// if you want to remove underlying scenes from outside the scene.
        void UnregisterUnderlyingScene(SceneID id);

        /// Returns whether the scene has an underlying scene with the given ID.
        bool HasUnderlyingScene(SceneID id) const;

        /// Returns the underlying scene with the given ID. Throws if not found.
        UnderlyingScene &GetUnderlyingScene(SceneID id);

        /// Stores underlying scenes that will be displayed under this scene.
        /// Prefer to use RegisterUnderlyingScene and UnregisterUnderlyingScene
        /// functions to manage underlying scenes.
        std::vector<UnderlyingScene> underlying_scenes;


    private:

        void activate_scene();

        void deactivate_scene();

        void reconstruct_layers();

        //called by SceneManager so that underlying scenes can be updated.
        void doframe_scene(unsigned int delta);
        void render_scene();
        void resize_scene(const Geometry::Size &newsize);
        
        bool isactive = false;
        bool first    = true;

        std::vector<Layer *> added_layers;
        Input::Mouse::Blocker mouseblocker;
        ConsumableEvent<SceneBase, Input::Key, float> shortcut_event{*this};
    };

}
