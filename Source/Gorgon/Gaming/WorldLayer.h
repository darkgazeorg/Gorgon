#pragma once 

#include"ECS/World.h"
#include"Layer.h"
#include"../Animation.h"
#include"AssetManager.h"
#include"InputManager.hpp"
namespace Gorgon::Gaming{

    class Object;

    class WorldLayer : public ECS::World , public Gaming::Layer {
        public:
        Gorgon::Animation::Governor governor;
        /// Keyboard state, updated by keyevent.
        InputManager inputManager;
        /// Assets of the scene.
        AssetManager assetManager;

        WorldLayer():ECS::World(*this){}
        WorldLayer(const WorldLayer& layer)=default;


        /// Creates an object that draws the bitmap with the given tag. The bitmap should already be
        /// loaded. bitmaprect is not used yet, the entire bitmap is drawn.
        Object CreateSpriteObject(const Geometry::Pointf& position, const Geometry::Sizef& scale ,const std::string& bitmapTag,const Geometry::Rectanglef& bitmaprect);
        /// Creates an object that plays the animation with the given tag. The animation should
        /// already be loaded, throws if it is not.
        Object CreateAnimatedObject(const Geometry::Pointf& position, const Geometry::Sizef& scale ,const std::string& animationTag,bool loop);
        
        void Step(unsigned int delta,bool render=true);

    };
}