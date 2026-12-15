#include "ColorPicker.h"
#include "../Input/Keyboard.h"


namespace Gorgon :: Widgets {
    
    ColorPicker::ColorPicker(const UI::Template &temp) :
        Inputbox<Graphics::RGBAf>(temp, Graphics::Color::Black),
        plane(
            *this,
             this->stack.GetTemplate(UI::ComponentTemplate::ListTag)  ? 
            *this->stack.GetTemplate(UI::ComponentTemplate::ListTag) :
             Registry::Active()[Registry::ColorPlane_Regular]
        ),
        backdrop([this]() {
            if(passthrough) {
                closing = true;
                return false;
            }

            Close();
            return true;
        })
    {
        stack.AddGenerator(UI::ComponentTemplate::ListTag, {}); 
        
        defaultsize  = plane.GetCurrentSize();
        
        updatevaluedisplay(false);
        
        stack.SetMouseUpEvent([this](auto tag, auto location, auto btn) {
            if(tag == UI::ComponentTemplate::NoTag) {
                int ind = stack.ComponentAt(location);
                
                if(ind != -1)
                    tag = stack.GetTemplate(ind).GetTag();
            }
            
            if(tag == UI::ComponentTemplate::ButtonTag) {
                return;
            }
            
            mouseup(tag, location, btn);
        });
        
        stack.SetMouseDownEvent([this](auto tag, auto location, auto btn) {
            if(tag == UI::ComponentTemplate::NoTag) {
                int ind = stack.ComponentAt(location);
                
                if(ind != -1)
                    tag = stack.GetTemplate(ind).GetTag();
            }
            
            if(tag == UI::ComponentTemplate::ButtonTag) {
                if(AllowFocus())
                    Focus();

                if(btn == Input::Mouse::Button::Left)
                    Toggle();
                
                return;
            }
            
            mousedown(tag, location, btn);
        });
        
        plane.ClickedEvent.Register([this](bool alphaclick) {
            bool eq = (*this == plane);
            
            *this = plane;
            ChangedEvent(*this);
            
            if(!alpha || eq || alphaclick)
                Close();
            
            if(autoselectall)
                SelectAll();
        });
    }
    
    void ColorPicker::SetDisplay(const DisplayType &value) {
        if(value == validator.Display)
            return;
        
        validator.Display = value;
        updatevaluedisplay(true);
    }
    
    void ColorPicker::Toggle() {
        if(opened)
            Close();
        else
            Open();
    }

    void ColorPicker::Open() {
        if(!HasParent())
            return;
        if(!GetParent().IsInPartialView(*this))
            return;
        if(opened)
            return;
        
        auto res = GetParent().RequestExtender(stack);
        
        if(!res.Extender)
            return;
        
        opened = true;
        closing = false;
        
        int below = res.TotalSize.Height - res.CoordinatesInExtender.Y - GetCurrentHeight();
        int above = res.CoordinatesInExtender.Y;
        reversed  = false;
        
        plane.Alpha      = alpha;
        plane.HueDensity = huedensity;
        plane.LCDensity  = lcdensity;
        
        if(below < defaultsize.Height && above > below) {
            plane.SetHeight(Pixels(std::min(defaultsize.Height, above)));
                
            reversed = true;
        }
        else {
            plane.SetHeight(Pixels(std::min(defaultsize.Height, below)));
        }
        
        int targetx = res.CoordinatesInExtender.X;

        if(targetx + plane.GetCurrentWidth() > res.TotalSize.Width) {
            targetx = res.TotalSize.Width - plane.GetCurrentWidth();
        }
        
        if(targetx < 0) {
            plane.SetWidth(Pixels(std::min(defaultsize.Width, res.TotalSize.Width - res.CoordinatesInExtender.X)));
            
            targetx = 0;
        }
        else {
            plane.SetWidth(Pixels(defaultsize.Width));
        }
        
        
        if(reversed) {
            plane.Move(Pixels(targetx, res.CoordinatesInExtender.Y - plane.GetCurrentHeight()));
        }
        else {
            plane.Move(Pixels(targetx, res.CoordinatesInExtender.Y + GetCurrentHeight()));
        }
        
        //plane.SetWidth(GetWidth());
        plane.SetFloating(true);
        plane = *this;
        res.Extender->GetLayer().Add(backdrop);
        res.Extender->Add(plane);
        
        stack.AddCondition(UI::ComponentCondition::Opened);
        stack.SetFrameEvent(std::bind(&ColorPicker::checkfocus, this));
    }
    
    void ColorPicker::Close() {
        if(!opened)
            return;
        
        opened = false;
        closing = false;
        stack.RemoveCondition(UI::ComponentCondition::Opened);
        stack.RemoveFrameEvent();
        plane.Remove();
        if(backdrop.HasParent())
            backdrop.GetParent().Remove(backdrop);
    }
    
    void ColorPicker::checkfocus() {
        if(closing || !this->IsFocused())
            Close();
    }

    bool ColorPicker::KeyPressed(Input::Key key, float status) {
        namespace Key = Input::Keyboard::Keycodes;

        if(opened) {
            if(key == Key::Left || key == Key::Right || key == Key::Up || key == Key::Down) {
                if(status) {
                    plane.ColorPlane::KeyPressed(key, status);
                    if(*this != plane) {
                        *this = plane;
                        ChangedEvent(*this);
                        if(autoselectall)
                            SelectAll();
                    }
                    return true;
                }
                return false;
            }

            if(status && (key == Key::Enter || key == Key::Numpad_Enter || key == Key::Space || key == Key::Escape)) {
                Close();
                return true;
            }
        }

        return Inputbox<Graphics::RGBAf>::KeyPressed(key, status);
    }
    
    constexpr ColorPicker::Density ColorPicker::Low;
    constexpr ColorPicker::Density ColorPicker::Medium;
    constexpr ColorPicker::Density ColorPicker::High;
    constexpr ColorPicker::Density ColorPicker::VeryHigh;
            
    constexpr ColorPicker::DisplayType ColorPicker::Hex;
    constexpr ColorPicker::DisplayType ColorPicker::HTML;
    constexpr ColorPicker::DisplayType ColorPicker::RGBAf;
    
}
