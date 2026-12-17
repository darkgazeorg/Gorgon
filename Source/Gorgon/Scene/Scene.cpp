#include "Scene.h"
#include "Gorgon/UI/Dimension.h"
#include "SceneManager.h"

namespace Gorgon {

    Scene::Scene(SceneID id) : 
        SceneBase(id), 
        ui(Widgets::Registry::Panel_Blank)
    {
        main.Add(graphics);

        ui.EnableScroll(false, false);
        ui.Resize(UI::Percent(100, 100));
{
            main.Add(mouse);
        }
    }

    Scene::Scene(SceneManager &manager, SceneID id) : 
        Scene(id)
    {
        this->parent = &manager;
    }


    void Scene::on_activate() {
        SceneBase::on_activate();

        assert(parent != nullptr);

        parent->Add(ui);
    }

    void Scene::on_deactivate() {
        SceneBase::on_deactivate();

        ui.Remove();
    }

}