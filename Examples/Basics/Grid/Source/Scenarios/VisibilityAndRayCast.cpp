#include "Scenario.h"

#include <Gorgon/Widgets/Checkbox.h>
#include <Gorgon/Widgets/Dropdown.h>
#include <Gorgon/Widgets/Label.h>
#include <Gorgon/Widgets/Numberbox.h>

#include <cmath>

namespace GridExplorer {

    namespace {
        constexpr float Pi = 3.14159265f;

        void SetupVisMap(AppState &s) {
            s.isHexMode = false;
            s.showOrigin = true;
            s.showTarget = true;
            s.origin = {6, 8};
            s.target = {18, 6};
            BuildDungeonMap(s.map);
        }
    }

    Scenario CreateVisibilityAndRayCastScenario() {
        Scenario sc;
        sc.title = "5. Visibility & RayCast";
        sc.description = "360/cone VisibleCells with corner blocking, plus Minimal & Dense RayCast.";
        sc.setupMap = SetupVisMap;

        sc.buildSettings = [](DynamicPanelHost &h, AppState &s, std::function<void()> refresh) {
            auto &rl = h.Make<Widgets::Label>("Max Distance:");
            rl.SetWidth(100_perc);
            h.panel.AddUnder(rl);

            auto &rb = h.Make<Widgets::Integerbox>();
            rb = s.radius;
            rb.SetWidth(100_perc);
            rb.ChangedEvent.Register([&s, &rb, refresh](const int &) {
                s.radius = std::max(1, std::min(25, int(rb)));
                refresh();
            });
            h.panel.AddUnder(rb);

            auto &cl = h.Make<Widgets::Label>("Cone Angle (deg):");
            cl.SetWidth(100_perc);
            h.panel.AddUnder(cl);

            auto &cb = h.Make<Widgets::Integerbox>();
            cb = s.coneDegrees;
            cb.SetWidth(100_perc);
            cb.ChangedEvent.Register([&s, &cb, refresh](const int &) {
                s.coneDegrees = std::max(10, std::min(360, int(cb)));
                refresh();
            });
            h.panel.AddUnder(cb);

            auto &iw = h.Make<Widgets::Checkbox>("Include Walls");
            iw = s.includeWalls;
            iw.ChangedEvent.Register([&s, &iw, refresh]() { s.includeWalls = bool(iw); refresh(); });
            h.panel.AddUnder(iw);

            auto &io = h.Make<Widgets::Checkbox>("Include Origin");
            io = s.includeOrigin;
            io.ChangedEvent.Register([&s, &io, refresh]() { s.includeOrigin = bool(io); refresh(); });
            h.panel.AddUnder(io);

            auto &cc = h.Make<Widgets::Checkbox>("Allow Corner Cutting");
            cc = s.allowCornerCutting;
            cc.ChangedEvent.Register([&s, &cc, refresh]() { s.allowCornerCutting = bool(cc); refresh(); });
            h.panel.AddUnder(cc);

            auto &rml = h.Make<Widgets::Label>("RayCast Mode:");
            rml.SetWidth(100_perc);
            h.panel.AddUnder(rml);

            std::vector<RayCastMode> rmodes = {RayCastMode::Minimal, RayCastMode::Dense};
            auto &rmdd = h.Make<Widgets::DropdownList<RayCastMode>>(rmodes.begin(), rmodes.end());
            h.panel.AddUnder(rmdd);
            rmdd.SetWidth(100_perc);
            rmdd = s.rayCastMode;
            rmdd.ChangedEvent.Register([&s, &rmdd, refresh]() {
                if(rmdd.List.HasSelectedItem()) { s.rayCastMode = rmdd.Get(); refresh(); }
            });

            auto &pml = h.Make<Widgets::Label>("Ray Path Mode:");
            pml.SetWidth(100_perc);
            h.panel.AddUnder(pml);

            std::vector<RayPathMode> pmodes = {
                RayPathMode::PathIncludeAll,
                RayPathMode::PathTaken,
                RayPathMode::PathIncludingStart,
                RayPathMode::PathIncludingHit,
                RayPathMode::None
            };
            auto &pmdd = h.Make<Widgets::DropdownList<RayPathMode>>(pmodes.begin(), pmodes.end());
            h.panel.AddUnder(pmdd);
            pmdd.SetWidth(100_perc);
            pmdd = s.rayPathMode;
            pmdd.ChangedEvent.Register([&s, &pmdd, refresh]() {
                if(pmdd.List.HasSelectedItem()) { s.rayPathMode = pmdd.Get(); refresh(); }
            });
        };

        // 1) VisibleCells 360
        {
            Operation op;
            op.name = "VisibleCells (360°)";
            op.hint = "Move mouse to cast 360° line-of-sight; click to toggle a Wall.";
            auto run = [](AppState &s) {
                s.highlighted.Clear();
                auto vis = s.map.VisibleCells(
                    s.origin, float(s.radius), s.metric,
                    s.includeWalls, s.includeOrigin, s.connectivity, s.allowCornerCutting
                );
                vis.On(s.highlighted).Fill(true);
                s.infoText = "Visible cells = " + std::to_string(vis.GetCount());
            };
            op.onActivate = [run](AppState &s) {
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
                    "// 360-deg line of sight blocked by Traits::IsOpaque (walls)\n"
                    "// Args: origin, maxDist, metric, includeWalls, includeOrigin, conn, cornerCut\n"
                    "auto vis = map.VisibleCells(origin, " + std::to_string(s.radius) + ".0f,\n"
                    "    " + std::string(MetricCode(s.metric)) + ", " +
                    (s.includeWalls ? "true" : "false") + ", " +
                    (s.includeOrigin ? "true" : "false") + ",\n"
                    "    " + std::string(ConnectivityCode(s.connectivity)) + ", " +
                    (s.allowCornerCutting ? "true" : "false") + ");\n"
                    "vis.On(highlighted).Fill(true);";
            };
            sc.operations.push_back(std::move(op));
        }

        // 2) VisibleCells Cone
        {
            Operation op;
            op.name = "VisibleCells (Cone)";
            op.hint = "Left-click sets viewer origin; move mouse or right-click aims the cone.";
            auto run = [](AppState &s) {
                s.highlighted.Clear();
                float dirAngle = std::atan2(float(s.target.Y - s.origin.Y), float(s.target.X - s.origin.X));
                float coneRad = float(s.coneDegrees) * Pi / 180.0f;
                auto vis = s.map.VisibleCells(
                    s.origin, dirAngle, coneRad, float(s.radius), s.metric,
                    s.includeWalls, s.includeOrigin, s.connectivity, s.allowCornerCutting
                );
                vis.On(s.highlighted).Fill(true);
                s.infoText = "Cone visible = " + std::to_string(vis.GetCount()) + " cells";
            };
            op.onActivate = [run](AppState &s) {
                s.ResetOverlays();
                s.showOrigin = true;
                s.showTarget = true;
                run(s);
            };
            op.onHover = [run](AppState &s, Point p) { s.target = p; run(s); };
            op.onClick = [run](AppState &s, Point p, Input::Mouse::Button btn) {
                if(btn == Input::Mouse::Button::Right) s.target = p;
                else s.origin = p;
                run(s);
            };
            op.getCode = [](const AppState &s) {
                return
                    "// Directional field of view cone (direction & cone width in radians)\n"
                    "float angle = std::atan2(target.Y - origin.Y, target.X - origin.X);\n"
                    "float cone  = " + std::to_string(s.coneDegrees) + ".0f * PI / 180.0f;\n"
                    "// Also accepts metric, includeWalls, includeOrigin, conn, allowCornerCutting\n"
                    "auto vis = map.VisibleCells(origin, angle, cone, " + std::to_string(s.radius) + ".0f);\n"
                    "vis.On(highlighted).Fill(true);";
            };
            sc.operations.push_back(std::move(op));
        }

        // 3) RayCast (Points)
        {
            Operation op;
            op.name = "RayCast (Points)";
            op.hint = "Left-click moves start (green); move/right-click aims target (red).";
            auto run = [](AppState &s) {
                s.highlighted.Clear();
                s.secondary.Clear();
                auto hit = s.map.RayCast(s.origin, s.target, s.rayCastMode, s.rayPathMode);
                hit.Path.On(s.highlighted).Fill(true);
                if(hit.Hit && s.secondary.IsInside(hit.Point)) s.secondary(hit.Point) = true;
                s.infoText = (hit.Hit ? "HIT at (" : "No hit, ended at (") +
                             std::to_string(hit.Point.X) + "," + std::to_string(hit.Point.Y) +
                             ")  dist=" + FormatFloat(hit.Distance);
            };
            op.onActivate = [run](AppState &s) {
                s.ResetOverlays();
                s.showOrigin = true;
                s.showTarget = true;
                run(s);
            };
            op.onHover = [run](AppState &s, Point p) { s.target = p; run(s); };
            op.onClick = [run](AppState &s, Point p, Input::Mouse::Button btn) {
                if(btn == Input::Mouse::Button::Right) s.target = p;
                else s.origin = p;
                run(s);
            };
            op.getCode = [](const AppState &s) {
                return
                    "// Minimal = Bresenham (fewest cells); Dense = supercover (no diagonal leaks)\n"
                    "// RayPathMode selects which cells (start / traversed / hit) go into hit.Path\n"
                    "auto hit = map.RayCast(origin, target,\n"
                    "    " + std::string(RayModeCode(s.rayCastMode)) + ", " +
                    std::string(RayPathModeCode(s.rayPathMode)) + ");\n"
                    "hit.Path.On(highlighted).Fill(true); // also: hit.Hit, hit.Point, hit.Distance";
            };
            sc.operations.push_back(std::move(op));
        }

        // 4) RayCast (Angle)
        {
            Operation op;
            op.name = "RayCast (Angle)";
            op.hint = "Move mouse to aim ray from origin up to max distance.";
            auto run = [](AppState &s) {
                s.highlighted.Clear();
                s.secondary.Clear();
                float angle = std::atan2(float(s.target.Y - s.origin.Y), float(s.target.X - s.origin.X));
                auto hit = s.map.RayCast(s.origin, angle, s.rayCastMode, s.rayPathMode, float(s.radius) * 2.0f);
                hit.Path.On(s.highlighted).Fill(true);
                if(hit.Hit && s.secondary.IsInside(hit.Point)) s.secondary(hit.Point) = true;
                s.infoText = (hit.Hit ? "HIT (" : "End (") +
                             std::to_string(hit.Point.X) + "," + std::to_string(hit.Point.Y) +
                             ")  dist=" + FormatFloat(hit.Distance);
            };
            op.onActivate = [run](AppState &s) {
                s.ResetOverlays();
                s.showOrigin = true;
                s.showTarget = true;
                run(s);
            };
            op.onHover = [run](AppState &s, Point p) { s.target = p; run(s); };
            op.onClick = [run](AppState &s, Point p, Input::Mouse::Button) { s.origin = p; run(s); };
            op.getCode = [](const AppState &s) {
                return
                    "// Cast a ray along an angle (radians) up to maxDistance (default: infinity)\n"
                    "float angle = std::atan2(target.Y - origin.Y, target.X - origin.X);\n"
                    "auto hit = map.RayCast(origin, angle, " + std::string(RayModeCode(s.rayCastMode)) + ",\n"
                    "    " + std::string(RayPathModeCode(s.rayPathMode)) + ", " +
                    std::to_string(s.radius * 2) + ".0f);\n"
                    "hit.Path.On(highlighted).Fill(true); // hit.Hit is true if blocked";
            };
            sc.operations.push_back(std::move(op));
        }

        // 5) Draw Wall with RayCast
        {
            Operation op;
            op.name = "Build Wall (RayCast)";
            op.hint = "Left-click sets start; right-click draws a solid Dense wall line.";
            op.onActivate = [](AppState &s) {
                s.ResetOverlays();
                s.showOrigin = true;
                s.showTarget = true;
                s.infoText = "Right-click to build a Dense wall from origin to cursor.";
            };
            op.onHover = [](AppState &s, Point p) {
                s.target = p;
                s.highlighted.Clear();
                s.map.RayCast(s.origin, s.target, [](const Tile &) { return false; },
                              RayCastMode::Dense, RayPathMode::PathIncludeAll)
                    .Path.On(s.highlighted).Fill(true);
            };
            op.onClick = [](AppState &s, Point p, Input::Mouse::Button btn) {
                if(btn == Input::Mouse::Button::Right) {
                    auto ray = s.map.RayCast(s.origin, p, [](const Tile &) { return false; },
                                             RayCastMode::Dense, RayPathMode::PathIncludeAll);
                    ray.Path.Fill(Tile::Wall);
                    s.infoText = "Placed " + std::to_string(ray.Path.GetCount()) + " wall tiles.";
                }
                else {
                    s.origin = p;
                }
            };
            op.getCode = [](const AppState &) {
                return
                    "// Pass a non-blocking predicate + Dense mode to draw a gap-free wall line\n"
                    "map.RayCast(origin, target,\n"
                    "            [](const Tile &) { return false; }, // ignore existing obstacles\n"
                    "            RayCastMode::Dense, RayPathMode::PathIncludeAll)\n"
                    "   .Path.Fill(Tile::Wall); // writes directly into map cells";
            };
            sc.operations.push_back(std::move(op));
        }

        return sc;
    }

}
