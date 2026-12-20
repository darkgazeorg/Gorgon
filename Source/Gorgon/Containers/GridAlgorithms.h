#pragma once

#include "Grid.h"

#include <algorithm>
#include <cstdint>
#include <initializer_list>
#include <random>
#include <type_traits>
#include <utility>
#include <vector>

namespace Gorgon::Containers {

    /// Matching mode used by FindRows and FindColumns when testing individual cells.
    enum class MatchMode {
        /// Row/column matches if every cell satisfies the criteria.
        All,

        /// Row/column matches if at least one cell satisfies the criteria.
        Any,

        /// Row/column matches if no cell satisfies the criteria.
        None
    };

    /// @cond INTERNAL
    namespace internal {
        /// Returns a thread-local default Mersenne Twister RNG for randomized grid algorithms.
        inline std::mt19937 &DefaultGridRng() {
            thread_local std::mt19937 rng{std::random_device{}()};
            return rng;
        }

        /// Widens 1-byte integral types for MSVC-safe std::uniform_int_distribution.
        template<class IntT_>
        using GridUniformIntType = std::conditional_t<
            (sizeof(IntT_) < sizeof(short)),
            std::conditional_t<std::is_signed_v<IntT_>, int, unsigned int>,
            IntT_
        >;

        /// Dispatches a ForEach callback accepting (Point, T&), (int, int, T&), or (T&).
        template<class Fn_, class ElemT_>
        void InvokeForEach(Fn_ &&fn, Geometry::Point p, ElemT_ &value) {
            if constexpr (std::is_invocable_v<Fn_ &, Geometry::Point, ElemT_ &>) {
                fn(p, value);
            }
            else if constexpr (std::is_invocable_v<Fn_ &, int, int, ElemT_ &>) {
                fn(p.X, p.Y, value);
            }
            else {
                fn(value);
            }
        }

        /// Tests whether a row or column matches a cell predicate under the given MatchMode.
        template<class ViewT_, class Pred_>
        bool LineMatchesPred(const ViewT_ &line, Pred_ &&pred, MatchMode mode) {
            switch(mode) {
                case MatchMode::All:
                    for(const auto &v : line) {
                        if(!pred(v)) {
                            return false;
                        }
                    }
                    return true;
                case MatchMode::Any:
                    for(const auto &v : line) {
                        if(pred(v)) {
                            return true;
                        }
                    }
                    return false;
                case MatchMode::None:
                    for(const auto &v : line) {
                        if(pred(v)) {
                            return false;
                        }
                    }
                    return true;
            }
            return false;
        }

        /// Fills a range of elements with uniform random values in [min, max].
        template<class Iter_, class RawT_, class URBG_>
        void RandomFillRangeImpl(Iter_ begin, Iter_ end, const RawT_ &minVal, const RawT_ &maxVal, URBG_ &&rng) {
            if(begin == end) {
                return;
            }

            if constexpr (std::is_floating_point_v<RawT_>) {
                std::uniform_real_distribution<RawT_> dist(minVal, maxVal);
                for(auto it = begin; it != end; ++it) {
                    *it = dist(rng);
                }
            }
            else {
                using DistT = GridUniformIntType<RawT_>;
                std::uniform_int_distribution<DistT> dist{DistT(minVal), DistT(maxVal)};
                for(auto it = begin; it != end; ++it) {
                    *it = RawT_(dist(rng));
                }
            }
        }

        /// Fills a range of elements by sampling uniformly from choices.
        template<class Iter_, class RawT_, class URBG_>
        void RandomFillChoicesImpl(Iter_ begin, Iter_ end, const std::vector<RawT_> &choices, URBG_ &&rng) {
            if(begin == end) {
                return;
            }
            ASSERT(!choices.empty(), "Choice list for RandomFill cannot be empty");
            std::uniform_int_distribution<size_t> dist(0, choices.size() - 1);
            for(auto it = begin; it != end; ++it) {
                *it = choices[dist(rng)];
            }
        }

        /// Fills a range of elements by invoking gen() for each cell.
        template<class Iter_, class Gen_>
        void RandomFillGenImpl(Iter_ begin, Iter_ end, Gen_ &&gen) {
            for(auto it = begin; it != end; ++it) {
                *it = gen();
            }
        }

