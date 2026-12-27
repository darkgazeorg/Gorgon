#include "Scenario.h"

#include <Gorgon/Widgets/Dropdown.h>
#include <Gorgon/Widgets/Label.h>
#include <Gorgon/Widgets/Numberbox.h>

#include <cmath>

namespace GridExplorer {

    namespace {
        void SetupHexMap(AppState &s) {
            s.isHexMode = true;
            s.isFlatHex = (s.hexConnectivity == Connectivity::HexFlatOdd ||
                           s.hexConnectivity == Connectivity::HexFlatEven);
            s.showOrigin = true;
            s.showTarget = true;
            s.origin = {4, 6};
            s.target = {13, 7};
            s.map.Recreate(18, 13, Tile::Dirt);
            for(int x = 0; x < s.map.GetWidth(); ++x) {
                s.map(x, 0) = Tile::Wall;
                s.map(x, s.map.GetHeight() - 1) = Tile::Wall;
            }
            for(int y = 0; y < s.map.GetHeight(); ++y) {
                s.map(0, y) = Tile::Wall;
                s.map(s.map.GetWidth() - 1, y) = Tile::Wall;
            }
            for(int y = 3; y <= 9; ++y) {
                if(y != 6) s.map(8, y) = Tile::Wall;
            }
            for(int y = 3; y <= 6; ++y)
                for(int x = 11; x <= 14; ++x)
                    s.map(x, y) = Tile::Grass;
            s.map(11, 8) = Tile::Water;
            s.map(12, 8) = Tile::Water;
            s.map(12, 9) = Tile::Water;
        }
    }

