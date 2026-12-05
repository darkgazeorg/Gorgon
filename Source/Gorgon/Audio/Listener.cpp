#include "Listener.h"

namespace Gorgon :: Audio {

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
    }
}
