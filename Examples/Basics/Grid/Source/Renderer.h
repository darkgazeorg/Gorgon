#pragma once

#include "Scenario.h"

#include <Gorgon/Graphics/Bitmap.h>
#include <Gorgon/Graphics/Layer.h>

namespace GridExplorer {

    /// Renders square and hexagonal grids (tiles, heatmap, highlights, slice box, markers).
    class GridRenderer {
    public:
        GridRenderer();

        /// Draws the current state onto `layer`, centered inside `viewportSize`.
        void Render(Graphics::Layer &layer, const AppState &state, Size viewportSize);

        /// Converts a pixel coordinate inside `layer` to a grid cell coordinate.
        /// Returns {-1, -1} if outside the grid.
        Point PixelToCell(Point pixel, const AppState &state, Size viewportSize) const;

    private:
        struct Layout {
            int offsetX = 0;
            int offsetY = 0;
            int cellSize = 32;
            float hexRadius = 20.0f;
            float hexW = 34.0f;
            float hexH = 40.0f;
        };

        Layout computeLayout(const AppState &state, Size viewportSize) const;
        void   rebuildHexBitmaps(int radius, bool flat);
        void   renderSquare(Graphics::Layer &layer, const AppState &state, const Layout &lay);
        void   renderHex(Graphics::Layer &layer, const AppState &state, const Layout &lay);

        Graphics::Bitmap highlightPattern;
        Graphics::Bitmap secondaryPattern;
        Graphics::Bitmap hexFill;
        Graphics::Bitmap hexHighlight;
        Graphics::Bitmap hexSecondary;
        int  cachedHexRadius = 0;
        bool cachedHexFlat   = false;
    };

}
