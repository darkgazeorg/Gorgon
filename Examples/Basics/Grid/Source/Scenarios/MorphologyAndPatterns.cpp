#include "Scenario.h"

#include <Gorgon/Widgets/Button.h>
#include <Gorgon/Widgets/Checkbox.h>
#include <Gorgon/Widgets/Dropdown.h>
#include <Gorgon/Widgets/Label.h>

#include <random>

namespace GridExplorer {

    namespace {
        enum class MorphKernel {
            Four,
            Eight,
            Circle,
            Box3
        };

        const char *KernelName(MorphKernel k) {
            switch(k) {
                case MorphKernel::Four:   return "4-way (Plus)";
                case MorphKernel::Eight:  return "8-way (Square)";
                case MorphKernel::Circle: return "Circle (r=1.5)";
                case MorphKernel::Box3:   return "Box (3x3)";
            }
            return "4-way (Plus)";
        }

        const char *KernelCode(MorphKernel k) {
            switch(k) {
                case MorphKernel::Four:   return "Connectivity::Four";
                case MorphKernel::Eight:  return "Connectivity::Eight";
                case MorphKernel::Circle: return "1.5f";
                case MorphKernel::Box3:   return "3";
            }
            return "Connectivity::Four";
        }

        struct MorphState {
            MorphKernel kernel = MorphKernel::Four;
            bool outOfBounds = false;
            int hitPreset = 0; // 0: Isolated Wall, 1: NW Corner, 2: Vertical Wall
        };

        void BuildNoisyCaveMap(TileGrid &map, unsigned seed = 42) {
            map.Recreate(24, 16, Tile::Dirt);
            std::mt19937 rng(seed);
            std::bernoulli_distribution wallDist(0.42);
            for(int y = 0; y < map.GetHeight(); ++y) {
                for(int x = 0; x < map.GetWidth(); ++x) {
                    bool border = (x == 0 || y == 0 || x == map.GetWidth() - 1 || y == map.GetHeight() - 1);
                    map(x, y) = (border || wallDist(rng)) ? Tile::Wall : Tile::Dirt;
                }
            }
        }

        void BuildMorphDemoMap(TileGrid &map) {
            map.Recreate(24, 16, Tile::Dirt);
            // Solid wall block with a hole
            for(int y = 3; y <= 8; ++y)
                for(int x = 3; x <= 9; ++x)
                    map(x, y) = Tile::Wall;
            map(6, 5) = Tile::Dirt;

            // L-shape & isolated walls for Hit-or-Miss
            for(int x = 13; x <= 19; ++x) map(x, 3) = Tile::Wall;
            for(int y = 3; y <= 9; ++y) map(13, y) = Tile::Wall;
            map(17, 7) = Tile::Wall;
            map(20, 11) = Tile::Wall;
            map(6, 12) = Tile::Wall;
            map(7, 12) = Tile::Wall;
            map(8, 12) = Tile::Wall;
            map(4, 11) = Tile::Wall;
        }

        template<class OpFn_>
        auto RunWithKernel(TileGrid &map, MorphKernel kernel, bool oob, OpFn_ &&op) {
            auto isWall = [](const Tile &t) { return t.type == Tile::Wall; };
            switch(kernel) {
                case MorphKernel::Four:   return op(map, isWall, Connectivity::Four, oob);
                case MorphKernel::Eight:  return op(map, isWall, Connectivity::Eight, oob);
                case MorphKernel::Circle: return op(map, isWall, 1.5f, oob);
                case MorphKernel::Box3:   return op(map, isWall, 3, oob);
            }
            return op(map, isWall, Connectivity::Four, oob);
        }

        void ApplyWallSelection(AppState &s, const Containers::GridSelection<Tile, TileTraits> &sel, const char *label) {
            size_t count = 0;
            s.highlighted.Clear();
            sel.StoreCount(count).On(s.highlighted).Fill(true);
            s.infoText = std::string(label) + ": " + std::to_string(count) + " wall cells.";
        }

        void CommitWallSelection(AppState &s, const Containers::GridSelection<Tile, TileTraits> &sel, const char *label) {
            size_t count = 0;
            auto next = sel;
            next.StoreCount(count);
            s.map.Fill(Tile::Dirt);
            next.Fill(Tile::Wall);
            s.highlighted.Clear();
            s.infoText = std::string("Applied ") + label + ": " + std::to_string(count) + " walls remaining.";
        }

