#include "Environment.h"

 
namespace Gorgon :: Audio {
    void Environment::init() {
        float maxboost = 0;
        for(int i=0; i<4; i++) {
            speaker_boost  [i] = speaker_locations[i].Distance();
			if(speaker_boost[i] > maxboost) maxboost = speaker_boost[i];
        }

		for(int i=0; i<4; i++) {
			speaker_boost[i] -= maxboost;
		}
		
		updateorientation();
    }
    
    void Environment::updateorientation() {
        left  = listener.transform * Geometry::Point3D(std::cos(PI-auricleangle), -std::sin(PI-auricleangle), 0);
        right = listener.transform * Geometry::Point3D( std::cos(   auricleangle), -std::sin(   auricleangle), 0);
            
        for(int i=0; i<4; i++) {
            speaker_vectors[i] = listener.transform * (speaker_locations[i].Normalize() * -1);
        }
    }
    
    void Listener::orientcalc() {
        auto side = orientation.CrossProduct(up);
        world_transform(0, 0) = side.X;
        world_transform(1, 0) = side.Y;
        world_transform(2, 0) = side.Z;
        
        world_transform(0, 1) = orientation.X;
        world_transform(1, 1) = orientation.Y;
        world_transform(2, 1) = orientation.Z;
        
        world_transform(0, 2) = up.X;
        world_transform(1, 2) = up.Y;
        world_transform(2, 2) = up.Z;
        
        rotcalc();
    }

    void Listener::rotcalc() {
        float c = std::cos(rotation);
        float s = std::sin(rotation);

        for(int r = 0; r < 3; r++) {
            float sx = world_transform.Get(r, 0);
            float sy = world_transform.Get(r, 1);
            transform(r, 0) =  sx * c + sy * s;
            transform(r, 1) = -sx * s + sy * c;
            transform(r, 2) = world_transform.Get(r, 2);
        }

        poscalc();

        env->updateorientation();
    }

}
