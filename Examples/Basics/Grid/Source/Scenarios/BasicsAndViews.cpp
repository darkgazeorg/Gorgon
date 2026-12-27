#include "Scenario.h"

#include <Gorgon/Widgets/Button.h>
#include <Gorgon/Widgets/Checkbox.h>
#include <Gorgon/Widgets/Label.h>
#include <Gorgon/Widgets/Numberbox.h>

namespace GridExplorer {

    namespace {
        void SetupBasicsMap(AppState &s) {
            s.isHexMode = false;
            s.showOrigin = false;
            s.showTarget = false;
            s.map.Recreate(24, 16, Tile::Dirt);
            for(int x = 0; x < s.map.GetWidth(); ++x) {
                s.map(x, 0) = Tile::Wall;
                s.map(x, s.map.GetHeight() - 1) = Tile::Wall;
            }
            for(int y = 0; y < s.map.GetHeight(); ++y) {
                s.map(0, y) = Tile::Wall;
                s.map(s.map.GetWidth() - 1, y) = Tile::Wall;
            }
            // Clearly asymmetric F-shape + corner accents inside slice (2, 2, 8, 8)
            // so TransposedView visibly swaps rows and columns across the main diagonal.
            for(int x = 3; x <= 8; ++x) s.map(x, 3) = Tile::Wall;   // top horizontal bar
            for(int y = 3; y <= 8; ++y) s.map(3, y) = Tile::Wall;   // left vertical spine
            for(int x = 3; x <= 6; ++x) s.map(x, 5) = Tile::Wall;   // shorter middle bar
            s.map(8, 4) = Tile::Water;
            s.map(7, 4) = Tile::Water;
            s.map(8, 5) = Tile::Potion;
            for(int y = 5; y <= 12; ++y)
                for(int x = 13; x <= 20; ++x)
                    s.map(x, y) = Tile::Grass;
            s.map(15, 7) = Tile::Water;
            s.map(16, 7) = Tile::Water;
            s.map(16, 8) = Tile::Water;
            s.slicePos = {4, 3};
            s.sliceSize = {10, 7};
        }
    }

