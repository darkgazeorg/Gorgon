#include"Layer.h"
#include "../Graphics.h"
#include "../GL.h"
#include "Gorgon/Utils/Assert.h"
#include "../Graphics/Shaders.h"
namespace Gorgon{
    extern Graphics::RGBAf LayerColor;
    extern Geometry::Size ScreenSize;
    namespace Gaming{

        void Layer::Render(){
            using namespace Gorgon::Graphics::internal;
            using namespace Gorgon::Graphics;
            
            if(!isvisible) return;
            
            auto prev_col = LayerColor;
            LayerColor *= tint;
            
            dotransformandclip();
            
            //apply the camera, the original transform is restored before rendering the children
            Gorgon::Geometry::Transform3D layerTransform=Transform;
            Transform*=camera.GetMatrix();
            
            bool isclipset = false;
            
            Geometry::Rectangle prevclip;
            
            //clip drawing to the visible area of the layer
            if(clippingenabled) {
                isclipset = GL::IsClipEnabled();
                GL::SetClipEnabled(true);
                
                prevclip = cliprectangle;
                
                cliprectangle = {Clip.Left, (Gorgon::ScreenSize.Height-Clip.Top)-Clip.Height(), Clip.Width(), Clip.Height()};
                GL::SetClipRectangle(cliprectangle);
            }
            
            preparedepth();

            ActivateQuadVertices();
            
            //operations are executed in between surfaces according to their index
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
                
                //switch the target when mask drawing starts or ends
                if(surface.GetDrawMode() == ToMask && current != ToMask) {
                    GL::SetMaskBlending();
                    mask.Use();
                }
                
                if(surface.GetDrawMode() != ToMask && current == ToMask) {
                    GL::SetDefaultBlending();
                    mask.RenderToScreen();
                }
                
                current = surface.GetDrawMode();
                
                //surfaces without a texture are filled with color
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
                    
                    //frame buffers are stored upside down
                    if(surface.GetDrawMode()==FrameBuffer) {
                        tex.FlipY();
                    }
                    
                    //alpha only textures are colored with the tint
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
            
            //finish the mask if it is the last thing drawn
            if(current == ToMask) {
                GL::SetDefaultBlending();
                mask.RenderToScreen();
            }
            
            //children are not affected by the camera
            Transform=layerTransform;

            
            for(auto &l : children) {
                l.Render();
            }
            
            //restore the previous clipping state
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
        
        
    };
};