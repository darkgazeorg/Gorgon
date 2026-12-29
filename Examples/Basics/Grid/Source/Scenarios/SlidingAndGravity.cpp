#include "Scenario.h"

#include <Gorgon/Widgets/Button.h>
#include <Gorgon/Widgets/Label.h>
#include <Gorgon/Widgets/Numberbox.h>

#include <algorithm>
#include <memory>

namespace GridExplorer {

    namespace {
        void SetupPuzzleBoard(AppState &s) {
            s.isHexMode = false;
            s.showOrigin = false;
            s.showTarget = false;
            s.map.Recreate(16, 12, Tile::Empty);
            static const Tile::Type palette[5] = {
                Tile::Grass, Tile::Dirt, Tile::Water, Tile::Potion, Tile::Monster
            };
            // Deterministic board with clear connected clusters and full rows/cols
            for(int y = 0; y < s.map.GetHeight(); ++y) {
                for(int x = 0; x < s.map.GetWidth(); ++x) {
                    if(y == 2 || y == 9) {
                        s.map(x, y) = Tile::Grass; // full rows for FindRows + RemoveRowsWithShift
                    }
                    else {
                        int cluster = ((x / 2) + (y / 2) * 3) % 5;
                        s.map(x, y) = palette[cluster];
                    }
                }
            }
            // Leave a couple empty cells at the top so gravity drops are easy to see
            s.map(3, 0) = Tile::Empty;
            s.map(4, 0) = Tile::Empty;
            s.map(11, 0) = Tile::Empty;
        }
    }

