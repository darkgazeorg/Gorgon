#pragma once

#include "../Graphics.h"
#include "Color.h"
#include "../Geometry/Point3D.h"
#include "../Geometry/Point.h"
#include "../Geometry/Size.h"
#include "../Geometry/Rectangle.h"
#include "TextureSource.h"

namespace Gorgon :: Graphics {

	/// This interface defines a class that can be used as a common target for texture based drawing.
	///
	/// Some variants of Draw accept a z coordinate, others use 0. It should be between -1 and 1, anything
	/// outside this range is not displayed. Smaller z is closer to the viewer and surfaces with the same z are
	/// displayed in the order they are drawn. z only orders the surfaces of the same target. Fully transparent
	/// pixels do not hide what is behind them, however, partially transparent surfaces should be drawn after
	/// the surfaces behind them. z has no effect while drawing to a mask.
	class TextureTarget {
	public:
		enum DrawMode {
			Normal,
			FrameBuffer,
			ToMask,
			UseMask
		};

		/// Draws a simple texture to the screen. This variant allows every corner on the target to be specified. The texture target should
		/// be cleared before the texture drawn on it is destroyed
		virtual void Draw(const TextureSource &image, const Geometry::Pointf &p1, const Geometry::Pointf &p2, 
			const Geometry::Pointf &p3, const Geometry::Pointf &p4, RGBAf color = RGBAf(1.f)) = 0;

		/// Draws a textureless solid colored rectangle on the screen.
		virtual void Draw(const Geometry::Pointf &p1, const Geometry::Pointf &p2, 
			const Geometry::Pointf &p3, const Geometry::Pointf &p4, RGBAf color = RGBAf(1.f)) = 0;

		virtual void Draw(const TextureSource &image, const Geometry::Point3D &p1, const Geometry::Point3D &p2, 
			const Geometry::Point3D &p3, const Geometry::Point3D &p4, RGBAf color = RGBAf(1.f)) = 0;

		/// Draws a textureless solid colored rectangle on the screen.
		virtual void Draw(const Geometry::Point3D &p1, const Geometry::Point3D &p2, 
			const Geometry::Point3D &p3, const Geometry::Point3D &p4, RGBAf color = RGBAf(1.f)) = 0;
		
		/// Draws a textureless solid colored rectangle on the screen.
		virtual void Draw(float x, float y, const Geometry::Sizef &size, RGBAf color = RGBAf(1.f)) {
			Draw({x, y, size}, color);
		}

		/// Draws a textureless solid colored rectangle on the screen.
		virtual void Draw(const Geometry::Pointf &location, float w, float h, RGBAf color = RGBAf(1.f)) {
			Draw({location, w, h}, color);
		}

		/// Draws a textureless solid colored rectangle on the screen.
		virtual void Draw(float x, float y, float w, float h, RGBAf color = RGBAf(1.f)) {
			Draw({x, y, w, h}, color);
		}

		/// Draws a textureless solid colored rectangle on the screen.
		virtual void Draw(int x, int y, int w, int h, RGBAf color = RGBAf(1.f)) {
			Draw({float(x), float(y), float(w), float(h)}, color);
		}

		/// Draws a textureless solid colored rectangle on the screen.
		virtual void Draw(const Geometry::Pointf &location, const Geometry::Sizef &size, RGBAf color = RGBAf(1.f)) {
			Draw({location, size}, color);
		}

		/// Draws a textureless solid colored rectangle on the screen.
		virtual void Draw(const Geometry::Rectanglef &location, RGBAf color = RGBAf(1.f)) {
			Draw(location.TopLeft(), location.TopRight(), location.BottomRight(), location.BottomLeft(), color);
		}

		/// Draws a textureless solid colored rectangle to cover the texture target.
		virtual void Draw(RGBAf color = RGBAf(1.f)) {
			Draw({0.f, 0.f}, Geometry::Sizef(GetTargetSize()), color);
		}


		/// Draws a textureless solid colored rectangle on the screen.
		virtual void Draw(float x, float y,float z, const Geometry::Sizef &size, RGBAf color = RGBAf(1.f)) {
			Draw(z,{x, y, size}, color);
		}

		/// Draws a textureless solid colored rectangle on the screen.
		virtual void Draw(const Geometry::Point3D &location, float w, float h, RGBAf color = RGBAf(1.f)) {
			Draw(location.Z,{Gorgon::Geometry::Pointf{location.X,location.Y}, w, h}, color);
		}

		/// Draws a textureless solid colored rectangle on the screen.
		virtual void Draw(const Geometry::Point3D &location, const Geometry::Sizef &size, RGBAf color = RGBAf(1.f)) {
			Draw(location.Z,{Gorgon::Geometry::Pointf(location.X,location.Y), size}, color);
		}

		/// Draws a textureless solid colored rectangle on the screen.
		virtual void Draw(float z,const Geometry::Rectanglef &location, RGBAf color = RGBAf(1.f)) {
			Draw(Gorgon::Geometry::Point3D{location.TopLeft(),z},
				 Gorgon::Geometry::Point3D{location.TopRight(),z}, 
				 Gorgon::Geometry::Point3D{location.BottomRight(),z}, 
				 Gorgon::Geometry::Point3D{location.BottomLeft(),z}, color);
		}

