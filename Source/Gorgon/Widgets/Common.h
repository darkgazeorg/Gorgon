#pragma once

#include "../Layer.h"
#include "../Input/Mouse.h"

#include <functional>

namespace Gorgon :: Widgets {

    ///@cond internal
    namespace internal {
        /// A full-bounds overlay layer used by popups (e.g., Dropdown, ColorPicker) to intercept
        /// clicks outside the popup widget and trigger dismissal.
        class ClickAwayLayer : public Gorgon::Layer {
        public:
            /// Constructs a click-away layer with a callback invoked when the popup should close.
            explicit ClickAwayLayer(std::function<void()> onclose) : onclose(std::move(onclose)) {}

            /// Attaches this backdrop layer to the given parent layer and resets deferred close state.
            void Attach(Gorgon::Layer &parent) {
                closing = false;
                parent.Add(*this);
            }

            /// Detaches this backdrop layer from its parent layer and resets deferred close state.
            void Detach() {
                closing = false;
                if(HasParent())
                    GetParent().Remove(*this);
            }

            /// Sets whether click-away events pass through to underlying layers.
            void SetPassThrough(bool value) {
                passthrough = value;
            }

            /// Returns whether click-away events pass through to underlying layers.
            bool GetPassThrough() const {
                return passthrough;
            }

            /// Returns whether a pass-through click-away occurred and the popup should close on the next frame.
            bool IsClosing() const {
                return closing;
            }

            /// Handles mouse events over the backdrop, either passing through with a deferred close
            /// or invoking the close callback immediately and consuming the event.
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

                    if(passthrough) {
                        closing = true;
                        return false;
                    }

                    if(onclose)
                        onclose();

                    handlers.Add(this);
                    return true;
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
            std::function<void()> onclose;
            /// Deferred close flag set during pass-through click-away so the popup closes on the next frame.
            bool closing = false;
            bool passthrough = false;
        };
    }
    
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
