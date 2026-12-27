#pragma once
#include<Gorgon/Scene/SceneBase.h>
#include<Gorgon/Graphics/Layer.h>
#include<Gorgon/Input/Layer.h>
#include<Gorgon/Input/Shortcuts.h>
#include<Gorgon/UI/LayerAdapter.h>
#include<Gorgon/Gaming/Layer.h>
#include"ECS/World.h"
#include"AssetManager.h"
#include"InputManager.hpp"
namespace Gorgon :: Gaming{

    class Object;
    /// Scene for games. Contains an entity world, assets, input and a layer with a camera.
    class Scene : public Gorgon::SceneBase
    {
    public:
        /// Creates a scene without a manager, it cannot be activated until it has one.
        Scene(Gorgon::SceneID id = Gorgon::NoSceneID, bool mouseinput = true);
        /// Creates a scene that belongs to the given manager.
        Scene(Gorgon::SceneManager &parent, Gorgon::SceneID id = Gorgon::NoSceneID, bool mouseinput = true);
        
        /// Returns the world that contains the entities.
        ECS::World& GetWorld(){return world;}
        
        /// Game scenes always receive keyboard input.
        virtual bool RequiresKeyInput() const override;
        
        /// Creates an object that draws the bitmap with the given tag. The bitmap should already be
        /// loaded. bitmaprect is not used yet, the entire bitmap is drawn.
        Object CreateSpriteObject(const Geometry::Pointf& position, const Geometry::Sizef& scale ,const std::string& bitmapTag,const Geometry::Rectanglef& bitmaprect);
        /// Creates an object that plays the animation with the given tag. The animation should
        /// already be loaded, throws if it is not.
        Object CreateAnimatedObject(const Geometry::Pointf& position, const Geometry::Sizef& scale ,const std::string& animationTag,bool loop);
        
        /// Keyboard shortcut and action key manager scoped to this scene
        Input::Shortcuts Shortcuts;
        
        /// Keyboard state, updated by keyevent.
        InputManager inputManager;
        /// Assets of the scene.
        AssetManager assetManager;
    
    protected:
        /// Called only for the first time this scene is activated.
        /// Allocate your resources here.
        virtual void first_activation() override{ }
        
        /// Called after very activation. first_activation will be called
        /// before activate.
        virtual void activate() override {  }
        /// Called *before* deactivation
        virtual void deactivate() override{  }
        /// Scene should perform its frame based operations in this
        /// function
        virtual void doframe(unsigned int delta) override;
        
        /// This is called after doframe to perform rendering operation.
        /// It is possible to receive render without receiving doframe,
        /// thus they should not be co-dependent.
        virtual void render() override;
        
        
        /// Feeds the input manager. Call this function if you override it.
        virtual void keyevent(Gorgon::Input::Key, float) override;
        
        /// Prepares the UI when the scene is activated.
        virtual void on_activate() override;
        /// Removes the UI focus when the scene is deactivated.
        virtual void on_deactivate() override;
        /// Updates the UI layout when the window is resized.
        virtual void on_resized(const Geometry::Size &newsize) override;
        /// Forwards keys to the UI first.
        virtual bool key_preview(Gorgon::Input::Key, float) override;
        /// Forwards characters to the UI.
        virtual bool char_preview(Char c) override;
        
        /// Graphics layer that can be drawn on, it is not affected by the camera
        Gorgon::Graphics::Layer graphics;
        
        /// Mouse layer that can be used to receive mouse events. Only attached if
        /// the mouseinput parameter of the constructor is true.
        Gorgon::Input::Layer mouse;
        
    private:
        /// Layer that contains the UI.
        Gorgon::Layer uilayer;
        
    protected:
        /// Covers the entire window, widgets in it are displayed above the game
        UI::LayerAdapter ui;
        
        /// Layers that the components are drawn on, each can use camera ,.
        /// order inside of the Component::Transform specifies the layer order

        /// Array based layer system will be removed after drawing with z value is added !!!  
        std::array<Gorgon::Gaming::Layer,16> gameLayers;

        /// Entities, components and scripts of the scene.
        ECS::World world;
    };
}
