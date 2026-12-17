#pragma once

#include "SceneBase.h"
#include "../Input/Layer.h"
#include "../Graphics/Layer.h"

namespace Gorgon {

    /**
     * This class is a simple scene that can be used to create a scene without
     * a UI layer. It is useful for creating a scene that only needs to render
     * graphics and use mouse input. Similar to regular Scene, it is designed
     * to be overridden to implement the scene's behavior. 
     */
    class SimpleScene : public SceneBase {
    public:
        /// Constructor to setup a simple scene with no manager
        explicit SimpleScene(SceneID id = NoSceneID, bool mouseinput = true) : SceneBase(id) { 
            main.Add(graphics);

            if(mouseinput) {
                main.Add(mouse);
            }
        }

        /// Construct the scene while assigning the manager.
        explicit SimpleScene(SceneManager &manager, SceneID id = NoSceneID, bool mouseinput = true) : SimpleScene(id, mouseinput) {
            this->parent = &manager;
        }


    protected:

        /// Graphics layer that can be drawn on
        Gorgon::Graphics::Layer graphics;

        /// Mouse layer that can be used to receive mouse events.
        /// If the mouseinput parameter of the constructor is
        /// set to true, this layer will be attached, otherwise
        /// it will not be functional.
        Gorgon::Input::Layer    mouse;

    };


}
