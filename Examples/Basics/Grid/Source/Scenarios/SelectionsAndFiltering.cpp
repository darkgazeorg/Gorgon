#include "Scenario.h"

#include <Gorgon/Widgets/Button.h>
#include <Gorgon/Widgets/Checkbox.h>
#include <Gorgon/Widgets/Dropdown.h>
#include <Gorgon/Widgets/Label.h>
#include <Gorgon/Widgets/Numberbox.h>

namespace GridExplorer {

    namespace {
        void SetupSelectionMap(AppState &s) {
            s.isHexMode = false;
            s.showOrigin = true;
            s.showTarget = true;
            s.origin = {6, 7};
            s.target = {15, 9};
            s.map.Recreate(24, 16, Tile::Empty);
            for(int x = 0; x < s.map.GetWidth(); ++x) {
                s.map(x, 0) = Tile::Wall;
                s.map(x, s.map.GetHeight() - 1) = Tile::Wall;
            }
            for(int y = 0; y < s.map.GetHeight(); ++y) {
                s.map(0, y) = Tile::Wall;
                s.map(s.map.GetWidth() - 1, y) = Tile::Wall;
            }
            for(int y = 4; y <= 11; ++y)
                for(int x = 4; x <= 9; ++x)
                    s.map(x, y) = Tile::Grass;
            for(int x = 12; x <= 19; ++x) s.map(x, 6) = Tile::Dirt;
            for(int x = 12; x <= 19; ++x) s.map(x, 7) = Tile::Dirt;
            s.map(15, 11) = Tile::Water;
            s.map(16, 11) = Tile::Water;
            s.map(15, 12) = Tile::Water;
            s.map(18, 3) = Tile::Potion;
            s.map(19, 12) = Tile::Monster;
        }
    }

