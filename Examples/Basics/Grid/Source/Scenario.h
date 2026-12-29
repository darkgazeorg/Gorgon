#pragma once

#include "AppTypes.h"

#include <Gorgon/Input/Mouse.h>
#include <Gorgon/Widgets/Panel.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace GridExplorer {

    namespace UI      = Gorgon::UI;
    namespace Widgets = Gorgon::Widgets;
    namespace Input   = Gorgon::Input;

    using namespace Gorgon::UI::literals;

    /// Helper that owns dynamically created widgets for a panel so they are destroyed on clear.
    struct DynamicPanelHost {
        Widgets::Panel &panel;
        std::vector<std::unique_ptr<UI::Widget>> owned;

        explicit DynamicPanelHost(Widgets::Panel &p) : panel(p) {}

        void Clear() {
            panel.Clear();
            owned.clear();
        }

        template<class W_, class... Args_>
        W_ &Make(Args_ &&...args) {
            auto ptr = std::make_unique<W_>(std::forward<Args_>(args)...);
            W_ &ref = *ptr;
            owned.push_back(std::move(ptr));
            return ref;
        }
    };

    /// Mutable runtime state shared by the canvas renderer, inspector controls, and scenarios.
    struct AppState {
        TileGrid  map{24, 16, Tile::Empty};
        BoolGrid  highlighted{24, 16, false};
        BoolGrid  secondary{24, 16, false};
        FloatGrid heatmap{24, 16, 0.0f};
        bool      showHeatmap = false;
        bool      showSliceBox = false;
        bool      showAutoTile = false;
        bool      outOfBoundsMatches = false;
        Point     slicePos = {4, 3};
        Size      sliceSize = {10, 7};

        bool isHexMode = false;
        bool isFlatHex = false;

        Point origin = {6, 8};
        Point target = {17, 7};
        Point hover  = {-1, -1};
        bool  showOrigin = true;
        bool  showTarget = true;

        // Shared tunable settings across scenarios
        Connectivity   connectivity       = Connectivity::Eight;
        Connectivity   hexConnectivity    = Connectivity::HexPointyOdd;
        DistanceMetric metric             = DistanceMetric::Euclidean;
        int            radius             = 5;
        int            coneDegrees        = 60;
        bool           includeWalls       = true;
        bool           includeOrigin      = true;
        bool           allowCornerCutting = false;
        RayCastMode    rayCastMode        = RayCastMode::Minimal;
        RayPathMode    rayPathMode        = RayPathMode::PathIncludeAll;
        Tile::Type     paintTile          = Tile::Wall;
        float          apBudget           = 6.0f;
        MatchMode      matchMode          = MatchMode::Any;
        int            spawnCount         = 6;

        // Optional override for bottom code viewer (used e.g. by JSON preview)
        std::string codeOverride;
        std::string infoText;

        void ResetOverlays() {
            highlighted.Recreate(map.GetSize(), false);
            secondary.Recreate(map.GetSize(), false);
            showHeatmap = false;
            showSliceBox = false;
            showAutoTile = false;
            codeOverride.clear();
        }
    };

    /// A single interactive operation inside a scenario, keeping each code snippet concise.
    struct Operation {
        std::string name;
        std::string hint;
        std::function<void(AppState &)> onActivate;
        std::function<void(AppState &, Point)> onHover;
        std::function<void(AppState &, Point, Input::Mouse::Button)> onClick;
        std::function<void(DynamicPanelHost &, AppState &, std::function<void()>)> buildControls;
        std::function<std::string(const AppState &)> getCode;
    };

    /// A teaching scenario grouping 3-5 focused operations and optional shared settings.
    struct Scenario {
        std::string title;
        std::string description;
        std::function<void(AppState &)> setupMap;
        std::function<void(DynamicPanelHost &, AppState &, std::function<void()>)> buildSettings;
        std::vector<Operation> operations;
    };

    /// Standard dungeon-like starter map for FoV, RayCast, Pathfinding, and Flood examples.
    inline void BuildDungeonMap(TileGrid &map) {
        map.Recreate(24, 16, Tile::Dirt);
        for(int x = 0; x < map.GetWidth(); ++x) {
            map(x, 0) = Tile::Wall;
            map(x, map.GetHeight() - 1) = Tile::Wall;
        }
        for(int y = 0; y < map.GetHeight(); ++y) {
            map(0, y) = Tile::Wall;
            map(map.GetWidth() - 1, y) = Tile::Wall;
        }
        // Central wall with doorway and diagonal pillars
        for(int y = 3; y <= 12; ++y) {
            if(y != 7 && y != 8) map(11, y) = Tile::Wall;
        }
        map(6, 4) = Tile::Wall;
        map(7, 5) = Tile::Wall;
        map(16, 4) = Tile::Wall;
        map(17, 4) = Tile::Wall;
        map(16, 5) = Tile::Wall;
        // Grass meadow (cost 1.5) and water pond (blocked)
        for(int y = 9; y <= 13; ++y)
            for(int x = 13; x <= 20; ++x)
                map(x, y) = Tile::Grass;
        for(int y = 10; y <= 12; ++y)
            for(int x = 15; x <= 17; ++x)
                map(x, y) = Tile::Water;
        for(int y = 2; y <= 5; ++y)
            for(int x = 2; x <= 4; ++x)
                map(x, y) = Tile::Grass;
        map(3, 12) = Tile::Water;
        map(4, 12) = Tile::Water;
        map(3, 13) = Tile::Water;
    }

    inline std::string FormatFloat(float v) {
        std::string s = std::to_string(v);
        auto dot = s.find('.');
        if(dot != std::string::npos) {
            while(s.size() > dot + 2 && s.back() == '0') s.pop_back();
        }
        return s;
    }

    // Scenario factory declarations
    Scenario CreateBasicsAndViewsScenario();
    Scenario CreateSelectionsAndFilteringScenario();
    Scenario CreateFloodAndRegionsScenario();
    Scenario CreateDistanceAndCirclesScenario();
    Scenario CreateVisibilityAndRayCastScenario();
    Scenario CreatePathfindingAndMovementScenario();
    Scenario CreateHexGridsScenario();
    Scenario CreateOperatorsAndTransformsScenario();
    Scenario CreateSerializationScenario();
    Scenario CreateSlidingAndGravityScenario();
    Scenario CreateMorphologyAndPatternsScenario();

}
