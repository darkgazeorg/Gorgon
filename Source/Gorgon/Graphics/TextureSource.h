#pragma once

#include "../Graphics.h"
#include "../GL.h"

namespace Gorgon::Graphics {

    /// This interface represents a GL texture source.
    class TextureSource {
    public:
        /// Should return GL::Texture to be drawn. This could be 0 to denote no texture is to be used.
        virtual GL::Texture GetID() const = 0;
        
        virtual ColorMode GetMode() const = 0;

        /// Should return the size of the image stored in texture. Not the whole texture size.
        virtual Geometry::Size GetImageSize() const = 0;

        /// Should return the coordinates of the texture to be used
        virtual const Geometry::Pointf *GetCoordinates() const = 0;

        /// Returns whether this texture uses only a part of the GL::Texture. This indicates that the tiling
        /// operations should be performed without texture repeating method.
        bool IsPartial() const {
            return memcmp(GetCoordinates(), fullcoordinates, sizeof(fullcoordinates))!=0;
        }

        /// Returns whether this texture repeats when UVs extend beyond [0, 1]. Default is Auto.
        virtual YesNoAuto GetRepeatingTexture() const {
            return YesNoAuto::Auto;
        }

    protected:
        /// Coordinates that selects the entire texture to be used
        static const Geometry::Pointf fullcoordinates[4];
    };

    namespace internal {


        extern GL::Texture LastTexture;

        void ActivateQuadVertices();
        void DrawQuadVertices();

    }

}