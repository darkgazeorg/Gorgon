#include "Scene.h"
#include "SceneManager.h"
#include <cassert>

namespace Gorgon {

    Scene::Scene(SceneID id) : 
        SceneBase(id),
        Shortcuts(*this),
        ui(uilayer)
    {
        ui.SetFocusStrategy(UI::WidgetContainer::Strict);
        main.Add(graphics);
        main.Add(mouse);
        main.Add(uilayer);
    }

    Scene::Scene(SceneManager &manager, SceneID id) : 
        Scene(id)
    {
        this->parent = &manager;
    }


    void Scene::on_activate() {
        SceneBase::on_activate();

        assert(parent != nullptr);
    }

    void Scene::on_deactivate() {
        SceneBase::on_deactivate();
    }

    bool Scene::key_preview(Gorgon::Input::Key key, float status) {
        return ui.KeyPressed(key, status);
    }

}
