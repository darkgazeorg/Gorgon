#include "Scenario.h"

#include <Gorgon/Widgets/Checkbox.h>
#include <Gorgon/Widgets/Dropdown.h>
#include <Gorgon/Widgets/Label.h>
#include <Gorgon/Widgets/Numberbox.h>

#include <cmath>

namespace GridExplorer {

    namespace {
        void SetupPathMap(AppState &s) {
            s.isHexMode = false;
            s.showOrigin = true;
            s.showTarget = true;
            s.origin = {4, 7};
            s.target = {19, 10};
            BuildDungeonMap(s.map);
        }
    }

    Scenario CreatePathfindingAndMovementScenario() {
        Scenario sc;
        sc.title = "6. Pathfinding & AP Range";
        sc.description = "Weighted A* FindPath with totalCost, single-pass Dijkstra ReachableCells, and live terrain editing.";
        sc.setupMap = SetupPathMap;

        sc.buildSettings = [](DynamicPanelHost &h, AppState &s, std::function<void()> refresh) {
            auto &cl = h.Make<Widgets::Label>("Connectivity:");
            cl.SetWidth(100_perc);
            h.panel.AddUnder(cl);

            std::vector<Connectivity> conns = {Connectivity::Four, Connectivity::Eight};
            auto &cdd = h.Make<Widgets::DropdownList<Connectivity>>(conns.begin(), conns.end());
            h.panel.AddUnder(cdd);
            cdd.SetWidth(100_perc);
            cdd = s.connectivity;
            cdd.ChangedEvent.Register([&s, &cdd, refresh]() {
                if(cdd.List.HasSelectedItem()) { s.connectivity = cdd.Get(); refresh(); }
            });

            auto &al = h.Make<Widgets::Label>("AP Budget:");
            al.SetWidth(100_perc);
            h.panel.AddUnder(al);

            auto &ab = h.Make<Widgets::Numberbox>();
            ab = s.apBudget;
            ab.SetWidth(100_perc);
            ab.ChangedEvent.Register([&s, &ab, refresh](const float &) {
                s.apBudget = std::max(0.5f, std::min(40.0f, float(ab)));
                refresh();
            });
            h.panel.AddUnder(ab);

            auto &cc = h.Make<Widgets::Checkbox>("Allow Corner Cutting");
            cc = s.allowCornerCutting;
            cc.ChangedEvent.Register([&s, &cc, refresh]() { s.allowCornerCutting = bool(cc); refresh(); });
            h.panel.AddUnder(cc);

            auto &io = h.Make<Widgets::Checkbox>("Include Origin");
            io = s.includeOrigin;
            io.ChangedEvent.Register([&s, &io, refresh]() { s.includeOrigin = bool(io); refresh(); });
            h.panel.AddUnder(io);

            auto &tl = h.Make<Widgets::Label>("Paint Tile:");
            tl.SetWidth(100_perc);
            h.panel.AddUnder(tl);

            std::vector<Tile::Type> tiles = {Tile::Wall, Tile::Dirt, Tile::Grass, Tile::Water};
            auto &tdd = h.Make<Widgets::DropdownList<Tile::Type>>(tiles.begin(), tiles.end());
            h.panel.AddUnder(tdd);
            tdd.SetWidth(100_perc);
            tdd = s.paintTile;
            tdd.ChangedEvent.Register([&s, &tdd, refresh]() {
                if(tdd.List.HasSelectedItem()) { s.paintTile = tdd.Get(); refresh(); }
            });
        };

        // 1) FindPath (Weighted)
        {
            Operation op;
            op.name = "FindPath (Weighted)";
            op.hint = "Left-click moves start (green); right-click moves goal (red). Dirt=1.0, Grass=1.5.";
            auto run = [](AppState &s) {
                s.highlighted.Clear();
                float totalCost = 0.0f;
                auto path = s.map.FindPath(s.origin, s.target, totalCost, s.connectivity, s.allowCornerCutting);
                path.On(s.highlighted).Fill(true);
                if(std::isinf(totalCost))
                    s.infoText = "Unreachable (totalCost = +inf)";
                else
                    s.infoText = "Steps: " + std::to_string(path.GetCount()) +
                                 "  |  totalCost = " + FormatFloat(totalCost);
            };
            op.onActivate = [run](AppState &s) {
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
                    "// A* pathfinding using Traits::IsWalkable and Traits::MoveCost(from, to)\n"
                    "// totalCost is 0.0f if start == goal, or +infinity if unreachable\n"
                    "float totalCost = 0.0f;\n"
                    "auto path = map.FindPath(start, goal, totalCost,\n"
                    "    " + std::string(ConnectivityCode(s.connectivity)) + ", " +
                    (s.allowCornerCutting ? "true" : "false") + "); // allowCornerCutting\n"
                    "path.On(highlighted).Fill(true);";
            };
            sc.operations.push_back(std::move(op));
        }

        // 2) ReachableCells (AP)
        {
            Operation op;
            op.name = "ReachableCells (AP)";
            op.hint = "Move mouse or click to preview all tiles reachable within AP budget.";
            auto run = [](AppState &s) {
                s.highlighted.Clear();
                auto reach = s.map.ReachableCells(
                    s.origin, s.apBudget, s.connectivity, s.includeOrigin, s.allowCornerCutting
                );
                reach.On(s.highlighted).Fill(true);
                s.infoText = "Reachable within " + FormatFloat(s.apBudget) + " AP: " +
                             std::to_string(reach.GetCount()) + " cells";
            };
            op.onActivate = [run](AppState &s) {
                s.ResetOverlays();
                s.showOrigin = true;
                s.showTarget = false;
                run(s);
            };
            op.onHover = [run](AppState &s, Point p) { s.origin = p; run(s); };
            op.onClick = [run](AppState &s, Point p, Input::Mouse::Button) { s.origin = p; run(s); };
            op.getCode = [](const AppState &s) {
                return
                    "// Single-pass Dijkstra movement range (respects negative/blocked MoveCost)\n"
                    "// Args: origin, maxCost, connectivity, includeOrigin, allowCornerCutting\n"
                    "auto reach = map.ReachableCells(origin, " + FormatFloat(s.apBudget) + "f,\n"
                    "    " + std::string(ConnectivityCode(s.connectivity)) + ", " +
                    (s.includeOrigin ? "true" : "false") + ", " +
                    (s.allowCornerCutting ? "true" : "false") + ");\n"
                    "reach.On(highlighted).Fill(true);";
            };
            sc.operations.push_back(std::move(op));
        }

        // 3) Paint Terrain
        {
            Operation op;
            op.name = "Paint Terrain";
            op.hint = "Click to paint terrain and immediately re-run FindPath from start to goal.";
            auto run = [](AppState &s) {
                s.highlighted.Clear();
                float totalCost = 0.0f;
                auto path = s.map.FindPath(s.origin, s.target, totalCost, s.connectivity, s.allowCornerCutting);
                path.On(s.highlighted).Fill(true);
                s.infoText = std::isinf(totalCost)
                    ? "Path blocked!"
                    : "Path cost: " + FormatFloat(totalCost) + " (" + std::to_string(path.GetCount()) + " steps)";
            };
            op.onActivate = [run](AppState &s) {
                s.ResetOverlays();
                s.showOrigin = true;
                s.showTarget = true;
                run(s);
            };
            op.onClick = [run](AppState &s, Point p, Input::Mouse::Button) {
                if(s.map.IsInside(p)) {
                    s.map(p) = s.paintTile;
                    run(s);
                }
            };
            op.getCode = [](const AppState &s) {
                return
                    "// Edit a tile directly and immediately re-compute the weighted path\n"
                    "map(p) = Tile::" + std::string(TileName(s.paintTile)) + ";\n"
                    "float cost = 0.0f; // filled with total movement cost (+inf if blocked)\n"
                    "map.FindPath(start, goal, cost, " + std::string(ConnectivityCode(s.connectivity)) + ")\n"
                    "   .On(highlighted).Fill(true);";
            };
            sc.operations.push_back(std::move(op));
        }

        return sc;
    }

}
