#pragma once

#include<Gorgon/Geometry.h> 
#include"ComponentBase.h"
namespace Gorgon::Gaming::Component{
    /// Makes the scene camera follow the center of the Transform of the entity.
    struct Camera2D: public ComponentBase{
        using ComponentBase::ComponentBase;
        /// Point on the world where the camera lock.
        Gorgon::Geometry::Pointf target={0.0f,0.0f};
        /// Point on the screen where the target is displayed.
        Gorgon::Geometry::Pointf offset={0.0f,0.0f};
        /// Zoom factor, 1 is the original size.
        float zoom=1;
        /// Rotation around the target in degrees.
        float rotation=0;
        //Smooth Follow Camera TODO
        
    };
};