        /// Dispatches a FloodFind / FloodFill predicate accepting (Point, const T&) or (const T&).
        template<class Pred_, class RawT_>
        bool InvokeCellPred(Pred_ &&pred, Geometry::Point p, const RawT_ &value) {
            if constexpr (std::is_invocable_r_v<bool, Pred_ &, Geometry::Point, const RawT_ &>) {
                return pred(p, value);
            }
            else {
                return pred(value);
            }
        }
    }
    /// @endcond

    // =========================================================================
    // ForEach
    // =========================================================================

    /// Calls fn for every element in view. Supports `(Point, T&)`, `(int x, int y, T&)`, or `(T&)`.
    template<class T_, class Fn_>
    void ForEach(GridView<T_> view, Fn_ &&fn) {
        const int w = view.GetWidth();
        const int h = view.GetHeight();
        for(int y = 0; y < h; ++y) {
            for(int x = 0; x < w; ++x) {
                internal::InvokeForEach(fn, Geometry::Point{x, y}, view(x, y));
            }
        }
    }

    /// Calls fn for every element in grid. Supports `(Point, T&)`, `(int x, int y, T&)`, or `(T&)`.
    template<class T_, class Fn_>
    void ForEach(Grid<T_> &grid, Fn_ &&fn) {
        ForEach(grid.GetView(), std::forward<Fn_>(fn));
    }

    /// Calls fn for every element in a const grid. Supports `(Point, const T&)`, `(int x, int y, const T&)`, or `(const T&)`.
    template<class T_, class Fn_>
    void ForEach(const Grid<T_> &grid, Fn_ &&fn) {
        ForEach(grid.GetView(), std::forward<Fn_>(fn));
    }

    /// Calls fn for every selected element in selection. Supports `(Point, T&)`, `(int x, int y, T&)`, or `(T&)`.
    template<class T_, class Fn_>
    void ForEach(GridSelection<T_> &selection, Fn_ &&fn) {
        const auto &pts = selection.GetPoints();
        for(size_t i = 0; i < pts.size(); ++i) {
            internal::InvokeForEach(fn, pts[i], selection[i]);
        }
    }

    /// Calls fn for every selected element in a const selection.
    template<class T_, class Fn_>
    void ForEach(const GridSelection<T_> &selection, Fn_ &&fn) {
        const auto &pts = selection.GetPoints();
        for(size_t i = 0; i < pts.size(); ++i) {
            internal::InvokeForEach(fn, pts[i], selection[i]);
        }
    }

    // =========================================================================
    // FindRows / FindColumns
    // =========================================================================

    /// Returns indices of all rows for which the row-view predicate returns true.
    template<class T_, class Pred_,
             std::enable_if_t<std::is_invocable_r_v<bool, Pred_, GridView<const std::remove_const_t<T_>>>, int> = 0>
    std::vector<int> FindRows(GridView<T_> view, Pred_ &&pred) {
        std::vector<int> result;
        const int h = view.GetHeight();
        for(int y = 0; y < h; ++y) {
            if(pred(view.GetRow(y))) {
                result.push_back(y);
            }
        }
        return result;
    }

    /// Returns indices of all rows matching the cell predicate under the given MatchMode.
    template<class T_, class Pred_,
             std::enable_if_t<!std::is_invocable_r_v<bool, Pred_, GridView<const std::remove_const_t<T_>>> &&
                              std::is_invocable_r_v<bool, Pred_, const std::remove_const_t<T_> &>, int> = 0>
    std::vector<int> FindRows(GridView<T_> view, Pred_ &&pred, MatchMode mode = MatchMode::All) {
        std::vector<int> result;
        const int h = view.GetHeight();
        for(int y = 0; y < h; ++y) {
            if(internal::LineMatchesPred(view.GetRow(y), pred, mode)) {
                result.push_back(y);
            }
        }
        return result;
    }

    /// Returns indices of all rows matching the target value under the given MatchMode.
    template<class T_, class Val_,
             std::enable_if_t<!std::is_invocable_v<Val_, GridView<const std::remove_const_t<T_>>> &&
                              !std::is_invocable_v<Val_, const std::remove_const_t<T_> &> &&
                              std::is_convertible_v<Val_, const std::remove_const_t<T_> &>, int> = 0>
    std::vector<int> FindRows(GridView<T_> view, const Val_ &value, MatchMode mode = MatchMode::All) {
        const std::remove_const_t<T_> target = value;
        return FindRows(view, [&](const std::remove_const_t<T_> &cell) { return cell == target; }, mode);
    }

