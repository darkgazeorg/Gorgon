#include "Shortcuts.h"
#include "../Window.h"
#include "../Scene/SceneBase.h"
#include "../Scene/SceneManager.h"

#ifdef GORGON_RGB_SUPPORT
#include "../Devices/RGB.h"
#include "../Devices/RGB/Context.h"
#endif

#include <map>

namespace Gorgon :: Input {

    struct ShortcutLess {
        bool operator()(const Shortcut &a, const Shortcut &b) const {
            if(a.key != b.key)
                return a.key < b.key;
            return a.modifier.Key < b.modifier.Key;
        }
    };

    struct Shortcuts::Impl {
        struct Entry {
            std::function<void(Key, Keyboard::Modifier)> callback;
            Graphics::RGBA color{0, 0, 0, 0};
        };

        std::map<Shortcut, Entry, ShortcutLess> shortcuts;

        bool enabled = true;
        ModifierHighlightMode highlight_mode = ModifierHighlightMode::ActiveModifiers;
        Graphics::RGBA modifier_key_color{60, 160, 255, 255};
        Keyboard::Modifier last_modifier = Keyboard::Modifier::None;

        Window *attached_window = nullptr;
        EventToken window_token;

        SceneBase *attached_scene = nullptr;
        EventToken scene_activate_token;
        EventToken scene_deactivate_token;
        EventToken scene_key_token;

#ifdef GORGON_RGB_SUPPORT
        const Gorgon::Animation::Governor *current_governor = nullptr;
        std::shared_ptr<Devices::RGB::internal::ShortcutOverlay> overlay;

        void syncRGB() {
            if(shortcuts.empty() && !overlay)
                return;

            if(!overlay) {
                overlay = Devices::RGB::internal::registerShortcutOverlay(current_governor);
            }

            std::vector<Devices::RGB::internal::ShortcutBinding> bindings;
            bindings.reserve(shortcuts.size());
            for(const auto &kv : shortcuts) {
                Devices::RGB::internal::ShortcutBinding b;
                b.key = kv.first.key;
                b.modifier = kv.first.modifier;
                b.color = kv.second.color;
                bindings.push_back(b);
            }

            bool active = enabled && (attached_window != nullptr || (attached_scene != nullptr && attached_scene->IsActive()));
            Devices::RGB::internal::updateShortcutOverlayBindings(
                overlay, current_governor, highlight_mode, modifier_key_color, active, std::move(bindings));
        }
#endif

        bool handleKey(Key key, float state) {
            if(!enabled) return false;

            auto cur_mod = Input::Keyboard::CurrentModifier;

#ifdef GORGON_RGB_SUPPORT
            if(overlay && highlight_mode == ModifierHighlightMode::ActiveModifiers) {
                if(cur_mod != last_modifier) {
                    last_modifier = cur_mod;
                    Devices::RGB::internal::markOverlayDirty();
                }
            }
#endif

            if(state > 0.0f) {
                Shortcut sc(key, cur_mod);
                auto it = shortcuts.find(sc);
                if(it != shortcuts.end() && it->second.callback) {
                    auto cb = it->second.callback;
                    cb(key, Input::Keyboard::CurrentModifier);
                    return true;
                }
            }

            return false;
        }

        void detachWindow() {
            if(attached_window && window_token != 0) {
                attached_window->KeyEvent.Unregister(window_token);
                window_token = 0;
            }
            attached_window = nullptr;
        }

        void detachScene() {
            if(attached_scene) {
                if(scene_activate_token != 0) {
                    attached_scene->ActivatedEvent.Unregister(scene_activate_token);
                    scene_activate_token = 0;
                }
                if(scene_deactivate_token != 0) {
                    attached_scene->DeactivatedEvent.Unregister(scene_deactivate_token);
                    scene_deactivate_token = 0;
                }
                if(scene_key_token != 0) {
                    attached_scene->shortcut_event.Unregister(scene_key_token);
                    scene_key_token = 0;
                }
                attached_scene = nullptr;
            }
        }
    };

    Shortcuts::Shortcuts(bool attach) : impl(std::make_unique<Impl>()) {
        if(attach) {
            if(Window::Windows.GetSize() > 0) {
                if(auto mngr = dynamic_cast<SceneManager*>(&Window::Windows[0]); mngr) {
                    if(mngr->HasActiveScene()) {
                        AttachTo(mngr->GetActiveScene());
                    }
                }
                else {
                    AttachTo(Window::Windows[0]);
                }
            }
        }
    }

    Shortcuts::Shortcuts(Window &window) : Shortcuts() {
        AttachTo(window);
    }

    Shortcuts::Shortcuts(SceneBase &scene) : Shortcuts() {
        AttachTo(scene);
    }

    Shortcuts::~Shortcuts() {
        if(impl) {
            Detach();
#ifdef GORGON_RGB_SUPPORT
            if(impl->overlay) {
                Devices::RGB::internal::unregisterShortcutOverlay(impl->overlay);
                impl->overlay.reset();
            }
#endif
        }
    }

    Shortcuts::Shortcuts(Shortcuts &&other) noexcept : impl(std::move(other.impl)) {
        if(!other.impl) {
            other.impl = std::make_unique<Impl>();
        }
    }