    Scenario CreateBasicsAndViewsScenario() {
        Scenario sc;
        sc.title = "1. Basics & Views";
        sc.description = "Dimensions, Fill/Clear, Slice views, row/column iteration, TransposedView, and ResizeCanvas.";
        sc.setupMap = SetupBasicsMap;

        // 1) Fill & Clear
        {
            Operation op;
            op.name = "Fill & Clear";
            op.hint = "Click to paint a tile; use buttons to Fill or Clear the entire grid.";
            op.onActivate = [](AppState &s) {
                s.ResetOverlays();
                s.showOrigin = false;
                s.showTarget = false;
                auto sz = s.map.GetSize();
                s.infoText = "Size: " + std::to_string(sz.Width) + "x" + std::to_string(sz.Height) +
                             "  |  Total: " + std::to_string(s.map.GetTotalSize());
            };
            op.onClick = [](AppState &s, Point p, Input::Mouse::Button) {
                if(s.map.IsInside(p)) {
                    s.map(p) = s.paintTile;
                }
            };
            op.buildControls = [](DynamicPanelHost &h, AppState &s, std::function<void()> refresh) {
                auto &lbl = h.Make<Widgets::Label>("Fill / Clear");
                lbl.SetWidth(100_perc);
                h.panel.AddUnder(lbl);

                auto &fillGrass = h.Make<Widgets::Button>("Fill(Grass)");
                fillGrass.SetWidth(100_perc);
                fillGrass.ClickEvent.Register([&s, refresh]() {
                    s.map.Fill(Tile::Grass);
                    s.infoText = "Filled " + std::to_string(s.map.GetTotalSize()) + " cells with Grass.";
                    refresh();
                });
                h.panel.AddUnder(fillGrass);

                auto &clearBtn = h.Make<Widgets::Button>("Clear()");
                clearBtn.SetWidth(100_perc);
                clearBtn.ClickEvent.Register([&s, refresh]() {
                    s.map.Clear();
                    s.infoText = "Cleared grid to Traits::EmptyValue().";
                    refresh();
                });
                h.panel.AddUnder(clearBtn);
            };
            op.getCode = [](const AppState &s) {
                return
                    "// Query grid dimensions and total cell count (width * height)\n"
                    "auto sz   = map.GetSize();      // " + std::to_string(s.map.GetWidth()) + "x" + std::to_string(s.map.GetHeight()) + "\n"
                    "int total = map.GetTotalSize(); // " + std::to_string(s.map.GetTotalSize()) + "\n"
                    "map.Fill(Tile::Grass);          // overwrite every cell\n"
                    "map.Clear();                    // reset all cells to Traits::EmptyValue()";
            };
            sc.operations.push_back(std::move(op));
        }

        // 2) Slice
        {
            Operation op;
            op.name = "Slice View";
            op.hint = "Click to move the Slice origin; the red frame marks the sub-view.";
            op.onActivate = [](AppState &s) {
                s.ResetOverlays();
                s.showSliceBox = true;
                auto sub = s.map.Slice(s.slicePos.X, s.slicePos.Y, s.sliceSize.Width, s.sliceSize.Height);
                auto b = sub.GetBounds();
                s.infoText = "Slice origin=(" + std::to_string(sub.GetOrigin().X) + "," +
                             std::to_string(sub.GetOrigin().Y) + ")  bounds=[" +
                             std::to_string(b.Left) + "," + std::to_string(b.Top) + " -> " +
                             std::to_string(b.Right) + "," + std::to_string(b.Bottom) + "]";
            };
            op.onClick = [](AppState &s, Point p, Input::Mouse::Button) {
                int x = std::max(0, std::min(p.X, s.map.GetWidth() - s.sliceSize.Width));
                int y = std::max(0, std::min(p.Y, s.map.GetHeight() - s.sliceSize.Height));
                s.slicePos = {x, y};
                auto sub = s.map.Slice(s.slicePos.X, s.slicePos.Y, s.sliceSize.Width, s.sliceSize.Height);
                s.infoText = "Moved Slice to (" + std::to_string(sub.GetOrigin().X) + "," +
                             std::to_string(sub.GetOrigin().Y) + ")";
            };
            op.buildControls = [](DynamicPanelHost &h, AppState &s, std::function<void()> refresh) {
                auto &fillSlice = h.Make<Widgets::Button>("Fill Slice with Water");
                fillSlice.SetWidth(100_perc);
                fillSlice.ClickEvent.Register([&s, refresh]() {
                    s.map.Slice(s.slicePos.X, s.slicePos.Y, s.sliceSize.Width, s.sliceSize.Height).Fill(Tile::Water);
                    s.infoText = "Modified underlying map in-place via Slice view.";
                    refresh();
                });
                h.panel.AddUnder(fillSlice);

                auto &clearSlice = h.Make<Widgets::Button>("Clear Slice");
                clearSlice.SetWidth(100_perc);
                clearSlice.ClickEvent.Register([&s, refresh]() {
                    s.map.Slice(s.slicePos.X, s.slicePos.Y, s.sliceSize.Width, s.sliceSize.Height).Clear();
                    refresh();
                });
                h.panel.AddUnder(clearSlice);
            };
            op.getCode = [](const AppState &s) {
                return
                    "// Slice(x, y, w, h) returns a lightweight, zero-copy GridView sub-region\n"
                    "auto view = map.Slice(" + std::to_string(s.slicePos.X) + ", " + std::to_string(s.slicePos.Y) + ", " +
                    std::to_string(s.sliceSize.Width) + ", " + std::to_string(s.sliceSize.Height) + ");\n"
                    "auto origin = view.GetOrigin(); // top-left offset in parent grid\n"
                    "auto bounds = view.GetBounds(); // Rectangle bounds in parent grid\n"
                    "view.Fill(Tile::Water);         // edits underlying map directly";
            };
            sc.operations.push_back(std::move(op));
        }

        // 3) Rows & Columns
        {
            Operation op;
            op.name = "Rows & Columns";
            op.hint = "Left-click highlights a row (GetRow); right-click highlights a column (GetColumn).";
            op.onActivate = [](AppState &s) {
                s.ResetOverlays();
                s.infoText = "Rows(): " + std::to_string(s.map.GetHeight()) +
                             "  |  Columns(): " + std::to_string(s.map.GetWidth());
            };
            op.onClick = [](AppState &s, Point p, Input::Mouse::Button btn) {
                if(!s.map.IsInside(p)) return;
                s.highlighted.Clear();
                if(btn == Input::Mouse::Button::Right) {
                    s.highlighted.GetColumn(p.X).Fill(true);
                    s.infoText = "Highlighted GetColumn(" + std::to_string(p.X) + ")";
                }
                else {
                    s.highlighted.GetRow(p.Y).Fill(true);
                    s.infoText = "Highlighted GetRow(" + std::to_string(p.Y) + ")";
                }
            };
            op.buildControls = [](DynamicPanelHost &h, AppState &s, std::function<void()> refresh) {
                auto &stripeBtn = h.Make<Widgets::Button>("Stripe Even Rows");
                stripeBtn.SetWidth(100_perc);
                stripeBtn.ClickEvent.Register([&s, refresh]() {
                    s.highlighted.Clear();
                    int r = 0;
                    for(auto row : s.highlighted.Rows()) {
                        if(r % 2 == 0) row.Fill(true);
                        ++r;
                    }
                    s.infoText = "Iterated highlighted.Rows() and filled even rows.";
                    refresh();
                });
                h.panel.AddUnder(stripeBtn);

                auto &colBtn = h.Make<Widgets::Button>("Stripe Every 3rd Col");
                colBtn.SetWidth(100_perc);
                colBtn.ClickEvent.Register([&s, refresh]() {
                    s.highlighted.Clear();
                    int c = 0;
                    for(auto col : s.highlighted.Columns()) {
                        if(c % 3 == 0) col.Fill(true);
                        ++c;
                    }
                    s.infoText = "Iterated highlighted.Columns() and filled every 3rd column.";
                    refresh();
                });
                h.panel.AddUnder(colBtn);
            };
            op.getCode = [](const AppState &) {
                return
                    "// GetRow / GetColumn return 1-cell-thick GridViews into the grid\n"
                    "highlighted.GetRow(y).Fill(true);\n"
                    "highlighted.GetColumn(x).Fill(true);\n"
                    "// Range iterators yield each row/column as a value GridView (no ref caching)\n"
                    "for(auto row : map.Rows())    { /* process row */ }\n"
                    "for(auto col : map.Columns()) { /* process col */ }";
            };
            sc.operations.push_back(std::move(op));
        }

        // 4) TransposedView
        {
            Operation op;
            op.name = "TransposedView";
            op.hint = "Click 'Copy Transposed' to copy a transposed sub-region onto the map.";
            op.onActivate = [](AppState &s) {
                s.ResetOverlays();
                s.showSliceBox = true;
                s.slicePos = {2, 2};
                s.sliceSize = {8, 8};
                s.infoText = "TransposedView swaps X/Y without reallocating memory.";
            };
            op.buildControls = [](DynamicPanelHost &h, AppState &s, std::function<void()> refresh) {
                auto &btn = h.Make<Widgets::Button>("Copy Transposed Into Slice");
                btn.SetWidth(100_perc);
                btn.ClickEvent.Register([&s, refresh]() {
                    auto copy = s.map.Slice(s.slicePos.X, s.slicePos.Y, s.sliceSize.Width, s.sliceSize.Height).ToGrid();
                    s.map.Slice(s.slicePos.X, s.slicePos.Y, s.sliceSize.Width, s.sliceSize.Height).CopyFrom(copy.TransposedView(), 0, 0);
                    s.infoText = "Copied 8x8 slice back through TransposedView().";
                    refresh();
                });
                h.panel.AddUnder(btn);
            };
            op.getCode = [](const AppState &) {
                return
                    "// Copy the 8x8 slice so source and destination do not alias\n"
                    "auto src = map.Slice(2, 2, 8, 8).ToGrid();\n"
                    "// TransposedView swaps X/Y coordinates lazily with zero reallocation\n"
                    "auto tv  = src.TransposedView();\n"
                    "map.Slice(2, 2, 8, 8).CopyFrom(tv, 0, 0);";
            };
            sc.operations.push_back(std::move(op));
        }

        // 5) ResizeCanvas & Safe Get
        {
            Operation op;
            op.name = "ResizeCanvas & Get";
            op.hint = "Resize the canvas preserving contents, or hover to inspect Get(x, y, default).";
            op.onActivate = [](AppState &s) {
                s.ResetOverlays();
                s.infoText = "Hover cells or click ResizeCanvas buttons on the right.";
            };
            op.onHover = [](AppState &s, Point p) {
                Tile fallback(Tile::Wall);
                bool inside = s.map.IsInside(p);
                Tile t = s.map.Get(p, fallback);
                s.infoText = "IsInside=" + std::string(inside ? "true" : "false") +
                             "  Get(p, Wall)=" + TileName(t.type);
            };
            op.buildControls = [](DynamicPanelHost &h, AppState &s, std::function<void()> refresh) {
                auto &grow = h.Make<Widgets::Button>("ResizeCanvas +2,+2 (Center)");
                grow.SetWidth(100_perc);
                grow.ClickEvent.Register([&s, refresh]() {
                    s.map.ResizeCanvas(s.map.GetWidth() + 2, s.map.GetHeight() + 2,
                                       Gorgon::Graphics::Placement::MiddleCenter, Tile::Water);
                    s.highlighted.Recreate(s.map.GetSize(), false);
                    s.secondary.Recreate(s.map.GetSize(), false);
                    s.infoText = "Resized to " + std::to_string(s.map.GetWidth()) + "x" +
                                 std::to_string(s.map.GetHeight());
                    refresh();
                });
                h.panel.AddUnder(grow);

                auto &shrink = h.Make<Widgets::Button>("ResizeCanvas -2,-2 (Center)");
                shrink.SetWidth(100_perc);
                shrink.ClickEvent.Register([&s, refresh]() {
                    if(s.map.GetWidth() > 8 && s.map.GetHeight() > 6) {
                        s.map.ResizeCanvas(s.map.GetWidth() - 2, s.map.GetHeight() - 2,
                                           Gorgon::Graphics::Placement::MiddleCenter, Tile::Water);
                        s.highlighted.Recreate(s.map.GetSize(), false);
                        s.secondary.Recreate(s.map.GetSize(), false);
                        s.infoText = "Resized to " + std::to_string(s.map.GetWidth()) + "x" +
                                     std::to_string(s.map.GetHeight());
                        refresh();
                    }
                });
                h.panel.AddUnder(shrink);
            };
            op.getCode = [](const AppState &s) {
                return
                    "// ResizeCanvas keeps existing tiles anchored by Placement; fills new area\n"
                    "map.ResizeCanvas(" + std::to_string(s.map.GetWidth() + 2) + ", " +
                    std::to_string(s.map.GetHeight() + 2) + ",\n"
                    "                 Graphics::Placement::MiddleCenter, Tile::Water);\n"
                    "// Check bounds with IsInside, or read safely with a fallback default\n"
                    "bool ok = map.IsInside(p);\n"
                    "Tile t  = map.Get(p, Tile::Wall);";
            };
            sc.operations.push_back(std::move(op));
        }

        return sc;
    }

}