    /// Returns indices of all columns for which the column-view predicate returns true.
    template<class T_, class Pred_,
             std::enable_if_t<std::is_invocable_r_v<bool, Pred_, GridView<const std::remove_const_t<T_>>>, int> = 0>
    std::vector<int> FindColumns(GridView<T_> view, Pred_ &&pred) {
        std::vector<int> result;
        const int w = view.GetWidth();
        for(int x = 0; x < w; ++x) {
            if(pred(view.GetColumn(x))) {
                result.push_back(x);
            }
        }
        return result;
    }

    /// Returns indices of all columns matching the cell predicate under the given MatchMode.
    template<class T_, class Pred_,
             std::enable_if_t<!std::is_invocable_r_v<bool, Pred_, GridView<const std::remove_const_t<T_>>> &&
                              std::is_invocable_r_v<bool, Pred_, const std::remove_const_t<T_> &>, int> = 0>
    std::vector<int> FindColumns(GridView<T_> view, Pred_ &&pred, MatchMode mode = MatchMode::All) {
        std::vector<int> result;
        const int w = view.GetWidth();
        for(int x = 0; x < w; ++x) {
            if(internal::LineMatchesPred(view.GetColumn(x), pred, mode)) {
                result.push_back(x);
            }
        }
        return result;
    }

    /// Returns indices of all columns matching the target value under the given MatchMode.
    template<class T_, class Val_,
             std::enable_if_t<!std::is_invocable_v<Val_, GridView<const std::remove_const_t<T_>>> &&
                              !std::is_invocable_v<Val_, const std::remove_const_t<T_> &> &&
                              std::is_convertible_v<Val_, const std::remove_const_t<T_> &>, int> = 0>
    std::vector<int> FindColumns(GridView<T_> view, const Val_ &value, MatchMode mode = MatchMode::All) {
        const std::remove_const_t<T_> target = value;
        return FindColumns(view, [&](const std::remove_const_t<T_> &cell) { return cell == target; }, mode);
    }

    // =========================================================================
    // RandomFill
    // =========================================================================

    /// Fills a GridView by invoking the generator callable for each cell.
    template<class T_, class Gen_,
             std::enable_if_t<!std::is_const_v<T_> && std::is_invocable_v<Gen_>, int> = 0>
    void RandomFill(GridView<T_> view, Gen_ &&gen) {
        internal::RandomFillGenImpl(view.begin(), view.end(), std::forward<Gen_>(gen));
    }

    /// Fills a GridView with uniformly distributed random values in [minVal, maxVal].
    template<class T_, class URBG_,
             std::enable_if_t<!std::is_const_v<T_> && std::is_arithmetic_v<T_> && !std::is_same_v<T_, bool>, int> = 0>
    void RandomFill(GridView<T_> view, const T_ &minVal, const T_ &maxVal, URBG_ &&rng) {
        internal::RandomFillRangeImpl(view.begin(), view.end(), minVal, maxVal, std::forward<URBG_>(rng));
    }

    /// Fills a GridView with uniformly distributed random values in [minVal, maxVal] using the default RNG.
    template<class T_,
             std::enable_if_t<!std::is_const_v<T_> && std::is_arithmetic_v<T_> && !std::is_same_v<T_, bool>, int> = 0>
    void RandomFill(GridView<T_> view, const T_ &minVal, const T_ &maxVal) {
        internal::RandomFillRangeImpl(view.begin(), view.end(), minVal, maxVal, internal::DefaultGridRng());
    }

    /// Fills a GridView by sampling uniformly from choices using the given RNG.
    template<class T_, class URBG_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void RandomFill(GridView<T_> view, const std::vector<T_> &choices, URBG_ &&rng) {
        internal::RandomFillChoicesImpl(view.begin(), view.end(), choices, std::forward<URBG_>(rng));
    }

    /// Fills a GridView by sampling uniformly from choices using the default RNG.
    template<class T_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void RandomFill(GridView<T_> view, const std::vector<T_> &choices) {
        internal::RandomFillChoicesImpl(view.begin(), view.end(), choices, internal::DefaultGridRng());
    }