    Shortcuts &Shortcuts::operator=(Shortcuts &&other) noexcept {
        if(this != &other) {
            Detach();
            impl = std::move(other.impl);
            if(!other.impl) {
                other.impl = std::make_unique<Impl>();
            }
        }
        return *this;
    }

    void Shortcuts::Swap(Shortcuts &other) noexcept {
        std::swap(impl, other.impl);
    }

    void Shortcuts::AttachTo(Window &window) {
        Detach();
        impl->attached_window = &window;

#ifdef GORGON_RGB_SUPPORT
        impl->current_governor = nullptr;
        impl->syncRGB();
#endif

        impl->window_token = window.KeyEvent.Register([p = impl.get()](Key key, float state) {
            return p->handleKey(key, state);
        });
        window.KeyEvent.MoveToBottom(impl->window_token);
    }

    void Shortcuts::AttachTo(SceneBase &scene) {
        Detach();
        impl->attached_scene = &scene;

#ifdef GORGON_RGB_SUPPORT
        impl->current_governor = &scene;
        impl->syncRGB();
#endif

        impl->scene_key_token = scene.shortcut_event.Register([p = impl.get()](Key key, float state) {
            return p->handleKey(key, state);
        });

#ifdef GORGON_RGB_SUPPORT
        auto onStateChange = [p = impl.get()](SceneBase &) {
            p->syncRGB();
        };

        impl->scene_activate_token = scene.ActivatedEvent.Register(onStateChange);
        impl->scene_deactivate_token = scene.DeactivatedEvent.Register(onStateChange);
#endif
    }

    void Shortcuts::Detach() {
        impl->detachWindow();
        impl->detachScene();
#ifdef GORGON_RGB_SUPPORT
        if(impl->overlay) {
            Devices::RGB::internal::setShortcutOverlayActive(impl->overlay, false);
        }
#endif
    }

    bool Shortcuts::IsAttached() const {
        return impl->attached_window != nullptr || impl->attached_scene != nullptr;
    }

    bool Shortcuts::HandleKey(Key key, float state) {
        return impl->handleKey(key, state);
    }

    void Shortcuts::SetEnabled(bool enabled) {
        impl->enabled = enabled;
#ifdef GORGON_RGB_SUPPORT
        if(impl->overlay) {
            bool active = enabled && (impl->attached_window != nullptr ||
                                      (impl->attached_scene != nullptr && impl->attached_scene->IsActive()));
            Devices::RGB::internal::setShortcutOverlayActive(impl->overlay, active);
        }
#endif
    }

    bool Shortcuts::IsEnabled() const {
        return impl->enabled;
    }

    void Shortcuts::Set(const Shortcut &shortcut, std::function<void(Key, Keyboard::Modifier)> fn, Graphics::RGBA color) {
        auto &entry = impl->shortcuts[shortcut];
        entry.callback = std::move(fn);
        if(color.A > 0 || entry.color.A == 0) {
            entry.color = color;
        }
#ifdef GORGON_RGB_SUPPORT
        impl->syncRGB();
#endif
    }

    void Shortcuts::Reset(Key key, Keyboard::Modifier::Type mod) {
        Reset(Shortcut(key, mod));
    }

    void Shortcuts::Reset(const Shortcut &shortcut) {
        impl->shortcuts.erase(shortcut);
#ifdef GORGON_RGB_SUPPORT
        impl->syncRGB();
#endif
    }

    void Shortcuts::Clear() {
        impl->shortcuts.clear();
#ifdef GORGON_RGB_SUPPORT
        impl->syncRGB();
#endif
    }

    bool Shortcuts::Has(Key key, Keyboard::Modifier::Type mod) const {
        return Has(Shortcut(key, mod));
    }

    bool Shortcuts::Has(const Shortcut &shortcut) const {
        return impl->shortcuts.find(shortcut) != impl->shortcuts.end();
    }

    void Shortcuts::SetColor(Key key, Keyboard::Modifier::Type mod, Graphics::RGBA color) {
        SetColor(Shortcut(key, mod), color);
    }

    void Shortcuts::SetColor(const Shortcut &shortcut, Graphics::RGBA color) {
        impl->shortcuts[shortcut].color = color;
#ifdef GORGON_RGB_SUPPORT
        impl->syncRGB();
#endif
    }

    void Shortcuts::SetModifierKeyColor(Graphics::RGBA color) {
        impl->modifier_key_color = color;
#ifdef GORGON_RGB_SUPPORT
        if(impl->overlay) {
            Devices::RGB::internal::setShortcutOverlayModifierColor(impl->overlay, color);
        }
#endif
    }

    Graphics::RGBA Shortcuts::GetModifierKeyColor() const {
        return impl->modifier_key_color;
    }

    void Shortcuts::SetHighlightMode(ModifierHighlightMode mode) {
        impl->highlight_mode = mode;
#ifdef GORGON_RGB_SUPPORT
        if(impl->overlay) {
            Devices::RGB::internal::setShortcutOverlayMode(impl->overlay, mode);
        }
#endif
    }

    ModifierHighlightMode Shortcuts::GetHighlightMode() const {
        return impl->highlight_mode;
    }

#ifdef GORGON_RGB_SUPPORT
    void Shortcuts::SetRGBContext(const Devices::RGB::Context &context) {
        impl->current_governor = context.GetGovernor();
        impl->syncRGB();
    }
#endif

} // namespace Gorgon::Input