        void RunHitOrMissPreset(AppState &s, int preset) {
            s.highlighted.Clear();
            auto isWall = [](const Tile &t) { return t.type == Tile::Wall; };
            size_t count = 0;

            if(preset == 0) {
                // Isolated wall (4-way neighbors are all empty/dirt)
                BoolGrid k(3, 3, false);
                k(1, 1) = true;
                auto sel = k.Circle(Point{1, 1}, 1.0f, DistanceMetric::Manhattan);
                s.map.HitOrMiss(isWall, sel).StoreCount(count).On(s.highlighted).Fill(true);
                s.infoText = "HitOrMiss (isolated wall, 4-way): " + std::to_string(count) + " matches.";
            }
            else if(preset == 1) {
                // Outer NW corner: center, E, S are wall; N, W are not wall (corners don't care)
                BoolGrid k(3, 3, false);
                k(1, 1) = true;
                k(2, 1) = true;
                k(1, 2) = true;
                auto sel = k.Circle(Point{1, 1}, 1.0f, DistanceMetric::Manhattan);
                s.map.HitOrMiss(isWall, sel).StoreCount(count).On(s.highlighted).Fill(true);
                s.infoText = "HitOrMiss (NW corner): " + std::to_string(count) + " matches.";
            }
            else {
                // Vertical wall segment: center, N, S are wall; E, W are not wall
                BoolGrid k(3, 3, false);
                k(1, 0) = true;
                k(1, 1) = true;
                k(1, 2) = true;
                auto sel = k.Circle(Point{1, 1}, 1.0f, DistanceMetric::Manhattan);
                s.map.HitOrMiss(isWall, sel).StoreCount(count).On(s.highlighted).Fill(true);
                s.infoText = "HitOrMiss (vertical wall): " + std::to_string(count) + " matches.";
            }
        }
    }