    Scenario CreateHexGridsScenario() {
        Scenario sc;
        sc.title = "7. Hex Grids (6-Way)";
        sc.description = "Pointy-top and flat-top hexagonal grids with Neighbors, Circle, VisibleCells, FindPath, and ReachableCells.";
        sc.setupMap = SetupHexMap;

        sc.buildSettings = [](DynamicPanelHost &h, AppState &s, std::function<void()> refresh) {
            auto &ol = h.Make<Widgets::Label>("Hex Orientation:");
            ol.SetWidth(100_perc);
            h.panel.AddUnder(ol);

            std::vector<Connectivity> hconns = {
                Connectivity::HexPointyOdd,
                Connectivity::HexPointyEven,
                Connectivity::HexFlatOdd,
                Connectivity::HexFlatEven
            };
            auto &odd = h.Make<Widgets::DropdownList<Connectivity>>(hconns.begin(), hconns.end());
            h.panel.AddUnder(odd);
            odd.SetWidth(100_perc);
            odd = s.hexConnectivity;
            odd.ChangedEvent.Register([&s, &odd, refresh]() {
                if(odd.List.HasSelectedItem()) {
                    s.hexConnectivity = odd.Get();
                    s.isFlatHex = (s.hexConnectivity == Connectivity::HexFlatOdd ||
                                   s.hexConnectivity == Connectivity::HexFlatEven);
                    refresh();
                }
            });

            auto &rl = h.Make<Widgets::Label>("Radius:");
            rl.SetWidth(100_perc);
            h.panel.AddUnder(rl);

            auto &rb = h.Make<Widgets::Integerbox>();
            rb = s.radius;
            rb.SetWidth(100_perc);
            rb.ChangedEvent.Register([&s, &rb, refresh](const int &) {
                s.radius = std::max(1, std::min(10, int(rb)));
                refresh();
            });
            h.panel.AddUnder(rb);

            auto &al = h.Make<Widgets::Label>("AP Budget:");
            al.SetWidth(100_perc);
            h.panel.AddUnder(al);

            auto &ab = h.Make<Widgets::Numberbox>();
            ab = s.apBudget;
            ab.SetWidth(100_perc);
            ab.ChangedEvent.Register([&s, &ab, refresh](const float &) {
                s.apBudget = std::max(1.0f, std::min(20.0f, float(ab)));
                refresh();
            });
            h.panel.AddUnder(ab);
        };

        // 1) Hex Neighbors
        {
            Operation op;
            op.name = "Hex Neighbors";
            op.hint = "Move mouse to inspect the 6 adjacent hex cells.";
            op.onActivate = [](AppState &s) {
                s.isHexMode = true;
                s.ResetOverlays();
                s.showOrigin = false;
                s.showTarget = false;
                s.infoText = "Hover a hex to see its 6 neighbors.";
            };
            op.onHover = [](AppState &s, Point p) {
                s.highlighted.Clear();
                auto nb = s.map.Neighbors(p, s.hexConnectivity);
                nb.On(s.highlighted).Fill(true);
                s.infoText = "Hex Neighbors count = " + std::to_string(nb.GetCount());
            };
            op.getCode = [](const AppState &s) {
                return
                    "// Hex connectivity handles odd-r/even-r (pointy) & odd-q/even-q (flat) offsets\n"
                    "auto nb = map.Neighbors(p, " + std::string(ConnectivityCode(s.hexConnectivity)) + ");\n"
                    "nb.On(highlighted).Fill(true); // up to 6 adjacent hexes";
            };
            sc.operations.push_back(std::move(op));
        }

        // 2) Hex Circle
        {
            Operation op;
            op.name = "Hex Circle";
            op.hint = "Hover or click to center a hex-distance ring/disk.";
            auto run = [](AppState &s) {
                s.highlighted.Clear();
                auto c = s.map.Circle(s.origin, float(s.radius), DistanceMetric::Hex, true, s.hexConnectivity);
                c.On(s.highlighted).Fill(true);
                s.infoText = "Hex Circle count = " + std::to_string(c.GetCount());
            };
            op.onActivate = [run](AppState &s) {
                s.isHexMode = true;
                s.ResetOverlays();
                s.showOrigin = true;
                s.showTarget = false;
                run(s);
            };
            op.onHover = [run](AppState &s, Point p) { s.origin = p; run(s); };
            op.onClick = [run](AppState &s, Point p, Input::Mouse::Button) { s.origin = p; run(s); };
            op.getCode = [](const AppState &s) {
                return
                    "// DistanceMetric::Hex computes exact cube-coordinate distance for offset grids\n"
                    "// Args: origin, radius, metric, includeOrigin, hexConnectivity\n"
                    "auto hexes = map.Circle(origin, " + std::to_string(s.radius) + ".0f,\n"
                    "    DistanceMetric::Hex, true, " + std::string(ConnectivityCode(s.hexConnectivity)) + ");\n"
                    "hexes.On(highlighted).Fill(true);";
            };
            sc.operations.push_back(std::move(op));
        }

        // 3) Hex VisibleCells
        {
            Operation op;
            op.name = "Hex VisibleCells";
            op.hint = "Hover to move viewer; click to toggle a Wall hex.";
            auto run = [](AppState &s) {
                s.highlighted.Clear();
                auto vis = s.map.VisibleCells(
                    s.origin, float(s.radius), DistanceMetric::Hex, true, true, s.hexConnectivity
                );
                vis.On(s.highlighted).Fill(true);
                s.infoText = "Hex visible = " + std::to_string(vis.GetCount());
            };
            op.onActivate = [run](AppState &s) {
                s.isHexMode = true;
                s.ResetOverlays();
                s.showOrigin = true;
                s.showTarget = false;
                run(s);
            };
            op.onHover = [run](AppState &s, Point p) { s.origin = p; run(s); };
            op.onClick = [run](AppState &s, Point p, Input::Mouse::Button) {
                if(s.map.IsInside(p)) {
                    s.map(p) = (s.map(p).type == Tile::Wall) ? Tile::Dirt : Tile::Wall;
                    run(s);
                }
            };
            op.getCode = [](const AppState &s) {
                return
                    "// Same VisibleCells API works on hex maps by passing hex connectivity\n"
                    "// Args: origin, maxDist, metric, includeWalls, includeOrigin, connectivity\n"
                    "auto vis = map.VisibleCells(origin, " + std::to_string(s.radius) + ".0f,\n"
                    "    DistanceMetric::Hex, true, true, " + std::string(ConnectivityCode(s.hexConnectivity)) + ");\n"
                    "vis.On(highlighted).Fill(true);";
            };
            sc.operations.push_back(std::move(op));
        }

        // 4) Hex FindPath
        {
            Operation op;
            op.name = "Hex FindPath";
            op.hint = "Left-click moves start (green); right-click moves goal (red).";
            auto run = [](AppState &s) {
                s.highlighted.Clear();
                float cost = 0.0f;
                auto path = s.map.FindPath(s.origin, s.target, cost, s.hexConnectivity);
                path.On(s.highlighted).Fill(true);
                s.infoText = std::isinf(cost)
                    ? "Hex path unreachable"
                    : "Hex steps: " + std::to_string(path.GetCount()) + "  |  cost = " + FormatFloat(cost);
            };
            op.onActivate = [run](AppState &s) {
                s.isHexMode = true;
                s.ResetOverlays();
                s.showOrigin = true;
                s.showTarget = true;
                run(s);
            };
            op.onClick = [run](AppState &s, Point p, Input::Mouse::Button btn) {
                if(btn == Input::Mouse::Button::Right) s.target = p;
                else s.origin = p;
                run(s);
            };
            op.getCode = [](const AppState &s) {
                return
                    "// A* automatically uses cube-distance heuristic for hex connectivity\n"
                    "float cost = 0.0f; // +infinity if no hex path exists\n"
                    "auto path = map.FindPath(start, goal, cost,\n"
                    "    " + std::string(ConnectivityCode(s.hexConnectivity)) + ");\n"
                    "path.On(highlighted).Fill(true);";
            };
            sc.operations.push_back(std::move(op));
        }

        // 5) Hex ReachableCells
        {
            Operation op;
            op.name = "Hex ReachableCells";
            op.hint = "Hover or click to compute hex movement range within AP budget.";
            auto run = [](AppState &s) {
                s.highlighted.Clear();
                auto reach = s.map.ReachableCells(s.origin, s.apBudget, s.hexConnectivity);
                reach.On(s.highlighted).Fill(true);
                s.infoText = "Reachable hexes = " + std::to_string(reach.GetCount());
            };
            op.onActivate = [run](AppState &s) {
                s.isHexMode = true;
                s.ResetOverlays();
                s.showOrigin = true;
                s.showTarget = false;
                run(s);
            };
            op.onHover = [run](AppState &s, Point p) { s.origin = p; run(s); };
            op.onClick = [run](AppState &s, Point p, Input::Mouse::Button) { s.origin = p; run(s); };
            op.getCode = [](const AppState &s) {
                return
                    "// Dijkstra movement range on hex tiles respecting Tile::MoveCost\n"
                    "auto reach = map.ReachableCells(origin, " + FormatFloat(s.apBudget) + "f,\n"
                    "    " + std::string(ConnectivityCode(s.hexConnectivity)) + ");\n"
                    "reach.On(highlighted).Fill(true); // highlight all reachable hexes";
            };
            sc.operations.push_back(std::move(op));
        }

        // 6) Hex NeighborMask (6-bit Autotile)
        {
            auto formatHexMask = [](uint8_t mask, bool flat) {
                std::string bin = "0b";
                for(int i = 5; i >= 0; --i) {
                    bin.push_back((mask & (1u << i)) ? '1' : '0');
                }
                static const char *pointyNames[6] = {"NE", "E", "SE", "SW", "W", "NW"};
                static const char *flatNames[6]   = {"N", "NE", "SE", "S", "SW", "NW"};
                const char *const *names = flat ? flatNames : pointyNames;
                std::string active;
                for(int i = 0; i < 6; ++i) {
                    if(mask & (1u << i)) {
                        if(!active.empty()) active += " ";
                        active += names[i];
                    }
                }
                if(active.empty()) active = "none";
                return std::to_string(mask) + " (" + bin + ") [" + active + "]";
            };

            Operation op;
            op.name = "Hex NeighborMask";
            op.hint = "Click to toggle Wall hexes; hover to inspect the 6-bit (0..63) clockwise mask.";
            op.onActivate = [](AppState &s) {
                s.isHexMode = true;
                s.ResetOverlays();
                s.showAutoTile = true;
                s.showOrigin = false;
                s.showTarget = false;
                s.infoText = "Hex autotiling active (" + std::string(ConnectivityCode(s.hexConnectivity)) + ").";
            };
            op.onHover = [formatHexMask](AppState &s, Point p) {
                uint8_t mask = s.map.NeighborMask(p, s.hexConnectivity, s.outOfBoundsMatches);
                s.infoText = "Hex NeighborMask(" + std::to_string(p.X) + "," + std::to_string(p.Y) +
                             ") = " + formatHexMask(mask, s.isFlatHex);
            };
            op.onClick = [formatHexMask](AppState &s, Point p, Input::Mouse::Button) {
                if(!s.map.IsInside(p)) return;
                s.map(p) = (s.map(p).type == Tile::Wall) ? Tile::Dirt : Tile::Wall;
                uint8_t mask = s.map.NeighborMask(p, s.hexConnectivity, s.outOfBoundsMatches);
                s.infoText = "Hex NeighborMask(" + std::to_string(p.X) + "," + std::to_string(p.Y) +
                             ") = " + formatHexMask(mask, s.isFlatHex);
            };
            op.getCode = [](const AppState &s) {
                std::string args = std::string(ConnectivityCode(s.hexConnectivity)) +
                                   (s.outOfBoundsMatches ? ", true" : "");
                return
                    "// 6-bit clockwise hex neighbor mask (0..63) for autotiling walls/coasts\n"
                    "// Traits::DefaultConnectivity is used if omitted; outOfBounds defaults to false\n"
                    "uint8_t mask = map.NeighborMask(p, " + args + ");\n"
                    "Grid<uint8_t> masks = map.NeighborMasks(" + args + ");";
            };
            sc.operations.push_back(std::move(op));
        }

        return sc;
    }

}
