#include"Scene.h"
#include"Object.h"
#include<Gorgon/Scene/SceneManager.h>
#include"Components/Transform.h"
#include"Components/AnimationPlayer.h"
#include"Components/Camera2D.h"

namespace Gorgon::Gaming{

    Scene::Scene(Gorgon::SceneID id, bool mouseinput): 
        Gorgon::SceneBase(id),
        Shortcuts(*this),
        ui(uilayer)
    {
        ui.SetFocusStrategy(UI::WidgetContainer::Strict);
        main.Add(graphics);      
        graphics.Add(worldLayer);
        if(mouseinput) main.Add(mouse);
        main.Add(uilayer);
    }
    Scene::Scene(Gorgon::SceneManager &parent, Gorgon::SceneID id, bool mouseinput): 
        Scene(id,mouseinput)
    {
        this->parent=&parent;
    }
    
    void Scene::on_activate() {
        parent->SetFocusStrategy(ui.GetFocusStrategy());
        ui.BoundsChanged();
    }
    void Scene::on_deactivate() {
        ui.RemoveFocus();
    }
    void Scene::on_resized(const Geometry::Size &newsize) {
        ui.BoundsChanged();
    }
    bool Scene::key_preview(Gorgon::Input::Key key, float pressed) {
        return ui.KeyPressed(key,pressed);
    }
    bool Scene::char_preview(Char c) {
        return ui.CharacterPressed(c);
    }
    
    void Scene::render(){
    }
    void Scene::doframe(unsigned int delta) {
        worldLayer.Step(delta,true);
    }
    
    void Scene::keyevent(Gorgon::Input::Key key, float pressed) { 
        worldLayer.inputManager.DetectKeys(key,pressed);
    }
    
    bool Scene::RequiresKeyInput() const {return true;}
    
   

};