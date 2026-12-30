#pragma once
#include<Gorgon/Geometry.h>
#include"ComponentBase.h"
namespace Gorgon::Gaming::Component{

    /// Position and size of an entity in the world.
    struct Transform: public ComponentBase{ 
        using ComponentBase::ComponentBase;
        /// Top left corner.
        Gorgon::Geometry::Pointf position={0.0f,0.0f};
        /// rotation around the pivot point
        float rotation=0.0f;
        /// scale
        Gorgon::Geometry::Sizef scale{1.0f,1.0f};
        //layer order
        uint8_t order=0;
    };
};