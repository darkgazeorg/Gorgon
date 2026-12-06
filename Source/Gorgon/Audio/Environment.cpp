#include "Environment.h"
#include "Gorgon/Audio.h"

 
namespace Gorgon :: Audio {

    void Environment::update() {
        std::lock_guard guard(internal::audiosync);

        float maxboost = 0;
        for(int i=0; i<4; i++) {
            speaker_boost  [i] = speaker_locations[i].Distance();
			if(speaker_boost[i] > maxboost) maxboost = speaker_boost[i];
        }

		for(int i=0; i<4; i++) {
			speaker_boost[i] -= maxboost;
		}
        
        for(int i=0; i<4; i++) {
            auto d = speaker_locations[i].Distance();
            speaker_vectors[i] = d > 1e-6f ? speaker_locations[i] / d : Geometry::Point3D{0, 0, 0};
        }

        left  = { std::cos(PI-auricleangle), std::sin(PI-auricleangle), 0};
        right = { std::cos(   auricleangle), std::sin(   auricleangle), 0};
    }
    
}
