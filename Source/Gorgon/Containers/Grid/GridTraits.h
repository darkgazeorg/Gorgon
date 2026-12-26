#pragma once

#include "../../Graphics/Color.h"
#include <type_traits>

namespace Gorgon::Containers {

    /// Neighbor connectivity mode for grid traversal and neighborhood queries.
    enum class Connectivity {
        /// Orthogonal neighbors only (up, down, left, right).
        Four = 4,

        /// Orthogonal and diagonal neighbors (all 8 surrounding cells).
        Eight = 8,

        /// 6-way pointy-top hexagonal grid (odd-r: odd rows shifted right by half a cell).
        HexPointyOdd = 60,

        /// 6-way pointy-top hexagonal grid (even-r: even rows shifted right by half a cell).
        HexPointyEven = 61,

        /// 6-way flat-top hexagonal grid (odd-q: odd columns shifted down by half a cell).
        HexFlatOdd = 62,

        /// 6-way flat-top hexagonal grid (even-q: even columns shifted down by half a cell).
        HexFlatEven = 63,

        /// Default pointy-top hexagonal layout (alias for HexPointyOdd).
        HexPointy = HexPointyOdd,

        /// Default flat-top hexagonal layout (alias for HexFlatOdd).
        HexFlat = HexFlatOdd
    };

    /// Returns true if the given connectivity mode represents a 6-way hexagonal layout.
    constexpr bool IsHexConnectivity(Connectivity connectivity) noexcept {
        return connectivity == Connectivity::HexPointyOdd ||
               connectivity == Connectivity::HexPointyEven ||
               connectivity == Connectivity::HexFlatOdd ||
               connectivity == Connectivity::HexFlatEven;
    }

    /// Direction in which remaining cells shift when elements, rows, or columns are removed.
    enum class ShiftDirection {
        /// Shift remaining cells upward (vacating cells at the bottom).
        Up,

        /// Shift remaining cells downward (gravity drop, vacating cells at the top).
        Down,

        /// Shift remaining cells leftward (vacating cells on the right).
        Left,

        /// Shift remaining cells rightward (vacating cells on the left).
        Right
    };

    /// Matching mode used by FindRows, FindColumns, and row/column filtering when testing individual cells.
    enum class MatchMode {
        /// Row/column matches if every cell satisfies the criteria.
        All,

        /// Row/column matches if at least one cell satisfies the criteria.
        Any,

        /// Row/column matches if no cell satisfies the criteria.
        None
    };

    /// Distance metric used by Circle, VisibleCells, and heuristic/distance queries.
    enum class DistanceMetric {
        /// Standard straight-line distance: sqrt(dx^2 + dy^2).
        Euclidean,

        /// 4-way grid walking distance: |dx| + |dy|.
        Manhattan,

        /// 8-way king-move distance: max(|dx|, |dy|).
        Chebyshev,

        /// 8-way true walking distance where diagonals cost sqrt(2).
        Octile,

        /// 6-way hexagonal cube distance (uses view origin + Connectivity).
        Hex,

        /// Automatically picks Manhattan (Four), Octile (Eight), or Hex (Hex*).
        Walking
    };

    /// Traversal density mode for RayCast.
    enum class RayCastMode {
        /// Picks minimal cells along the ray (Bresenham on square grids, single-step DDA on angle casts).
        Minimal,

        /// Supercover traversal that never misses a cell crossed by the ray (prevents leaking through diagonal walls).
        Dense
    };

    /// Controls which traversed points are included in RayHit::Path.
    enum class RayPathMode {
        /// Do not record any points in RayHit::Path.
        None,

        /// Record only cells strictly between start and hit (excludes start and hit).
        PathTaken,

        /// Record start and traversed cells, excluding the blocking hit cell.
        PathIncludingStart,

        /// Record traversed cells and the blocking hit cell, excluding start.
        PathIncludingHit,

        /// Record start, all traversed cells, and the hit/end cell.
        PathIncludeAll
    };