    Scenario CreateSelectionsAndFilteringScenario() {
        Scenario sc;
        sc.title = "2. Selections & Filtering";
        sc.description = "Filter, KeepEmpty, FilterRandomly, Neighbors, set ops, and Row/ColumnSelection.";
        sc.setupMap = SetupSelectionMap;

        sc.buildSettings = [](DynamicPanelHost &h, AppState &s, std::function<void()> refresh) {
            auto &lbl = h.Make<Widgets::Label>("Spawn / Pick Count:");
            lbl.SetWidth(100_perc);
            h.panel.AddUnder(lbl);

            auto &cnt = h.Make<Widgets::Integerbox>();
            cnt = s.spawnCount;
            cnt.SetWidth(100_perc);
            cnt.ChangedEvent.Register([&s, &cnt, refresh](const int &) {
                s.spawnCount = std::max(1, std::min(50, int(cnt)));
                refresh();
            });
            h.panel.AddUnder(cnt);

            auto &mlbl = h.Make<Widgets::Label>("Connectivity:");
            mlbl.SetWidth(100_perc);
            h.panel.AddUnder(mlbl);

            std::vector<Connectivity> opts = {Connectivity::Four, Connectivity::Eight};
            auto &dd = h.Make<Widgets::DropdownList<Connectivity>>(opts.begin(), opts.end());
            h.panel.AddUnder(dd);
            dd.SetWidth(100_perc);
            dd = s.connectivity;
            dd.ChangedEvent.Register([&s, &dd, refresh]() {
                if(dd.List.HasSelectedItem()) {
                    s.connectivity = dd.Get();
                    refresh();
                }
            });
        };

        // 1) Filter & KeepEmpty
        {
            Operation op;
            op.name = "Filter & KeepEmpty";
            op.hint = "Use buttons to filter empty, non-empty, or walkable cells.";
            op.onActivate = [](AppState &s) {
                s.ResetOverlays();
                s.showOrigin = false;
                s.showTarget = false;
                auto sel = s.map.KeepNotEmpty();
                sel.On(s.highlighted).Fill(true);
                s.infoText = "KeepNotEmpty().GetCount() = " + std::to_string(sel.GetCount());
            };
            op.buildControls = [](DynamicPanelHost &h, AppState &s, std::function<void()> refresh) {
                auto &b1 = h.Make<Widgets::Button>("KeepEmpty()");
                b1.SetWidth(100_perc);
                b1.ClickEvent.Register([&s, refresh]() {
                    s.highlighted.Clear();
                    auto sel = s.map.KeepEmpty();
                    sel.On(s.highlighted).Fill(true);
                    s.infoText = "KeepEmpty: " + std::to_string(sel.GetCount()) + " cells";
                    refresh();
                });
                h.panel.AddUnder(b1);

                auto &b2 = h.Make<Widgets::Button>("KeepNotEmpty()");
                b2.SetWidth(100_perc);
                b2.ClickEvent.Register([&s, refresh]() {
                    s.highlighted.Clear();
                    auto sel = s.map.KeepNotEmpty();
                    sel.On(s.highlighted).Fill(true);
                    s.infoText = "KeepNotEmpty: " + std::to_string(sel.GetCount()) + " cells";
                    refresh();
                });
                h.panel.AddUnder(b2);

                auto &b3 = h.Make<Widgets::Button>("Filter (Grass or Dirt)");
                b3.SetWidth(100_perc);
                b3.ClickEvent.Register([&s, refresh]() {
                    s.highlighted.Clear();
                    auto sel = s.map.Filter([](const Tile &t) {
                        return t.type == Tile::Grass || t.type == Tile::Dirt;
                    });
                    sel.On(s.highlighted).Fill(true);
                    s.infoText = "Matched: " + std::to_string(sel.GetCount()) + " cells";
                    refresh();
                });
                h.panel.AddUnder(b3);
            };
            op.getCode = [](const AppState &) {
                return
                    "// Filter retains matching cells and returns a GridSelection (coordinate list)\n"
                    "auto empty = map.KeepEmpty();    // keeps cells where Traits::IsEmpty() is true\n"
                    "auto used  = map.KeepNotEmpty(); // keeps cells where Traits::IsEmpty() is false\n"
                    "auto walk  = map.Filter([](const Tile &t) {\n"
                    "    return t.type == Tile::Grass || t.type == Tile::Dirt;\n"
                    "});";
            };
            sc.operations.push_back(std::move(op));
        }

        // 2) FilterRandomly & Generate
        {
            Operation op;
            op.name = "FilterRandomly & Fill";
            op.hint = "Pick random empty cells to spawn potions, or shuffle highlighted tiles.";
            op.onActivate = [](AppState &s) {
                s.ResetOverlays();
                auto sel = s.map.KeepEmpty().FilterRandomly(s.spawnCount);
                sel.On(s.highlighted).Fill(true);
                s.infoText = "Selected " + std::to_string(sel.GetCount()) + " random empty cells.";
            };
            op.buildControls = [](DynamicPanelHost &h, AppState &s, std::function<void()> refresh) {
                auto &pick = h.Make<Widgets::Button>("Pick Random Empty");
                pick.SetWidth(100_perc);
                pick.ClickEvent.Register([&s, refresh]() {
                    s.highlighted.Clear();
                    auto sel = s.map.KeepEmpty().FilterRandomly(s.spawnCount);
                    sel.On(s.highlighted).Fill(true);
                    s.infoText = "Picked " + std::to_string(sel.GetCount()) + " random cells.";
                    refresh();
                });
                h.panel.AddUnder(pick);

                auto &spawn = h.Make<Widgets::Button>("Spawn Potions Here");
                spawn.SetWidth(100_perc);
                spawn.ClickEvent.Register([&s, refresh]() {
                    s.highlighted.Filter(true).On(s.map).Fill(Tile::Potion);
                    s.infoText = "Filled highlighted selection with Tile::Potion.";
                    refresh();
                });
                h.panel.AddUnder(spawn);

                auto &gen = h.Make<Widgets::Button>("Generate (Alternate)");
                gen.SetWidth(100_perc);
                gen.ClickEvent.Register([&s, refresh]() {
                    int idx = 0;
                    s.highlighted.Filter(true).On(s.map).Generate([&](Point) {
                        return (idx++ % 2 == 0) ? Tile::Monster : Tile::Potion;
                    });
                    s.infoText = "Generated alternating Monster/Potion tiles.";
                    refresh();
                });
                h.panel.AddUnder(gen);
            };
            op.getCode = [](const AppState &s) {
                return
                    "// Chain KeepEmpty() -> FilterRandomly(count) (also accepts float ratio)\n"
                    "auto sel = map.KeepEmpty().FilterRandomly(" + std::to_string(s.spawnCount) + ");\n"
                    "// On(target) rebinds the coordinates onto another same-size grid\n"
                    "sel.On(highlighted).Fill(true);\n"
                    "sel.Fill(Tile::Potion);\n"
                    "// Or compute per-cell values: sel.Generate([](Point p) { return ...; });";
            };
            sc.operations.push_back(std::move(op));
        }

        // 3) Neighbors
        {
            Operation op;
            op.name = "Neighbors";
            op.hint = "Move mouse over the grid to highlight 4-way or 8-way neighbors.";
            op.onActivate = [](AppState &s) {
                s.ResetOverlays();
                s.showOrigin = false;
                s.showTarget = false;
                s.infoText = "Hover a cell to inspect Neighbors().";
            };
            op.onHover = [](AppState &s, Point p) {
                s.highlighted.Clear();
                auto nb = s.map.Neighbors(p, s.connectivity);
                nb.On(s.highlighted).Fill(true);
                s.infoText = "Neighbors(" + std::to_string(p.X) + "," + std::to_string(p.Y) +
                             ") count = " + std::to_string(nb.GetCount());
            };
            op.getCode = [](const AppState &s) {
                return
                    "// Returns a GridSelection of in-bounds adjacent cells (4, 6 hex, or 8)\n"
                    "auto nb = map.Neighbors(p, " + std::string(ConnectivityCode(s.connectivity)) + ");\n"
                    "// Rebind those coordinates onto the bool overlay grid and mark them true\n"
                    "nb.On(highlighted).Fill(true);";
            };
            sc.operations.push_back(std::move(op));
        }

        // 4) Union / Intersect / Difference
        {
            Operation op;
            op.name = "Set Operations";
            op.hint = "Left-click moves Circle A (green); right-click moves Circle B (red).";
            auto runSetOp = [](AppState &s, int mode) {
                s.highlighted.Clear();
                s.secondary.Clear();
                auto a = s.map.Circle(s.origin, 5);
                auto b = s.map.Circle(s.target, 5);
                if(mode == 0) {
                    auto u = Containers::Union(a, b);
                    u.On(s.highlighted).Fill(true);
                    s.infoText = "Union count = " + std::to_string(u.GetCount());
                }
                else if(mode == 1) {
                    a.On(s.secondary).Fill(true);
                    b.On(s.secondary).Fill(true);
                    auto i = Containers::Intersect(a, b);
                    i.On(s.highlighted).Fill(true);
                    s.infoText = "Intersect count = " + std::to_string(i.GetCount());
                }
                else {
                    b.On(s.secondary).Fill(true);
                    auto d = Containers::Difference(a, b);
                    d.On(s.highlighted).Fill(true);
                    s.infoText = "Difference(A, B) count = " + std::to_string(d.GetCount());
                }
            };
            static int currentMode = 1;
            op.onActivate = [runSetOp](AppState &s) {
                s.ResetOverlays();
                s.showOrigin = true;
                s.showTarget = true;
                runSetOp(s, currentMode);
            };
            op.onClick = [runSetOp](AppState &s, Point p, Input::Mouse::Button btn) {
                if(!s.map.IsInside(p)) return;
                if(btn == Input::Mouse::Button::Right) s.target = p;
                else s.origin = p;
                runSetOp(s, currentMode);
            };
            op.buildControls = [runSetOp](DynamicPanelHost &h, AppState &s, std::function<void()> refresh) {
                auto &u = h.Make<Widgets::Button>("Union(A, B)");
                u.SetWidth(100_perc);
                u.ClickEvent.Register([&s, refresh, runSetOp]() {
                    currentMode = 0; runSetOp(s, currentMode); refresh();
                });
                h.panel.AddUnder(u);

                auto &i = h.Make<Widgets::Button>("Intersect(A, B)");
                i.SetWidth(100_perc);
                i.ClickEvent.Register([&s, refresh, runSetOp]() {
                    currentMode = 1; runSetOp(s, currentMode); refresh();
                });
                h.panel.AddUnder(i);

                auto &d = h.Make<Widgets::Button>("Difference(A, B)");
                d.SetWidth(100_perc);
                d.ClickEvent.Register([&s, refresh, runSetOp]() {
                    currentMode = 2; runSetOp(s, currentMode); refresh();
                });
                h.panel.AddUnder(d);
            };
            op.getCode = [](const AppState &) {
                const char *fn = currentMode == 0 ? "Union" : (currentMode == 1 ? "Intersect" : "Difference");
                return
                    "// Set ops combine two GridSelections (order-preserving, deduplicated)\n"
                    "auto a = map.Circle(origin, 5);\n"
                    "auto b = map.Circle(target, 5);\n"
                    "// Union (A|B), Intersect (A&B), or Difference (A-B)\n"
                    "auto result = Containers::" + std::string(fn) + "(a, b);\n"
                    "result.On(highlighted).Fill(true);";
            };
            sc.operations.push_back(std::move(op));
        }

        // 5) Row & Column Selection
        {
            Operation op;
            op.name = "FindRows / Columns";
            op.hint = "Find rows or columns matching a predicate and convert them to a GridSelection.";
            op.onActivate = [](AppState &s) {
                s.ResetOverlays();
                s.showOrigin = false;
                s.showTarget = false;
                auto rows = s.map.FindRows([](const Tile &t) { return t.type == Tile::Grass; }, MatchMode::Any);
                rows.ToGridSelection().On(s.highlighted).Fill(true);
                s.infoText = "Found " + std::to_string(rows.GetCount()) + " rows containing Grass.";
            };
            op.buildControls = [](DynamicPanelHost &h, AppState &s, std::function<void()> refresh) {
                auto &rf = h.Make<Widgets::Button>("FindRows (any Grass)");
                rf.SetWidth(100_perc);
                rf.ClickEvent.Register([&s, refresh]() {
                    s.highlighted.Clear();
                    auto rows = s.map.FindRows([](const Tile &t) { return t.type == Tile::Grass; }, MatchMode::Any);
                    rows.ToGridSelection().On(s.highlighted).Fill(true);
                    s.infoText = "Rows matching Grass: " + std::to_string(rows.GetCount());
                    refresh();
                });
                h.panel.AddUnder(rf);

                auto &cf = h.Make<Widgets::Button>("FindColumns (any Water)");
                cf.SetWidth(100_perc);
                cf.ClickEvent.Register([&s, refresh]() {
                    s.highlighted.Clear();
                    auto cols = s.map.FindColumns([](const Tile &t) { return t.type == Tile::Water; }, MatchMode::Any);
                    cols.ToGridSelection().On(s.highlighted).Fill(true);
                    s.infoText = "Columns matching Water: " + std::to_string(cols.GetCount());
                    refresh();
                });
                h.panel.AddUnder(cf);
            };
            op.getCode = [](const AppState &) {
                return
                    "// MatchMode::Any (at least one), All (every cell), or None (no cell)\n"
                    "// Returns a RowSelection (or ColumnSelection for FindColumns)\n"
                    "auto rows = map.FindRows([](const Tile &t) {\n"
                    "    return t.type == Tile::Grass;\n"
                    "}, MatchMode::Any);\n"
                    "// Convert selected rows into cell coordinates and highlight them\n"
                    "rows.ToGridSelection().On(highlighted).Fill(true);";
            };
            sc.operations.push_back(std::move(op));
        }

        // 6) NeighborMask (Autotiling)
        {
            auto formatMask = [](uint8_t mask, Connectivity conn) {
                const int bits = (conn == Connectivity::Four) ? 4 : 8;
                std::string bin = "0b";
                for(int i = bits - 1; i >= 0; --i) {
                    bin.push_back((mask & (1u << i)) ? '1' : '0');
                }
                static const char *names4[4] = {"N", "E", "S", "W"};
                static const char *names8[8] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
                const char *const *names = (bits == 4) ? names4 : names8;
                std::string active;
                for(int i = 0; i < bits; ++i) {
                    if(mask & (1u << i)) {
                        if(!active.empty()) active += " ";
                        active += names[i];
                    }
                }
                if(active.empty()) active = "none";
                return std::to_string(mask) + " (" + bin + ") [" + active + "]";
            };

            Operation op;
            op.name = "NeighborMask (Autotile)";
            op.hint = "Click to toggle Wall/Empty; hover any cell to inspect its clockwise bitmask.";
            op.onActivate = [](AppState &s) {
                s.ResetOverlays();
                s.showAutoTile = true;
                s.showOrigin = false;
                s.showTarget = false;
                s.infoText = "Autotile active (" + std::string(ConnectivityCode(s.connectivity)) +
                             "). Click to toggle walls, hover to inspect mask.";
            };
            op.onHover = [formatMask](AppState &s, Point p) {
                uint8_t mask = s.map.NeighborMask(p, s.connectivity, s.outOfBoundsMatches);
                s.infoText = "NeighborMask(" + std::to_string(p.X) + "," + std::to_string(p.Y) +
                             ") = " + formatMask(mask, s.connectivity);
            };
            op.onClick = [formatMask](AppState &s, Point p, Input::Mouse::Button) {
                if(!s.map.IsInside(p)) return;
                s.map(p) = (s.map(p).type == Tile::Wall) ? Tile::Empty : Tile::Wall;
                uint8_t mask = s.map.NeighborMask(p, s.connectivity, s.outOfBoundsMatches);
                s.infoText = "NeighborMask(" + std::to_string(p.X) + "," + std::to_string(p.Y) +
                             ") = " + formatMask(mask, s.connectivity);
            };
            op.buildControls = [](DynamicPanelHost &h, AppState &s, std::function<void()> refresh) {
                auto &oob = h.Make<Widgets::Checkbox>("Out-of-Bounds Matches");
                oob = s.outOfBoundsMatches;
                oob.ChangedEvent.Register([&s, &oob, refresh]() {
                    s.outOfBoundsMatches = bool(oob);
                    refresh();
                });
                h.panel.AddUnder(oob);

                auto &tog = h.Make<Widgets::Button>("Toggle 4-Way / 8-Way");
                tog.SetWidth(100_perc);
                tog.ClickEvent.Register([&s, refresh]() {
                    s.connectivity = (s.connectivity == Connectivity::Four)
                        ? Connectivity::Eight
                        : Connectivity::Four;
                    s.infoText = "Switched to " + std::string(ConnectivityCode(s.connectivity));
                    refresh();
                });
                h.panel.AddUnder(tog);

                auto &maze = h.Make<Widgets::Button>("Build Sample Walls");
                maze.SetWidth(100_perc);
                maze.ClickEvent.Register([&s, refresh]() {
                    s.map.Recreate(24, 16, Tile::Empty);
                    for(int x = 0; x < s.map.GetWidth(); ++x) {
                        s.map(x, 0) = Tile::Wall;
                        s.map(x, s.map.GetHeight() - 1) = Tile::Wall;
                    }
                    for(int y = 0; y < s.map.GetHeight(); ++y) {
                        s.map(0, y) = Tile::Wall;
                        s.map(s.map.GetWidth() - 1, y) = Tile::Wall;
                    }
                    for(int x = 4; x <= 11; ++x) s.map(x, 4) = Tile::Wall;
                    for(int y = 4; y <= 11; ++y) s.map(8, y) = Tile::Wall;
                    for(int y = 6; y <= 10; ++y)
                        for(int x = 14; x <= 18; ++x)
                            s.map(x, y) = Tile::Wall;
                    s.map(16, 8) = Tile::Empty;
                    s.map(12, 10) = Tile::Wall;
                    s.infoText = "Built sample walls — try toggling 4-way / 8-way and OOB match.";
                    refresh();
                });
                h.panel.AddUnder(maze);
            };
            op.getCode = [](const AppState &s) {
                const bool isDefaultConn = (s.connectivity == TileTraits::DefaultConnectivity);
                const char *bits = (s.connectivity == Connectivity::Four)
                    ? "0..15 (N,E,S,W)"
                    : "0..255 (N,NE,E,SE,S,SW,W,NW)";
                std::string args;
                if(s.outOfBoundsMatches) {
                    args = std::string(ConnectivityCode(s.connectivity)) + ", true";
                }
                else if(!isDefaultConn) {
                    args = std::string(ConnectivityCode(s.connectivity));
                }
                std::string callMask  = args.empty() ? "map.NeighborMask(p)" : ("map.NeighborMask(p, " + args + ")");
                std::string callMasks = args.empty() ? "map.NeighborMasks()" : ("map.NeighborMasks(" + args + ")");
                return
                    "// LBP-style clockwise bitmask for autotiling corners/edges: " + std::string(bits) + "\n"
                    "// Omits connectivity to use map's Traits::DefaultConnectivity (outOfBounds defaults to false)\n"
                    "uint8_t mask = " + callMask + ";\n"
                    "// Compute the entire tile mask map in one call (optional custom predicate supported):\n"
                    "Grid<uint8_t> masks = " + callMasks + ";";
            };
            sc.operations.push_back(std::move(op));
        }

        return sc;
    }

}