    /// Fills a GridView by sampling uniformly from an initializer list using the given RNG.
    template<class T_, class URBG_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void RandomFill(GridView<T_> view, std::initializer_list<T_> choices, URBG_ &&rng) {
        std::vector<T_> vec(choices);
        internal::RandomFillChoicesImpl(view.begin(), view.end(), vec, std::forward<URBG_>(rng));
    }

    /// Fills a GridView by sampling uniformly from an initializer list using the default RNG.
    template<class T_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void RandomFill(GridView<T_> view, std::initializer_list<T_> choices) {
        std::vector<T_> vec(choices);
        internal::RandomFillChoicesImpl(view.begin(), view.end(), vec, internal::DefaultGridRng());
    }

    /// Fills a GridSelection by invoking the generator callable for each selected cell.
    template<class T_, class Gen_,
             std::enable_if_t<!std::is_const_v<T_> && std::is_invocable_v<Gen_>, int> = 0>
    void RandomFill(GridSelection<T_> &selection, Gen_ &&gen) {
        internal::RandomFillGenImpl(selection.begin(), selection.end(), std::forward<Gen_>(gen));
    }

    /// Fills a temporary GridSelection by invoking the generator callable for each selected cell.
    template<class T_, class Gen_,
             std::enable_if_t<!std::is_const_v<T_> && std::is_invocable_v<Gen_>, int> = 0>
    void RandomFill(GridSelection<T_> &&selection, Gen_ &&gen) {
        internal::RandomFillGenImpl(selection.begin(), selection.end(), std::forward<Gen_>(gen));
    }

    /// Fills a GridSelection with uniformly distributed random values in [minVal, maxVal].
    template<class T_, class URBG_,
             std::enable_if_t<!std::is_const_v<T_> && std::is_arithmetic_v<T_> && !std::is_same_v<T_, bool>, int> = 0>
    void RandomFill(GridSelection<T_> &selection, const T_ &minVal, const T_ &maxVal, URBG_ &&rng) {
        internal::RandomFillRangeImpl(selection.begin(), selection.end(), minVal, maxVal, std::forward<URBG_>(rng));
    }

    /// Fills a GridSelection with uniformly distributed random values in [minVal, maxVal] using the default RNG.
    template<class T_,
             std::enable_if_t<!std::is_const_v<T_> && std::is_arithmetic_v<T_> && !std::is_same_v<T_, bool>, int> = 0>
    void RandomFill(GridSelection<T_> &selection, const T_ &minVal, const T_ &maxVal) {
        internal::RandomFillRangeImpl(selection.begin(), selection.end(), minVal, maxVal, internal::DefaultGridRng());
    }

    /// Fills a GridSelection by sampling uniformly from choices using the given RNG.
    template<class T_, class URBG_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void RandomFill(GridSelection<T_> &selection, const std::vector<T_> &choices, URBG_ &&rng) {
        internal::RandomFillChoicesImpl(selection.begin(), selection.end(), choices, std::forward<URBG_>(rng));
    }

    /// Fills a GridSelection by sampling uniformly from choices using the default RNG.
    template<class T_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void RandomFill(GridSelection<T_> &selection, const std::vector<T_> &choices) {
        internal::RandomFillChoicesImpl(selection.begin(), selection.end(), choices, internal::DefaultGridRng());
    }

    /// Fills a GridSelection by sampling uniformly from an initializer list using the given RNG.
    template<class T_, class URBG_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void RandomFill(GridSelection<T_> &selection, std::initializer_list<T_> choices, URBG_ &&rng) {
        std::vector<T_> vec(choices);
        internal::RandomFillChoicesImpl(selection.begin(), selection.end(), vec, std::forward<URBG_>(rng));
    }

    /// Fills a GridSelection by sampling uniformly from an initializer list using the default RNG.
    template<class T_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void RandomFill(GridSelection<T_> &selection, std::initializer_list<T_> choices) {
        std::vector<T_> vec(choices);
        internal::RandomFillChoicesImpl(selection.begin(), selection.end(), vec, internal::DefaultGridRng());
    }

    // =========================================================================
    // Shuffle
    // =========================================================================

