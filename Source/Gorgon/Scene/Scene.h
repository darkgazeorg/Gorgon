#pragma once

#include "SceneBase.h"
#include "../Input/Shortcuts.h"

#include "../Input/Layer.h"
#include "../Graphics/Layer.h"
#include "../UI/LayerAdapter.h"

namespace Gorgon {

    class SceneManager;

    class Scene : public SceneBase {
    public:

        /// Constructor to setup a scene with no manager. The scene will not be able to be activated until it is assigned a manager.
        explicit Scene(SceneID id = NoSceneID);

        /// Construct the scene while assigning the manager.
        explicit Scene(SceneManager &manager, SceneID id = NoSceneID);

        virtual bool RequiresKeyInput() const override { return true; }

        /// Keyboard shortcut and action key manager scoped to this scene
        Input::Shortcuts Shortcuts;

    
    protected:

        virtual void on_activate() override;

        virtual void on_deactivate() override;

        virtual bool key_preview(Gorgon::Input::Key, float) override;

        /// Graphics layer that can be drawn on
        Gorgon::Graphics::Layer graphics;

        /// Mouse layer that can be used to receive mouse events.
        /// If the mouseinput parameter of the constructor is
        /// set to true, this layer will be attached, otherwise
        /// it will not be functional.
        Gorgon::Input::Layer    mouse;

        /// This container covers the entire area of the window. You may place 
        /// your widgets on top of this container. They will be displayed above
        /// drawing layer
        UI::LayerAdapter ui;

    private:
        Layer uilayer;
    };


}
