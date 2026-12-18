#include "SceneManager.h"
#include "../Main.h"
#include "../Time.h"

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

        KeyEvent.Enable(inputtoken);
        KeyEvent.MoveToTop(inputtoken);
        CharacterEvent.Enable(chartoken);
        CharacterEvent.MoveToTop(chartoken);

        ActivatedEvent(*active);
    }
    
    void SceneManager::Deactivate() {
        if(active) {
            active->deactivate_scene();
        }

        active = nullptr;

        KeyEvent.Disable(inputtoken);
        CharacterEvent.Disable(chartoken);
    }


    void SceneManager::ActivateKeyboard() {
        if(active) {
            KeyEvent.Enable(inputtoken);
            KeyEvent.MoveToTop(inputtoken);
            CharacterEvent.Enable(chartoken);
            CharacterEvent.MoveToTop(chartoken);
        }
    }
    
    void SceneManager::DeleteScene(SceneID id) {
        if(!scenes.Exists(id))
            return;

        auto &scene = Release(id);
        delete &scene;
    }

    SceneBase &SceneManager::Release(SceneID id) {
        auto &scene = scenes[id];

        if(active == &scene) {
            Deactivate();
        }

        scenes.Remove(id);
        scene.parent = nullptr;

        if(active) {
            active->reconstruct_layers();
        }

        return scene;
    }
    
    void SceneManager::Run() {
        while(!quiting) {
            Step();
        }

        SwitchScene(NoSceneID);
    }
    
    void SceneManager::Step() {
        if(active) {
            active->doframe_scene(Time::DeltaTime());
            active->render_scene();
        }

        Gorgon::NextFrame();
    }

    EventToken SceneManager::init() {
        inputtoken = KeyEvent.Register([this](Input::Key key, float amount) {
            if(active) {
                return active->DispatchKey(key, amount);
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

    EventToken SceneManager::charinit() {
        chartoken = CharacterEvent.Register([this](Char c) {
            if(active) {
                return active->DispatchChar(c);
            }

            return false;
        });

        CharacterEvent.MoveToBottom(chartoken);
        CharacterEvent.Disable(chartoken);

        return chartoken;
    }

    void SceneManager::resized() {
        Window::resized();

        if(active) {
            auto size = GetInteriorSize();
            active->resize_scene(size);
        }
    }
}