    Scenario CreateMorphologyAndPatternsScenario() {
        auto ms = std::make_shared<MorphState>();

        Scenario sc;
        sc.title = "11. Morphology & Patterns";
        sc.description = "Erode, Dilate, Open, Close, HitOrMiss, and SearchPattern for map cleanup and feature detection.";
        sc.setupMap = [](AppState &s) {
            s.isHexMode = false;
            s.showOrigin = false;
            s.showTarget = false;
            BuildMorphDemoMap(s.map);
        };

        sc.buildSettings = [ms](DynamicPanelHost &h, AppState &, std::function<void()> refresh) {
            auto &kl = h.Make<Widgets::Label>("Kernel:");
            kl.SetWidth(100_perc);
            h.panel.AddUnder(kl);

            std::vector<std::string> kernelNames = {
                KernelName(MorphKernel::Four),
                KernelName(MorphKernel::Eight),
                KernelName(MorphKernel::Circle),
                KernelName(MorphKernel::Box3)
            };
            auto &kdd = h.Make<Widgets::DropdownList<std::string>>(kernelNames.begin(), kernelNames.end());
            h.panel.AddUnder(kdd);
            kdd.SetWidth(100_perc);
            kdd = std::string(KernelName(ms->kernel));
            kdd.ChangedEvent.Register([ms, &kdd, refresh]() {
                if(kdd.List.HasSelectedItem()) {
                    ms->kernel = static_cast<MorphKernel>(kdd.List.GetSelectedIndex());
                    refresh();
                }
            });

            auto &oob = h.Make<Widgets::Checkbox>("Out-of-bounds = solid");
            oob = ms->outOfBounds;
            h.panel.AddUnder(oob);
            oob.ChangedEvent.Register([ms, &oob, refresh]() {
                ms->outOfBounds = bool(oob);
                refresh();
            });
        };

        // 1) Erode & Dilate
        {
            Operation op;
            op.name = "Erode & Dilate";
            op.hint = "Click any tile to toggle Wall/Dirt, then use the buttons to preview or apply Erode/Dilate.";
            op.onActivate = [ms](AppState &s) {
                s.ResetOverlays();
                auto sel = RunWithKernel(s.map, ms->kernel, ms->outOfBounds,
                    [](auto &m, auto pred, auto k, bool oob) { return m.Erode(pred, k, oob); });
                ApplyWallSelection(s, sel, "Erode preview");
            };
            op.onClick = [](AppState &s, Point p, Input::Mouse::Button) {
                s.map(p) = (s.map(p).type == Tile::Wall) ? Tile::Dirt : Tile::Wall;
                s.highlighted.Clear();
            };
            op.buildControls = [ms](DynamicPanelHost &h, AppState &s, std::function<void()> refresh) {
                auto &bE = h.Make<Widgets::Button>("Apply Erode");
                bE.SetWidth(100_perc);
                h.panel.AddUnder(bE);
                bE.ClickEvent.Register([ms, &s, refresh]() {
                    auto sel = RunWithKernel(s.map, ms->kernel, ms->outOfBounds,
                        [](auto &m, auto pred, auto k, bool oob) { return m.Erode(pred, k, oob); });
                    CommitWallSelection(s, sel, "Erode");
                    refresh();
                });

                auto &bD = h.Make<Widgets::Button>("Apply Dilate");
                bD.SetWidth(100_perc);
                h.panel.AddUnder(bD);
                bD.ClickEvent.Register([ms, &s, refresh]() {
                    auto sel = RunWithKernel(s.map, ms->kernel, ms->outOfBounds,
                        [](auto &m, auto pred, auto k, bool oob) { return m.Dilate(pred, k, oob); });
                    CommitWallSelection(s, sel, "Dilate");
                    refresh();
                });

                auto &bR = h.Make<Widgets::Button>("Reset Map");
                bR.SetWidth(100_perc);
                h.panel.AddUnder(bR);
                bR.ClickEvent.Register([&s, refresh]() {
                    BuildMorphDemoMap(s.map);
                    s.highlighted.Clear();
                    refresh();
                });
            };
            op.getCode = [ms](const AppState &) {
                return
                    "auto isWall = [](const Tile &t) { return t.type == Tile::Wall; };\n"
                    "size_t count = 0;\n"
                    "auto eroded  = map.Erode(isWall, " + std::string(KernelCode(ms->kernel)) + ", " +
                        (ms->outOfBounds ? "true" : "false") + ").StoreCount(count);\n"
                    "auto dilated = map.Dilate(isWall, " + std::string(KernelCode(ms->kernel)) + ", " +
                        (ms->outOfBounds ? "true" : "false") + ").StoreCount(count);\n"
                    "eroded.On(highlighted).Fill(true);";
            };
            sc.operations.push_back(std::move(op));
        }

        // 2) Open & Close (noisy cave cleanup)
        {
            Operation op;
            op.name = "Open & Close";
            op.hint = "Generate a noisy cave and clean specks with Open or fill holes with Close.";
            op.onActivate = [](AppState &s) {
                s.ResetOverlays();
                BuildNoisyCaveMap(s.map, 42);
                s.infoText = "Noisy cave ready. Apply Open (removes specks) or Close (fills holes).";
            };
            op.buildControls = [ms](DynamicPanelHost &h, AppState &s, std::function<void()> refresh) {
                auto &bO = h.Make<Widgets::Button>("Apply Open");
                bO.SetWidth(100_perc);
                h.panel.AddUnder(bO);
                bO.ClickEvent.Register([ms, &s, refresh]() {
                    auto sel = RunWithKernel(s.map, ms->kernel, ms->outOfBounds,
                        [](auto &m, auto pred, auto k, bool oob) { return m.Open(pred, k, oob); });
                    CommitWallSelection(s, sel, "Open");
                    refresh();
                });

                auto &bC = h.Make<Widgets::Button>("Apply Close");
                bC.SetWidth(100_perc);
                h.panel.AddUnder(bC);
                bC.ClickEvent.Register([ms, &s, refresh]() {
                    auto sel = RunWithKernel(s.map, ms->kernel, ms->outOfBounds,
                        [](auto &m, auto pred, auto k, bool oob) { return m.Close(pred, k, oob); });
                    CommitWallSelection(s, sel, "Close");
                    refresh();
                });

                auto &bN = h.Make<Widgets::Button>("New Noisy Cave");
                bN.SetWidth(100_perc);
                h.panel.AddUnder(bN);
                bN.ClickEvent.Register([&s, refresh]() {
                    static unsigned seed = 42;
                    BuildNoisyCaveMap(s.map, ++seed);
                    s.highlighted.Clear();
                    s.infoText = "Generated new noisy cave (seed " + std::to_string(seed) + ").";
                    refresh();
                });
            };
            op.getCode = [ms](const AppState &) {
                return
                    "auto isWall = [](const Tile &t) { return t.type == Tile::Wall; };\n"
                    "// Open = Erode then Dilate (removes small isolated walls)\n"
                    "auto opened = map.Open(isWall, " + std::string(KernelCode(ms->kernel)) + ", " +
                        (ms->outOfBounds ? "true" : "false") + ");\n"
                    "// Close = Dilate then Erode (fills small holes inside walls)\n"
                    "auto closed = map.Close(isWall, " + std::string(KernelCode(ms->kernel)) + ", " +
                        (ms->outOfBounds ? "true" : "false") + ");";
            };
            sc.operations.push_back(std::move(op));
        }

        // 3) Hit-or-Miss transform
        {
            Operation op;
            op.name = "Hit-or-Miss";
            op.hint = "Click tiles to toggle Wall/Dirt and highlight structural patterns using HitOrMiss().";
            op.onActivate = [ms](AppState &s) {
                s.ResetOverlays();
                BuildMorphDemoMap(s.map);
                RunHitOrMissPreset(s, ms->hitPreset);
            };
            op.onClick = [ms](AppState &s, Point p, Input::Mouse::Button) {
                s.map(p) = (s.map(p).type == Tile::Wall) ? Tile::Dirt : Tile::Wall;
                RunHitOrMissPreset(s, ms->hitPreset);
            };
            op.buildControls = [ms](DynamicPanelHost &h, AppState &s, std::function<void()> refresh) {
                std::vector<std::string> presets = {
                    "Isolated Wall (4-way)",
                    "NW Outer Corner",
                    "Vertical Wall Segment"
                };
                auto &dd = h.Make<Widgets::DropdownList<std::string>>(presets.begin(), presets.end());
                dd.SetWidth(100_perc);
                h.panel.AddUnder(dd);
                dd = presets[ms->hitPreset];
                dd.ChangedEvent.Register([ms, &s, &dd, refresh]() {
                    if(dd.List.HasSelectedItem()) {
                        ms->hitPreset = int(dd.List.GetSelectedIndex());
                        RunHitOrMissPreset(s, ms->hitPreset);
                        refresh();
                    }
                });
            };
            op.getCode = [](const AppState &) {
                return
                    "// Single GridSelection kernel: non-empty = hit, empty = miss, unselected = don't care\n"
                    "Grid<bool> k(3, 3, false);\n"
                    "k(1, 1) = true; // center must be Wall\n"
                    "auto kernel = k.Circle(Point{1, 1}, 1.0f, DistanceMetric::Manhattan);\n"
                    "auto isWall = [](const Tile &t) { return t.type == Tile::Wall; };\n"
                    "map.HitOrMiss(isWall, kernel).On(highlighted).Fill(true);";
            };
            sc.operations.push_back(std::move(op));
        }

        // 4) Pattern Search
        {
            auto runSearch = [](AppState &s) {
                s.highlighted.Clear();
                s.secondary.Clear();
                TileGrid pat(3, 2, Tile::Dirt);
                pat(0, 0) = Tile::Wall;
                pat(1, 0) = Tile::Wall;
                pat(2, 0) = Tile::Wall;
                size_t count = 0;
                auto anchors = s.map.SearchPattern(pat).StoreCount(count);
                anchors.On(s.highlighted).Fill(true);
                for(const auto &p : anchors.GetPoints()) {
                    s.secondary(p.X + 1, p.Y) = true;
                    s.secondary(p.X + 2, p.Y) = true;
                }
                s.infoText = "SearchPattern (3x1 wall over 3x1 dirt): " + std::to_string(count) + " matches (anchors highlighted).";
            };

            Operation op;
            op.name = "Pattern Search";
            op.hint = "Click tiles to toggle Wall/Dirt; highlights top-left anchors matching a 3x2 Wall-over-Dirt pattern.";
            op.onActivate = [runSearch](AppState &s) {
                s.ResetOverlays();
                BuildMorphDemoMap(s.map);
                runSearch(s);
            };
            op.onClick = [runSearch](AppState &s, Point p, Input::Mouse::Button) {
                s.map(p) = (s.map(p).type == Tile::Wall) ? Tile::Dirt : Tile::Wall;
                runSearch(s);
            };
            op.getCode = [](const AppState &) {
                return
                    "TileGrid pat(3, 2, Tile::Dirt);\n"
                    "pat(0, 0) = pat(1, 0) = pat(2, 0) = Tile::Wall;\n"
                    "size_t count = 0;\n"
                    "// Returns top-left anchor points of every match (supports Grid, GridView, or GridSelection)\n"
                    "auto anchors = map.SearchPattern(pat).StoreCount(count);\n"
                    "anchors.On(highlighted).Fill(true);";
            };
            sc.operations.push_back(std::move(op));
        }

        return sc;
    }

}