    /// Randomly shuffles all elements in view using the given RNG.
    template<class T_, class URBG_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void Shuffle(GridView<T_> view, URBG_ &&rng) {
        std::shuffle(view.begin(), view.end(), std::forward<URBG_>(rng));
    }

    /// Randomly shuffles all elements in view using the default thread-local RNG.
    template<class T_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void Shuffle(GridView<T_> view) {
        Shuffle(view, internal::DefaultGridRng());
    }

    /// Randomly shuffles all elements in grid using the given RNG.
    template<class T_, class URBG_>
    void Shuffle(Grid<T_> &grid, URBG_ &&rng) {
        std::shuffle(grid.GetData().begin(), grid.GetData().end(), std::forward<URBG_>(rng));
    }

    /// Randomly shuffles all elements in grid using the default thread-local RNG.
    template<class T_>
    void Shuffle(Grid<T_> &grid) {
        Shuffle(grid, internal::DefaultGridRng());
    }

    /// Randomly shuffles entire rows in a RowRange using Fisher-Yates and the given RNG.
    template<class T_, class URBG_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void Shuffle(const typename GridView<T_>::RowRange &rows, URBG_ &&rng) {
        const int count = rows.GetCount();
        if(count <= 1) {
            return;
        }

        using std::swap;
        for(int i = count - 1; i > 0; --i) {
            std::uniform_int_distribution<int> dist(0, i);
            const int j = dist(rng);
            if(i != j) {
                auto rowI = rows[i];
                auto rowJ = rows[j];
                const int w = rowI.GetWidth();
                for(int x = 0; x < w; ++x) {
                    swap(rowI(x, 0), rowJ(x, 0));
                }
            }
        }
    }

    /// Randomly shuffles entire rows in a RowRange using the default thread-local RNG.
    template<class T_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void Shuffle(const typename GridView<T_>::RowRange &rows) {
        Shuffle<T_>(rows, internal::DefaultGridRng());
    }

    /// Randomly shuffles entire columns in a ColumnRange using Fisher-Yates and the given RNG.
    template<class T_, class URBG_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void Shuffle(const typename GridView<T_>::ColumnRange &columns, URBG_ &&rng) {
        const int count = columns.GetCount();
        if(count <= 1) {
            return;
        }

        using std::swap;
        for(int i = count - 1; i > 0; --i) {
            std::uniform_int_distribution<int> dist(0, i);
            const int j = dist(rng);
            if(i != j) {
                auto colI = columns[i];
                auto colJ = columns[j];
                const int h = colI.GetHeight();
                for(int y = 0; y < h; ++y) {
                    swap(colI(0, y), colJ(0, y));
                }
            }
        }
    }

    /// Randomly shuffles entire columns in a ColumnRange using the default thread-local RNG.
    template<class T_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void Shuffle(const typename GridView<T_>::ColumnRange &columns) {
        Shuffle<T_>(columns, internal::DefaultGridRng());
    }

    /// Randomly shuffles the values at the coordinates referenced by selection (unselected cells stay put).
    template<class T_, class URBG_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void Shuffle(GridSelection<T_> &selection, URBG_ &&rng) {
        std::shuffle(selection.begin(), selection.end(), std::forward<URBG_>(rng));
    }

    /// Randomly shuffles the values at the coordinates referenced by a temporary selection.
    template<class T_, class URBG_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void Shuffle(GridSelection<T_> &&selection, URBG_ &&rng) {
        std::shuffle(selection.begin(), selection.end(), std::forward<URBG_>(rng));
    }

    /// Randomly shuffles the values at the coordinates referenced by selection using the default RNG.
    template<class T_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void Shuffle(GridSelection<T_> &selection) {
        Shuffle(selection, internal::DefaultGridRng());
    }

    /// Randomly shuffles the values at the coordinates referenced by a temporary selection using the default RNG.
    template<class T_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void Shuffle(GridSelection<T_> &&selection) {
        Shuffle(selection, internal::DefaultGridRng());
    }

    // =========================================================================
    // FloodFind / FloodFill
    // =========================================================================

