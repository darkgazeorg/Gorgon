#include "SceneManager.h"

namespace Gorgon {

    void SceneManager::SwitchScene(SceneID scene) {
        if(active && active->GetID() == scene)
            return;

        Deactivate();

        if(scene == NoSceneID) {
            return;
        }

        if(!scenes.Exists(scene))
            throw std::runtime_error("Scene does not exist");

        active = &scenes[scene];
        active->activate_scene();

        if(active->RequiresKeyInput()) {
            KeyEvent.Enable(inputtoken);
            KeyEvent.MoveToTop(inputtoken);
        }

        ActivatedEvent(*active);
    }
    
    void SceneManager::Deactivate() {
        if(active) {
            active->deactivate_scene();
        }

        active = nullptr;

        KeyEvent.Disable(inputtoken);
    }


    void SceneManager::ActivateKeyboard() {
        if(active && active->RequiresKeyInput()) {
            KeyEvent.Enable(inputtoken);
            KeyEvent.MoveToTop(inputtoken);
        }
    }
    
    SceneBase &SceneManager::Release(SceneID id) {
        auto &scene = scenes[id];

        scenes.Remove(id);
        scene.parent = nullptr;

        return scene;
    }
    
    void SceneManager::Run() {
        while(!quiting) {
            if(active) {
                active->doframe(Time::DeltaTime());
                active->render();
            }

            Gorgon::NextFrame();
        }

        SwitchScene(NoSceneID);
    }
    
    EventToken SceneManager::init() {
        inputtoken = KeyEvent.Register([this](Input::Key key, float amount) {
            if(active) {
                if(active->key_preview(key, amount)) return true;

                if(active->RequiresKeyInput()) {
                    active->KeyEvent(key, amount);

                    return true;
                }
            }

            return false;
        });
        
        //run after ui events
        KeyEvent.MoveToBottom(inputtoken);
        
        //but ensure ui will not hog focus
        SetFocusStrategy(Strict);
        
        KeyEvent.Disable(inputtoken);

        return inputtoken;
    }

    void SceneManager::resized() {
        Window::resized();
        if (active) {
            auto size = GetInteriorSize();
            active->on_resized(size);
            active->resized(size);
        }
    }
}
