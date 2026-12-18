#pragma once

#include "SceneBase.h"
#include "../Input/Shortcuts.h"

#include "../Input/Layer.h"
#include "../Graphics/Layer.h"
#include "../UI/LayerAdapter.h"

namespace Gorgon {

    class SceneManager;

    /**
    * This an scene base class that can be used in many different scenarios. It has a graphics layer, a mouse layer and a UI layer,
    * as well as a keyboard shortcuts manager. It is designed to be overridden to implement the scene's behavior. You can use SimpleScene
    * if you don't need the UI layer and UIScene if you want to use the scene for only UI purposes.
    */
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

        virtual void on_resized(const Geometry::Size &newsize) override;

        virtual bool key_preview(Gorgon::Input::Key, float) override;

        virtual bool char_preview(Char c) override;


        /// Changes the focus strategy of the scene's UI container. Default is Strict, which allows 
        /// only widgets that strictly require input to function can receive focus (such as inputbox).
        /// You can promote this function to public if you want to change the focus strategy from outside the scene.
        void SetFocusStrategy(UI::WidgetContainer::FocusStrategy strategy) {
            ui.SetFocusStrategy(strategy);
        }

        /// Returns the focus strategy of the scene's UI container.
        UI::WidgetContainer::FocusStrategy GetFocusStrategy() const {
            return ui.GetFocusStrategy();
        }

        /// Graphics layer that can be drawn on
        Gorgon::Graphics::Layer graphics;

        /// Mouse layer that can be used to receive mouse events.
        Gorgon::Input::Layer    mouse;

    private:
        Layer uilayer;

    protected:
        /// This container covers the entire area of the window. You may place 
        /// your widgets on top of this container. They will be displayed above
        /// drawing layer
        UI::LayerAdapter ui;

    };


}
