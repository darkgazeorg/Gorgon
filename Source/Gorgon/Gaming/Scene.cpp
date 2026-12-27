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
        ui(uilayer),
        world(*this)
    {
        ui.SetFocusStrategy(UI::WidgetContainer::Strict);
        main.Add(graphics);
        Gorgon::Graphics::Layer* last=&graphics;
        for (auto& layer:gameLayers)
        {
            last->Add(layer);
            last=&layer;
        }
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
        using Component::Transform;
        using Component::Camera2D;
        using Component::RectangleDrawer;
        using Component::AnimationPlayer;
        using Gorgon::Geometry::Rectanglef;
        using Gorgon::Geometry::Pointf;
        using ECS::ScriptStage;

       for(auto &layer : gameLayers) layer.Clear();


        world.Each<Transform, RectangleDrawer>([&](Transform &t, RectangleDrawer &sr) {
            if(size_t(t.order) >= gameLayers.size()) return;
            auto *layer = (&gameLayers[t.order]);
            auto *d = sr.Drawable();
            if(!layer || !d || !sr.Visible()) return;

            Gorgon::Geometry::Rectanglef rect={
                    t.position,
                    Gorgon::Geometry::Sizef(t.scale.Width * sr.Size().Width,
                                            t.scale.Height * sr.Size().Height)
            };
            if(sr.Flip()){
                rect=Gorgon::Geometry::Rectanglef(rect.TopRight(),rect.BottomLeft());
            }
            
            d->DrawStretched(*layer,
                rect,
                sr.Tint());
        });

        world.RunScriptStage(ECS::ScriptStage::RENDER);   
    }
    void Scene::doframe(unsigned int delta) {

        using Component::Camera2D;
        using Component::Transform;
        using Gorgon::Geometry::Rectanglef;
        using Gorgon::Geometry::Pointf;
        using ECS::ScriptStage;

        world.RunScriptStage(ScriptStage::FRAME,delta);
        world.Step(delta);   
        //pressed and released states are valid only for a single frame
        inputManager.Clear();  
        
        //if there are multiple cameras, the last one is used
        world.Each<Camera2D ,Transform>([&](Camera2D& camera,Transform& transform){
            
            for (size_t i=0;i<gameLayers.size();i++)
            {   
                if(transform.order>=gameLayers.size()){ continue;}
                gameLayers[i].GetCamera()=Gorgon::Gaming::Camera{
                    camera.target,
                    camera.offset,
                    camera.zoom,
                    camera.rotation
                };
            }
        });
    }
    
    void Scene::keyevent(Gorgon::Input::Key key, float pressed) { 
        //escape closes the application
        if(key==Gorgon::Input::Keyboard::Keycodes::Escape && pressed) exit(0);
        inputManager.DetectKeys(key,pressed);
    }
    
    bool Scene::RequiresKeyInput() const {return true;}
    
    Object Scene::CreateSpriteObject(const Geometry::Pointf &position, const Geometry::Sizef &scale,
                                 const std::string &bitmapTag, const Geometry::Rectanglef &) {
        Object obj(this);
        Component::Transform t(obj);
        t.position = position;
        t.scale = scale;
        obj.AddComponent<Component::Transform>(std::move(t));
        obj.AddComponent<Component::RectangleDrawer>(Component::RectangleDrawer(obj));
        obj.GetComponent<Component::RectangleDrawer>()->SetDrawable(bitmapTag);
        return obj;
    }

    Object Scene::CreateAnimatedObject(const Geometry::Pointf &position, const Geometry::Sizef &scale,
                                    const std::string &animationTag, bool loop) {
        //checked first, otherwise SetClip would throw after the entity is created
        if(!assetManager.Get(animationTag)) throw std::runtime_error("Invalid Clip Tag: "+animationTag);

        Object obj(this);
        Component::Transform t(obj);
        t.position = position;
        t.scale = scale;
        t.order = 0;
        obj.AddComponent<Component::Transform>(std::move(t));
        obj.AddComponent<Component::RectangleDrawer>(Component::RectangleDrawer(obj));
        obj.AddComponent<Component::AnimationPlayer>(Component::AnimationPlayer(obj));
        obj.GetComponent<Component::AnimationPlayer>()->SetClip(animationTag,loop);
        return obj;
    }

};