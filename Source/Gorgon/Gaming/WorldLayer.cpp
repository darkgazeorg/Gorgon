#include"WorldLayer.h"
#include"Components.h"
#include"Object.h"

namespace Gorgon::Gaming{

    Object WorldLayer::CreateSpriteObject(const Geometry::Pointf &position, const Geometry::Sizef &scale,
        const std::string &bitmapTag) {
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
            Clear();
            governor.Animate();
            Each<Component::Transform, Component::RectangleDrawer>([&](Component::Transform &t, Component::RectangleDrawer &sr) {
                auto *d = sr.Drawable();
                if(!d || !sr.Visible()) return;

                
                std::vector<Gorgon::Geometry::Pointf> points{
                    {0.0f,0.0f},
                    {1.0f,0.0f},
                    {1.0f,1.0f},
                    {0.0f,1.0f}
                };
                float cos_=std::cos(t.rotation*Gorgon::PI/(180.0f));
                float sin_=std::sin(t.rotation*Gorgon::PI/(180.0f));
                for (auto &p:points)
                {
                    p -= sr.Pivot();
                    p.X *= (t.scale.Width*sr.Size().Width);
                    p.Y *= (t.scale.Height*sr.Size().Height);
                    p={p.X*cos_-p.Y*sin_,p.X*sin_+p.Y*cos_};
                    p+=t.position;
                }
                
                float depth=1.0f-float(t.order)/255.0f;
                Gorgon::Geometry::Rectanglef textureCoords={
                    Gorgon::Geometry::Pointf{0.0f,0.0f},
                    Gorgon::Geometry::Pointf{1.0f,1.0f}
                };
                if(sr.Flip()) textureCoords=Gorgon::Geometry::Rectanglef(textureCoords.TopRight(),textureCoords.BottomLeft());
                d->Draw(*this,
                    {points[0].X,points[0].Y,depth},{points[1].X,points[1].Y,depth},{points[2].X,points[2].Y,depth},{points[3].X,points[3].Y,depth},
                    textureCoords.TopLeft(),textureCoords.TopRight(),textureCoords.BottomRight(),textureCoords.BottomLeft(),
                    sr.Tint());
            });
            
            RunScriptStage(ECS::ScriptStage::RENDER);   
        }
        inputManager.Clear();
    }
}