#pragma once

#include "../UI/ComponentStackWidget.h"
#include "../Property.h"
#include "Layerbox.h"

#include "Registry.h"

#include "../Graphics/Bitmap.h"

namespace Gorgon :: Widgets {
    
    /**
     * This class shows a color plane allowing user to select one of them. The selected color may
     * have a border according to the template. It is also possible to adjust how it will be 
     * presented: as a list or as a wheel. Finally, it will be possible to use add fixed colors to
     * be displayed in the list. ColorPlane works with RGBAf, which can be substituted for RGBA when
     * needed.
     */
    class ColorPlane : public UI::ComponentStackWidget {
    public:
        using ColorType = Graphics::RGBAf;
        
        /// Color plane modes
        enum Mode {
            List,
        };
        
        /// Display density constants
        enum Density {
            Low,
            Medium,
            High,
            VeryHigh
        };
        
        explicit ColorPlane(Registry::TemplateType type = Registry::ColorPlane_Regular) : 
            ColorPlane(Registry::Active()[type]) 
        { }

        explicit ColorPlane(const UI::Template &temp);

        /// Returns the current color
        ColorType GetValue() const {
            return color;
        }
        
        /// Sets the color. If the color does not match any color exactly, nothing will be shown as
        /// selected.
        void SetValue(const ColorType &value) {
            if(color == value)
                return;
            
            color = value;
            Refresh();
            ChangedEvent(value);
        }
        
        /// Sets the color. If the color does not match any color exactly, nothing will be shown as
        /// selected.
        ColorPlane &operator =(const ColorType &value) {
            SetValue(value);
            
            return *this;
        }
        
        /// Returns the current color
        operator ColorType() const {
            return GetValue();
        }
        
        //Get/Set/Property Mode
        
        
        virtual bool Activate() override {
            return Focus();
        }
        
        
        //SetCellSize
        
        
        void Refresh();
        
        Event<ColorPlane, Graphics::RGBAf> ChangedEvent = Event<ColorPlane, Graphics::RGBAf>{*this};
        Event<ColorPlane, bool /*alpha*/> ClickedEvent = Event<ColorPlane, bool>{*this};
        
        /// Huedensity changes the number of different hue values displayed
        PROPERTY_REFRESH_VN(ColorPlane, , Density, HueDensity, huedensity);
        
        /// LCDensity changes the number of different luminance chromacity pairs displayed
        PROPERTY_REFRESH_VN(ColorPlane, , Density, LCDensity, lcdensity);
        
        /// Controls whether alpha channel will be displayed
        PROPERTY_REFRESH_VN(ColorPlane, Boolean, bool, Alpha, alpha);
        
        /// Sentinel value indicating automatic spacing derived from the parent container.
        static constexpr int AutomaticSpacing = -1;

        /// Controls the spacing between colors in pixels. Set to AutomaticSpacing for automatic spacing.
        PROPERTY_REFRESH_VN(ColorPlane, , int, Spacing, spacing);

        /// Returns the (x, y) grid index of the currently selected color, where (0, 0) is the
        /// first color and (1, 0) is the next. Returns (-1, -1) if the current color is not in
        /// the plane.
        Geometry::Point GetSelectionIndex() const;

        /// Returns the color at the given (x, y) grid index. Returns Transparent if the index is
        /// out of range.
        ColorType GetColorAt(Geometry::Point index) const;

        /// Returns the color at the given (x, y) grid index. Returns Transparent if the index is
        /// out of range.
        ColorType GetColorAt(int x, int y) const {
            return GetColorAt({x, y});
        }

        /// Handles keyboard input for color selection and arrow-key navigation.
        bool KeyPressed(Input::Key key, float status) override;

    private:
        Density lcdensity  = Medium;
        Density huedensity = Medium;
        bool alpha = false;
        
        Geometry::Pointf grayscaleoffset = {0, 0};
        Geometry::Pointf colortableoffset = {0, 0};
        Geometry::Pointf halftableoffset = {0, 0};
        Geometry::Pointf alphaoffset = {0, 0};
        Geometry::Sizef  stride = {0, 0};
        
        const std::vector<int> *htbl = nullptr;
        const std::vector<std::pair<int, int>> *lctbl = nullptr;

        Graphics::Layer  displaylayer;
        Input::Layer     inputlayer;
        Graphics::Bitmap display;
        Graphics::Bitmap selection;

        int spacing = AutomaticSpacing; ///< Spacing between colors in pixels, or AutomaticSpacing.
        
        ColorType color = Graphics::Color::Black;
    
    protected:
        /// Returns the (columns, rows) dimensions of the color grid.
        Geometry::Size getgridsize() const;

        virtual void resize(const Geometry::Size &size) override;

        void click(Geometry::Point location);
        
        Gorgon::Layer &getlayer() const {
            return stack.GetLayerOf(stack.IndexOfTag(UI::ComponentTemplate::ContentsTag));
        }
        
        Geometry::Size getinteriorsize() const {
            return getlayer().GetSize();
        }

        /// Refreshes the color plane layout after being added to a parent container.
        void addedto(UI::WidgetContainer &parent) override {
            ComponentStackWidget::addedto(parent);
            Refresh();
        }
        
        bool allowfocus() const override {
            return !HasParent() || GetParent().CurrentFocusStrategy() == UI::WidgetContainer::AllowAll;
        }

        
        static const std::vector<std::pair<int, int>> lcpairs5;
        static const std::vector<std::pair<int, int>> lcpairs7;
        static const std::vector<std::pair<int, int>> lcpairs9;
        static const std::vector<std::pair<int, int>> lcpairs13;
        
        static const std::vector<int> huetable6;
        static const std::vector<int> huetable8;
        static const std::vector<int> huetable12;
        static const std::vector<int> huetable24;
    };
    
    
}
