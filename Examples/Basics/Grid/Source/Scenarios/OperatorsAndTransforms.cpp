#include "Scenario.h"

#include <Gorgon/Widgets/Button.h>
#include <Gorgon/Widgets/Label.h>

#include <cmath>

namespace GridExplorer {

    namespace {
        void SetupOpsMap(AppState &s) {
            s.isHexMode = false;
            s.showOrigin = true;
            s.showTarget = true;
            s.origin = {6, 6};
            s.target = {17, 10};
            s.map.Recreate(24, 16, Tile::Dirt);
            // Asymmetric arrow/shape so rotations & flips are unmistakable
            for(int x = 5; x <= 14; ++x) s.map(x, 4) = Tile::Wall;
            for(int y = 4; y <= 11; ++y) s.map(5, y) = Tile::Wall;
            for(int y = 8; y <= 12; ++y)
                for(int x = 14; x <= 20; ++x)
                    s.map(x, y) = Tile::Grass;
            s.map(10, 8) = Tile::Water;
            s.map(11, 8) = Tile::Water;
            s.map(11, 9) = Tile::Water;
            s.map(18, 4) = Tile::Potion;
            s.map(19, 4) = Tile::Monster;
        }

        void RebuildHeatmap(AppState &s) {
            s.heatmap.Recreate(s.map.GetSize(), 0.0f);
            FloatGrid b(s.map.GetSize(), 0.0f);
            s.heatmap.Generate([&](Point p) {
                float dx = float(p.X - s.origin.X);
                float dy = float(p.Y - s.origin.Y);
                return std::max(0.0f, 10.0f - std::sqrt(dx * dx + dy * dy));
            });
            b.Generate([&](Point p) {
                float dx = float(p.X - s.target.X);
                float dy = float(p.Y - s.target.Y);
                return std::max(0.0f, 8.0f - std::sqrt(dx * dx + dy * dy));
            });
            s.heatmap += b * 0.8f;
        }
    }