    /**
     * Default traits controlling cell semantics, sentinel values, and default algorithm
     * behavior for Grid, GridView, GridSelection, RowSelection, and ColumnSelection.
     *
     * Specialize `template<> struct GridTraits<MyType>` for type-wide defaults, or derive
     * using the optional CRTP parameter (`struct MyTraits : GridTraits<int, MyTraits>`) so
     * that `IsEmpty`, `IsWalkable`, and `IsOpaque` automatically dispatch to overridden
     * `EmptyValue()` / `IsEmpty()` functions.
     */
    template<class T_, class Derived_ = void>
    struct GridTraits {
        /// Effective traits type (Derived_ when inherited via CRTP, otherwise this specialization).
        using Self = std::conditional_t<std::is_void_v<Derived_>, GridTraits<T_, Derived_>, Derived_>;

        /// Underlying unqualified element type.
        using ValueType = T_;

        /// Default neighbor connectivity used by Neighbors, FloodFind, and FloodFill.
        static constexpr Connectivity DefaultConnectivity = Connectivity::Four;

        /// Returns the empty/sentinel value used by Clear() and as the default fill value.
        static T_ EmptyValue() {
            return T_{};
        }

        /// Returns true if the given cell is considered empty.
        static bool IsEmpty(const T_ &cell) {
            return cell == Self::EmptyValue();
        }

        /// Returns true if the given cell can be walked through (used by pathfinding).
        static bool IsWalkable(const T_ &cell) {
            return Self::IsEmpty(cell);
        }

        /// Returns the traversal cost of entering the given cell (used by pathfinding).
        /// Return a negative value to mark movement as blocked.
        static float MoveCost(const T_ &) {
            return 1.0f;
        }

        /// Returns the traversal cost of moving from `from` to `to` (used by pathfinding).
        /// Defaults to returning `Self::MoveCost(to)`. Return a negative value to block movement.
        static float MoveCost(const T_ &, const T_ &to) {
            return Self::MoveCost(to);
        }

        /// Returns true if the given cell blocks line of sight (used by visibility/raycasting).
        static bool IsOpaque(const T_ &cell) {
            return !Self::IsEmpty(cell);
        }
    };

    /// Specialization of GridTraits for Graphics::RGBA pixels.
    template<>
    struct GridTraits<Graphics::RGBA> {
        using ValueType = Graphics::RGBA;
        static constexpr Connectivity DefaultConnectivity = Connectivity::Eight;
        static Graphics::RGBA EmptyValue() { return Graphics::RGBA{0, 0, 0, 0}; }
        static bool IsEmpty(const Graphics::RGBA &cell) { return cell.A == 0; }
        static bool IsWalkable(const Graphics::RGBA &cell) { return cell.A == 0; }
        static float MoveCost(const Graphics::RGBA &) { return 1.0f; }
        static float MoveCost(const Graphics::RGBA &, const Graphics::RGBA &) { return 1.0f; }
        static bool IsOpaque(const Graphics::RGBA &cell) { return cell.A > 63; }
    };

    /// Specialization of GridTraits for Graphics::RGBAf pixels.
    template<>
    struct GridTraits<Graphics::RGBAf> {
        using ValueType = Graphics::RGBAf;
        static constexpr Connectivity DefaultConnectivity = Connectivity::Eight;
        static Graphics::RGBAf EmptyValue() { return Graphics::RGBAf{0.0f, 0.0f, 0.0f, 0.0f}; }
        static bool IsEmpty(const Graphics::RGBAf &cell) { return cell.A == 0.0f; }
        static bool IsWalkable(const Graphics::RGBAf &cell) { return cell.A == 0.0f; }
        static float MoveCost(const Graphics::RGBAf &) { return 1.0f; }
        static float MoveCost(const Graphics::RGBAf &, const Graphics::RGBAf &) { return 1.0f; }
        static bool IsOpaque(const Graphics::RGBAf &cell) { return cell.A > 0.25f; }
    };

}
