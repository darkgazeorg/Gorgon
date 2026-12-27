#pragma once
#include<Gorgon/Graphics/TextureAnimation.h>
#include<Gorgon/Animation/Instance.h>
#include<Gorgon/Animation.h>
#include<memory>
#pragma once
#include <memory>
#include <utility>
#include <Gorgon/Animation.h>
#include <Gorgon/Graphics/Animations.h>
#include"RectangleDrawer.h"
#include "ComponentBase.h"

namespace Gorgon::Gaming::Component{

/// Plays an animation clip at the Transform of the entity.
struct AnimationPlayer: public ComponentBase{
    
    /// Controls the timing of the animation. Kept on the heap so its address is stable.
    std::unique_ptr<Gorgon::Animation::Controller> controller;
    
    void detach() {
        if(!controller) return;               
        if(auto *sr = owner().GetComponent<RectangleDrawer>())
            sr->ClearDrawable();
    }
    public:
    using ComponentBase::ComponentBase;
    /// Creates a player that starts playing the given clip. Governor is generally the scene.
    AnimationPlayer(Gorgon::Gaming::Object object)
        : ComponentBase::ComponentBase(object), controller(std::make_unique<Gorgon::Animation::Controller>()) {
            
            Gorgon::Animation::Governor* governor=owner().GetScene();
            controller->SetGovernor(*governor);
            if(!object.HasComponent<RectangleDrawer>()){throw std::runtime_error("Animation controller cannot be attached an object which does not has a SpriteRenderer!");}
        }
        /// Players can be moved but not copied.
        AnimationPlayer(AnimationPlayer &&) = default;
        AnimationPlayer &operator=(AnimationPlayer &&other) {
            if(this != &other) {
                controller  = std::move(other.controller);
            }
            return *this;
        }
        AnimationPlayer(const AnimationPlayer &) = delete;
        AnimationPlayer &operator=(const AnimationPlayer &) = delete;
        ~AnimationPlayer() { detach(); }
        /// Changes the clip 
        void SetClip(const std::string& animationTag, bool loop = true) {
            auto sRenderer=owner().GetComponent<RectangleDrawer>();
            if(!sRenderer || !controller) throw std::runtime_error("Invalid Clip Tag!");
            controller->Reset();
            sRenderer->SetDrawable(animationTag,*controller);
            controller->SetLength(unsigned(std::max(0, sRenderer->Drawable()->GetDuration())));

            if(loop) controller->Loop(); 
            else controller->Play();
        }
        /// Returns Controller
        Gorgon::Animation::Controller& GetController(){return *controller.get();}
    };
};