#pragma once

#include "../../Graphics/Color.h"
#include <cstdint>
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

    /// Clockwise neighbor bit positions returned by `NeighborMask` and `NeighborMasks`.
    namespace NeighborBit {
        /// 4-way orthogonal neighbor bit flags (mask range: `0..15`).
        namespace Four {
            constexpr uint8_t North = 1u << 0;
            constexpr uint8_t East  = 1u << 1;
            constexpr uint8_t South = 1u << 2;
            constexpr uint8_t West  = 1u << 3;
        }

        /// 8-way orthogonal and diagonal neighbor bit flags (mask range: `0..255`).
        namespace Eight {
            constexpr uint8_t N  = 1u << 0;
            constexpr uint8_t NE = 1u << 1;
            constexpr uint8_t E  = 1u << 2;
            constexpr uint8_t SE = 1u << 3;
            constexpr uint8_t S  = 1u << 4;
            constexpr uint8_t SW = 1u << 5;
            constexpr uint8_t W  = 1u << 6;
            constexpr uint8_t NW = 1u << 7;
        }

        /// 6-way pointy-top hexagonal neighbor bit flags (mask range: `0..63`).
        namespace HexPointy {
            constexpr uint8_t NE = 1u << 0;
            constexpr uint8_t E  = 1u << 1;
            constexpr uint8_t SE = 1u << 2;
            constexpr uint8_t SW = 1u << 3;
            constexpr uint8_t W  = 1u << 4;
            constexpr uint8_t NW = 1u << 5;
        }

        /// 6-way flat-top hexagonal neighbor bit flags (mask range: `0..63`).
        namespace HexFlat {
            constexpr uint8_t N  = 1u << 0;
            constexpr uint8_t NE = 1u << 1;
            constexpr uint8_t SE = 1u << 2;
            constexpr uint8_t S  = 1u << 3;
            constexpr uint8_t SW = 1u << 4;
            constexpr uint8_t NW = 1u << 5;
        }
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

    /// @cond INTERNAL
    namespace internal {

        template<class T_, class = void>
        struct HasStaticEmptyValue : std::false_type {};
        template<class T_>
        struct HasStaticEmptyValue<T_, std::enable_if_t<std::is_convertible_v<decltype(T_::EmptyValue()), T_>>> : std::true_type {};

        template<class T_, class = void>
        struct HasMemberIsEmpty : std::false_type {};
        template<class T_>
        struct HasMemberIsEmpty<T_, std::enable_if_t<std::is_convertible_v<decltype(std::declval<const T_ &>().IsEmpty()), bool>>> : std::true_type {};

        template<class T_, class = void>
        struct HasMemberIsWalkable : std::false_type {};
        template<class T_>
        struct HasMemberIsWalkable<T_, std::enable_if_t<std::is_convertible_v<decltype(std::declval<const T_ &>().IsWalkable()), bool>>> : std::true_type {};

        template<class T_, class = void>
        struct HasMemberMoveCost1 : std::false_type {};
        template<class T_>
        struct HasMemberMoveCost1<T_, std::enable_if_t<std::is_convertible_v<decltype(std::declval<const T_ &>().MoveCost()), float>>> : std::true_type {};

        template<class T_, class = void>
        struct HasMemberMoveCost2 : std::false_type {};
        template<class T_>
        struct HasMemberMoveCost2<T_, std::enable_if_t<std::is_convertible_v<decltype(std::declval<const T_ &>().MoveCost(std::declval<const T_ &>())), float>>> : std::true_type {};

        template<class T_, class = void>
        struct HasMemberIsOpaque : std::false_type {};
        template<class T_>
        struct HasMemberIsOpaque<T_, std::enable_if_t<std::is_convertible_v<decltype(std::declval<const T_ &>().IsOpaque()), bool>>> : std::true_type {};

    }
    /// @endcond

    /**
     * Default traits controlling cell semantics, sentinel values, and default algorithm
     * behavior for Grid, GridView, GridSelection, RowSelection, and ColumnSelection.
     *
     * Automatically detects matching struct member functions when present:
     * `static T_ EmptyValue()`, `IsEmpty() const`, `IsWalkable() const`,
     * `MoveCost() const`, `MoveCost(const T_ &to) const`, and `IsOpaque() const`.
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
        /// Uses `T_::EmptyValue()` if available, otherwise `T_{}`.
        static T_ EmptyValue() {
            if constexpr (internal::HasStaticEmptyValue<T_>::value) {
                return T_::EmptyValue();
            }
            else {
                return T_{};
            }
        }

        /// Returns true if the given cell is considered empty.
        /// Uses `cell.IsEmpty()` if available (no `operator==` required), otherwise `cell == Self::EmptyValue()`.
        static bool IsEmpty(const T_ &cell) {
            if constexpr (internal::HasMemberIsEmpty<T_>::value) {
                return bool(cell.IsEmpty());
            }
            else {
                return cell == Self::EmptyValue();
            }
        }

        /// Returns true if the given cell can be walked through (used by pathfinding).
        /// Uses `cell.IsWalkable()` if available, otherwise `Self::IsEmpty(cell)`.
        static bool IsWalkable(const T_ &cell) {
            if constexpr (internal::HasMemberIsWalkable<T_>::value) {
                return bool(cell.IsWalkable());
            }
            else {
                return Self::IsEmpty(cell);
            }
        }

        /// Returns the traversal cost of entering the given cell (used by pathfinding).
        /// Uses `cell.MoveCost()` if available, otherwise `1.0f`.
        /// Return a negative value to mark movement as blocked.
        static float MoveCost(const T_ &cell) {
            if constexpr (internal::HasMemberMoveCost1<T_>::value) {
                return float(cell.MoveCost());
            }
            else {
                return 1.0f;
            }
        }

        /// Returns the traversal cost of moving from `from` to `to` (used by pathfinding).
        /// Uses `from.MoveCost(to)` if available, otherwise `Self::MoveCost(to)`.
        /// Return a negative value to block movement.
        static float MoveCost(const T_ &from, const T_ &to) {
            if constexpr (internal::HasMemberMoveCost2<T_>::value) {
                return float(from.MoveCost(to));
            }
            else {
                return Self::MoveCost(to);
            }
        }

        /// Returns true if the given cell blocks line of sight (used by visibility/raycasting).
        /// Uses `cell.IsOpaque()` if available, otherwise `!Self::IsEmpty(cell)`.
        static bool IsOpaque(const T_ &cell) {
            if constexpr (internal::HasMemberIsOpaque<T_>::value) {
                return bool(cell.IsOpaque());
            }
            else {
                return !Self::IsEmpty(cell);
            }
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
