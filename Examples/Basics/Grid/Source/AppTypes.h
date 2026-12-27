#pragma once

#include <Gorgon/Containers/Grid.h>
#include <Gorgon/Containers/Grid/JSON.h>
#include <Gorgon/Enum.h>
#include <Gorgon/Graphics/Color.h>

#include <string>

namespace GridExplorer {

    namespace Containers = Gorgon::Containers;
    namespace Graphics   = Gorgon::Graphics;
    namespace Geometry   = Gorgon::Geometry;
    using JSON       = Gorgon::Encoding::JSON;

    using Geometry::Point;
    using Geometry::Size;
    using Containers::Connectivity;
    using Containers::DistanceMetric;
    using Containers::MatchMode;
    using Containers::RayCastMode;
    using Containers::RayPathMode;
    using Containers::ShiftDirection;

    /// Sample tile type shared across the interactive Grid Explorer scenarios.
    struct Tile {
        enum Type {
            Empty,
            Wall,
            Grass,
            Dirt,
            Water,
            Monster,
            Potion
        };

        Type type = Empty;

        Tile(Type type = Empty) : type(type) {}

        operator Type() const { return type; }

        bool IsEmpty() const { return type == Empty; }

        bool IsWalkable() const {
            return type == Empty || type == Grass || type == Dirt ||
                   type == Monster || type == Potion;
        }

        bool IsOpaque() const { return type == Wall; }

        float MoveCost() const {
            switch(type) {
                case Dirt:    return 1.0f;
                case Empty:   return 1.0f;
                case Grass:   return 1.5f;
                case Potion:  return 1.0f;
                case Monster: return 2.0f;
                case Water:   return -1.0f; // negative blocks movement
                case Wall:    return -1.0f;
            }
            return -1.0f;
        }

        JSON::Value ToJSON() const;
        static Tile FromJSON(const JSON::Value &val);
    };

    inline bool operator ==(const Tile &a, const Tile &b) { return a.type == b.type; }
    inline bool operator !=(const Tile &a, const Tile &b) { return a.type != b.type; }

    /// Traits inheriting auto-detected IsEmpty/IsWalkable/IsOpaque/MoveCost from Tile.
    struct TileTraits : Containers::GridTraits<Tile, TileTraits> {
        static constexpr Connectivity DefaultConnectivity = Connectivity::Eight;
    };

    using TileGrid = Containers::Grid<Tile, TileTraits>;
    using BoolGrid = Containers::Grid<bool>;
    using FloatGrid = Containers::Grid<float>;

    inline Graphics::RGBA TileColor(Tile::Type type) {
        switch(type) {
            case Tile::Empty:   return {232, 236, 240, 255};
            case Tile::Wall:    return {58,  64,  74,  255};
            case Tile::Grass:   return {96,  168, 78,  255};
            case Tile::Dirt:    return {184, 146, 102, 255};
            case Tile::Water:   return {64,  134, 198, 255};
            case Tile::Monster: return {198, 72,  72,  255};
            case Tile::Potion:  return {154, 88,  204, 255};
        }
        return {232, 236, 240, 255};
    }

    inline const char *TileName(Tile::Type type) {
        switch(type) {
            case Tile::Empty:   return "Empty";
            case Tile::Wall:    return "Wall";
            case Tile::Grass:   return "Grass";
            case Tile::Dirt:    return "Dirt";
            case Tile::Water:   return "Water";
            case Tile::Monster: return "Monster";
            case Tile::Potion:  return "Potion";
        }
        return "Empty";
    }

    inline const char *ConnectivityCode(Connectivity c) {
        switch(c) {
            case Connectivity::Four:          return "Connectivity::Four";
            case Connectivity::Eight:         return "Connectivity::Eight";
            case Connectivity::HexPointyOdd:  return "Connectivity::HexPointyOdd";
            case Connectivity::HexPointyEven: return "Connectivity::HexPointyEven";
            case Connectivity::HexFlatOdd:    return "Connectivity::HexFlatOdd";
            case Connectivity::HexFlatEven:   return "Connectivity::HexFlatEven";
        }
        return "Connectivity::Eight";
    }

    inline const char *MetricCode(DistanceMetric m) {
        switch(m) {
            case DistanceMetric::Euclidean: return "DistanceMetric::Euclidean";
            case DistanceMetric::Manhattan: return "DistanceMetric::Manhattan";
            case DistanceMetric::Chebyshev: return "DistanceMetric::Chebyshev";
            case DistanceMetric::Octile:    return "DistanceMetric::Octile";
            case DistanceMetric::Hex:       return "DistanceMetric::Hex";
            case DistanceMetric::Walking:   return "DistanceMetric::Walking";
        }
        return "DistanceMetric::Euclidean";
    }