    Scenario CreateOperatorsAndTransformsScenario() {
        Scenario sc;
        sc.title = "8. Operators & Transforms";
        sc.description = "Grid<float> arithmetic, Min/Max/MinLocation/MaxLocation, geometric transforms, and Grid<bool> logic.";
        sc.setupMap = SetupOpsMap;

        // 1) Heatmap Operators
        {
            Operation op;
            op.name = "Heatmap (+, *, +=)";
            op.hint = "Left-click moves heat source A (green); right-click moves B (red).";
            op.onActivate = [](AppState &s) {
                s.ResetOverlays();
                s.showHeatmap = true;
                s.showOrigin = true;
                s.showTarget = true;
                RebuildHeatmap(s);
                auto mm = s.heatmap.MinMax();
                s.infoText = "Heatmap range: [" + FormatFloat(mm.first) + ", " + FormatFloat(mm.second) + "]";
            };
            op.onClick = [](AppState &s, Point p, Input::Mouse::Button btn) {
                if(btn == Input::Mouse::Button::Right) s.target = p;
                else s.origin = p;
                RebuildHeatmap(s);
                auto mm = s.heatmap.MinMax();
                s.infoText = "Heatmap range: [" + FormatFloat(mm.first) + ", " + FormatFloat(mm.second) + "]";
            };
            op.getCode = [](const AppState &) {
                return
                    "// Generate fills each cell from a callable taking (), (Point), or (int, int)\n"
                    "Grid<float> heatA(size), heatB(size);\n"
                    "heatA.Generate([&](Point p) { return ...; });\n"
                    "heatB.Generate([&](Point p) { return ...; });\n"
                    "// Element-wise arithmetic works between grids, views, and scalars\n"
                    "heatA += heatB * 0.8f;";
            };
            sc.operations.push_back(std::move(op));
        }

        // 2) Min / Max & Locations
        {
            Operation op;
            op.name = "Min / Max Locations";
            op.hint = "Highlights the global maximum (blue) and minimum (orange) cells in the heatmap.";
            auto run = [](AppState &s) {
                s.ResetOverlays();
                s.showHeatmap = true;
                s.showOrigin = false;
                s.showTarget = false;
                RebuildHeatmap(s);
                Point maxLoc = s.heatmap.MaxLocation();
                Point minLoc = s.heatmap.MinLocation();
                auto mm = s.heatmap.MinMax();
                s.highlighted(maxLoc) = true;
                s.secondary(minLoc) = true;
                s.infoText = "Min=" + FormatFloat(mm.first) + " @ (" + std::to_string(minLoc.X) + "," + std::to_string(minLoc.Y) +
                             ")  |  Max=" + FormatFloat(mm.second) + " @ (" + std::to_string(maxLoc.X) + "," + std::to_string(maxLoc.Y) + ")";
            };
            op.onActivate = run;
            op.buildControls = [run](DynamicPanelHost &h, AppState &s, std::function<void()> refresh) {
                auto &rnd = h.Make<Widgets::Button>("Randomize Noise");
                rnd.SetWidth(100_perc);
                rnd.ClickEvent.Register([&s, refresh]() {
                    s.heatmap.RandomFill(0.0f, 100.0f);
                    Point maxLoc = s.heatmap.MaxLocation();
                    Point minLoc = s.heatmap.MinLocation();
                    auto mm = s.heatmap.MinMax();
                    s.highlighted.Clear();
                    s.secondary.Clear();
                    s.highlighted(maxLoc) = true;
                    s.secondary(minLoc) = true;
                    s.infoText = "RandomFill -> Min=" + FormatFloat(mm.first) + "  Max=" + FormatFloat(mm.second);
                    refresh();
                });
                h.panel.AddUnder(rnd);

                auto &rst = h.Make<Widgets::Button>("Restore Source Heatmap");
                rst.SetWidth(100_perc);
                rst.ClickEvent.Register([&s, refresh, run]() { run(s); refresh(); });
                h.panel.AddUnder(rst);
            };
            op.getCode = [](const AppState &) {
                return
                    "// Single-pass MinMax returns std::pair<min, max> (optional comparator supported)\n"
                    "auto [minVal, maxVal] = heatmap.MinMax();\n"
                    "Point maxLoc = heatmap.MaxLocation(); // coordinates of global maximum\n"
                    "Point minLoc = heatmap.MinLocation(); // coordinates of global minimum\n"
                    "float peak   = heatmap.Max();         // value at maxLoc";
            };
            sc.operations.push_back(std::move(op));
        }

        // 3) Geometric Transforms
        {
            Operation op;
            op.name = "Rotate / Flip / Transpose";
            op.hint = "Apply in-place geometric transforms to the map grid.";
            op.onActivate = [](AppState &s) {
                s.ResetOverlays();
                s.showOrigin = false;
                s.showTarget = false;
                s.infoText = "Map size: " + std::to_string(s.map.GetWidth()) + "x" + std::to_string(s.map.GetHeight());
            };
            op.buildControls = [](DynamicPanelHost &h, AppState &s, std::function<void()> refresh) {
                auto addBtn = [&](const char *label, auto fn) {
                    auto &b = h.Make<Widgets::Button>(label);
                    b.SetWidth(100_perc);
                    b.ClickEvent.Register([&s, refresh, fn]() {
                        fn(s.map);
                        s.highlighted.Recreate(s.map.GetSize(), false);
                        s.secondary.Recreate(s.map.GetSize(), false);
                        s.infoText = "Map size: " + std::to_string(s.map.GetWidth()) + "x" + std::to_string(s.map.GetHeight());
                        refresh();
                    });
                    h.panel.AddUnder(b);
                };
                addBtn("Rotate90()",       [](TileGrid &m) { m.Rotate90(); });
                addBtn("Rotate180()",      [](TileGrid &m) { m.Rotate180(); });
                addBtn("Rotate270()",      [](TileGrid &m) { m.Rotate270(); });
                addBtn("FlipHorizontal()", [](TileGrid &m) { m.FlipHorizontal(); });
                addBtn("FlipVertical()",   [](TileGrid &m) { m.FlipVertical(); });
                addBtn("Transpose()",      [](TileGrid &m) { m.Transpose(); });
            };
            op.getCode = [](const AppState &) {
                return
                    "// In-place geometric transforms (Rotate90/270 and Transpose swap W <-> H)\n"
                    "map.Rotate90();       // clockwise; also Rotate180(), Rotate270()\n"
                    "map.FlipHorizontal(); // mirrors left <-> right\n"
                    "map.FlipVertical();   // mirrors top  <-> bottom\n"
                    "map.Transpose();      // swaps rows and columns";
            };
            sc.operations.push_back(std::move(op));
        }

        // 4) Bool Grid Logic
        {
            Operation op;
            op.name = "Grid<bool> Logic";
            op.hint = "Combine two Grid<bool> masks with !, &, |, ^ and walk matches via ForEachTrue.";
            auto apply = [](AppState &s, int mode) {
                s.ResetOverlays();
                BoolGrid a(s.map.GetSize(), false);
                BoolGrid b(s.map.GetSize(), false);
                s.map.Circle(s.origin, 6.0f).On(a).Fill(true);
                s.map.Circle(s.target, 6.0f).On(b).Fill(true);
                if(mode == 0)      s.highlighted = a & b;
                else if(mode == 1) s.highlighted = a | b;
                else if(mode == 2) s.highlighted = a ^ b;
                else               s.highlighted = !a;
                int count = 0;
                s.highlighted.ForEachTrue([&](int, int) { ++count; });
                s.infoText = "ForEachTrue visited " + std::to_string(count) + " true cells.";
            };
            static int boolMode = 2;
            op.onActivate = [apply](AppState &s) {
                s.origin = {8, 8};
                s.target = {14, 8};
                s.showOrigin = true;
                s.showTarget = true;
                apply(s, boolMode);
            };
            op.onClick = [apply](AppState &s, Point p, Input::Mouse::Button btn) {
                if(btn == Input::Mouse::Button::Right) s.target = p;
                else s.origin = p;
                apply(s, boolMode);
            };
            op.buildControls = [apply](DynamicPanelHost &h, AppState &s, std::function<void()> refresh) {
                auto add = [&h, &s, refresh, apply](const char *lbl, int m) {
                    auto &b = h.Make<Widgets::Button>(lbl);
                    b.SetWidth(100_perc);
                    b.ClickEvent.Register([&s, refresh, apply, m]() {
                        boolMode = m; apply(s, boolMode); refresh();
                    });
                    h.panel.AddUnder(b);
                };
                add("AND  (a & b)", 0);
                add("OR   (a | b)", 1);
                add("XOR  (a ^ b)", 2);
                add("NOT  (!a)",    3);
            };
            op.getCode = [](const AppState &) {
                const char *expr = boolMode == 0 ? "a & b" : (boolMode == 1 ? "a | b" : (boolMode == 2 ? "a ^ b" : "!a"));
                return
                    "// Grid<bool> stores 1 byte per cell (no proxy references) and supports ! & | ^\n"
                    "Grid<bool> result = " + std::string(expr) + ";\n"
                    "// ForEachTrue skips false cells without allocating a GridSelection\n"
                    "result.ForEachTrue([&](int x, int y) {\n"
                    "    // draw overlay or apply effect at (x, y)\n"
                    "});";
            };
            sc.operations.push_back(std::move(op));
        }

        return sc;
    }

}
