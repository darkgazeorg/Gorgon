#include "Listener.h"
#include <cmath>

namespace Gorgon :: Audio {

    void Listener::orientcalc() {
        auto fwd = orientation.Distance() > 1e-6f ? orientation.Normalize() : Geometry::Point3D{0, 1, 0};
        auto side = fwd.CrossProduct(up);
        if(side.Distance() <= 1e-6f) {
            Geometry::Point3D fallback = std::abs(fwd.Z) < 0.9f ? Geometry::Point3D{0, 0, 1} : Geometry::Point3D{0, 1, 0};
            side = fwd.CrossProduct(fallback);
        }
        side = side.Normalize();
        auto ortho_up = side.CrossProduct(fwd).Normalize();

        world_transform(0, 0) = side.X;
        world_transform(1, 0) = side.Y;
        world_transform(2, 0) = side.Z;

        world_transform(0, 1) = fwd.X;
        world_transform(1, 1) = fwd.Y;
        world_transform(2, 1) = fwd.Z;

        world_transform(0, 2) = ortho_up.X;
        world_transform(1, 2) = ortho_up.Y;
        world_transform(2, 2) = ortho_up.Z;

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
