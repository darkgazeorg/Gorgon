#include "SceneBase.h"
#include "SceneManager.h"
#include <algorithm>

namespace Gorgon {
    /**
    * @page scene Scene Mechanism
    * Scene mechanism in Gorgon Library helps with rapid game development. In games there are multiple scenes or
    * stages. Designing switching mechanisms between these scenes requires time, especially in smaller games where
    * this development time becomes significant. %Scene system is designed to remove the need to code scene
    * switching and management work, speeding up game development.
    *
    * @section scene_manager SceneManager
    * SceneManager is the manager of the system. It is also a Window and a Runner. Before creating a manager,
    * Gorgon Library modules should be initialized using Initialize() function. A manager itself is not very useful.
    * In order to have any functionality, you need to create scene classes derived from SceneBase (such as Scene or
    * SimpleScene) and add them to the manager using SceneManager::NewScene (or SceneManager::Assume). While adding
    * the scene to the manager, you should specify a SceneID; this identifier is used to switch between scenes via
    * SceneManager::SwitchScene. Scenes can also be removed safely using SceneManager::DeleteScene or SceneManager::Release.
    * Once the scenes are ready and the initial scene is activated, call SceneManager::Run (or SceneManager::Step per
    * frame) to drive execution. The manager calls doframe and render on the active scene and invokes NextFrame() to
    * handle frame tasks such as rendering and input handling.
    *
    * @section scene_hierarchy Scene Hierarchy
    * - SceneBase: Abstract base class inheriting Animation::Governor and owning the main Layer and DispatchKey
    *   pipeline. Derived user scenes override protected hooks: first_activation, activate, deactivate, doframe,
    *   render, resized, and keyevent. Archetype subclasses customize behavior via on_activate, on_deactivate,
    *   on_resized, and key_preview.
    * - Scene: Full-featured scene deriving from SceneBase that provides precreated Graphics::Layer (graphics),
    *   Input::Layer (mouse), UI::LayerAdapter (ui, using Strict focus strategy by default), and Input::Shortcuts
    *   (Shortcuts). Unhandled mouse events over transparent UI areas propagate down to the scene's mouse layer.
    * - SimpleScene: Lightweight scene deriving from SceneBase with graphics and optional mouse input, excluding
    *   UI and shortcut overhead.
    * - UIScene: UI-focused scene deriving from SceneBase with a background graphics layer (background),
    *   a fullscreen Widgets::Panel (ui, with customizable panel template and AllowAll focus strategy by
    *   default), and Input::Shortcuts (Shortcuts), without a separate mouse layer, and with default empty
    *   doframe/render implementations.
    *
    * A scene can use SceneBase::parent (or GetManager()) to access its manager. If your workflow includes running
    * scenes without a manager, check whether parent is nullptr. Once a scene is deactivated, its layers are
    * detached and it will no longer receive doframe calls, effectively pausing it.
    *
    * @section scene_compositing Multi-Scene Compositing (Underlying Scenes)
    * A scene can register other scenes to be displayed underneath it using RegisterUnderlyingScene(id, render, resize)
    * and remove them with UnregisterUnderlyingScene(id) at any time, including chained underlying scenes. Underlying
    * scenes remain paused (doframe, Animation::Governor, keyboard input, and mouse input—blocked by an
    * Input::Mouse::Blocker—are disabled). When render is false, the underlying scene retains and displays its last
    * rendered frame; setting render to true forwards render calls every frame, and resize controls whether window
    * resize events (followed by a render when frozen) are forwarded.
    */

    void SceneBase::RegisterUnderlyingScene(SceneID id, bool render, bool resize) {
        ASSERT(id != this->id, "Cannot register self as underlying scene");
        if(id == this->id)
            return;

        if(HasUnderlyingScene(id)) {
            auto &us = GetUnderlyingScene(id);
            us.render = render;
            us.resize = resize;

            return;
        }

        underlying_scenes.push_back({id, render, resize});

        if(parent && parent->HasActiveScene()) {
            parent->GetActiveScene().reconstruct_layers();
        }
    }

    void SceneBase::UnregisterUnderlyingScene(SceneID id) {
        if(underlying_scenes.empty())
            return;

        auto oldsize = underlying_scenes.size();
        underlying_scenes.erase(std::remove_if(
            underlying_scenes.begin(), underlying_scenes.end(), [id](const UnderlyingScene &scene) {
                return scene.id == id;
            }),
            underlying_scenes.end());

        if(underlying_scenes.size() != oldsize && parent && parent->HasActiveScene()) {
            parent->GetActiveScene().reconstruct_layers();
        }
    }

    bool SceneBase::HasUnderlyingScene(SceneID id) const {
        return std::any_of(
            underlying_scenes.begin(), underlying_scenes.end(),
            [id](const UnderlyingScene &scene) { return scene.id == id; }
        );
    }

