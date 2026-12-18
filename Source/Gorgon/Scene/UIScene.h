#pragma once

#include "SceneBase.h"
#include "../Input/Shortcuts.h"
#include "../Graphics/Layer.h"
#include "../UI/LayerAdapter.h"
#include "../Widgets/Panel.h"

namespace Gorgon {

    class SceneManager;

    /**
    * This scene base class is designed for UI-only screens such as menus, settings,
    * dialogs, or pause overlays. It provides a background graphics layer, a fullscreen
    * Widgets::Panel (with AllowAll focus strategy by default), and a scene-scoped
    * keyboard shortcut manager, without a separate mouse layer. Empty doframe and
    * render implementations are provided so derived UI scenes only need to override
    * what they use.
    */
    class UIScene : public SceneBase {
    public:
        /// Constructor to setup a UI scene with no manager using a registry panel template.
        /// The scene cannot be activated until it is assigned a manager.
        explicit UIScene(SceneID id = NoSceneID, Widgets::Registry::TemplateType type = Widgets::Registry::Panel_Regular);

        /// Constructor to setup a UI scene with no manager using a custom panel template.
        /// The scene cannot be activated until it is assigned a manager.
        explicit UIScene(SceneID id, const UI::Template &temp);

        /// Construct the UI scene while assigning the manager using a registry panel template.
        explicit UIScene(SceneManager &manager, SceneID id = NoSceneID, Widgets::Registry::TemplateType type = Widgets::Registry::Panel_Regular);

        /// Construct the UI scene while assigning the manager using a custom panel template.
        explicit UIScene(SceneManager &manager, SceneID id, const UI::Template &temp);

        virtual bool RequiresKeyInput() const override {
            return false;
        }

        /// Keyboard shortcut and action key manager scoped to this scene
        Input::Shortcuts Shortcuts;

    protected:
        virtual void on_activate() override;

        virtual void on_deactivate() override;

        virtual void on_resized(const Geometry::Size &newsize) override;

        virtual void doframe(unsigned int) override { }

        virtual void render() override { }

        virtual bool key_preview(Gorgon::Input::Key key, float status) override;

        virtual bool char_preview(Char c) override;

        /// Changes the focus strategy of the scene's UI panel. Default is AllowAll,
        /// which allows all focusable widgets (including buttons) to receive focus.
        /// You can promote this function to public if you want to change the focus strategy
        /// from outside the scene.
        void SetFocusStrategy(UI::WidgetContainer::FocusStrategy strategy) {
            ui.SetFocusStrategy(strategy);
        }

        /// Returns the focus strategy of the scene's UI panel.
        UI::WidgetContainer::FocusStrategy GetFocusStrategy() const {
            return ui.GetFocusStrategy();
        }

    private:
        Layer uilayer;
        UI::LayerAdapter adapter;

        void init();

    protected:
        /// Background graphics layer drawn underneath the UI panel
        Gorgon::Graphics::Layer background;

        /// This panel covers the entire area of the window. Widgets placed in this
        /// panel are displayed above the background layer.
        Widgets::Panel ui;
    };

}