    /// Finds the connected region containing start whose cells satisfy pred using iterative BFS.
    /// Supports predicates taking `(Point, const T&)` or `(const T&)`.
    /// Returns a GridSelection referencing the matched cells (empty if start is out of bounds or fails pred).
    template<class T_, class Pred_,
             std::enable_if_t<!std::is_same_v<std::decay_t<Pred_>, Connectivity>, int> = 0>
    GridSelection<T_> FloodFind(GridView<T_> view, Geometry::Point start, Pred_ &&pred,
                                Connectivity connectivity = Connectivity::Four) {
        if(!view.IsInside(start) || !internal::InvokeCellPred(pred, start, view(start))) {
            return GridSelection<T_>(view.GetData(), view.GetSize(), view.GetStride());
        }

        const int w = view.GetWidth();
        const int h = view.GetHeight();
        std::vector<uint8_t> visited(size_t(w) * h, 0);
        std::vector<Geometry::Point> queue;
        queue.push_back(start);
        visited[size_t(start.Y) * w + start.X] = 1;

        static constexpr int dx4[4] = {1, -1, 0, 0};
        static constexpr int dy4[4] = {0, 0, 1, -1};
        static constexpr int dx8[8] = {-1, 0, 1, -1, 1, -1, 0, 1};
        static constexpr int dy8[8] = {-1, -1, -1, 0, 0, 1, 1, 1};

        const int dirCount = (connectivity == Connectivity::Eight) ? 8 : 4;
        const int *dx = (connectivity == Connectivity::Eight) ? dx8 : dx4;
        const int *dy = (connectivity == Connectivity::Eight) ? dy8 : dy4;

        size_t head = 0;
        while(head < queue.size()) {
            const Geometry::Point curr = queue[head++];
            for(int i = 0; i < dirCount; ++i) {
                const Geometry::Point next{curr.X + dx[i], curr.Y + dy[i]};
                if(next.X < 0 || next.Y < 0 || next.X >= w || next.Y >= h) {
                    continue;
                }
                const size_t idx = size_t(next.Y) * w + next.X;
                if(visited[idx]) {
                    continue;
                }
                if(internal::InvokeCellPred(pred, next, view(next))) {
                    visited[idx] = 1;
                    queue.push_back(next);
                }
            }
        }

        return GridSelection<T_>(view.GetData(), view.GetSize(), view.GetStride(), std::move(queue));
    }

    /// Finds the connected region containing (x, y) whose cells satisfy pred using iterative BFS.
    template<class T_, class Pred_,
             std::enable_if_t<!std::is_same_v<std::decay_t<Pred_>, Connectivity>, int> = 0>
    GridSelection<T_> FloodFind(GridView<T_> view, int x, int y, Pred_ &&pred,
                                Connectivity connectivity = Connectivity::Four) {
        return FloodFind(view, Geometry::Point{x, y}, std::forward<Pred_>(pred), connectivity);
    }

    /// Finds the connected region containing start whose cells equal the value at start.
    template<class T_>
    GridSelection<T_> FloodFind(GridView<T_> view, Geometry::Point start,
                                Connectivity connectivity = Connectivity::Four) {
        if(!view.IsInside(start)) {
            return GridSelection<T_>(view.GetData(), view.GetSize(), view.GetStride());
        }
        const std::remove_const_t<T_> target = view(start);
        return FloodFind(view, start, [&](const std::remove_const_t<T_> &v) { return v == target; }, connectivity);
    }

    /// Finds the connected region containing (x, y) whose cells equal the value at (x, y).
    template<class T_>
    GridSelection<T_> FloodFind(GridView<T_> view, int x, int y,
                                Connectivity connectivity = Connectivity::Four) {
        return FloodFind(view, Geometry::Point{x, y}, connectivity);
    }

    /// Flood-fills the connected region containing start matching pred with newValue.
    /// Returns the number of filled cells. Safe when newValue matches existing values.
    template<class T_, class Pred_,
             std::enable_if_t<!std::is_const_v<T_> && !std::is_same_v<std::decay_t<Pred_>, Connectivity>, int> = 0>
    size_t FloodFill(GridView<T_> view, Geometry::Point start, const std::remove_const_t<T_> &newValue,
                     Pred_ &&pred, Connectivity connectivity = Connectivity::Four) {
        auto region = FloodFind(view, start, std::forward<Pred_>(pred), connectivity);
        const size_t count = region.GetCount();
        region.Fill(newValue);
        return count;
    }