    SceneBase::UnderlyingScene &SceneBase::GetUnderlyingScene(SceneID id) {
        auto it = std::find_if(
            underlying_scenes.begin(), underlying_scenes.end(),
            [id](const UnderlyingScene &scene) { return scene.id == id; }
        );

        if(it == underlying_scenes.end())
            throw std::runtime_error("Underlying scene not found");

        return *it;
    }

    void SceneBase::reconstruct_layers() {
        if(!isactive || !parent)
            return;

        for(auto *l : added_layers) {
            if(l->HasParent())
                l->GetParent().Remove(*l);
        }
        added_layers.clear();

        if(mouseblocker.HasParent())
            mouseblocker.GetParent().Remove(mouseblocker);

        if(main.HasParent())
            main.GetParent().Remove(main);

        // collect all underlying scenes
        struct collector_t {
            std::vector<UnderlyingScene>::iterator cur, end;
        };

        // collect all scenes in the tree of underlying scenes.
        // this algorithm places the underlying scenes in the order they will be rendered.
        std::vector<collector_t> collector;
        std::vector<UnderlyingScene> allscenes;
        std::vector<SceneID> seen = {id};
        collector.push_back({underlying_scenes.begin(), underlying_scenes.end()});

        while(!collector.empty()) {
            // last element in this vector. Since we are finished, we will add the current element
            if(collector.back().cur == collector.back().end) {
                collector.pop_back();

                if(collector.empty())
                    break;

                allscenes.push_back(*collector.back().cur);

                ++collector.back().cur;
                continue;
            }
            else {
                auto it = collector.back().cur;

                if(!parent->SceneExists(it->id)) {
                    ++collector.back().cur;
                    continue;
                }

                bool duplicate = std::find(seen.begin(), seen.end(), it->id) != seen.end();
                ASSERT(!duplicate, "Recursive or duplicate underlying scene detected.");
                if(duplicate) {
                    ++collector.back().cur;
                    continue;
                }

                seen.push_back(it->id);
                auto &scene = parent->GetScene(it->id);
                collector.push_back({scene.underlying_scenes.begin(), scene.underlying_scenes.end()});
            }
        }

        for(const auto &us : allscenes) {
            auto &layer = parent->GetScene(us.id).main;
            parent->Add(layer);
            added_layers.push_back(&layer);
        }

        if(!allscenes.empty()) {
            parent->Add(mouseblocker);
        }

        parent->Add(main);
    }

    void SceneBase::activate_scene() {
        if(isactive)
            return;

        if(!parent)
            throw std::runtime_error("This scene has no parent");

        Animation::Governor::Activate();

        isactive = true;

        reconstruct_layers();

        if(first) {
            first = false;
            first_activation();
        }

        on_activate();

        activate();

        ActivatedEvent();
    }

    void SceneBase::deactivate_scene() {
        if(!isactive) return;

        deactivate();

        on_deactivate();

        for(auto *l : added_layers) {
            if(l->HasParent())
                l->GetParent().Remove(*l);
        }
        added_layers.clear();

        if(mouseblocker.HasParent())
            mouseblocker.GetParent().Remove(mouseblocker);
        
        if(main.HasParent())
            main.GetParent().Remove(main);
        
        Animation::Governor::Default().Activate();

        isactive = false;

        DeactivatedEvent();
    }

    void SceneBase::doframe_scene(unsigned int delta) {
        doframe(delta);
    }

    void SceneBase::render_scene() {
        render();

        for(const auto &us : underlying_scenes) {
            if(us.render && parent && parent->SceneExists(us.id))
                parent->GetScene(us.id).render_scene();
        }
    }

    void SceneBase::resize_scene(const Geometry::Size &newsize) {
        on_resized(newsize);

        for(const auto &us : underlying_scenes) {
            if(us.resize && parent && parent->SceneExists(us.id)) {
                parent->GetScene(us.id).resize_scene(newsize);

                // if render is true, no need to call render_scene, it will be called later
                if(!us.render) 
                    parent->GetScene(us.id).render_scene();
            }
        }

        resized(newsize);
    }
    
    void SceneBase::Activate() {
        if(parent)
            parent->SwitchScene(id);
    }

    bool SceneBase::DispatchKey(Gorgon::Input::Key key, float pressed) {
        if (key_preview(key, pressed)) {
            return true;
        }

        if (shortcut_event(key, pressed)) {
            return true;
        }
        
        if(RequiresKeyInput()) {
            keyevent(key, pressed);
            return true;
        }

        return false;
    }

    bool SceneBase::DispatchChar(Char c) {
        return char_preview(c);
    }

    SceneBase::~SceneBase() {
        if(parent && parent->SceneExists(id) && &parent->GetScene(id) == this) {
            parent->Release(id);
        }
    }

    SceneBase::SceneBase(SceneID id) : 
        id(id)
    { }
    

    SceneBase::SceneBase(SceneManager& parent, SceneID id) : 
        SceneBase(id)
    {
        this->parent = &parent;
    }

}
