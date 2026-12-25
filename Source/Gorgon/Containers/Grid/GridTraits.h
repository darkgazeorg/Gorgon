#pragma once

#include <type_traits>

namespace Gorgon::Containers {

    /// Neighbor connectivity mode for grid traversal and neighborhood queries.
    enum class Connectivity {
        /// Orthogonal neighbors only (up, down, left, right).
        Four = 4,

        /// Orthogonal and diagonal neighbors (all 8 surrounding cells).
        Eight = 8
    };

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
        static float MoveCost(const T_ &) {
            return 1.0f;
        }

        /// Returns true if the given cell blocks line of sight (used by visibility/raycasting).
        static bool IsOpaque(const T_ &cell) {
            return !Self::IsEmpty(cell);
        }
    };

}