    /// Flood-fills the connected region containing (x, y) matching pred with newValue.
    template<class T_, class Pred_,
             std::enable_if_t<!std::is_const_v<T_> && !std::is_same_v<std::decay_t<Pred_>, Connectivity>, int> = 0>
    size_t FloodFill(GridView<T_> view, int x, int y, const std::remove_const_t<T_> &newValue,
                     Pred_ &&pred, Connectivity connectivity = Connectivity::Four) {
        return FloodFill(view, Geometry::Point{x, y}, newValue, std::forward<Pred_>(pred), connectivity);
    }

    /// Flood-fills the connected region containing start with values equal to view(start).
    /// Returns the number of filled cells. Terminates cleanly when newValue == oldValue.
    template<class T_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    size_t FloodFill(GridView<T_> view, Geometry::Point start, const std::remove_const_t<T_> &newValue,
                     Connectivity connectivity = Connectivity::Four) {
        auto region = FloodFind(view, start, connectivity);
        const size_t count = region.GetCount();
        region.Fill(newValue);
        return count;
    }

    /// Flood-fills the connected region containing (x, y) with values equal to view(x, y).
    template<class T_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    size_t FloodFill(GridView<T_> view, int x, int y, const std::remove_const_t<T_> &newValue,
                     Connectivity connectivity = Connectivity::Four) {
        return FloodFill(view, Geometry::Point{x, y}, newValue, connectivity);
    }

    // =========================================================================
    // Inline Member Forwarder Definitions
    // =========================================================================

    template<class T_>
    template<class Fn_>
    void GridSelection<T_>::ForEach(Fn_ &&fn) {
        Containers::ForEach(*this, std::forward<Fn_>(fn));
    }

    template<class T_>
    template<class Fn_>
    void GridSelection<T_>::ForEach(Fn_ &&fn) const {
        Containers::ForEach(*this, std::forward<Fn_>(fn));
    }

    template<class T_>
    template<class URBG_, class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridSelection<T_>::Shuffle(URBG_ &&rng) {
        Containers::Shuffle(*this, std::forward<URBG_>(rng));
    }

    template<class T_>
    template<class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridSelection<T_>::Shuffle() {
        Containers::Shuffle(*this);
    }

    template<class T_>
    template<class URBG_, class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridView<T_>::RowRange::Shuffle(URBG_ &&rng) const {
        Containers::Shuffle<T_>(*this, std::forward<URBG_>(rng));
    }

    template<class T_>
    template<class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridView<T_>::RowRange::Shuffle() const {
        Containers::Shuffle<T_>(*this);
    }

    template<class T_>
    template<class URBG_, class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridView<T_>::ColumnRange::Shuffle(URBG_ &&rng) const {
        Containers::Shuffle<T_>(*this, std::forward<URBG_>(rng));
    }

    template<class T_>
    template<class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridView<T_>::ColumnRange::Shuffle() const {
        Containers::Shuffle<T_>(*this);
    }

    template<class T_>
    template<class Fn_>
    void GridView<T_>::ForEach(Fn_ &&fn) {
        Containers::ForEach(*this, std::forward<Fn_>(fn));
    }

    template<class T_>
    template<class Fn_>
    void GridView<T_>::ForEach(Fn_ &&fn) const {
        Containers::ForEach(GridView<const T_>(data, size, stride), std::forward<Fn_>(fn));
    }

    template<class T_>
    template<class URBG_, class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridView<T_>::Shuffle(URBG_ &&rng) {
        Containers::Shuffle(*this, std::forward<URBG_>(rng));
    }

    template<class T_>
    template<class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridView<T_>::Shuffle() {
        Containers::Shuffle(*this);
    }

    template<class T_>
    template<class Fn_>
    void Grid<T_>::ForEach(Fn_ &&fn) {
        Containers::ForEach(*this, std::forward<Fn_>(fn));
    }

    template<class T_>
    template<class Fn_>
    void Grid<T_>::ForEach(Fn_ &&fn) const {
        Containers::ForEach(*this, std::forward<Fn_>(fn));
    }

    template<class T_>
    template<class URBG_>
    void Grid<T_>::Shuffle(URBG_ &&rng) {
        Containers::Shuffle(*this, std::forward<URBG_>(rng));
    }

