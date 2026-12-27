#include "Scenario.h"

#include <Gorgon/Widgets/Dropdown.h>
#include <Gorgon/Widgets/Label.h>

namespace GridExplorer {

    namespace {
        void SetupFloodMap(AppState &s) {
            s.isHexMode = false;
            s.showOrigin = false;
            s.showTarget = false;
            BuildDungeonMap(s.map);
        }
    }

    Scenario CreateFloodAndRegionsScenario() {
        Scenario sc;
        sc.title = "3. Flood Fill & Regions";
        sc.description = "Contiguous region discovery with FloodFind, FloodFill, and custom predicates.";
        sc.setupMap = SetupFloodMap;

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
                if(cdd.List.HasSelectedItem()) {
                    s.connectivity = cdd.Get();
                    refresh();
                }
            });

            auto &tl = h.Make<Widgets::Label>("Fill Tile:");
            tl.SetWidth(100_perc);
            h.panel.AddUnder(tl);

            std::vector<Tile::Type> tiles = {Tile::Grass, Tile::Dirt, Tile::Water, Tile::Wall, Tile::Empty};
            auto &tdd = h.Make<Widgets::DropdownList<Tile::Type>>(tiles.begin(), tiles.end());
            h.panel.AddUnder(tdd);
            tdd.SetWidth(100_perc);
            tdd = s.paintTile;
            tdd.ChangedEvent.Register([&s, &tdd, refresh]() {
                if(tdd.List.HasSelectedItem()) {
                    s.paintTile = tdd.Get();
                    refresh();
                }
            });
        };

        // 1) FloodFind
        {
            Operation op;
            op.name = "FloodFind";
            op.hint = "Move mouse over the map to preview the contiguous matching region.";
            op.onActivate = [](AppState &s) {
                s.ResetOverlays();
                s.infoText = "Hover any tile to run FloodFind().";
            };
            op.onHover = [](AppState &s, Point p) {
                s.highlighted.Clear();
                auto region = s.map.FloodFind(p, s.connectivity);
                region.On(s.highlighted).Fill(true);
                s.infoText = "FloodFind region size = " + std::to_string(region.GetCount());
            };
            op.getCode = [](const AppState &s) {
                return
                    "// FloodFind runs iterative BFS matching tiles equal to map(p)\n"
                    "// Returns a GridSelection of all connected cells (4-way or 8-way)\n"
                    "auto region = map.FloodFind(p, " + std::string(ConnectivityCode(s.connectivity)) + ");\n"
                    "region.On(highlighted).Fill(true);\n"
                    "// region.GetCount() gives the total number of cells in the region";
            };
            sc.operations.push_back(std::move(op));
        }

        // 2) FloodFill
        {
            Operation op;
            op.name = "FloodFill";
            op.hint = "Click any region to flood-fill it with the selected tile.";
            op.onActivate = [](AppState &s) {
                s.ResetOverlays();
                s.infoText = "Click a region to fill it with " + std::string(TileName(s.paintTile)) + ".";
            };
            op.onHover = [](AppState &s, Point p) {
                s.highlighted.Clear();
                s.map.FloodFind(p, s.connectivity).On(s.highlighted).Fill(true);
            };
            op.onClick = [](AppState &s, Point p, Input::Mouse::Button) {
                size_t filled = s.map.FloodFill(p, s.paintTile, s.connectivity);
                s.highlighted.Clear();
                s.infoText = "FloodFill changed " + std::to_string(filled) + " cells.";
            };
            op.getCode = [](const AppState &s) {
                return
                    "// FloodFill = FloodFind + Fill (safe even when target already matches)\n"
                    "size_t n = map.FloodFill(p, Tile::" + std::string(TileName(s.paintTile)) + ",\n"
                    "                         " + std::string(ConnectivityCode(s.connectivity)) + ");\n"
                    "// n is the number of cells replaced";
            };
            sc.operations.push_back(std::move(op));
        }

        // 3) Custom predicate
        {
            Operation op;
            op.name = "Custom Predicate";
            op.hint = "Hover any walkable tile to flood-find ALL connected walkable terrain.";
            op.onActivate = [](AppState &s) {
                s.ResetOverlays();
                s.infoText = "Hover to find connected walkable cells (Dirt + Grass).";
            };
            op.onHover = [](AppState &s, Point p) {
                s.highlighted.Clear();
                auto region = s.map.FloodFind(p, [](const Tile &t) { return t.IsWalkable(); }, s.connectivity);
                region.On(s.highlighted).Fill(true);
                s.infoText = "Walkable region = " + std::to_string(region.GetCount()) + " cells";
            };
            op.getCode = [](const AppState &s) {
                return
                    "// Pass a custom predicate (bool(const Tile&) or bool(Point, const Tile&))\n"
                    "// Here it groups all connected walkable tiles regardless of terrain type\n"
                    "auto region = map.FloodFind(p,\n"
                    "    [](const Tile &t) { return t.IsWalkable(); },\n"
                    "    " + std::string(ConnectivityCode(s.connectivity)) + ");\n"
                    "region.On(highlighted).Fill(true);";
            };
            sc.operations.push_back(std::move(op));
        }

        return sc;
    }

}
