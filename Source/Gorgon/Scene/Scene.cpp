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

        parent->SetFocusStrategy(ui.GetFocusStrategy());
        ui.BoundsChanged();
    }

    void Scene::SetFocusStrategy(UI::WidgetContainer::FocusStrategy strategy) {
        ui.SetFocusStrategy(strategy);
        if(IsActive() && parent)
            parent->SetFocusStrategy(strategy);
    }

    void Scene::on_deactivate() {
        ui.RemoveFocus();
        SceneBase::on_deactivate();
    }

    void Scene::on_resized(const Geometry::Size &newsize) {
        SceneBase::on_resized(newsize);

        ui.BoundsChanged();
    }

    bool Scene::key_preview(Gorgon::Input::Key key, float status) {
        return ui.KeyPressed(key, status);
    }

    bool Scene::char_preview(Char c) {
        return ui.CharacterPressed(c);
    }

}