		/// Draws a textureless solid colored rectangle to cover the texture target.
		virtual void Draw(RGBAf color,float z) {
			Draw({0.f, 0.f,z}, Geometry::Sizef(GetTargetSize()), color);
		}

		/// Draws a simple texture to the screen. This variant allows every corner on the target and on the texture be specified. The texture 
		/// target should be cleared before the texture drawn on it is destroyed
		virtual void Draw(const TextureSource &image,
			const Geometry::Pointf &p1, const Geometry::Pointf &p2, 
			const Geometry::Pointf &p3, const Geometry::Pointf &p4, 
			const Geometry::Pointf &tex1, const Geometry::Pointf &tex2, 
			const Geometry::Pointf &tex3, const Geometry::Pointf &tex4, RGBAf color = RGBAf(1.f)) = 0;
		
		virtual void Draw(const TextureSource &image,
			const Geometry::Point3D &p1, const Geometry::Point3D &p2, 
			const Geometry::Point3D &p3, const Geometry::Point3D &p4, 
			const Geometry::Pointf &tex1, const Geometry::Pointf &tex2, 
			const Geometry::Pointf &tex3, const Geometry::Pointf &tex4, RGBAf color = RGBAf(1.f)) = 0;

		/// Draws a simple image to the screen to the given position
		virtual void Draw(const TextureSource &image, const Geometry::Pointf &location, RGBAf color) {
			Draw(image, {location, image.GetImageSize()}, color);
		}

		/// Draws a simple image to the screen to the given position with the given size.
		virtual void Draw(const TextureSource &image, const Geometry::Rectanglef &location, RGBAf color = RGBAf(1.f)) {
			Draw(image, location.TopLeft(), location.TopRight(), location.BottomRight(), location.BottomLeft(), color);
		}

		/// Draws a simple image to the screen using the given tiling method, coordinates and size
		virtual void Draw(const TextureSource &image, Tiling tiling, const Geometry::Rectanglef &location, RGBAf color = RGBAf(1.f)) = 0;

		/// Clears drawing buffer, in layer architecture this request only affects
		/// the layer itself, not its children
		virtual void Clear()=0;

		/// Get size of the target
		virtual Geometry::Size GetTargetSize() const = 0;
		
		/// Returns current draw mode
		virtual DrawMode GetDrawMode() const = 0;

		/// Sets current draw mode
		virtual void SetDrawMode(DrawMode mode) = 0 ;

		/// Should queue the start of a new mask. Only one mask buffer exists and it will be cleared and reused.
		virtual void NewMask() = 0;
<<<<<<< HEAD
		/// @brief  Draws a spritesheet with full transform and pivot-size  
        /// @param image spritesheet / atlas
        /// @param rect the rectangular region inside of the spritesheet(pivot & size) which we will use it to take the texture part we want
        /// @param position world-screen location 
        /// @param rotation world-screen rotation 
=======

		/// @brief  Draws a part of a spritesheet to the given position with the given size
        /// @param image spritesheet / atlas
        /// @param rect the rectangular region inside of the spritesheet that will be drawn, in pixels
        /// @param position world-screen location of the top left corner
>>>>>>> main
        /// @param size world-screen size
        /// @param color color tint
        virtual void Draw(const Gorgon::Graphics::TextureSource &image ,const Geometry::Rectanglef& rect,const Geometry::Pointf& position,const Geometry::Sizef& size,Gorgon::Graphics::RGBAf color = Gorgon::Graphics::RGBAf(1.f)){
            auto imgsize = image.GetImageSize();
            if(imgsize.Width == 0 || imgsize.Height == 0) return;

            float u0 = rect.X / imgsize.Width;
            float v0 = rect.Y / imgsize.Height;
            float u1 = (rect.X + rect.Width)  / imgsize.Width;
            float v1 = (rect.Y + rect.Height) / imgsize.Height;

            const Geometry::Pointf *c = image.GetCoordinates(); 
            auto lerpUV = [&](float u, float v) {
                return Geometry::Pointf(
                    c[0].X + (c[2].X - c[0].X) * u,
                    c[0].Y + (c[2].Y - c[0].Y) * v
                );
            };

            Geometry::Pointf t1 = lerpUV(u0, v0);
            Geometry::Pointf t2 = lerpUV(u1, v0);
            Geometry::Pointf t3 = lerpUV(u1, v1);
            Geometry::Pointf t4 = lerpUV(u0, v1);


            auto transform = [&](float x, float y) {
                return Geometry::Pointf(
                    x+position.X,
                    y+position.Y 
                );
            };

            Geometry::Pointf p1 = transform(0, 0); 
            Geometry::Pointf p2 = transform(size.Width,0); 
            Geometry::Pointf p3 = transform(size.Width,size.Height); 
            Geometry::Pointf p4 = transform(0,size.Height); 

            Draw(image, p1, p2, p3, p4, t1, t2, t3, t4, color);
        }

	};

}
