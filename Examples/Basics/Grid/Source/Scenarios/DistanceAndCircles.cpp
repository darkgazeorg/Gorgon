#include "Scenario.h"

#include <Gorgon/Widgets/Button.h>
#include <Gorgon/Widgets/Checkbox.h>
#include <Gorgon/Widgets/Dropdown.h>
#include <Gorgon/Widgets/Label.h>
#include <Gorgon/Widgets/Numberbox.h>

namespace GridExplorer {

    namespace {
        void SetupCircleMap(AppState &s) {
            s.isHexMode = false;
            s.showOrigin = true;
            s.showTarget = false;
            s.origin = {11, 8};
            s.map.Recreate(24, 16, Tile::Empty);
            for(int x = 0; x < s.map.GetWidth(); ++x) {
                s.map(x, 0) = Tile::Wall;
                s.map(x, s.map.GetHeight() - 1) = Tile::Wall;
            }
            for(int y = 0; y < s.map.GetHeight(); ++y) {
                s.map(0, y) = Tile::Wall;
                s.map(s.map.GetWidth() - 1, y) = Tile::Wall;
            }
        }
    }

    Scenario CreateDistanceAndCirclesScenario() {
        Scenario sc;
        sc.title = "4. Distance & Circles";
        sc.description = "Circle selections with Euclidean, Manhattan, Chebyshev, Octile, and Walking metrics.";
        sc.setupMap = SetupCircleMap;

        sc.buildSettings = [](DynamicPanelHost &h, AppState &s, std::function<void()> refresh) {
            auto &rl = h.Make<Widgets::Label>("Radius:");
            rl.SetWidth(100_perc);
            h.panel.AddUnder(rl);

            auto &rb = h.Make<Widgets::Integerbox>();
            rb = s.radius;
            rb.SetWidth(100_perc);
            rb.ChangedEvent.Register([&s, &rb, refresh](const int &) {
                s.radius = std::max(1, std::min(15, int(rb)));
                refresh();
            });
            h.panel.AddUnder(rb);

            auto &ml = h.Make<Widgets::Label>("Distance Metric:");
            ml.SetWidth(100_perc);
            h.panel.AddUnder(ml);

            std::vector<DistanceMetric> metrics = {
                DistanceMetric::Euclidean,
                DistanceMetric::Manhattan,
                DistanceMetric::Chebyshev,
                DistanceMetric::Octile,
                DistanceMetric::Walking
            };
            auto &mdd = h.Make<Widgets::DropdownList<DistanceMetric>>(metrics.begin(), metrics.end());
            h.panel.AddUnder(mdd);
            mdd.SetWidth(100_perc);
            mdd = s.metric;
            mdd.ChangedEvent.Register([&s, &mdd, refresh]() {
                if(mdd.List.HasSelectedItem()) {
                    s.metric = mdd.Get();
                    refresh();
                }
            });

            auto &inc = h.Make<Widgets::Checkbox>("Include Origin");
            inc = s.includeOrigin;
            inc.ChangedEvent.Register([&s, &inc, refresh]() {
                s.includeOrigin = bool(inc);
                refresh();
            });
            h.panel.AddUnder(inc);
        };

        // 1) Circle
        {
            Operation op;
            op.name = "Circle (Metric)";
            op.hint = "Move mouse or click to move the center of the Circle().";
            auto run = [](AppState &s) {
                s.highlighted.Clear();
                auto c = s.map.Circle(s.origin, float(s.radius), s.metric, s.includeOrigin);
                c.On(s.highlighted).Fill(true);
                s.infoText = "Circle count = " + std::to_string(c.GetCount());
            };
            op.onActivate = [run](AppState &s) {
                s.ResetOverlays();
                run(s);
            };
            op.onHover = [run](AppState &s, Point p) {
                s.origin = p;
                run(s);
            };
            op.onClick = [run](AppState &s, Point p, Input::Mouse::Button) {
                s.origin = p;
                run(s);
            };
            op.getCode = [](const AppState &s) {
                return
                    "// Circle(center, radius, metric, includeOrigin) returns a GridSelection\n"
                    "// Try Euclidean, Manhattan (diamond), Chebyshev (square), Octile, or Walking\n"
                    "auto c = map.Circle(origin, " + std::to_string(s.radius) + ".0f,\n"
                    "                    " + std::string(MetricCode(s.metric)) + ", " +
                    (s.includeOrigin ? "true" : "false") + ");\n"
                    "c.On(highlighted).Fill(true);";
            };
            sc.operations.push_back(std::move(op));
        }

        // 2) Safe-Zone Spawn
        {
            Operation op;
            op.name = "Safe-Zone Spawn";
            op.hint = "Spawns monsters on empty cells outside the player's safe circle.";
            op.onActivate = [](AppState &s) {
                s.ResetOverlays();
                s.map.Circle(s.origin, float(s.radius), s.metric, true).On(s.secondary).Fill(true);
                auto spawnable = Containers::Difference(s.map.KeepEmpty(), s.map.Circle(s.origin, float(s.radius), s.metric));
                spawnable.On(s.highlighted).Fill(true);
                s.infoText = "Spawnable cells outside safe zone = " + std::to_string(spawnable.GetCount());
            };
            op.buildControls = [](DynamicPanelHost &h, AppState &s, std::function<void()> refresh) {
                auto &btn = h.Make<Widgets::Button>("Spawn 6 Monsters");
                btn.SetWidth(100_perc);
                btn.ClickEvent.Register([&s, refresh]() {
                    // Clear previous monsters
                    s.map.Filter([](const Tile &t) { return t.type == Tile::Monster; }).Fill(Tile::Empty);
                    auto pool = Containers::Difference(s.map.KeepEmpty(), s.map.Circle(s.origin, float(s.radius), s.metric));
                    auto chosen = pool.FilterRandomly(6);
                    chosen.Fill(Tile::Monster);
                    s.infoText = "Spawned " + std::to_string(chosen.GetCount()) + " monsters outside radius.";
                    refresh();
                });
                h.panel.AddUnder(btn);
            };
            op.getCode = [](const AppState &s) {
                return
                    "// Exclude a safe radius around the player from empty spawn candidates\n"
                    "auto safe = map.Circle(origin, " + std::to_string(s.radius) + ".0f, " +
                    std::string(MetricCode(s.metric)) + ");\n"
                    "// Chain set difference -> random pick -> fill in one expression\n"
                    "Containers::Difference(map.KeepEmpty(), safe)\n"
                    "    .FilterRandomly(6)\n"
                    "    .Fill(Tile::Monster);";
            };
            sc.operations.push_back(std::move(op));
        }

        // 3) Ring / Donut
        {
            Operation op;
            op.name = "Ring (Difference)";
            op.hint = "Click to move the center of an outer-minus-inner Circle ring.";
            auto run = [](AppState &s) {
                s.highlighted.Clear();
                float inner = float(std::max(0, s.radius - 2));
                auto ring = Containers::Difference(
                    s.map.Circle(s.origin, float(s.radius), s.metric),
                    s.map.Circle(s.origin, inner, s.metric)
                );
                ring.On(s.highlighted).Fill(true);
                s.infoText = "Ring cells = " + std::to_string(ring.GetCount());
            };
            op.onActivate = [run](AppState &s) {
                s.ResetOverlays();
                run(s);
            };
            op.onClick = [run](AppState &s, Point p, Input::Mouse::Button) {
                s.origin = p;
                run(s);
            };
            op.getCode = [](const AppState &s) {
                int inner = std::max(0, s.radius - 2);
                return
                    "// Subtract an inner circle from an outer circle to form a ring/donut\n"
                    "auto ring = Containers::Difference(\n"
                    "    map.Circle(origin, " + std::to_string(s.radius) + ".0f, " + std::string(MetricCode(s.metric)) + "),\n"
                    "    map.Circle(origin, " + std::to_string(inner) + ".0f, " + std::string(MetricCode(s.metric)) + "));\n"
                    "ring.On(highlighted).Fill(true);";
            };
            sc.operations.push_back(std::move(op));
        }

        return sc;
    }

}
