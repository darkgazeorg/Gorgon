#include "UIScene.h"
#include "SceneManager.h"
#include <cassert>

namespace Gorgon {

    void UIScene::init() {
        adapter.SetFocusStrategy(UI::WidgetContainer::AllowAll);
        ui.SetFocusStrategy(UI::WidgetContainer::AllowAll);
        main.Add(background);
        main.Add(uilayer);
        adapter.Add(ui);
        ui.Resize(UI::Percent(100, 100));
    }

    UIScene::UIScene(SceneID id, Widgets::Registry::TemplateType type) :
        SceneBase(id),
        Shortcuts(*this),
        adapter(uilayer),
        ui(type)
    {
        init();
    }

    UIScene::UIScene(SceneID id, const UI::Template &temp) :
        SceneBase(id),
        Shortcuts(*this),
        adapter(uilayer),
        ui(temp)
    {
        init();
    }

    UIScene::UIScene(SceneManager &manager, SceneID id, Widgets::Registry::TemplateType type) :
        UIScene(id, type)
    {
        this->parent = &manager;
    }

    UIScene::UIScene(SceneManager &manager, SceneID id, const UI::Template &temp) :
        UIScene(id, temp)
    {
        this->parent = &manager;
    }

    void UIScene::on_activate() {
        SceneBase::on_activate();

        assert(parent != nullptr);

        adapter.BoundsChanged();
    }

    void UIScene::on_deactivate() {
        ui.RemoveFocus();
        SceneBase::on_deactivate();
    }

    void UIScene::on_resized(const Geometry::Size &newsize) {
        SceneBase::on_resized(newsize);

        adapter.BoundsChanged();
    }

    bool UIScene::key_preview(Gorgon::Input::Key key, float status) {
        return ui.KeyPressed(key, status);
    }

    bool UIScene::char_preview(Char c) {
        return ui.CharacterPressed(c);
    }

}
