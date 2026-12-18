#pragma once

#include "Gorgon/Layer.h"

namespace Gorgon::Input {

    /**
    * This class is a layer that can be used to block mouse input. It can be used
    * to prevent mouse events from being processed by other layers underneath it. 
    * It can be activated and deactivated as needed. This layer will never 
    * forward mouse events to its children, even if it is deactivated.
    */
    class MouseBlocker : public Gorgon::Layer {
    public:

        /// Activate the mouse blocker.
        void Activate() {
            active = true;
        }

        /// Deactivate the mouse blocker.
        void Deactivate() {
            active = false;
        }

        /// Check if the mouse blocker is active.
        bool IsActive() const {
            return active;
        }

        /// Propagate a mouse event to the layer.
        virtual bool propagate_mouseevent(Input::Mouse::EventType evet, Geometry::Point location, Input::Mouse::Button button, float amount, MouseHandler &handlers) override {
            return active;
        }

    private:
        bool active = true;
    };

}