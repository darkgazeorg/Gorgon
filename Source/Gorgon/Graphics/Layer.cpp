#include "Layer.h"
#include "../Graphics.h"
#include "../GL.h"
#include "Gorgon/Utils/Assert.h"
#include "Shaders.h"

namespace Gorgon { 

    extern Graphics::RGBAf LayerColor;
    extern Geometry::Size ScreenSize;

namespace Graphics {

    void Layer::Draw(const TextureSource &image, Tiling tiling, const Geometry::Rectanglef &location, RGBAf color) {
        if(tiling==Tiling::None) {
            Draw(image, location.TopLeft(), location.TopRight(), location.BottomRight(), location.BottomLeft(), color);
        }
        else if(!image.IsPartial()) {			
            if(tiling == Tiling::Both) {
                auto texc = image.GetCoordinates();
                auto sz   = image.GetImageSize();

                Geometry::Rectanglef r ={texc[0], texc[2]};
                auto wr = location.Width / sz.Width;
                auto hr = location.Height / sz.Height;

                surfaces.emplace_back(image,
                    location.TopLeft(), location.TopRight(), location.BottomRight(), location.BottomLeft(),
                    r.TopLeft(), Geometry::Pointf{r.X + r.Width*wr, r.Y}, Geometry::Pointf{r.X + r.Width*wr, r.Y + r.Height*hr}, Geometry::Pointf{r.X, r.Y + r.Height*hr},
                    color*this->color, mode, false);
            }
            else if(tiling == Tiling::Horizontal) {
                auto texc = image.GetCoordinates();
                auto sz   = image.GetImageSize();

                Geometry::Rectanglef r ={texc[0], texc[2]};
                auto wr = location.Width / sz.Width;

                surfaces.emplace_back(image,
                    location.TopLeft(), location.TopRight(), location.BottomRight(), location.BottomLeft(),
                    r.TopLeft(), Geometry::Pointf{r.X + r.Width*wr, r.Y}, Geometry::Pointf{r.X + r.Width*wr, r.Bottom()}, r.BottomLeft(),
                    color*this->color, mode, false);
            }
            else {
                auto texc = image.GetCoordinates();
                auto sz   = image.GetImageSize();

                Geometry::Rectanglef r ={texc[0], texc[2]};
                auto hr = location.Height / sz.Height;

                surfaces.emplace_back(image,
                    location.TopLeft(), location.TopRight(), location.BottomRight(), location.BottomLeft(),
                    r.TopLeft(), r.TopRight(), Geometry::Pointf{r.Right(), r.Y + r.Height*hr}, Geometry::Pointf{r.X, r.Y + r.Height*hr},
                    color*this->color, mode, false);
            }
        }
        else {
            Utils::NotImplemented("Tiled atlas rendering");
        }
    }

    void Layer::preparedepth() {
        if(surfaces.empty()) return;

        bool hasdepth = false;
        for(auto &surface : surfaces) {
            if(surface.HasDepth()) {
                hasdepth = true;
                break;
            }
        }

        //if z is always 0, drawing order is enough
        if(hasdepth || depthused) {
            GL::ClearDepth();
        }

        depthused = hasdepth;
    }

