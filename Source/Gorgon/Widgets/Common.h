#pragma once

#include "../Layer.h"
#include "../Input/Mouse.h"

#include <functional>

namespace Gorgon :: Widgets {

    namespace internal {
        class ClickAwayLayer : public Gorgon::Layer {
        public:
            explicit ClickAwayLayer(std::function<bool()> ondown) : ondown(std::move(ondown)) {}

            virtual bool propagate_mouseevent(Input::Mouse::EventType event, Geometry::Point location, Input::Mouse::Button, float, MouseHandler &handlers) override {
                if(event == Input::Mouse::EventType::Down) {
                    dotransformandclip(true);
                    auto curlocation = Transform * location;
                    auto size = GetCalculatedSize();
                    bool out =
                        curlocation.X < 0 ||
                        curlocation.Y < 0 ||
                        curlocation.X >= size.Width ||
                        curlocation.Y >= size.Height;
                    reverttransformandclip();

                    if(out)
                        return false;

                    if(ondown && ondown()) {
                        handlers.Add(this);
                        return true;
                    }

                    return false;
                }
                else if(
                    event == Input::Mouse::EventType::Up ||
                    event == Input::Mouse::EventType::MovePressed ||
                    event == Input::Mouse::EventType::DownPressed ||
                    event == Input::Mouse::EventType::Over ||
                    event == Input::Mouse::EventType::Out
                ) {
                    return true;
                }

                return false;
            }

        private:
            std::function<bool()> ondown;
        };
    }

    ///@cond internal
    
    template<class T_>
    float FloatDivider(T_ left, T_ min, T_ max) {
        if(min == max) return 0.f;
        
        return float(left - min) / float(max - min);
    }
    
    template<class T_>
    T_ FloatToValue(float value, T_ min, T_ max) {
        return T_((max - min) * value + min);
    }
    
    ///@endcond
    
}