    inline const char *RayModeCode(RayCastMode m) {
        return m == RayCastMode::Dense ? "RayCastMode::Dense" : "RayCastMode::Minimal";
    }

    inline const char *RayPathModeCode(RayPathMode m) {
        switch(m) {
            case RayPathMode::None:               return "RayPathMode::None";
            case RayPathMode::PathTaken:          return "RayPathMode::PathTaken";
            case RayPathMode::PathIncludingStart: return "RayPathMode::PathIncludingStart";
            case RayPathMode::PathIncludingHit:   return "RayPathMode::PathIncludingHit";
            case RayPathMode::PathIncludeAll:     return "RayPathMode::PathIncludeAll";
        }
        return "RayPathMode::PathIncludeAll";
    }

    inline std::string SharedTileSetupCode() {
        return
            "// Shared tile & traits definition used across scenarios\n"
            "struct Tile {\n"
            "    enum Type { Empty, Wall, Grass, Dirt, Water, Monster, Potion };\n"
            "    Type type = Empty;\n"
            "    Tile(Type t = Empty) : type(t) {}\n"
            "    bool  IsEmpty()    const { return type == Empty; }\n"
            "    bool  IsWalkable() const { return type != Wall && type != Water; }\n"
            "    bool  IsOpaque()   const { return type == Wall; }\n"
            "    float MoveCost()   const {\n"
            "        switch(type) {\n"
            "            case Grass:   return 1.5f;\n"
            "            case Monster: return 2.0f;\n"
            "            case Wall: case Water: return -1.0f; // blocked\n"
            "            default:      return 1.0f;\n"
            "        }\n"
            "    }\n"
            "};\n"
            "\n"
            "struct TileTraits : Containers::GridTraits<Tile, TileTraits> {\n"
            "    static constexpr Connectivity DefaultConnectivity = Connectivity::Eight;\n"
            "};\n"
            "\n"
            "Containers::Grid<Tile, TileTraits> map(24, 16);\n"
            "Containers::Grid<bool> highlighted(map.GetSize(), false);\n";
    }

}

DefineEnumStringsCM(GridExplorer::Tile, Type, {
    {GridExplorer::Tile::Empty,   "Empty"},
    {GridExplorer::Tile::Wall,    "Wall"},
    {GridExplorer::Tile::Grass,   "Grass"},
    {GridExplorer::Tile::Dirt,    "Dirt"},
    {GridExplorer::Tile::Water,   "Water"},
    {GridExplorer::Tile::Monster, "Monster"},
    {GridExplorer::Tile::Potion,  "Potion"},
});

namespace Gorgon::Containers {

    DefineEnumStrings(Connectivity, {
        {Connectivity::Four,          "Four (4-way)"},
        {Connectivity::Eight,         "Eight (8-way)"},
        {Connectivity::HexPointyOdd,  "Hex Pointy Odd"},
        {Connectivity::HexPointyEven, "Hex Pointy Even"},
        {Connectivity::HexFlatOdd,    "Hex Flat Odd"},
        {Connectivity::HexFlatEven,   "Hex Flat Even"},
    });

    DefineEnumStrings(DistanceMetric, {
        {DistanceMetric::Euclidean, "Euclidean"},
        {DistanceMetric::Manhattan, "Manhattan"},
        {DistanceMetric::Chebyshev, "Chebyshev"},
        {DistanceMetric::Octile,    "Octile"},
        {DistanceMetric::Hex,       "Hex"},
        {DistanceMetric::Walking,   "Walking"},
    });

    DefineEnumStrings(RayCastMode, {
        {RayCastMode::Minimal, "Minimal"},
        {RayCastMode::Dense,   "Dense"},
    });

    DefineEnumStrings(RayPathMode, {
        {RayPathMode::None,               "None"},
        {RayPathMode::PathTaken,          "PathTaken"},
        {RayPathMode::PathIncludingStart, "PathIncludingStart"},
        {RayPathMode::PathIncludingHit,   "PathIncludingHit"},
        {RayPathMode::PathIncludeAll,     "PathIncludeAll"},
    });

}

inline Gorgon::Encoding::JSON::Value GridExplorer::Tile::ToJSON() const {
    return Gorgon::Encoding::ToValue(type);
}

inline GridExplorer::Tile GridExplorer::Tile::FromJSON(const Gorgon::Encoding::JSON::Value &val) {
    return Tile(Gorgon::Encoding::FromValue<Type>(val));
}
