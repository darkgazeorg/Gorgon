#include"WorldLayer.h"
#include"Components.h"
#include"Object.h"

namespace Gorgon::Gaming{

    Object WorldLayer::CreateSpriteObject(const Geometry::Pointf &position, const Geometry::Sizef &scale,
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
    Object WorldLayer::CreateAnimatedObject(const Geometry::Pointf &position, const Geometry::Sizef &scale,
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
    void WorldLayer::Step(unsigned int delta,bool render){
        Clear();
        governor.Animate();

        RunScriptStage(ECS::ScriptStage::FRAME,delta);
        World::Step(delta);

        //if there are multiple cameras, the last one is used
        Each<Component::Camera2D>([&](Component::Camera2D& camera){
            GetCamera()=Gorgon::Gaming::Camera{
                camera.target,
                camera.offset,
                camera.zoom,
                camera.rotation
            };
        });

        if(render){
            Each<Component::Transform, Component::RectangleDrawer>([&](Component::Transform &t, Component::RectangleDrawer &sr) {
                auto *d = sr.Drawable();
                if(!d || !sr.Visible()) return;

                Gorgon::Geometry::Rectanglef rect={
                        t.position,
                        Gorgon::Geometry::Sizef(t.scale.Width * sr.Size().Width,
                                                t.scale.Height * sr.Size().Height)
                };
                if(sr.Flip()){
                    rect=Gorgon::Geometry::Rectanglef(rect.TopRight(),rect.BottomLeft());
                }
                
                d->DrawStretched(*this,
                    float(t.order)/255.0f,
                    rect,
                    sr.Tint());
            });
            
            RunScriptStage(ECS::ScriptStage::RENDER);   
        }
        inputManager.Clear();
    }
}