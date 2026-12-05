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
            speaker_vectors[i] = speaker_locations[i].Normalize() * -1;
        }

        left  = { std::cos(PI-auricleangle), -std::sin(PI-auricleangle), 0};
        right = { std::cos(   auricleangle), -std::sin(   auricleangle), 0};
    }
    
}
