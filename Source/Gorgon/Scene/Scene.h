#pragma once

#include "SceneBase.h"
#include "../Input/Shortcuts.h"

#include "../Input/Layer.h"
#include "../Graphics/Layer.h"
#include "../Widgets/Panel.h"

namespace Gorgon {

    class Scene : public SceneBase {
    public:

        Scene(SceneID id = NoSceneID, bool mouseinput = true);

        Scene(SceneManager &manager, SceneID id = NoSceneID, bool mouseinput = true);


        /// Keyboard shortcut and action key manager scoped to this scene
        Input::Shortcuts Shortcuts;

    
    protected:

        virtual void on_activate() override;

        virtual void on_deactivate() override;

        /// Graphics layer that can be drawn on
        Gorgon::Graphics::Layer graphics;

        /// Mouse layer that can be used to receive mouse events.
        /// If the mouseinput parameter of the constructor is
        /// set to true, this layer will be attached, otherwise
        /// it will not be functional.
        Gorgon::Input::Layer    mouse;

        /// This panel covers the entire area of the window. You may place 
        /// your widgets on top of this panel. They will be displayed above
        /// drawing layer
        Widgets::Panel ui;

    private:
        bool mouseinput = false;
    };


}