    template<class T_>
    void Grid<T_>::Shuffle() {
        Containers::Shuffle(*this);
    }

    template<class T_>
    template<class... Args_, class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridSelection<T_>::RandomFill(Args_ &&...args) {
        Containers::RandomFill(*this, std::forward<Args_>(args)...);
    }

    template<class T_>
    template<class URBG_, class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridSelection<T_>::RandomFill(std::initializer_list<RawType> choices, URBG_ &&rng) {
        Containers::RandomFill(*this, choices, std::forward<URBG_>(rng));
    }

    template<class T_>
    template<class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridSelection<T_>::RandomFill(std::initializer_list<RawType> choices) {
        Containers::RandomFill(*this, choices);
    }

    template<class T_>
    template<class... Args_>
    std::vector<int> GridView<T_>::FindRows(Args_ &&...args) const {
        return Containers::FindRows(GridView<const T_>(data, size, stride), std::forward<Args_>(args)...);
    }

    template<class T_>
    template<class... Args_>
    std::vector<int> GridView<T_>::FindColumns(Args_ &&...args) const {
        return Containers::FindColumns(GridView<const T_>(data, size, stride), std::forward<Args_>(args)...);
    }

    template<class T_>
    template<class... Args_, class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridView<T_>::RandomFill(Args_ &&...args) {
        Containers::RandomFill(*this, std::forward<Args_>(args)...);
    }

    template<class T_>
    template<class URBG_, class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridView<T_>::RandomFill(std::initializer_list<std::remove_const_t<T_>> choices, URBG_ &&rng) {
        Containers::RandomFill(*this, choices, std::forward<URBG_>(rng));
    }

    template<class T_>
    template<class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridView<T_>::RandomFill(std::initializer_list<std::remove_const_t<T_>> choices) {
        Containers::RandomFill(*this, choices);
    }

    template<class T_>
    template<class... Args_>
    std::vector<int> Grid<T_>::FindRows(Args_ &&...args) const {
        return Containers::FindRows(GetView(), std::forward<Args_>(args)...);
    }

    template<class T_>
    template<class... Args_>
    std::vector<int> Grid<T_>::FindColumns(Args_ &&...args) const {
        return Containers::FindColumns(GetView(), std::forward<Args_>(args)...);
    }

    template<class T_>
    template<class... Args_>
    void Grid<T_>::RandomFill(Args_ &&...args) {
        Containers::RandomFill(GetView(), std::forward<Args_>(args)...);
    }

    template<class T_>
    template<class URBG_>
    void Grid<T_>::RandomFill(std::initializer_list<T_> choices, URBG_ &&rng) {
        Containers::RandomFill(GetView(), choices, std::forward<URBG_>(rng));
    }

    template<class T_>
    void Grid<T_>::RandomFill(std::initializer_list<T_> choices) {
        Containers::RandomFill(GetView(), choices);
    }

    template<class T_>
    template<class... Args_>
    GridSelection<T_> GridView<T_>::FloodFind(Args_ &&...args) {
        return Containers::FloodFind(*this, std::forward<Args_>(args)...);
    }

    template<class T_>
    template<class... Args_>
    GridSelection<const T_> GridView<T_>::FloodFind(Args_ &&...args) const {
        return Containers::FloodFind(GridView<const T_>(data, size, stride), std::forward<Args_>(args)...);
    }

    template<class T_>
    template<class... Args_, class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    size_t GridView<T_>::FloodFill(Args_ &&...args) {
        return Containers::FloodFill(*this, std::forward<Args_>(args)...);
    }

    template<class T_>
    template<class... Args_>
    GridSelection<T_> Grid<T_>::FloodFind(Args_ &&...args) {
        return Containers::FloodFind(GetView(), std::forward<Args_>(args)...);
    }

    template<class T_>
    template<class... Args_>
    GridSelection<const T_> Grid<T_>::FloodFind(Args_ &&...args) const {
        return Containers::FloodFind(GetView(), std::forward<Args_>(args)...);
    }

    template<class T_>
    template<class... Args_>
    size_t Grid<T_>::FloodFill(Args_ &&...args) {
        return Containers::FloodFill(GetView(), std::forward<Args_>(args)...);
    }

}
