#include "Scene.h"
#include "SceneManager.h"

namespace Gorgon {

    Scene::Scene(SceneID id, bool mouseinput) : 
        SceneBase(id), 
        ui(Widgets::Registry::Panel_Blank), 
        mouseinput(mouseinput) 
    {
        main.Add(graphics);

        ui.EnableScroll(false, false);

        if(mouseinput) {
            main.Add(mouse);
        }
    }

    Scene::Scene(SceneManager &manager, SceneID id, bool mouseinput) : 
        Scene(id, mouseinput)
    {
        this->parent = &manager;
    }


    void Scene::on_activate() {
        SceneBase::on_activate();

        assert(parent != nullptr);
        
        parent->Add(ui);
        ui.Resize(UI::Pixels(parent->GetInteriorSize()));

        if(mouseinput) {
            main.Add(mouse);
        }
    }

    void Scene::on_deactivate() {
        SceneBase::on_deactivate();

        ui.Remove();
    }

}