    Scenario CreateSlidingAndGravityScenario() {
        Scenario sc;
        sc.title = "10. Sliding & Gravity";
        sc.description = "Shift, Rotate (wrap-around), RemoveRow/ColumnWithShift, RemoveWithShift match-3 drops, and Shuffle.";
        sc.setupMap = SetupPuzzleBoard;

        // 1) Shift (Push)
        {
            Operation op;
            op.name = "Shift (Push)";
            op.hint = "Push the entire board by 1 cell; vacated edges are filled with Empty.";
            op.onActivate = [](AppState &s) {
                s.ResetOverlays();
                s.infoText = "Use the Shift buttons to push tiles (edges fill with Traits::EmptyValue()).";
            };
            op.buildControls = [](DynamicPanelHost &h, AppState &s, std::function<void()> refresh) {
                auto add = [&](const char *lbl, auto fn) {
                    auto &b = h.Make<Widgets::Button>(lbl);
                    b.SetWidth(100_perc);
                    b.ClickEvent.Register([&s, refresh, fn]() {
                        fn(s.map);
                        refresh();
                    });
                    h.panel.AddUnder(b);
                };
                add("ShiftUp(1)",    [&s](TileGrid &m) { m.ShiftUp(1);    s.infoText = "Shifted board up by 1."; });
                add("ShiftDown(1)",  [&s](TileGrid &m) { m.ShiftDown(1);  s.infoText = "Shifted board down by 1."; });
                add("ShiftLeft(1)",  [&s](TileGrid &m) { m.ShiftLeft(1);  s.infoText = "Shifted board left by 1."; });
                add("ShiftRight(1)", [&s](TileGrid &m) { m.ShiftRight(1); s.infoText = "Shifted board right by 1."; });
            };
            op.getCode = [](const AppState &) {
                return
                    "// Shift pushes tiles by N cells and fills vacated edges with EmptyValue()\n"
                    "map.ShiftUp(1);    // also accepts optional fillValue parameter\n"
                    "map.ShiftDown(1);\n"
                    "map.ShiftLeft(1);\n"
                    "map.ShiftRight(1);";
            };
            sc.operations.push_back(std::move(op));
        }

        // 2) Rotate (Wrap-Around)
        {
            Operation op;
            op.name = "Rotate (Wrap)";
            op.hint = "Toroidally wrap rows or columns around the edges with zero allocation.";
            op.onActivate = [](AppState &s) {
                s.ResetOverlays();
                s.infoText = "Use the Rotate buttons to wrap tiles around the board edges.";
            };
            op.buildControls = [](DynamicPanelHost &h, AppState &s, std::function<void()> refresh) {
                auto add = [&](const char *lbl, auto fn) {
                    auto &b = h.Make<Widgets::Button>(lbl);
                    b.SetWidth(100_perc);
                    b.ClickEvent.Register([&s, refresh, fn]() {
                        fn(s.map);
                        refresh();
                    });
                    h.panel.AddUnder(b);
                };
                add("RotateUp(1)",    [&s](TileGrid &m) { m.RotateUp(1);    s.infoText = "Wrapped rows up by 1."; });
                add("RotateDown(1)",  [&s](TileGrid &m) { m.RotateDown(1);  s.infoText = "Wrapped rows down by 1."; });
                add("RotateLeft(1)",  [&s](TileGrid &m) { m.RotateLeft(1);  s.infoText = "Wrapped columns left by 1."; });
                add("RotateRight(1)", [&s](TileGrid &m) { m.RotateRight(1); s.infoText = "Wrapped columns right by 1."; });
            };
            op.getCode = [](const AppState &) {
                return
                    "// Rotate wraps tiles around the opposite edge (3-reversal, zero allocation)\n"
                    "map.RotateUp(1);\n"
                    "map.RotateDown(1);\n"
                    "map.RotateLeft(1);\n"
                    "map.RotateRight(1);";
            };
            sc.operations.push_back(std::move(op));
        }

        // 3) Remove Row / Column With Shift
        {
            Operation op;
            op.name = "Remove Row/Col + Shift";
            op.hint = "Left-click removes row (drop down); right-click removes column (shift left).";
            op.onActivate = [](AppState &s) {
                s.ResetOverlays();
                s.infoText = "Click a cell to collapse its row or column, or clear uniform rows.";
            };
            op.onClick = [](AppState &s, Point p, Input::Mouse::Button btn) {
                if(!s.map.IsInside(p)) return;
                if(btn == Input::Mouse::Button::Right) {
                    s.map.RemoveColumnWithShift(p.X, ShiftDirection::Left);
                    s.infoText = "Removed column " + std::to_string(p.X) + " (shifted Left).";
                }
                else {
                    s.map.RemoveRowWithShift(p.Y, ShiftDirection::Down);
                    s.infoText = "Removed row " + std::to_string(p.Y) + " (gravity Down).";
                }
            };
            op.buildControls = [](DynamicPanelHost &h, AppState &s, std::function<void()> refresh) {
                auto &clearFull = h.Make<Widgets::Button>("Clear Uniform Grass Rows");
                clearFull.SetWidth(100_perc);
                clearFull.ClickEvent.Register([&s, refresh]() {
                    auto rows = s.map.FindRows(Tile(Tile::Grass), MatchMode::All);
                    const size_t removed = rows.GetCount();
                    s.map.RemoveRowsWithShift(rows, ShiftDirection::Down);
                    s.infoText = "Removed " + std::to_string(removed) + " uniform Grass row(s) with gravity.";
                    refresh();
                });
                h.panel.AddUnder(clearFull);

                auto &clearCols = h.Make<Widgets::Button>("Clear All-Empty Columns");
                clearCols.SetWidth(100_perc);
                clearCols.ClickEvent.Register([&s, refresh]() {
                    auto cols = s.map.FindColumns(Tile(Tile::Empty), MatchMode::All);
                    const size_t removed = cols.GetCount();
                    s.map.RemoveColumnsWithShift(cols, ShiftDirection::Left);
                    s.infoText = "Removed " + std::to_string(removed) + " empty column(s).";
                    refresh();
                });
                h.panel.AddUnder(clearCols);
            };
            op.getCode = [](const AppState &) {
                return
                    "// Collapse single rows/columns (e.g. Tetris line clear):\n"
                    "map.RemoveRowWithShift(y, ShiftDirection::Down);\n"
                    "map.RemoveColumnWithShift(x, ShiftDirection::Left);\n"
                    "// Or pass a RowSelection / ColumnSelection directly:\n"
                    "auto full = map.FindRows(Tile::Grass, MatchMode::All);\n"
                    "map.RemoveRowsWithShift(full, ShiftDirection::Down);";
            };
            sc.operations.push_back(std::move(op));
        }

        // 4) Match-3 Cluster Drop & Shuffle
        {
            auto minCluster = std::make_shared<int>(3);

            Operation op;
            op.name = "Match-3 Drop & Shuffle";
            op.hint = "Hover to preview a connected cluster; click to clear it with gravity drop (respects RejectFewer).";
            op.onActivate = [minCluster](AppState &s) {
                s.ResetOverlays();
                s.infoText = "Hover a cluster and click to clear it (min size = " + std::to_string(*minCluster) + ").";
            };
            op.onHover = [minCluster](AppState &s, Point p) {
                s.highlighted.Clear();
                if(!s.map.IsInside(p) || s.map(p).IsEmpty()) return;
                size_t rawSize = 0;
                auto cluster = s.map.FloodFind(p, Connectivity::Four)
                                    .StoreCount(rawSize)
                                    .RejectFewer(size_t(*minCluster));
                cluster.On(s.highlighted).Fill(true);
                if(cluster.IsEmpty()) {
                    s.infoText = "Cluster size: " + std::to_string(rawSize) +
                                 " (rejected: < " + std::to_string(*minCluster) + ")";
                }
                else {
                    s.infoText = "Cluster size: " + std::to_string(rawSize) + " (click to drop)";
                }
            };
            op.onClick = [minCluster](AppState &s, Point p, Input::Mouse::Button) {
                if(!s.map.IsInside(p) || s.map(p).IsEmpty()) return;
                int removed = 0;
                s.map.RemoveWithShift(
                    s.map.FloodFind(p, Connectivity::Four)
                         .RejectFewer(size_t(*minCluster))
                         .StoreCount(removed),
                    ShiftDirection::Down
                );
                s.highlighted.Clear();
                if(removed == 0) {
                    s.infoText = "Cluster rejected (< " + std::to_string(*minCluster) + " tiles).";
                }
                else {
                    s.infoText = "Cleared " + std::to_string(removed) + " tile(s) with gravity drop.";
                }
            };
            op.buildControls = [minCluster](DynamicPanelHost &h, AppState &s, std::function<void()> refresh) {
                auto &ml = h.Make<Widgets::Label>("Min Cluster (RejectFewer):");
                ml.SetWidth(100_perc);
                h.panel.AddUnder(ml);

                auto &mb = h.Make<Widgets::Integerbox>();
                mb = *minCluster;
                mb.SetWidth(100_perc);
                mb.ChangedEvent.Register([minCluster, &mb, refresh](const int &) {
                    *minCluster = std::max(1, std::min(10, int(mb)));
                    refresh();
                });
                h.panel.AddUnder(mb);

                auto &shuf = h.Make<Widgets::Button>("Shuffle()");
                shuf.SetWidth(100_perc);
                shuf.ClickEvent.Register([&s, refresh]() {
                    s.map.Shuffle();
                    s.highlighted.Clear();
                    s.infoText = "Shuffled all board tiles with Fisher-Yates (map.Shuffle()).";
                    refresh();
                });
                h.panel.AddUnder(shuf);
            };
            op.getCode = [minCluster](const AppState &) {
                const std::string n = std::to_string(*minCluster);
                return
                    "// Match-3 removal with RejectFewer + StoreCount:\n"
                    "int removed = 0;\n"
                    "map.RemoveWithShift(\n"
                    "    map.FloodFind(p, Connectivity::Four)\n"
                    "       .RejectFewer(" + n + ")\n"
                    "       .StoreCount(removed),\n"
                    "    ShiftDirection::Down\n"
                    ");\n"
                    "// Re-randomize the board (also works on .Rows(), .Columns(), or selections):\n"
                    "map.Shuffle();";
            };
            sc.operations.push_back(std::move(op));
        }

        return sc;
    }

}