    void Layer::Render() {
        using namespace internal;

        if(!isvisible) return;

        auto prev_col = LayerColor;
        LayerColor *= tint;

        dotransformandclip();

        

        bool isclipset = false;
        
        Geometry::Rectangle prevclip;

        if(clippingenabled) {
            isclipset = GL::IsClipEnabled();
            GL::SetClipEnabled(true);
            
            prevclip = cliprectangle;
            
            cliprectangle = {Clip.Left, (ScreenSize.Height-Clip.Top)-Clip.Height(), Clip.Width(), Clip.Height()};
            GL::SetClipRectangle(cliprectangle);
        }

        preparedepth();

        ActivateQuadVertices();
        
        int ind = 0;
        auto nextop = operations.begin();
        int nextopind = -1;
        if(nextop != operations.end())
            nextopind = (int)nextop->index;

        DrawMode current = Normal;

        for(auto &surface : surfaces) {            
            while(ind == nextopind) {
                switch(nextop->type) {
                case Operation::NewMask:
                    mask.Use();
                    GL::SetClearColor(1.0f, 0, 0, 0);
                    GL::Clear();
                    GL::SetDefaultClear();
                    mask.RenderToScreen();
                    break;
                }

                ++nextop;
                if(nextop != operations.end())
                    nextopind = (int)nextop->index;
                else
                    nextopind = -1;

                ind++;
            }

            if(surface.GetDrawMode() == ToMask && current != ToMask) {
                GL::SetMaskBlending();
                mask.Use();
            }

            if(surface.GetDrawMode() != ToMask && current == ToMask) {
                GL::SetDefaultBlending();
                mask.RenderToScreen();
            }

            current = surface.GetDrawMode();

            if(!surface.IsSet()) {
                if(surface.GetDrawMode() == UseMask) {
                    MaskedFillShader::Use()
                        .SetTint(surface.GetColor()*LayerColor)
                        .SetVertexCoords(surface.GetVertices(Transform))
                        .SetMask(mask.GetTexture())
                        .SetClampUV(surface.ClampUV())
                    ;
            }
                else {
                    FillShader::Use(surface.GetDrawMode() == ToMask ? ShaderMode::ToMask : ShaderMode::Normal)
                        .SetTint(surface.GetColor()*LayerColor)
                        .SetVertexCoords(surface.GetVertices(Transform))
                    ;
                }
            }
            else {
                auto tex=surface.GetTextureCoords();

                if(surface.GetDrawMode()==FrameBuffer) {
                    tex.FlipY();
                }

                if(surface.GetMode() == ColorMode::Alpha) {
                    if(surface.GetDrawMode() == UseMask) {
                        MaskedAlphaShader::Use()
                            .SetTint(surface.GetColor()*LayerColor)
                            .SetAlpha(surface.TextureID())
                            .SetVertexCoords(surface.GetVertices(Transform))
                            .SetTextureCoords(tex)
                            .SetMask(mask.GetTexture())
                            .SetClampUV(surface.ClampUV())
                        ;
                    }
                    else {
                        AlphaShader::Use(surface.GetDrawMode() == ToMask ? ShaderMode::ToMask : ShaderMode::Normal)
                            .SetTint(surface.GetColor()*LayerColor)
                            .SetAlpha(surface.TextureID())
                            .SetVertexCoords(surface.GetVertices(Transform))
                            .SetTextureCoords(tex)
                            .SetClampUV(surface.ClampUV())
                        ;
                    }
                }
                else {
                    if(surface.GetDrawMode() == UseMask) {
                        MaskedShader::Use()
                            .SetTint(surface.GetColor()*LayerColor)
                            .SetDiffuse(surface.TextureID())
                            .SetVertexCoords(surface.GetVertices(Transform))
                            .SetTextureCoords(tex)
                            .SetMask(mask.GetTexture())
                            .SetClampUV(surface.ClampUV())
                        ;
                    }
                    else {
                        SimpleShader::Use(surface.GetDrawMode() == ToMask ? ShaderMode::ToMask : ShaderMode::Normal)
                            .SetTint(surface.GetColor()*LayerColor)
                            .SetDiffuse(surface.TextureID())
                            .SetVertexCoords(surface.GetVertices(Transform))
                            .SetTextureCoords(tex)
                            .SetClampUV(surface.ClampUV())
                        ;
                    }
                }
            }

            DrawQuadVertices();
            ind++;
        }
        
        if(current == ToMask) {
            GL::SetDefaultBlending();
            mask.RenderToScreen();
        }
        

        for(auto &l : children) {
            l.Render();
        }

        if(clippingenabled) {
            if(!isclipset)
                GL::SetClipEnabled(false);
            else {
                cliprectangle = prevclip;
                GL::SetClipRectangle(cliprectangle);
            }
        }

        reverttransformandclip();
        LayerColor = prev_col;
    }

    GL::FrameBuffer Layer::mask;
    bool Layer::depthused = false;
    Geometry::Rectangle Layer::cliprectangle;

} }
