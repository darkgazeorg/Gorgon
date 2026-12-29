#pragma once

#include "Grid.h"

#include <algorithm>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <queue>
#include <random>
#include <type_traits>
#include <utility>
#include <vector>

namespace Gorgon::Containers {

    /// @cond INTERNAL
    namespace internal {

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

        /// Reverses a contiguous index span along a single column of a GridView.
        template<class T_, class Traits_>
        void ReverseColumnRange(GridView<T_, Traits_> &view, int x, int first, int last) {
            using std::swap;
            while(first < last) {
                --last;
                swap(view(x, first), view(x, last));
                ++first;
            }
        }

        /// Reverses a contiguous index span along a single row of a GridView.
        template<class T_, class Traits_>
        void ReverseRowRange(GridView<T_, Traits_> &view, int y, int first, int last) {
            using std::swap;
            while(first < last) {
                --last;
                swap(view(first, y), view(last, y));
                ++first;
            }
        }

        /// Compacts a GridView using a flat row-major removal mask and returns the removed count.
        template<class T_, class Traits_>
        size_t CompactWithMask(GridView<T_, Traits_> view, const std::vector<uint8_t> &mask, size_t removed,
                               ShiftDirection shift, const std::remove_const_t<T_> &fillValue) {
            if(removed == 0) {
                // Nothing matched, skip compaction pass
                return 0;
            }

            const std::remove_const_t<T_> fill = fillValue;
            const int w = view.GetWidth();
            const int h = view.GetHeight();

            switch(shift) {
                case ShiftDirection::Down:
                    for(int x = 0; x < w; ++x) {
                        int writeY = h - 1;
                        for(int readY = h - 1; readY >= 0; --readY) {
                            if(!mask[size_t(readY) * w + x]) {
                                // Skip self-move before the first removed cell
                                if(readY != writeY) {
                                    view(x, writeY) = std::move(view(x, readY));
                                }
                                --writeY;
                            }
                        }
                        for(int y = 0; y <= writeY; ++y) {
                            view(x, y) = fill;
                        }
                    }
                    break;

                case ShiftDirection::Up:
                    for(int x = 0; x < w; ++x) {
                        int writeY = 0;
                        for(int readY = 0; readY < h; ++readY) {
                            if(!mask[size_t(readY) * w + x]) {
                                // Skip self-move before the first removed cell
                                if(readY != writeY) {
                                    view(x, writeY) = std::move(view(x, readY));
                                }
                                ++writeY;
                            }
                        }
                        for(int y = writeY; y < h; ++y) {
                            view(x, y) = fill;
                        }
                    }
                    break;

                case ShiftDirection::Right:
                    for(int y = 0; y < h; ++y) {
                        int writeX = w - 1;
                        for(int readX = w - 1; readX >= 0; --readX) {
                            if(!mask[size_t(y) * w + readX]) {
                                // Skip self-move before the first removed cell
                                if(readX != writeX) {
                                    view(writeX, y) = std::move(view(readX, y));
                                }
                                --writeX;
                            }
                        }
                        for(int x = 0; x <= writeX; ++x) {
                            view(x, y) = fill;
                        }
                    }
                    break;

                case ShiftDirection::Left:
                    for(int y = 0; y < h; ++y) {
                        int writeX = 0;
                        for(int readX = 0; readX < w; ++readX) {
                            if(!mask[size_t(y) * w + readX]) {
                                // Skip self-move before the first removed cell
                                if(readX != writeX) {
                                    view(writeX, y) = std::move(view(readX, y));
                                }
                                ++writeX;
                            }
                        }
                        for(int x = writeX; x < w; ++x) {
                            view(x, y) = fill;
                        }
                    }
                    break;
            }

            return removed;
        }

        /// Compacts a GridView using a flat row-major removal mask with a per-cell slide callback.
        /// Callback returning `void` keeps currentShift; `bool false` sets currentShift = 0 (stop now,
        /// may grow again if more removed cells follow); integral replaces currentShift (negative stops
        /// the remainder of the row/column while still clearing removed cells).
        template<class T_, class Traits_, class Fn_>
        size_t CompactWithMaskCallback(GridView<T_, Traits_> view, const std::vector<uint8_t> &mask, size_t removed,
                                       ShiftDirection shift, const std::remove_const_t<T_> &fillValue, Fn_ &&cb) {
            if(removed == 0) {
                return 0;
            }

            const std::remove_const_t<T_> fill = fillValue;
            const int w = view.GetWidth();
            const int h = view.GetHeight();

            switch(shift) {
                case ShiftDirection::Down:
                    for(int x = 0; x < w; ++x) {
                        int currentShift = 0;
                        bool stopped = false;
                        for(int y = h - 1; y >= 0; --y) {
                            if(mask[size_t(y) * w + x]) {
                                view(x, y) = fill;
                                if(!stopped) {
                                    ++currentShift;
                                }
                            }
                            else if(!stopped && currentShift > 0) {
                                int res = InvokeSlideCallback(cb, Geometry::Point{x, y}, view(x, y), currentShift);
                                if(res < 0) {
                                    stopped = true;
                                    currentShift = 0;
                                }
                                else {
                                    currentShift = res;
                                    if(currentShift > 0) {
                                        const int destY = y + currentShift;
                                        if(destY >= 0 && destY < h) {
                                            view(x, destY) = std::move(view(x, y));
                                        }
                                        view(x, y) = fill;
                                    }
                                }
                            }
                        }
                    }
                    break;

                case ShiftDirection::Up:
                    for(int x = 0; x < w; ++x) {
                        int currentShift = 0;
                        bool stopped = false;
                        for(int y = 0; y < h; ++y) {
                            if(mask[size_t(y) * w + x]) {
                                view(x, y) = fill;
                                if(!stopped) {
                                    ++currentShift;
                                }
                            }
                            else if(!stopped && currentShift > 0) {
                                int res = InvokeSlideCallback(cb, Geometry::Point{x, y}, view(x, y), currentShift);
                                if(res < 0) {
                                    stopped = true;
                                    currentShift = 0;
                                }
                                else {
                                    currentShift = res;
                                    if(currentShift > 0) {
                                        const int destY = y - currentShift;
                                        if(destY >= 0 && destY < h) {
                                            view(x, destY) = std::move(view(x, y));
                                        }
                                        view(x, y) = fill;
                                    }
                                }
                            }
                        }
                    }
                    break;

                case ShiftDirection::Right:
                    for(int y = 0; y < h; ++y) {
                        int currentShift = 0;
                        bool stopped = false;
                        for(int x = w - 1; x >= 0; --x) {
                            if(mask[size_t(y) * w + x]) {
                                view(x, y) = fill;
                                if(!stopped) {
                                    ++currentShift;
                                }
                            }
                            else if(!stopped && currentShift > 0) {
                                int res = InvokeSlideCallback(cb, Geometry::Point{x, y}, view(x, y), currentShift);
                                if(res < 0) {
                                    stopped = true;
                                    currentShift = 0;
                                }
                                else {
                                    currentShift = res;
                                    if(currentShift > 0) {
                                        const int destX = x + currentShift;
                                        if(destX >= 0 && destX < w) {
                                            view(destX, y) = std::move(view(x, y));
                                        }
                                        view(x, y) = fill;
                                    }
                                }
                            }
                        }
                    }
                    break;

                case ShiftDirection::Left:
                    for(int y = 0; y < h; ++y) {
                        int currentShift = 0;
                        bool stopped = false;
                        for(int x = 0; x < w; ++x) {
                            if(mask[size_t(y) * w + x]) {
                                view(x, y) = fill;
                                if(!stopped) {
                                    ++currentShift;
                                }
                            }
                            else if(!stopped && currentShift > 0) {
                                int res = InvokeSlideCallback(cb, Geometry::Point{x, y}, view(x, y), currentShift);
                                if(res < 0) {
                                    stopped = true;
                                    currentShift = 0;
                                }
                                else {
                                    currentShift = res;
                                    if(currentShift > 0) {
                                        const int destX = x - currentShift;
                                        if(destX >= 0 && destX < w) {
                                            view(destX, y) = std::move(view(x, y));
                                        }
                                        view(x, y) = fill;
                                    }
                                }
                            }
                        }
                    }
                    break;
            }

            return removed;
        }
    }
    /// @endcond

    // =========================================================================
    // ForEach
    // =========================================================================

    /// Calls fn for every element in view. Supports `(Point, T&)`, `(int x, int y, T&)`, or `(T&)`.
    template<class T_, class Traits_, class Fn_>
    void ForEach(GridView<T_, Traits_> view, Fn_ &&fn) {
        const int w = view.GetWidth();
        const int h = view.GetHeight();
        for(int y = 0; y < h; ++y) {
            for(int x = 0; x < w; ++x) {
                internal::InvokeForEach(fn, Geometry::Point{x, y}, view(x, y));
            }
        }
    }

    /// Calls fn for every element in grid. Supports `(Point, T&)`, `(int x, int y, T&)`, or `(T&)`.
    template<class T_, class Traits_, class Fn_>
    void ForEach(Grid<T_, Traits_> &grid, Fn_ &&fn) {
        ForEach(grid.GetView(), std::forward<Fn_>(fn));
    }

    /// Calls fn for every element in a const grid. Supports `(Point, const T&)`, `(int x, int y, const T&)`, or `(const T&)`.
    template<class T_, class Traits_, class Fn_>
    void ForEach(const Grid<T_, Traits_> &grid, Fn_ &&fn) {
        ForEach(grid.GetView(), std::forward<Fn_>(fn));
    }

    /// Calls fn for every selected element in selection. Supports `(Point, T&)`, `(int x, int y, T&)`, or `(T&)`.
    template<class T_, class Traits_, class Fn_>
    void ForEach(GridSelection<T_, Traits_> &selection, Fn_ &&fn) {
        const auto &pts = selection.GetPoints();
        for(size_t i = 0; i < pts.GetSize(); ++i) {
            internal::InvokeForEach(fn, pts[i], selection[i]);
        }
    }

    /// Calls fn for every selected element in a const selection.
    template<class T_, class Traits_, class Fn_>
    void ForEach(const GridSelection<T_, Traits_> &selection, Fn_ &&fn) {
        const auto &pts = selection.GetPoints();
        for(size_t i = 0; i < pts.GetSize(); ++i) {
            internal::InvokeForEach(fn, pts[i], selection[i]);
        }
    }

    /// Calls fn for every cell in all rows referenced by selection. Supports `(Point, T&)`, `(int x, int y, T&)`, or `(T&)`.
    template<class T_, class Traits_, class Fn_>
    void ForEach(RowSelection<T_, Traits_> &selection, Fn_ &&fn) {
        const int w = selection.GetGridSize().Width;
        for(int r : selection.GetIndices()) {
            auto row = GridView<T_, Traits_>(selection.GetData() + std::ptrdiff_t(r) * selection.GetStride().Height,
                                             {w, 1}, selection.GetStride(),
                                             {selection.GetOrigin().X, selection.GetOrigin().Y + r});
            for(int x = 0; x < w; ++x) {
                internal::InvokeForEach(fn, Geometry::Point{x, r}, row(x, 0));
            }
        }
    }

    /// Calls fn for every cell in all rows referenced by a const RowSelection.
    template<class T_, class Traits_, class Fn_>
    void ForEach(const RowSelection<T_, Traits_> &selection, Fn_ &&fn) {
        const int w = selection.GetGridSize().Width;
        for(int r : selection.GetIndices()) {
            auto row = GridView<const T_, Traits_>(selection.GetData() + std::ptrdiff_t(r) * selection.GetStride().Height,
                                                   {w, 1}, selection.GetStride(),
                                                   {selection.GetOrigin().X, selection.GetOrigin().Y + r});
            for(int x = 0; x < w; ++x) {
                internal::InvokeForEach(fn, Geometry::Point{x, r}, row(x, 0));
            }
        }
    }

    /// Calls fn for every cell in all columns referenced by selection. Supports `(Point, T&)`, `(int x, int y, T&)`, or `(T&)`.
    template<class T_, class Traits_, class Fn_>
    void ForEach(ColumnSelection<T_, Traits_> &selection, Fn_ &&fn) {
        const int h = selection.GetGridSize().Height;
        for(int c : selection.GetIndices()) {
            auto col = GridView<T_, Traits_>(selection.GetData() + std::ptrdiff_t(c) * selection.GetStride().Width,
                                             {1, h}, selection.GetStride(),
                                             {selection.GetOrigin().X + c, selection.GetOrigin().Y});
            for(int y = 0; y < h; ++y) {
                internal::InvokeForEach(fn, Geometry::Point{c, y}, col(0, y));
            }
        }
    }

    /// Calls fn for every cell in all columns referenced by a const ColumnSelection.
    template<class T_, class Traits_, class Fn_>
    void ForEach(const ColumnSelection<T_, Traits_> &selection, Fn_ &&fn) {
        const int h = selection.GetGridSize().Height;
        for(int c : selection.GetIndices()) {
            auto col = GridView<const T_, Traits_>(selection.GetData() + std::ptrdiff_t(c) * selection.GetStride().Width,
                                                   {1, h}, selection.GetStride(),
                                                   {selection.GetOrigin().X + c, selection.GetOrigin().Y});
            for(int y = 0; y < h; ++y) {
                internal::InvokeForEach(fn, Geometry::Point{c, y}, col(0, y));
            }
        }
    }

    // =========================================================================
    // ForEachTrue
    // =========================================================================

    /// Calls fn for every truthy (set) element in view. Supports `(int x, int y)`, `(Point)`, `(Point, T&)`, `(int x, int y, T&)`, or `(T&)`.
    template<class T_, class Traits_, class Fn_,
             std::enable_if_t<std::is_constructible_v<bool, const std::remove_const_t<T_> &>, int> = 0>
    void ForEachTrue(GridView<T_, Traits_> view, Fn_ &&fn) {
        const int w = view.GetWidth();
        const int h = view.GetHeight();
        for(int y = 0; y < h; ++y) {
            for(int x = 0; x < w; ++x) {
                auto &v = view(x, y);
                if(static_cast<bool>(v)) {
                    internal::InvokeForEachTrue(fn, Geometry::Point{x, y}, v);
                }
            }
        }
    }

    /// Calls fn for every truthy (set) element in grid. Supports `(int x, int y)`, `(Point)`, `(Point, T&)`, `(int x, int y, T&)`, or `(T&)`.
    template<class T_, class Traits_, class Fn_,
             std::enable_if_t<std::is_constructible_v<bool, const std::remove_const_t<T_> &>, int> = 0>
    void ForEachTrue(Grid<T_, Traits_> &grid, Fn_ &&fn) {
        ForEachTrue(grid.GetView(), std::forward<Fn_>(fn));
    }

    /// Calls fn for every truthy (set) element in a const grid.
    template<class T_, class Traits_, class Fn_,
             std::enable_if_t<std::is_constructible_v<bool, const std::remove_const_t<T_> &>, int> = 0>
    void ForEachTrue(const Grid<T_, Traits_> &grid, Fn_ &&fn) {
        ForEachTrue(grid.GetView(), std::forward<Fn_>(fn));
    }

    /// Calls fn for every truthy (set) selected element in selection.
    template<class T_, class Traits_, class Fn_,
             std::enable_if_t<std::is_constructible_v<bool, const std::remove_const_t<T_> &>, int> = 0>
    void ForEachTrue(GridSelection<T_, Traits_> &selection, Fn_ &&fn) {
        const auto &pts = selection.GetPoints();
        for(size_t i = 0; i < pts.GetSize(); ++i) {
            auto &v = selection[i];
            if(static_cast<bool>(v)) {
                internal::InvokeForEachTrue(fn, pts[i], v);
            }
        }
    }

    /// Calls fn for every truthy (set) selected element in a const selection.
    template<class T_, class Traits_, class Fn_,
             std::enable_if_t<std::is_constructible_v<bool, const std::remove_const_t<T_> &>, int> = 0>
    void ForEachTrue(const GridSelection<T_, Traits_> &selection, Fn_ &&fn) {
        const auto &pts = selection.GetPoints();
        for(size_t i = 0; i < pts.GetSize(); ++i) {
            const auto &v = selection[i];
            if(static_cast<bool>(v)) {
                internal::InvokeForEachTrue(fn, pts[i], v);
            }
        }
    }

    /// Calls fn for every truthy (set) cell in all rows referenced by selection.
    template<class T_, class Traits_, class Fn_,
             std::enable_if_t<std::is_constructible_v<bool, const std::remove_const_t<T_> &>, int> = 0>
    void ForEachTrue(RowSelection<T_, Traits_> &selection, Fn_ &&fn) {
        const int w = selection.GetGridSize().Width;
        for(int r : selection.GetIndices()) {
            auto row = GridView<T_, Traits_>(selection.GetData() + std::ptrdiff_t(r) * selection.GetStride().Height,
                                             {w, 1}, selection.GetStride(),
                                             {selection.GetOrigin().X, selection.GetOrigin().Y + r});
            for(int x = 0; x < w; ++x) {
                auto &v = row(x, 0);
                if(static_cast<bool>(v)) {
                    internal::InvokeForEachTrue(fn, Geometry::Point{x, r}, v);
                }
            }
        }
    }

    /// Calls fn for every truthy (set) cell in all rows referenced by a const RowSelection.
    template<class T_, class Traits_, class Fn_,
             std::enable_if_t<std::is_constructible_v<bool, const std::remove_const_t<T_> &>, int> = 0>
    void ForEachTrue(const RowSelection<T_, Traits_> &selection, Fn_ &&fn) {
        const int w = selection.GetGridSize().Width;
        for(int r : selection.GetIndices()) {
            auto row = GridView<const T_, Traits_>(selection.GetData() + std::ptrdiff_t(r) * selection.GetStride().Height,
                                                   {w, 1}, selection.GetStride(),
                                                   {selection.GetOrigin().X, selection.GetOrigin().Y + r});
            for(int x = 0; x < w; ++x) {
                const auto &v = row(x, 0);
                if(static_cast<bool>(v)) {
                    internal::InvokeForEachTrue(fn, Geometry::Point{x, r}, v);
                }
            }
        }
    }

    /// Calls fn for every truthy (set) cell in all columns referenced by selection.
    template<class T_, class Traits_, class Fn_,
             std::enable_if_t<std::is_constructible_v<bool, const std::remove_const_t<T_> &>, int> = 0>
    void ForEachTrue(ColumnSelection<T_, Traits_> &selection, Fn_ &&fn) {
        const int h = selection.GetGridSize().Height;
        for(int c : selection.GetIndices()) {
            auto col = GridView<T_, Traits_>(selection.GetData() + std::ptrdiff_t(c) * selection.GetStride().Width,
                                             {1, h}, selection.GetStride(),
                                             {selection.GetOrigin().X + c, selection.GetOrigin().Y});
            for(int y = 0; y < h; ++y) {
                auto &v = col(0, y);
                if(static_cast<bool>(v)) {
                    internal::InvokeForEachTrue(fn, Geometry::Point{c, y}, v);
                }
            }
        }
    }

    /// Calls fn for every truthy (set) cell in all columns referenced by a const ColumnSelection.
    template<class T_, class Traits_, class Fn_,
             std::enable_if_t<std::is_constructible_v<bool, const std::remove_const_t<T_> &>, int> = 0>
    void ForEachTrue(const ColumnSelection<T_, Traits_> &selection, Fn_ &&fn) {
        const int h = selection.GetGridSize().Height;
        for(int c : selection.GetIndices()) {
            auto col = GridView<const T_, Traits_>(selection.GetData() + std::ptrdiff_t(c) * selection.GetStride().Width,
                                                   {1, h}, selection.GetStride(),
                                                   {selection.GetOrigin().X + c, selection.GetOrigin().Y});
            for(int y = 0; y < h; ++y) {
                const auto &v = col(0, y);
                if(static_cast<bool>(v)) {
                    internal::InvokeForEachTrue(fn, Geometry::Point{c, y}, v);
                }
            }
        }
    }

    // =========================================================================
    // FindRows / FindColumns
    // =========================================================================

    /// Returns a RowSelection containing all rows for which the row-view predicate returns true.
    template<class T_, class Traits_, class Pred_,
             std::enable_if_t<std::is_invocable_r_v<bool, Pred_, GridView<const std::remove_const_t<T_>, Traits_>>, int> = 0>
    RowSelection<T_, Traits_> FindRows(GridView<T_, Traits_> view, Pred_ &&pred) {
        std::vector<int> result;
        const int h = view.GetHeight();
        for(int y = 0; y < h; ++y) {
            if(pred(view.GetRow(y))) {
                result.push_back(y);
            }
        }
        return RowSelection<T_, Traits_>(view, std::move(result));
    }

    /// Returns a RowSelection containing all rows matching the cell predicate under the given MatchMode.
    template<class T_, class Traits_, class Pred_,
             std::enable_if_t<!std::is_invocable_r_v<bool, Pred_, GridView<const std::remove_const_t<T_>, Traits_>> &&
                              std::is_invocable_r_v<bool, Pred_, const std::remove_const_t<T_> &>, int> = 0>
    RowSelection<T_, Traits_> FindRows(GridView<T_, Traits_> view, Pred_ &&pred, MatchMode mode = MatchMode::All) {
        std::vector<int> result;
        const int h = view.GetHeight();
        for(int y = 0; y < h; ++y) {
            if(internal::LineMatchesPred(view.GetRow(y), pred, mode)) {
                result.push_back(y);
            }
        }
        return RowSelection<T_, Traits_>(view, std::move(result));
    }

    /// Returns a RowSelection containing all rows matching the target value under the given MatchMode.
    template<class T_, class Traits_, class Val_,
             std::enable_if_t<!std::is_invocable_v<Val_, GridView<const std::remove_const_t<T_>, Traits_>> &&
                              !std::is_invocable_v<Val_, const std::remove_const_t<T_> &> &&
                              std::is_convertible_v<Val_, const std::remove_const_t<T_> &>, int> = 0>
    RowSelection<T_, Traits_> FindRows(GridView<T_, Traits_> view, const Val_ &value, MatchMode mode = MatchMode::All) {
        const std::remove_const_t<T_> target = value;
        return FindRows(view, [&](const std::remove_const_t<T_> &cell) { return cell == target; }, mode);
    }

    /// Returns a ColumnSelection containing all columns for which the column-view predicate returns true.
    template<class T_, class Traits_, class Pred_,
             std::enable_if_t<std::is_invocable_r_v<bool, Pred_, GridView<const std::remove_const_t<T_>, Traits_>>, int> = 0>
    ColumnSelection<T_, Traits_> FindColumns(GridView<T_, Traits_> view, Pred_ &&pred) {
        std::vector<int> result;
        const int w = view.GetWidth();
        for(int x = 0; x < w; ++x) {
            if(pred(view.GetColumn(x))) {
                result.push_back(x);
            }
        }
        return ColumnSelection<T_, Traits_>(view, std::move(result));
    }

    /// Returns a ColumnSelection containing all columns matching the cell predicate under the given MatchMode.
    template<class T_, class Traits_, class Pred_,
             std::enable_if_t<!std::is_invocable_r_v<bool, Pred_, GridView<const std::remove_const_t<T_>, Traits_>> &&
                              std::is_invocable_r_v<bool, Pred_, const std::remove_const_t<T_> &>, int> = 0>
    ColumnSelection<T_, Traits_> FindColumns(GridView<T_, Traits_> view, Pred_ &&pred, MatchMode mode = MatchMode::All) {
        std::vector<int> result;
        const int w = view.GetWidth();
        for(int x = 0; x < w; ++x) {
            if(internal::LineMatchesPred(view.GetColumn(x), pred, mode)) {
                result.push_back(x);
            }
        }
        return ColumnSelection<T_, Traits_>(view, std::move(result));
    }

    /// Returns a ColumnSelection containing all columns matching the target value under the given MatchMode.
    template<class T_, class Traits_, class Val_,
             std::enable_if_t<!std::is_invocable_v<Val_, GridView<const std::remove_const_t<T_>, Traits_>> &&
                              !std::is_invocable_v<Val_, const std::remove_const_t<T_> &> &&
                              std::is_convertible_v<Val_, const std::remove_const_t<T_> &>, int> = 0>
    ColumnSelection<T_, Traits_> FindColumns(GridView<T_, Traits_> view, const Val_ &value, MatchMode mode = MatchMode::All) {
        const std::remove_const_t<T_> target = value;
        return FindColumns(view, [&](const std::remove_const_t<T_> &cell) { return cell == target; }, mode);
    }

    // =========================================================================
    // RandomFill
    // =========================================================================

    /// Fills a GridView by invoking the generator callable for each cell.
    template<class T_, class Traits_, class Gen_,
             std::enable_if_t<!std::is_const_v<T_> && std::is_invocable_v<Gen_>, int> = 0>
    void RandomFill(GridView<T_, Traits_> view, Gen_ &&gen) {
        internal::RandomFillGenImpl(view.begin(), view.end(), std::forward<Gen_>(gen));
    }

    /// Fills a GridView with uniformly distributed random values in [minVal, maxVal].
    template<class T_, class Traits_, class URBG_,
             std::enable_if_t<!std::is_const_v<T_> && std::is_arithmetic_v<T_>, int> = 0>
    void RandomFill(GridView<T_, Traits_> view, const T_ &minVal, const T_ &maxVal, URBG_ &&rng) {
        internal::RandomFillRangeImpl(view.begin(), view.end(), minVal, maxVal, std::forward<URBG_>(rng));
    }

    /// Fills a GridView with uniformly distributed random values in [minVal, maxVal] using the default RNG.
    template<class T_, class Traits_,
             std::enable_if_t<!std::is_const_v<T_> && std::is_arithmetic_v<T_>, int> = 0>
    void RandomFill(GridView<T_, Traits_> view, const T_ &minVal, const T_ &maxVal) {
        internal::RandomFillRangeImpl(view.begin(), view.end(), minVal, maxVal, internal::DefaultGridRng());
    }

    /// Fills a GridView by sampling uniformly from choices using the given RNG.
    template<class T_, class Traits_, class URBG_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void RandomFill(GridView<T_, Traits_> view, const std::vector<T_> &choices, URBG_ &&rng) {
        internal::RandomFillChoicesImpl(view.begin(), view.end(), choices, std::forward<URBG_>(rng));
    }

    /// Fills a GridView by sampling uniformly from choices using the default RNG.
    template<class T_, class Traits_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void RandomFill(GridView<T_, Traits_> view, const std::vector<T_> &choices) {
        internal::RandomFillChoicesImpl(view.begin(), view.end(), choices, internal::DefaultGridRng());
    }

    /// Fills a GridView by sampling uniformly from an initializer list using the given RNG.
    template<class T_, class Traits_, class URBG_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void RandomFill(GridView<T_, Traits_> view, std::initializer_list<T_> choices, URBG_ &&rng) {
        std::vector<T_> vec(choices);
        internal::RandomFillChoicesImpl(view.begin(), view.end(), vec, std::forward<URBG_>(rng));
    }

    /// Fills a GridView by sampling uniformly from an initializer list using the default RNG.
    template<class T_, class Traits_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void RandomFill(GridView<T_, Traits_> view, std::initializer_list<T_> choices) {
        std::vector<T_> vec(choices);
        internal::RandomFillChoicesImpl(view.begin(), view.end(), vec, internal::DefaultGridRng());
    }

    /// Fills a GridSelection by invoking the generator callable for each selected cell.
    template<class T_, class Traits_, class Gen_,
             std::enable_if_t<!std::is_const_v<T_> && std::is_invocable_v<Gen_>, int> = 0>
    void RandomFill(GridSelection<T_, Traits_> &selection, Gen_ &&gen) {
        internal::RandomFillGenImpl(selection.begin(), selection.end(), std::forward<Gen_>(gen));
    }

    /// Fills a temporary GridSelection by invoking the generator callable for each selected cell.
    template<class T_, class Traits_, class Gen_,
             std::enable_if_t<!std::is_const_v<T_> && std::is_invocable_v<Gen_>, int> = 0>
    void RandomFill(GridSelection<T_, Traits_> &&selection, Gen_ &&gen) {
        internal::RandomFillGenImpl(selection.begin(), selection.end(), std::forward<Gen_>(gen));
    }

    /// Fills a GridSelection with uniformly distributed random values in [minVal, maxVal].
    template<class T_, class Traits_, class URBG_,
             std::enable_if_t<!std::is_const_v<T_> && std::is_arithmetic_v<T_>, int> = 0>
    void RandomFill(GridSelection<T_, Traits_> &selection, const T_ &minVal, const T_ &maxVal, URBG_ &&rng) {
        internal::RandomFillRangeImpl(selection.begin(), selection.end(), minVal, maxVal, std::forward<URBG_>(rng));
    }

    /// Fills a GridSelection with uniformly distributed random values in [minVal, maxVal] using the default RNG.
    template<class T_, class Traits_,
             std::enable_if_t<!std::is_const_v<T_> && std::is_arithmetic_v<T_>, int> = 0>
    void RandomFill(GridSelection<T_, Traits_> &selection, const T_ &minVal, const T_ &maxVal) {
        internal::RandomFillRangeImpl(selection.begin(), selection.end(), minVal, maxVal, internal::DefaultGridRng());
    }

    /// Fills a GridSelection by sampling uniformly from choices using the given RNG.
    template<class T_, class Traits_, class URBG_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void RandomFill(GridSelection<T_, Traits_> &selection, const std::vector<T_> &choices, URBG_ &&rng) {
        internal::RandomFillChoicesImpl(selection.begin(), selection.end(), choices, std::forward<URBG_>(rng));
    }

    /// Fills a GridSelection by sampling uniformly from choices using the default RNG.
    template<class T_, class Traits_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void RandomFill(GridSelection<T_, Traits_> &selection, const std::vector<T_> &choices) {
        internal::RandomFillChoicesImpl(selection.begin(), selection.end(), choices, internal::DefaultGridRng());
    }

    /// Fills a GridSelection by sampling uniformly from an initializer list using the given RNG.
    template<class T_, class Traits_, class URBG_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void RandomFill(GridSelection<T_, Traits_> &selection, std::initializer_list<T_> choices, URBG_ &&rng) {
        std::vector<T_> vec(choices);
        internal::RandomFillChoicesImpl(selection.begin(), selection.end(), vec, std::forward<URBG_>(rng));
    }

    /// Fills a GridSelection by sampling uniformly from an initializer list using the default RNG.
    template<class T_, class Traits_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void RandomFill(GridSelection<T_, Traits_> &selection, std::initializer_list<T_> choices) {
        std::vector<T_> vec(choices);
        internal::RandomFillChoicesImpl(selection.begin(), selection.end(), vec, internal::DefaultGridRng());
    }

    /// Fills all cells in selected rows by invoking the generator callable for each cell.
    template<class T_, class Traits_, class Gen_,
             std::enable_if_t<!std::is_const_v<T_> && std::is_invocable_v<Gen_>, int> = 0>
    void RandomFill(RowSelection<T_, Traits_> &selection, Gen_ &&gen) {
        for(auto row : selection) {
            internal::RandomFillGenImpl(row.begin(), row.end(), gen);
        }
    }

    /// Fills all cells in selected rows with uniformly distributed random values in [minVal, maxVal].
    template<class T_, class Traits_, class URBG_,
             std::enable_if_t<!std::is_const_v<T_> && std::is_arithmetic_v<T_>, int> = 0>
    void RandomFill(RowSelection<T_, Traits_> &selection, const T_ &minVal, const T_ &maxVal, URBG_ &&rng) {
        for(auto row : selection) {
            internal::RandomFillRangeImpl(row.begin(), row.end(), minVal, maxVal, rng);
        }
    }

    /// Fills all cells in selected rows with uniformly distributed random values in [minVal, maxVal] using default RNG.
    template<class T_, class Traits_,
             std::enable_if_t<!std::is_const_v<T_> && std::is_arithmetic_v<T_>, int> = 0>
    void RandomFill(RowSelection<T_, Traits_> &selection, const T_ &minVal, const T_ &maxVal) {
        RandomFill(selection, minVal, maxVal, internal::DefaultGridRng());
    }

    /// Fills all cells in selected rows by sampling uniformly from choices using the given RNG.
    template<class T_, class Traits_, class URBG_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void RandomFill(RowSelection<T_, Traits_> &selection, const std::vector<T_> &choices, URBG_ &&rng) {
        for(auto row : selection) {
            internal::RandomFillChoicesImpl(row.begin(), row.end(), choices, rng);
        }
    }

    /// Fills all cells in selected rows by sampling uniformly from choices using the default RNG.
    template<class T_, class Traits_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void RandomFill(RowSelection<T_, Traits_> &selection, const std::vector<T_> &choices) {
        RandomFill(selection, choices, internal::DefaultGridRng());
    }

    /// Fills all cells in selected rows by sampling uniformly from an initializer list using the given RNG.
    template<class T_, class Traits_, class URBG_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void RandomFill(RowSelection<T_, Traits_> &selection, std::initializer_list<T_> choices, URBG_ &&rng) {
        std::vector<T_> vec(choices);
        RandomFill(selection, vec, rng);
    }

    /// Fills all cells in selected rows by sampling uniformly from an initializer list using the default RNG.
    template<class T_, class Traits_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void RandomFill(RowSelection<T_, Traits_> &selection, std::initializer_list<T_> choices) {
        std::vector<T_> vec(choices);
        RandomFill(selection, vec, internal::DefaultGridRng());
    }

    /// Fills all cells in selected columns by invoking the generator callable for each cell.
    template<class T_, class Traits_, class Gen_,
             std::enable_if_t<!std::is_const_v<T_> && std::is_invocable_v<Gen_>, int> = 0>
    void RandomFill(ColumnSelection<T_, Traits_> &selection, Gen_ &&gen) {
        for(auto col : selection) {
            internal::RandomFillGenImpl(col.begin(), col.end(), gen);
        }
    }

    /// Fills all cells in selected columns with uniformly distributed random values in [minVal, maxVal].
    template<class T_, class Traits_, class URBG_,
             std::enable_if_t<!std::is_const_v<T_> && std::is_arithmetic_v<T_>, int> = 0>
    void RandomFill(ColumnSelection<T_, Traits_> &selection, const T_ &minVal, const T_ &maxVal, URBG_ &&rng) {
        for(auto col : selection) {
            internal::RandomFillRangeImpl(col.begin(), col.end(), minVal, maxVal, rng);
        }
    }

    /// Fills all cells in selected columns with uniformly distributed random values in [minVal, maxVal] using default RNG.
    template<class T_, class Traits_,
             std::enable_if_t<!std::is_const_v<T_> && std::is_arithmetic_v<T_>, int> = 0>
    void RandomFill(ColumnSelection<T_, Traits_> &selection, const T_ &minVal, const T_ &maxVal) {
        RandomFill(selection, minVal, maxVal, internal::DefaultGridRng());
    }

    /// Fills all cells in selected columns by sampling uniformly from choices using the given RNG.
    template<class T_, class Traits_, class URBG_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void RandomFill(ColumnSelection<T_, Traits_> &selection, const std::vector<T_> &choices, URBG_ &&rng) {
        for(auto col : selection) {
            internal::RandomFillChoicesImpl(col.begin(), col.end(), choices, rng);
        }
    }

    /// Fills all cells in selected columns by sampling uniformly from choices using the default RNG.
    template<class T_, class Traits_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void RandomFill(ColumnSelection<T_, Traits_> &selection, const std::vector<T_> &choices) {
        RandomFill(selection, choices, internal::DefaultGridRng());
    }

    /// Fills all cells in selected columns by sampling uniformly from an initializer list using the given RNG.
    template<class T_, class Traits_, class URBG_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void RandomFill(ColumnSelection<T_, Traits_> &selection, std::initializer_list<T_> choices, URBG_ &&rng) {
        std::vector<T_> vec(choices);
        RandomFill(selection, vec, rng);
    }

    /// Fills all cells in selected columns by sampling uniformly from an initializer list using the default RNG.
    template<class T_, class Traits_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void RandomFill(ColumnSelection<T_, Traits_> &selection, std::initializer_list<T_> choices) {
        std::vector<T_> vec(choices);
        RandomFill(selection, vec, internal::DefaultGridRng());
    }

    // =========================================================================
    // Shuffle
    // =========================================================================

    /// Randomly shuffles all elements in view using the given RNG.
    template<class T_, class Traits_, class URBG_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void Shuffle(GridView<T_, Traits_> view, URBG_ &&rng) {
        std::shuffle(view.begin(), view.end(), std::forward<URBG_>(rng));
    }

    /// Randomly shuffles all elements in view using the default thread-local RNG.
    template<class T_, class Traits_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void Shuffle(GridView<T_, Traits_> view) {
        Shuffle(view, internal::DefaultGridRng());
    }

    /// Randomly shuffles all elements in grid using the given RNG.
    template<class T_, class Traits_, class URBG_>
    void Shuffle(Grid<T_, Traits_> &grid, URBG_ &&rng) {
        // A continuous grid, shuffle underlying vector directly
        std::shuffle(grid.GetData().begin(), grid.GetData().end(), std::forward<URBG_>(rng));
    }

    /// Randomly shuffles all elements in grid using the default thread-local RNG.
    template<class T_, class Traits_>
    void Shuffle(Grid<T_, Traits_> &grid) {
        Shuffle(grid, internal::DefaultGridRng());
    }

    /// Randomly shuffles entire rows in a RowRange using Fisher-Yates and the given RNG.
    template<class T_, class Traits_, class URBG_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void Shuffle(const typename GridView<T_, Traits_>::RowRange &rows, URBG_ &&rng) {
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
    template<class T_, class Traits_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void Shuffle(const typename GridView<T_, Traits_>::RowRange &rows) {
        Shuffle<T_, Traits_>(rows, internal::DefaultGridRng());
    }

    /// Randomly shuffles entire columns in a ColumnRange using Fisher-Yates and the given RNG.
    template<class T_, class Traits_, class URBG_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void Shuffle(const typename GridView<T_, Traits_>::ColumnRange &columns, URBG_ &&rng) {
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
    template<class T_, class Traits_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void Shuffle(const typename GridView<T_, Traits_>::ColumnRange &columns) {
        Shuffle<T_, Traits_>(columns, internal::DefaultGridRng());
    }

    /// Randomly shuffles the values at the coordinates referenced by selection (unselected cells stay put).
    template<class T_, class Traits_, class URBG_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void Shuffle(GridSelection<T_, Traits_> &selection, URBG_ &&rng) {
        std::shuffle(selection.begin(), selection.end(), std::forward<URBG_>(rng));
    }

    /// Randomly shuffles the values at the coordinates referenced by a temporary selection.
    template<class T_, class Traits_, class URBG_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void Shuffle(GridSelection<T_, Traits_> &&selection, URBG_ &&rng) {
        std::shuffle(selection.begin(), selection.end(), std::forward<URBG_>(rng));
    }

    /// Randomly shuffles the values at the coordinates referenced by selection using the default RNG.
    template<class T_, class Traits_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void Shuffle(GridSelection<T_, Traits_> &selection) {
        Shuffle(selection, internal::DefaultGridRng());
    }

    /// Randomly shuffles the values at the coordinates referenced by a temporary selection using the default RNG.
    template<class T_, class Traits_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void Shuffle(GridSelection<T_, Traits_> &&selection) {
        Shuffle(selection, internal::DefaultGridRng());
    }

    /// Randomly shuffles the selected rows (swapping entire rows) using Fisher-Yates and the given RNG.
    template<class T_, class Traits_, class URBG_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void Shuffle(RowSelection<T_, Traits_> &selection, URBG_ &&rng) {
        const size_t count = selection.GetCount();
        if(count <= 1) {
            return;
        }
        using std::swap;
        for(size_t i = count - 1; i > 0; --i) {
            std::uniform_int_distribution<size_t> dist{0, i};
            const size_t j = dist(rng);
            if(i != j) {
                auto rowI = selection[i];
                auto rowJ = selection[j];
                const int w = rowI.GetWidth();
                for(int x = 0; x < w; ++x) {
                    swap(rowI(x, 0), rowJ(x, 0));
                }
            }
        }
    }

    /// Randomly shuffles the selected rows using the default RNG.
    template<class T_, class Traits_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void Shuffle(RowSelection<T_, Traits_> &selection) {
        Shuffle(selection, internal::DefaultGridRng());
    }

    /// Randomly shuffles the selected columns (swapping entire columns) using Fisher-Yates and the given RNG.
    template<class T_, class Traits_, class URBG_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void Shuffle(ColumnSelection<T_, Traits_> &selection, URBG_ &&rng) {
        const size_t count = selection.GetCount();
        if(count <= 1) {
            return;
        }
        using std::swap;
        for(size_t i = count - 1; i > 0; --i) {
            std::uniform_int_distribution<size_t> dist{0, i};
            const size_t j = dist(rng);
            if(i != j) {
                auto colI = selection[i];
                auto colJ = selection[j];
                const int h = colI.GetHeight();
                for(int y = 0; y < h; ++y) {
                    swap(colI(0, y), colJ(0, y));
                }
            }
        }
    }

    /// Randomly shuffles the selected columns using the default RNG.
    template<class T_, class Traits_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void Shuffle(ColumnSelection<T_, Traits_> &selection) {
        Shuffle(selection, internal::DefaultGridRng());
    }

    // =========================================================================
    // FloodFind / FloodFill
    // =========================================================================

    /// Finds the connected region containing start whose cells satisfy pred using iterative BFS.
    /// Supports predicates taking `(Point, const T&)` or `(const T&)`.
    /// Returns a GridSelection referencing the matched cells (empty if start is out of bounds or fails pred).
    template<class T_, class Traits_, class Pred_,
             std::enable_if_t<!std::is_same_v<std::decay_t<Pred_>, Connectivity>, int> = 0>
    GridSelection<T_, Traits_> FloodFind(GridView<T_, Traits_> view, Geometry::Point start, Pred_ &&pred,
                                         Connectivity connectivity = Traits_::DefaultConnectivity) {
        if(!view.IsInside(start) || !internal::InvokeCellPred(pred, start, view(start))) {
            // Start is out of bounds or rejected, return empty selection without allocating BFS buffers
            return GridSelection<T_, Traits_>(view.GetData(), view.GetSize(), view.GetStride());
        }

        const int w = view.GetWidth();
        const int h = view.GetHeight();
        std::vector<uint8_t> visited(size_t(w) * h, 0);
        std::vector<Geometry::Point> queue;
        queue.push_back(start);
        visited[size_t(start.Y) * w + start.X] = 1;

        const Geometry::Point origin = view.GetOrigin();
        size_t head = 0;
        while(head < queue.size()) {
            const Geometry::Point curr = queue[head++];
            int dirCount = 0;
            const auto *dirs = internal::GetNeighborOffsets(connectivity, curr, origin, dirCount);
            for(int i = 0; i < dirCount; ++i) {
                const Geometry::Point next{curr.X + dirs[i].X, curr.Y + dirs[i].Y};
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

        // Move BFS queue directly into the selection's point list without copying
        return GridSelection<T_, Traits_>(view.GetData(), view.GetSize(), view.GetStride(), std::move(queue));
    }

    /// Finds the connected region containing (x, y) whose cells satisfy pred using iterative BFS.
    template<class T_, class Traits_, class Pred_,
             std::enable_if_t<!std::is_same_v<std::decay_t<Pred_>, Connectivity>, int> = 0>
    GridSelection<T_, Traits_> FloodFind(GridView<T_, Traits_> view, int x, int y, Pred_ &&pred,
                                         Connectivity connectivity = Traits_::DefaultConnectivity) {
        return FloodFind(view, Geometry::Point{x, y}, std::forward<Pred_>(pred), connectivity);
    }

    /// Finds the connected region containing start whose cells equal the value at start.
    template<class T_, class Traits_>
    GridSelection<T_, Traits_> FloodFind(GridView<T_, Traits_> view, Geometry::Point start,
                                         Connectivity connectivity = Traits_::DefaultConnectivity) {
        if(!view.IsInside(start)) {
            return GridSelection<T_, Traits_>(view.GetData(), view.GetSize(), view.GetStride());
        }
        const std::remove_const_t<T_> target = view(start);
        return FloodFind(view, start, [&](const std::remove_const_t<T_> &v) { return v == target; }, connectivity);
    }

    /// Finds the connected region containing (x, y) whose cells equal the value at (x, y).
    template<class T_, class Traits_>
    GridSelection<T_, Traits_> FloodFind(GridView<T_, Traits_> view, int x, int y,
                                         Connectivity connectivity = Traits_::DefaultConnectivity) {
        return FloodFind(view, Geometry::Point{x, y}, connectivity);
    }

    /// Flood-fills the connected region containing start matching pred with newValue.
    /// Returns the number of filled cells. Safe when newValue matches existing values.
    template<class T_, class Traits_, class Pred_,
             std::enable_if_t<!std::is_const_v<T_> && !std::is_same_v<std::decay_t<Pred_>, Connectivity>, int> = 0>
    size_t FloodFill(GridView<T_, Traits_> view, Geometry::Point start, const std::remove_const_t<T_> &newValue,
                     Pred_ &&pred, Connectivity connectivity = Traits_::DefaultConnectivity) {
        auto region = FloodFind(view, start, std::forward<Pred_>(pred), connectivity);
        const size_t count = region.GetCount();
        region.Fill(newValue);
        return count;
    }

    /// Flood-fills the connected region containing (x, y) matching pred with newValue.
    template<class T_, class Traits_, class Pred_,
             std::enable_if_t<!std::is_const_v<T_> && !std::is_same_v<std::decay_t<Pred_>, Connectivity>, int> = 0>
    size_t FloodFill(GridView<T_, Traits_> view, int x, int y, const std::remove_const_t<T_> &newValue,
                     Pred_ &&pred, Connectivity connectivity = Traits_::DefaultConnectivity) {
        return FloodFill(view, Geometry::Point{x, y}, newValue, std::forward<Pred_>(pred), connectivity);
    }

    /// Flood-fills the connected region containing start with values equal to view(start).
    /// Returns the number of filled cells. Terminates cleanly when newValue == oldValue.
    template<class T_, class Traits_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    size_t FloodFill(GridView<T_, Traits_> view, Geometry::Point start, const std::remove_const_t<T_> &newValue,
                     Connectivity connectivity = Traits_::DefaultConnectivity) {
        auto region = FloodFind(view, start, connectivity);
        const size_t count = region.GetCount();
        region.Fill(newValue);
        return count;
    }

    /// Flood-fills the connected region containing (x, y) with values equal to view(x, y).
    template<class T_, class Traits_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    size_t FloodFill(GridView<T_, Traits_> view, int x, int y, const std::remove_const_t<T_> &newValue,
                     Connectivity connectivity = Traits_::DefaultConnectivity) {
        return FloodFill(view, Geometry::Point{x, y}, newValue, connectivity);
    }

    // =========================================================================
    // Shift / Rotate
    // =========================================================================

    template<class T_, class Traits_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void ShiftDown(GridView<T_, Traits_> view, int amount = 1,
                   const std::remove_const_t<T_> &fillValue = Traits_::EmptyValue());

    template<class T_, class Traits_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void ShiftRight(GridView<T_, Traits_> view, int amount = 1,
                    const std::remove_const_t<T_> &fillValue = Traits_::EmptyValue());

    template<class T_, class Traits_, class Fn_,
             std::enable_if_t<!std::is_const_v<T_> && internal::IsSlideCallback<Fn_, std::remove_const_t<T_>>::value, int> = 0>
    void ShiftDown(GridView<T_, Traits_> view, int amount, const std::remove_const_t<T_> &fillValue, Fn_ &&cb);

    template<class T_, class Traits_, class Fn_,
             std::enable_if_t<!std::is_const_v<T_> && internal::IsSlideCallback<Fn_, std::remove_const_t<T_>>::value, int> = 0>
    void ShiftRight(GridView<T_, Traits_> view, int amount, const std::remove_const_t<T_> &fillValue, Fn_ &&cb);

    /// Shifts all elements upward by amount rows, filling vacated bottom rows with fillValue.
    /// Negative amounts shift downward.
    template<class T_, class Traits_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void ShiftUp(GridView<T_, Traits_> view, int amount = 1,
                 const std::remove_const_t<T_> &fillValue = Traits_::EmptyValue()) {
        if(amount < 0) {
            ShiftDown(view, -amount, fillValue);
            return;
        }
        const int w = view.GetWidth();
        const int h = view.GetHeight();
        if(amount == 0 || w == 0 || h == 0) {
            return;
        }

        const std::remove_const_t<T_> fill = fillValue;
        if(amount >= h) {
            // Shift covers entire height, fill whole view directly
            view.Fill(fill);
            return;
        }

        for(int y = 0; y < h - amount; ++y) {
            for(int x = 0; x < w; ++x) {
                view(x, y) = std::move(view(x, y + amount));
            }
        }
        for(int y = h - amount; y < h; ++y) {
            for(int x = 0; x < w; ++x) {
                view(x, y) = fill;
            }
        }
    }

    /// Shifts all elements downward by amount rows, filling vacated top rows with fillValue.
    /// Negative amounts shift upward.
    template<class T_, class Traits_, std::enable_if_t<!std::is_const_v<T_>, int>>
    void ShiftDown(GridView<T_, Traits_> view, int amount,
                   const std::remove_const_t<T_> &fillValue) {
        if(amount < 0) {
            ShiftUp(view, -amount, fillValue);
            return;
        }
        const int w = view.GetWidth();
        const int h = view.GetHeight();
        if(amount == 0 || w == 0 || h == 0) {
            return;
        }

        const std::remove_const_t<T_> fill = fillValue;
        if(amount >= h) {
            // Shift covers entire height, fill whole view directly
            view.Fill(fill);
            return;
        }

        for(int y = h - 1; y >= amount; --y) {
            for(int x = 0; x < w; ++x) {
                view(x, y) = std::move(view(x, y - amount));
            }
        }
        for(int y = 0; y < amount; ++y) {
            for(int x = 0; x < w; ++x) {
                view(x, y) = fill;
            }
        }
    }

    /// Shifts all elements leftward by amount columns, filling vacated right columns with fillValue.
    /// Negative amounts shift rightward.
    template<class T_, class Traits_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void ShiftLeft(GridView<T_, Traits_> view, int amount = 1,
                   const std::remove_const_t<T_> &fillValue = Traits_::EmptyValue()) {
        if(amount < 0) {
            ShiftRight(view, -amount, fillValue);
            return;
        }
        const int w = view.GetWidth();
        const int h = view.GetHeight();
        if(amount == 0 || w == 0 || h == 0) {
            return;
        }

        const std::remove_const_t<T_> fill = fillValue;
        if(amount >= w) {
            // Shift covers entire width, fill whole view directly
            view.Fill(fill);
            return;
        }

        for(int y = 0; y < h; ++y) {
            for(int x = 0; x < w - amount; ++x) {
                view(x, y) = std::move(view(x + amount, y));
            }
            for(int x = w - amount; x < w; ++x) {
                view(x, y) = fill;
            }
        }
    }

    /// Shifts all elements rightward by amount columns, filling vacated left columns with fillValue.
    /// Negative amounts shift leftward.
    template<class T_, class Traits_, std::enable_if_t<!std::is_const_v<T_>, int>>
    void ShiftRight(GridView<T_, Traits_> view, int amount,
                    const std::remove_const_t<T_> &fillValue) {
        if(amount < 0) {
            ShiftLeft(view, -amount, fillValue);
            return;
        }
        const int w = view.GetWidth();
        const int h = view.GetHeight();
        if(amount == 0 || w == 0 || h == 0) {
            return;
        }

        const std::remove_const_t<T_> fill = fillValue;
        if(amount >= w) {
            // Shift covers entire width, fill whole view directly
            view.Fill(fill);
            return;
        }

        for(int y = 0; y < h; ++y) {
            for(int x = w - 1; x >= amount; --x) {
                view(x, y) = std::move(view(x - amount, y));
            }
            for(int x = 0; x < amount; ++x) {
                view(x, y) = fill;
            }
        }
    }

    /// Shifts all elements upward by amount rows invoking a per-cell slide callback.
    template<class T_, class Traits_, class Fn_,
             std::enable_if_t<!std::is_const_v<T_> && internal::IsSlideCallback<Fn_, std::remove_const_t<T_>>::value, int> = 0>
    void ShiftUp(GridView<T_, Traits_> view, int amount, const std::remove_const_t<T_> &fillValue, Fn_ &&cb) {
        if(amount < 0) {
            ShiftDown(view, -amount, fillValue, std::forward<Fn_>(cb));
            return;
        }
        const int w = view.GetWidth();
        const int h = view.GetHeight();
        if(amount == 0 || w == 0 || h == 0) {
            return;
        }
        const std::remove_const_t<T_> fill = fillValue;
        for(int x = 0; x < w; ++x) {
            int currentShift = amount;
            for(int y = 0; y < h; ++y) {
                if(currentShift <= 0) break;
                int res = internal::InvokeSlideCallback(cb, Geometry::Point{x, y}, view(x, y), currentShift);
                if(res < 0) break;
                currentShift = res;
                if(currentShift > 0) {
                    const int destY = y - currentShift;
                    if(destY >= 0 && destY < h) {
                        view(x, destY) = std::move(view(x, y));
                    }
                    view(x, y) = fill;
                }
            }
        }
    }

    /// Shifts all elements upward by amount rows invoking a per-cell slide callback (default fillValue).
    template<class T_, class Traits_, class Fn_,
             std::enable_if_t<!std::is_const_v<T_> && internal::IsSlideCallback<Fn_, std::remove_const_t<T_>>::value, int> = 0>
    void ShiftUp(GridView<T_, Traits_> view, int amount, Fn_ &&cb) {
        ShiftUp(view, amount, Traits_::EmptyValue(), std::forward<Fn_>(cb));
    }

    /// Shifts all elements downward by amount rows invoking a per-cell slide callback.
    template<class T_, class Traits_, class Fn_,
             std::enable_if_t<!std::is_const_v<T_> && internal::IsSlideCallback<Fn_, std::remove_const_t<T_>>::value, int>>
    void ShiftDown(GridView<T_, Traits_> view, int amount, const std::remove_const_t<T_> &fillValue, Fn_ &&cb) {
        if(amount < 0) {
            ShiftUp(view, -amount, fillValue, std::forward<Fn_>(cb));
            return;
        }
        const int w = view.GetWidth();
        const int h = view.GetHeight();
        if(amount == 0 || w == 0 || h == 0) {
            return;
        }
        const std::remove_const_t<T_> fill = fillValue;
        for(int x = 0; x < w; ++x) {
            int currentShift = amount;
            for(int y = h - 1; y >= 0; --y) {
                if(currentShift <= 0) break;
                int res = internal::InvokeSlideCallback(cb, Geometry::Point{x, y}, view(x, y), currentShift);
                if(res < 0) break;
                currentShift = res;
                if(currentShift > 0) {
                    const int destY = y + currentShift;
                    if(destY >= 0 && destY < h) {
                        view(x, destY) = std::move(view(x, y));
                    }
                    view(x, y) = fill;
                }
            }
        }
    }

    /// Shifts all elements downward by amount rows invoking a per-cell slide callback (default fillValue).
    template<class T_, class Traits_, class Fn_,
             std::enable_if_t<!std::is_const_v<T_> && internal::IsSlideCallback<Fn_, std::remove_const_t<T_>>::value, int> = 0>
    void ShiftDown(GridView<T_, Traits_> view, int amount, Fn_ &&cb) {
        ShiftDown(view, amount, Traits_::EmptyValue(), std::forward<Fn_>(cb));
    }

    /// Shifts all elements leftward by amount columns invoking a per-cell slide callback.
    template<class T_, class Traits_, class Fn_,
             std::enable_if_t<!std::is_const_v<T_> && internal::IsSlideCallback<Fn_, std::remove_const_t<T_>>::value, int> = 0>
    void ShiftLeft(GridView<T_, Traits_> view, int amount, const std::remove_const_t<T_> &fillValue, Fn_ &&cb) {
        if(amount < 0) {
            ShiftRight(view, -amount, fillValue, std::forward<Fn_>(cb));
            return;
        }
        const int w = view.GetWidth();
        const int h = view.GetHeight();
        if(amount == 0 || w == 0 || h == 0) {
            return;
        }
        const std::remove_const_t<T_> fill = fillValue;
        for(int y = 0; y < h; ++y) {
            int currentShift = amount;
            for(int x = 0; x < w; ++x) {
                if(currentShift <= 0) break;
                int res = internal::InvokeSlideCallback(cb, Geometry::Point{x, y}, view(x, y), currentShift);
                if(res < 0) break;
                currentShift = res;
                if(currentShift > 0) {
                    const int destX = x - currentShift;
                    if(destX >= 0 && destX < w) {
                        view(destX, y) = std::move(view(x, y));
                    }
                    view(x, y) = fill;
                }
            }
        }
    }

    /// Shifts all elements leftward by amount columns invoking a per-cell slide callback (default fillValue).
    template<class T_, class Traits_, class Fn_,
             std::enable_if_t<!std::is_const_v<T_> && internal::IsSlideCallback<Fn_, std::remove_const_t<T_>>::value, int> = 0>
    void ShiftLeft(GridView<T_, Traits_> view, int amount, Fn_ &&cb) {
        ShiftLeft(view, amount, Traits_::EmptyValue(), std::forward<Fn_>(cb));
    }

    /// Shifts all elements rightward by amount columns invoking a per-cell slide callback.
    template<class T_, class Traits_, class Fn_,
             std::enable_if_t<!std::is_const_v<T_> && internal::IsSlideCallback<Fn_, std::remove_const_t<T_>>::value, int>>
    void ShiftRight(GridView<T_, Traits_> view, int amount, const std::remove_const_t<T_> &fillValue, Fn_ &&cb) {
        if(amount < 0) {
            ShiftLeft(view, -amount, fillValue, std::forward<Fn_>(cb));
            return;
        }
        const int w = view.GetWidth();
        const int h = view.GetHeight();
        if(amount == 0 || w == 0 || h == 0) {
            return;
        }
        const std::remove_const_t<T_> fill = fillValue;
        for(int y = 0; y < h; ++y) {
            int currentShift = amount;
            for(int x = w - 1; x >= 0; --x) {
                if(currentShift <= 0) break;
                int res = internal::InvokeSlideCallback(cb, Geometry::Point{x, y}, view(x, y), currentShift);
                if(res < 0) break;
                currentShift = res;
                if(currentShift > 0) {
                    const int destX = x + currentShift;
                    if(destX >= 0 && destX < w) {
                        view(destX, y) = std::move(view(x, y));
                    }
                    view(x, y) = fill;
                }
            }
        }
    }

    /// Shifts all elements rightward by amount columns invoking a per-cell slide callback (default fillValue).
    template<class T_, class Traits_, class Fn_,
             std::enable_if_t<!std::is_const_v<T_> && internal::IsSlideCallback<Fn_, std::remove_const_t<T_>>::value, int> = 0>
    void ShiftRight(GridView<T_, Traits_> view, int amount, Fn_ &&cb) {
        ShiftRight(view, amount, Traits_::EmptyValue(), std::forward<Fn_>(cb));
    }

    /// Rotates all rows upward by amount with wrap-around (negative amounts rotate downward).
    template<class T_, class Traits_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void RotateUp(GridView<T_, Traits_> view, int amount = 1) {
        const int w = view.GetWidth();
        const int h = view.GetHeight();
        if(w == 0 || h <= 1) {
            return;
        }

        const int k = ((amount % h) + h) % h;
        if(k == 0) {
            // Full-cycle multiple, nothing to rotate
            return;
        }

        // Three-reversal rotation in place without temporary buffer
        for(int x = 0; x < w; ++x) {
            internal::ReverseColumnRange(view, x, 0, k);
            internal::ReverseColumnRange(view, x, k, h);
            internal::ReverseColumnRange(view, x, 0, h);
        }
    }

    /// Rotates all rows downward by amount with wrap-around (negative amounts rotate upward).
    template<class T_, class Traits_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void RotateDown(GridView<T_, Traits_> view, int amount = 1) {
        RotateUp(view, -amount);
    }

    /// Rotates all columns leftward by amount with wrap-around (negative amounts rotate rightward).
    template<class T_, class Traits_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void RotateLeft(GridView<T_, Traits_> view, int amount = 1) {
        const int w = view.GetWidth();
        const int h = view.GetHeight();
        if(h == 0 || w <= 1) {
            return;
        }

        const int k = ((amount % w) + w) % w;
        if(k == 0) {
            // Full-cycle multiple, nothing to rotate
            return;
        }

        // Three-reversal rotation in place without temporary buffer
        for(int y = 0; y < h; ++y) {
            internal::ReverseRowRange(view, y, 0, k);
            internal::ReverseRowRange(view, y, k, w);
            internal::ReverseRowRange(view, y, 0, w);
        }
    }

    /// Rotates all columns rightward by amount with wrap-around (negative amounts rotate leftward).
    template<class T_, class Traits_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void RotateRight(GridView<T_, Traits_> view, int amount = 1) {
        RotateLeft(view, -amount);
    }

    // =========================================================================
    // RemoveWithShift
    // =========================================================================

    /// Removes the specified rows in a single O(W*H) pass and shifts remaining rows in shift direction
    /// (Up or Down), filling vacated rows with fillValue.
    template<class T_, class Traits_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void RemoveRowsWithShift(GridView<T_, Traits_> view, std::vector<int> rows,
                             ShiftDirection shift = ShiftDirection::Down,
                             const std::remove_const_t<T_> &fillValue = Traits_::EmptyValue()) {
        ASSERT(shift == ShiftDirection::Down || shift == ShiftDirection::Up,
               "Row removal requires Up or Down shift direction");
        if(rows.empty()) {
            return;
        }

        const int w = view.GetWidth();
        const int h = view.GetHeight();
        for(int r : rows) {
            ASSERT(r >= 0 && r < h, "Row index out of bounds");
            (void)r;
        }
        if(w == 0 || h == 0) {
            return;
        }

        std::sort(rows.begin(), rows.end());
        rows.erase(std::unique(rows.begin(), rows.end()), rows.end());

        std::vector<uint8_t> removed(size_t(h), 0);
        for(int r : rows) {
            removed[size_t(r)] = 1;
        }

        const std::remove_const_t<T_> fill = fillValue;
        if(shift == ShiftDirection::Down) {
            int writeY = h - 1;
            for(int readY = h - 1; readY >= 0; --readY) {
                if(!removed[size_t(readY)]) {
                    // Skip self-move before the first removed row
                    if(readY != writeY) {
                        for(int x = 0; x < w; ++x) {
                            view(x, writeY) = std::move(view(x, readY));
                        }
                    }
                    --writeY;
                }
            }
            for(int y = 0; y <= writeY; ++y) {
                for(int x = 0; x < w; ++x) {
                    view(x, y) = fill;
                }
            }
        }
        else {
            int writeY = 0;
            for(int readY = 0; readY < h; ++readY) {
                if(!removed[size_t(readY)]) {
                    // Skip self-move before the first removed row
                    if(readY != writeY) {
                        for(int x = 0; x < w; ++x) {
                            view(x, writeY) = std::move(view(x, readY));
                        }
                    }
                    ++writeY;
                }
            }
            for(int y = writeY; y < h; ++y) {
                for(int x = 0; x < w; ++x) {
                    view(x, y) = fill;
                }
            }
        }
    }

    /// Removes a single row and shifts remaining rows in shift direction (Up or Down).
    template<class T_, class Traits_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void RemoveRowWithShift(GridView<T_, Traits_> view, int row,
                            ShiftDirection shift = ShiftDirection::Down,
                            const std::remove_const_t<T_> &fillValue = Traits_::EmptyValue()) {
        ASSERT(row >= 0 && row < view.GetHeight(), "Row index out of bounds");
        RemoveRowsWithShift(view, {row}, shift, fillValue);
    }

    /// Removes the specified columns in a single O(W*H) pass and shifts remaining columns in shift direction
    /// (Left or Right), filling vacated columns with fillValue.
    template<class T_, class Traits_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void RemoveColumnsWithShift(GridView<T_, Traits_> view, std::vector<int> columns,
                                ShiftDirection shift = ShiftDirection::Left,
                                const std::remove_const_t<T_> &fillValue = Traits_::EmptyValue()) {
        ASSERT(shift == ShiftDirection::Left || shift == ShiftDirection::Right,
               "Column removal requires Left or Right shift direction");
        if(columns.empty()) {
            return;
        }

        const int w = view.GetWidth();
        const int h = view.GetHeight();
        for(int c : columns) {
            ASSERT(c >= 0 && c < w, "Column index out of bounds");
            (void)c;
        }
        if(w == 0 || h == 0) {
            return;
        }

        std::sort(columns.begin(), columns.end());
        columns.erase(std::unique(columns.begin(), columns.end()), columns.end());

        std::vector<uint8_t> removed(size_t(w), 0);
        for(int c : columns) {
            removed[size_t(c)] = 1;
        }

        const std::remove_const_t<T_> fill = fillValue;
        if(shift == ShiftDirection::Left) {
            int writeX = 0;
            for(int readX = 0; readX < w; ++readX) {
                if(!removed[size_t(readX)]) {
                    // Skip self-move before the first removed column
                    if(readX != writeX) {
                        for(int y = 0; y < h; ++y) {
                            view(writeX, y) = std::move(view(readX, y));
                        }
                    }
                    ++writeX;
                }
            }
            for(int y = 0; y < h; ++y) {
                for(int x = writeX; x < w; ++x) {
                    view(x, y) = fill;
                }
            }
        }
        else {
            int writeX = w - 1;
            for(int readX = w - 1; readX >= 0; --readX) {
                if(!removed[size_t(readX)]) {
                    // Skip self-move before the first removed column
                    if(readX != writeX) {
                        for(int y = 0; y < h; ++y) {
                            view(writeX, y) = std::move(view(readX, y));
                        }
                    }
                    --writeX;
                }
            }
            for(int y = 0; y < h; ++y) {
                for(int x = 0; x <= writeX; ++x) {
                    view(x, y) = fill;
                }
            }
        }
    }

    /// Removes a single column and shifts remaining columns in shift direction (Left or Right).
    template<class T_, class Traits_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void RemoveColumnWithShift(GridView<T_, Traits_> view, int column,
                               ShiftDirection shift = ShiftDirection::Left,
                               const std::remove_const_t<T_> &fillValue = Traits_::EmptyValue()) {
        ASSERT(column >= 0 && column < view.GetWidth(), "Column index out of bounds");
        RemoveColumnsWithShift(view, {column}, shift, fillValue);
    }

    /// Removes all cells referenced by selection and compacts remaining cells in shift direction.
    /// Returns the number of unique cells removed.
    template<class T_, class Traits_, class O_, class OTraits_,
             std::enable_if_t<!std::is_const_v<T_> &&
                              std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>>, int> = 0>
    size_t RemoveWithShift(GridView<T_, Traits_> view, const GridSelection<O_, OTraits_> &selection,
                           ShiftDirection shift = ShiftDirection::Down,
                           const std::remove_const_t<T_> &fillValue = Traits_::EmptyValue()) {
        if(selection.IsEmpty() || view.GetTotalSize() == 0) {
            return 0;
        }

        ASSERT(selection.GetData() == view.GetData() && selection.GetStride() == view.GetStride(),
               "Selection must reference the same grid view");

        const int w = view.GetWidth();
        const int h = view.GetHeight();
        std::vector<uint8_t> mask(size_t(w) * h, 0);
        size_t removed = 0;
        for(const auto &pt : selection.GetPoints()) {
            if(view.IsInside(pt)) {
                const size_t idx = size_t(pt.Y) * w + pt.X;
                if(!mask[idx]) {
                    mask[idx] = 1;
                    ++removed;
                }
            }
        }

        return internal::CompactWithMask(view, mask, removed, shift, fillValue);
    }

    /// Removes all rows referenced by selection and shifts remaining rows in shift direction (Up or Down).
    template<class T_, class Traits_, class O_, class OTraits_,
             std::enable_if_t<!std::is_const_v<T_> &&
                              std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>>, int> = 0>
    void RemoveRowsWithShift(GridView<T_, Traits_> view, const RowSelection<O_, OTraits_> &selection,
                             ShiftDirection shift = ShiftDirection::Down,
                             const std::remove_const_t<T_> &fillValue = Traits_::EmptyValue()) {
        if(selection.IsEmpty()) {
            return;
        }
        ASSERT(selection.GetData() == view.GetData() && selection.GetStride() == view.GetStride(),
               "RowSelection must reference the same grid view");
        RemoveRowsWithShift(view, selection.GetIndices(), shift, fillValue);
    }

    /// Removes all columns referenced by selection and shifts remaining columns in shift direction (Left or Right).
    template<class T_, class Traits_, class O_, class OTraits_,
             std::enable_if_t<!std::is_const_v<T_> &&
                              std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>>, int> = 0>
    void RemoveColumnsWithShift(GridView<T_, Traits_> view, const ColumnSelection<O_, OTraits_> &selection,
                                ShiftDirection shift = ShiftDirection::Left,
                                const std::remove_const_t<T_> &fillValue = Traits_::EmptyValue()) {
        if(selection.IsEmpty()) {
            return;
        }
        ASSERT(selection.GetData() == view.GetData() && selection.GetStride() == view.GetStride(),
               "ColumnSelection must reference the same grid view");
        RemoveColumnsWithShift(view, selection.GetIndices(), shift, fillValue);
    }

    /// Removes all cells in rows referenced by RowSelection and compacts remaining cells in shift direction.
    /// Returns the number of unique cells removed.
    template<class T_, class Traits_, class O_, class OTraits_,
             std::enable_if_t<!std::is_const_v<T_> &&
                              std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>>, int> = 0>
    size_t RemoveWithShift(GridView<T_, Traits_> view, const RowSelection<O_, OTraits_> &selection,
                           ShiftDirection shift = ShiftDirection::Down,
                           const std::remove_const_t<T_> &fillValue = Traits_::EmptyValue()) {
        return RemoveWithShift(view, selection.ToGridSelection(), shift, fillValue);
    }

    /// Removes all cells in columns referenced by ColumnSelection and compacts remaining cells in shift direction.
    /// Returns the number of unique cells removed.
    template<class T_, class Traits_, class O_, class OTraits_,
             std::enable_if_t<!std::is_const_v<T_> &&
                              std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>>, int> = 0>
    size_t RemoveWithShift(GridView<T_, Traits_> view, const ColumnSelection<O_, OTraits_> &selection,
                           ShiftDirection shift = ShiftDirection::Left,
                           const std::remove_const_t<T_> &fillValue = Traits_::EmptyValue()) {
        return RemoveWithShift(view, selection.ToGridSelection(), shift, fillValue);
    }

    /// Removes all cells matching pred (accepting `(Point, const T&)` or `(const T&)`) and shifts
    /// remaining cells in shift direction. Returns the number of removed cells.
    template<class T_, class Traits_, class Pred_,
             std::enable_if_t<!std::is_const_v<T_> &&
                              !internal::IsGridSelection<std::decay_t<Pred_>>::value &&
                              !internal::IsRowSelection<std::decay_t<Pred_>>::value &&
                              !internal::IsColumnSelection<std::decay_t<Pred_>>::value &&
                              (std::is_invocable_r_v<bool, Pred_ &, Geometry::Point, const std::remove_const_t<T_> &> ||
                               std::is_invocable_r_v<bool, Pred_ &, const std::remove_const_t<T_> &>), int> = 0>
    size_t RemoveWithShift(GridView<T_, Traits_> view, Pred_ &&pred,
                           ShiftDirection shift = ShiftDirection::Down,
                           const std::remove_const_t<T_> &fillValue = Traits_::EmptyValue()) {
        const int w = view.GetWidth();
        const int h = view.GetHeight();
        if(w == 0 || h == 0) {
            return 0;
        }

        std::vector<uint8_t> mask(size_t(w) * h, 0);
        size_t removed = 0;
        for(int y = 0; y < h; ++y) {
            for(int x = 0; x < w; ++x) {
                if(internal::InvokeCellPred(pred, Geometry::Point{x, y}, view(x, y))) {
                    mask[size_t(y) * w + x] = 1;
                    ++removed;
                }
            }
        }

        return internal::CompactWithMask(view, mask, removed, shift, fillValue);
    }

    /// Removes all cells equal to valueToRemove and shifts remaining cells in shift direction.
    /// Returns the number of removed cells.
    template<class T_, class Traits_, class Val_,
             std::enable_if_t<!std::is_const_v<T_> &&
                              !internal::IsGridSelection<std::decay_t<Val_>>::value &&
                              !internal::IsRowSelection<std::decay_t<Val_>>::value &&
                              !internal::IsColumnSelection<std::decay_t<Val_>>::value &&
                              !std::is_invocable_v<Val_ &, Geometry::Point, const std::remove_const_t<T_> &> &&
                              !std::is_invocable_v<Val_ &, const std::remove_const_t<T_> &> &&
                              std::is_convertible_v<const Val_ &, std::remove_const_t<T_>>, int> = 0>
    size_t RemoveWithShift(GridView<T_, Traits_> view, const Val_ &valueToRemove,
                           ShiftDirection shift = ShiftDirection::Down,
                           const std::remove_const_t<T_> &fillValue = Traits_::EmptyValue()) {
        const std::remove_const_t<T_> target = valueToRemove;
        return RemoveWithShift(view, [&](const std::remove_const_t<T_> &v) { return v == target; }, shift, fillValue);
    }

    // ---- Callback overloads for RemoveRow(s)WithShift / RemoveColumn(s)WithShift / RemoveWithShift ----

    template<class T_, class Traits_, class Fn_,
             std::enable_if_t<!std::is_const_v<T_> && internal::IsSlideCallback<Fn_, std::remove_const_t<T_>>::value, int> = 0>
    void RemoveRowsWithShift(GridView<T_, Traits_> view, std::vector<int> rows,
                             ShiftDirection shift, const std::remove_const_t<T_> &fillValue, Fn_ &&cb) {
        ASSERT(shift == ShiftDirection::Down || shift == ShiftDirection::Up,
               "Row removal requires Up or Down shift direction");
        if(rows.empty() || view.GetTotalSize() == 0) {
            return;
        }
        const int w = view.GetWidth();
        const int h = view.GetHeight();
        std::vector<uint8_t> mask(size_t(w) * h, 0);
        size_t removed = 0;
        for(int r : rows) {
            ASSERT(r >= 0 && r < h, "Row index out of bounds");
            for(int x = 0; x < w; ++x) {
                const size_t idx = size_t(r) * w + x;
                if(!mask[idx]) {
                    mask[idx] = 1;
                    ++removed;
                }
            }
        }
        internal::CompactWithMaskCallback(view, mask, removed, shift, fillValue, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_, class Fn_,
             std::enable_if_t<!std::is_const_v<T_> && internal::IsSlideCallback<Fn_, std::remove_const_t<T_>>::value, int> = 0>
    void RemoveRowsWithShift(GridView<T_, Traits_> view, std::vector<int> rows,
                             ShiftDirection shift, Fn_ &&cb) {
        RemoveRowsWithShift(view, std::move(rows), shift, Traits_::EmptyValue(), std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_, class Fn_,
             std::enable_if_t<!std::is_const_v<T_> && internal::IsSlideCallback<Fn_, std::remove_const_t<T_>>::value, int> = 0>
    void RemoveRowWithShift(GridView<T_, Traits_> view, int row,
                            ShiftDirection shift, const std::remove_const_t<T_> &fillValue, Fn_ &&cb) {
        ASSERT(row >= 0 && row < view.GetHeight(), "Row index out of bounds");
        RemoveRowsWithShift(view, {row}, shift, fillValue, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_, class Fn_,
             std::enable_if_t<!std::is_const_v<T_> && internal::IsSlideCallback<Fn_, std::remove_const_t<T_>>::value, int> = 0>
    void RemoveRowWithShift(GridView<T_, Traits_> view, int row,
                            ShiftDirection shift, Fn_ &&cb) {
        RemoveRowWithShift(view, row, shift, Traits_::EmptyValue(), std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_, class O_, class OTraits_, class Fn_,
             std::enable_if_t<!std::is_const_v<T_> &&
                              std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>> &&
                              internal::IsSlideCallback<Fn_, std::remove_const_t<T_>>::value, int> = 0>
    void RemoveRowsWithShift(GridView<T_, Traits_> view, const RowSelection<O_, OTraits_> &selection,
                             ShiftDirection shift, const std::remove_const_t<T_> &fillValue, Fn_ &&cb) {
        if(selection.IsEmpty()) return;
        ASSERT(selection.GetData() == view.GetData() && selection.GetStride() == view.GetStride(),
               "RowSelection must reference the same grid view");
        RemoveRowsWithShift(view, selection.GetIndices(), shift, fillValue, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_, class O_, class OTraits_, class Fn_,
             std::enable_if_t<!std::is_const_v<T_> &&
                              std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>> &&
                              internal::IsSlideCallback<Fn_, std::remove_const_t<T_>>::value, int> = 0>
    void RemoveRowsWithShift(GridView<T_, Traits_> view, const RowSelection<O_, OTraits_> &selection,
                             ShiftDirection shift, Fn_ &&cb) {
        RemoveRowsWithShift(view, selection, shift, Traits_::EmptyValue(), std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_, class Fn_,
             std::enable_if_t<!std::is_const_v<T_> && internal::IsSlideCallback<Fn_, std::remove_const_t<T_>>::value, int> = 0>
    void RemoveColumnsWithShift(GridView<T_, Traits_> view, std::vector<int> columns,
                                ShiftDirection shift, const std::remove_const_t<T_> &fillValue, Fn_ &&cb) {
        ASSERT(shift == ShiftDirection::Left || shift == ShiftDirection::Right,
               "Column removal requires Left or Right shift direction");
        if(columns.empty() || view.GetTotalSize() == 0) {
            return;
        }
        const int w = view.GetWidth();
        const int h = view.GetHeight();
        std::vector<uint8_t> mask(size_t(w) * h, 0);
        size_t removed = 0;
        for(int c : columns) {
            ASSERT(c >= 0 && c < w, "Column index out of bounds");
            for(int y = 0; y < h; ++y) {
                const size_t idx = size_t(y) * w + c;
                if(!mask[idx]) {
                    mask[idx] = 1;
                    ++removed;
                }
            }
        }
        internal::CompactWithMaskCallback(view, mask, removed, shift, fillValue, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_, class Fn_,
             std::enable_if_t<!std::is_const_v<T_> && internal::IsSlideCallback<Fn_, std::remove_const_t<T_>>::value, int> = 0>
    void RemoveColumnsWithShift(GridView<T_, Traits_> view, std::vector<int> columns,
                                ShiftDirection shift, Fn_ &&cb) {
        RemoveColumnsWithShift(view, std::move(columns), shift, Traits_::EmptyValue(), std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_, class Fn_,
             std::enable_if_t<!std::is_const_v<T_> && internal::IsSlideCallback<Fn_, std::remove_const_t<T_>>::value, int> = 0>
    void RemoveColumnWithShift(GridView<T_, Traits_> view, int column,
                               ShiftDirection shift, const std::remove_const_t<T_> &fillValue, Fn_ &&cb) {
        ASSERT(column >= 0 && column < view.GetWidth(), "Column index out of bounds");
        RemoveColumnsWithShift(view, {column}, shift, fillValue, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_, class Fn_,
             std::enable_if_t<!std::is_const_v<T_> && internal::IsSlideCallback<Fn_, std::remove_const_t<T_>>::value, int> = 0>
    void RemoveColumnWithShift(GridView<T_, Traits_> view, int column,
                               ShiftDirection shift, Fn_ &&cb) {
        RemoveColumnWithShift(view, column, shift, Traits_::EmptyValue(), std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_, class O_, class OTraits_, class Fn_,
             std::enable_if_t<!std::is_const_v<T_> &&
                              std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>> &&
                              internal::IsSlideCallback<Fn_, std::remove_const_t<T_>>::value, int> = 0>
    void RemoveColumnsWithShift(GridView<T_, Traits_> view, const ColumnSelection<O_, OTraits_> &selection,
                                ShiftDirection shift, const std::remove_const_t<T_> &fillValue, Fn_ &&cb) {
        if(selection.IsEmpty()) return;
        ASSERT(selection.GetData() == view.GetData() && selection.GetStride() == view.GetStride(),
               "ColumnSelection must reference the same grid view");
        RemoveColumnsWithShift(view, selection.GetIndices(), shift, fillValue, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_, class O_, class OTraits_, class Fn_,
             std::enable_if_t<!std::is_const_v<T_> &&
                              std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>> &&
                              internal::IsSlideCallback<Fn_, std::remove_const_t<T_>>::value, int> = 0>
    void RemoveColumnsWithShift(GridView<T_, Traits_> view, const ColumnSelection<O_, OTraits_> &selection,
                                ShiftDirection shift, Fn_ &&cb) {
        RemoveColumnsWithShift(view, selection, shift, Traits_::EmptyValue(), std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_, class O_, class OTraits_, class Fn_,
             std::enable_if_t<!std::is_const_v<T_> &&
                              std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>> &&
                              internal::IsSlideCallback<Fn_, std::remove_const_t<T_>>::value, int> = 0>
    size_t RemoveWithShift(GridView<T_, Traits_> view, const GridSelection<O_, OTraits_> &selection,
                           ShiftDirection shift, const std::remove_const_t<T_> &fillValue, Fn_ &&cb) {
        if(selection.IsEmpty() || view.GetTotalSize() == 0) {
            return 0;
        }
        ASSERT(selection.GetData() == view.GetData() && selection.GetStride() == view.GetStride(),
               "Selection must reference the same grid view");
        const int w = view.GetWidth();
        const int h = view.GetHeight();
        std::vector<uint8_t> mask(size_t(w) * h, 0);
        size_t removed = 0;
        for(const auto &pt : selection.GetPoints()) {
            if(view.IsInside(pt)) {
                const size_t idx = size_t(pt.Y) * w + pt.X;
                if(!mask[idx]) {
                    mask[idx] = 1;
                    ++removed;
                }
            }
        }
        return internal::CompactWithMaskCallback(view, mask, removed, shift, fillValue, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_, class O_, class OTraits_, class Fn_,
             std::enable_if_t<!std::is_const_v<T_> &&
                              std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>> &&
                              internal::IsSlideCallback<Fn_, std::remove_const_t<T_>>::value, int> = 0>
    size_t RemoveWithShift(GridView<T_, Traits_> view, const GridSelection<O_, OTraits_> &selection,
                           ShiftDirection shift, Fn_ &&cb) {
        return RemoveWithShift(view, selection, shift, Traits_::EmptyValue(), std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_, class O_, class OTraits_, class Fn_,
             std::enable_if_t<!std::is_const_v<T_> &&
                              std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>> &&
                              internal::IsSlideCallback<Fn_, std::remove_const_t<T_>>::value, int> = 0>
    size_t RemoveWithShift(GridView<T_, Traits_> view, const RowSelection<O_, OTraits_> &selection,
                           ShiftDirection shift, const std::remove_const_t<T_> &fillValue, Fn_ &&cb) {
        return RemoveWithShift(view, selection.ToGridSelection(), shift, fillValue, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_, class O_, class OTraits_, class Fn_,
             std::enable_if_t<!std::is_const_v<T_> &&
                              std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>> &&
                              internal::IsSlideCallback<Fn_, std::remove_const_t<T_>>::value, int> = 0>
    size_t RemoveWithShift(GridView<T_, Traits_> view, const RowSelection<O_, OTraits_> &selection,
                           ShiftDirection shift, Fn_ &&cb) {
        return RemoveWithShift(view, selection.ToGridSelection(), shift, Traits_::EmptyValue(), std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_, class O_, class OTraits_, class Fn_,
             std::enable_if_t<!std::is_const_v<T_> &&
                              std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>> &&
                              internal::IsSlideCallback<Fn_, std::remove_const_t<T_>>::value, int> = 0>
    size_t RemoveWithShift(GridView<T_, Traits_> view, const ColumnSelection<O_, OTraits_> &selection,
                           ShiftDirection shift, const std::remove_const_t<T_> &fillValue, Fn_ &&cb) {
        return RemoveWithShift(view, selection.ToGridSelection(), shift, fillValue, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_, class O_, class OTraits_, class Fn_,
             std::enable_if_t<!std::is_const_v<T_> &&
                              std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>> &&
                              internal::IsSlideCallback<Fn_, std::remove_const_t<T_>>::value, int> = 0>
    size_t RemoveWithShift(GridView<T_, Traits_> view, const ColumnSelection<O_, OTraits_> &selection,
                           ShiftDirection shift, Fn_ &&cb) {
        return RemoveWithShift(view, selection.ToGridSelection(), shift, Traits_::EmptyValue(), std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_, class Pred_, class Fn_,
             std::enable_if_t<!std::is_const_v<T_> &&
                              !internal::IsGridSelection<std::decay_t<Pred_>>::value &&
                              !internal::IsRowSelection<std::decay_t<Pred_>>::value &&
                              !internal::IsColumnSelection<std::decay_t<Pred_>>::value &&
                              (std::is_invocable_r_v<bool, Pred_ &, Geometry::Point, const std::remove_const_t<T_> &> ||
                               std::is_invocable_r_v<bool, Pred_ &, const std::remove_const_t<T_> &>) &&
                              internal::IsSlideCallback<Fn_, std::remove_const_t<T_>>::value, int> = 0>
    size_t RemoveWithShift(GridView<T_, Traits_> view, Pred_ &&pred,
                           ShiftDirection shift, const std::remove_const_t<T_> &fillValue, Fn_ &&cb) {
        const int w = view.GetWidth();
        const int h = view.GetHeight();
        if(w == 0 || h == 0) {
            return 0;
        }
        std::vector<uint8_t> mask(size_t(w) * h, 0);
        size_t removed = 0;
        for(int y = 0; y < h; ++y) {
            for(int x = 0; x < w; ++x) {
                if(internal::InvokeCellPred(pred, Geometry::Point{x, y}, view(x, y))) {
                    mask[size_t(y) * w + x] = 1;
                    ++removed;
                }
            }
        }
        return internal::CompactWithMaskCallback(view, mask, removed, shift, fillValue, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_, class Pred_, class Fn_,
             std::enable_if_t<!std::is_const_v<T_> &&
                              !internal::IsGridSelection<std::decay_t<Pred_>>::value &&
                              !internal::IsRowSelection<std::decay_t<Pred_>>::value &&
                              !internal::IsColumnSelection<std::decay_t<Pred_>>::value &&
                              (std::is_invocable_r_v<bool, Pred_ &, Geometry::Point, const std::remove_const_t<T_> &> ||
                               std::is_invocable_r_v<bool, Pred_ &, const std::remove_const_t<T_> &>) &&
                              internal::IsSlideCallback<Fn_, std::remove_const_t<T_>>::value, int> = 0>
    size_t RemoveWithShift(GridView<T_, Traits_> view, Pred_ &&pred,
                           ShiftDirection shift, Fn_ &&cb) {
        return RemoveWithShift(view, std::forward<Pred_>(pred), shift, Traits_::EmptyValue(), std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_, class Val_, class Fn_,
             std::enable_if_t<!std::is_const_v<T_> &&
                              !internal::IsGridSelection<std::decay_t<Val_>>::value &&
                              !internal::IsRowSelection<std::decay_t<Val_>>::value &&
                              !internal::IsColumnSelection<std::decay_t<Val_>>::value &&
                              !std::is_invocable_v<Val_ &, Geometry::Point, const std::remove_const_t<T_> &> &&
                              !std::is_invocable_v<Val_ &, const std::remove_const_t<T_> &> &&
                              std::is_convertible_v<const Val_ &, std::remove_const_t<T_>> &&
                              internal::IsSlideCallback<Fn_, std::remove_const_t<T_>>::value, int> = 0>
    size_t RemoveWithShift(GridView<T_, Traits_> view, const Val_ &valueToRemove,
                           ShiftDirection shift, const std::remove_const_t<T_> &fillValue, Fn_ &&cb) {
        const std::remove_const_t<T_> target = valueToRemove;
        return RemoveWithShift(view, [&](const std::remove_const_t<T_> &v) { return v == target; }, shift, fillValue, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_, class Val_, class Fn_,
             std::enable_if_t<!std::is_const_v<T_> &&
                              !internal::IsGridSelection<std::decay_t<Val_>>::value &&
                              !internal::IsRowSelection<std::decay_t<Val_>>::value &&
                              !internal::IsColumnSelection<std::decay_t<Val_>>::value &&
                              !std::is_invocable_v<Val_ &, Geometry::Point, const std::remove_const_t<T_> &> &&
                              !std::is_invocable_v<Val_ &, const std::remove_const_t<T_> &> &&
                              std::is_convertible_v<const Val_ &, std::remove_const_t<T_>> &&
                              internal::IsSlideCallback<Fn_, std::remove_const_t<T_>>::value, int> = 0>
    size_t RemoveWithShift(GridView<T_, Traits_> view, const Val_ &valueToRemove,
                           ShiftDirection shift, Fn_ &&cb) {
        return RemoveWithShift(view, valueToRemove, shift, Traits_::EmptyValue(), std::forward<Fn_>(cb));
    }

    // =========================================================================
    // Inline Member Forwarder Definitions
    // =========================================================================

    template<class T_, class Traits_>
    template<class Fn_>
    void GridSelection<T_, Traits_>::ForEach(Fn_ &&fn) {
        Containers::ForEach(*this, std::forward<Fn_>(fn));
    }

    template<class T_, class Traits_>
    template<class Fn_>
    void GridSelection<T_, Traits_>::ForEach(Fn_ &&fn) const {
        Containers::ForEach(*this, std::forward<Fn_>(fn));
    }

    template<class T_, class Traits_>
    template<class Fn_, class U_, std::enable_if_t<std::is_constructible_v<bool, const std::remove_const_t<U_> &>, int>>
    void GridSelection<T_, Traits_>::ForEachTrue(Fn_ &&fn) {
        Containers::ForEachTrue(*this, std::forward<Fn_>(fn));
    }

    template<class T_, class Traits_>
    template<class Fn_, class U_, std::enable_if_t<std::is_constructible_v<bool, const std::remove_const_t<U_> &>, int>>
    void GridSelection<T_, Traits_>::ForEachTrue(Fn_ &&fn) const {
        Containers::ForEachTrue(*this, std::forward<Fn_>(fn));
    }

    template<class T_, class Traits_>
    template<class Fn_>
    void RowSelection<T_, Traits_>::ForEach(Fn_ &&fn) {
        Containers::ForEach(*this, std::forward<Fn_>(fn));
    }

    template<class T_, class Traits_>
    template<class Fn_>
    void RowSelection<T_, Traits_>::ForEach(Fn_ &&fn) const {
        Containers::ForEach(*this, std::forward<Fn_>(fn));
    }

    template<class T_, class Traits_>
    template<class Fn_, class U_, std::enable_if_t<std::is_constructible_v<bool, const std::remove_const_t<U_> &>, int>>
    void RowSelection<T_, Traits_>::ForEachTrue(Fn_ &&fn) {
        Containers::ForEachTrue(*this, std::forward<Fn_>(fn));
    }

    template<class T_, class Traits_>
    template<class Fn_, class U_, std::enable_if_t<std::is_constructible_v<bool, const std::remove_const_t<U_> &>, int>>
    void RowSelection<T_, Traits_>::ForEachTrue(Fn_ &&fn) const {
        Containers::ForEachTrue(*this, std::forward<Fn_>(fn));
    }

    template<class T_, class Traits_>
    template<class URBG_, class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void RowSelection<T_, Traits_>::Shuffle(URBG_ &&rng) {
        Containers::Shuffle(*this, std::forward<URBG_>(rng));
    }

    template<class T_, class Traits_>
    template<class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void RowSelection<T_, Traits_>::Shuffle() {
        Containers::Shuffle(*this);
    }

    template<class T_, class Traits_>
    template<class... Args_, class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void RowSelection<T_, Traits_>::RandomFill(Args_ &&...args) {
        Containers::RandomFill(*this, std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class URBG_, class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void RowSelection<T_, Traits_>::RandomFill(std::initializer_list<RawType> choices, URBG_ &&rng) {
        Containers::RandomFill(*this, choices, std::forward<URBG_>(rng));
    }

    template<class T_, class Traits_>
    template<class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void RowSelection<T_, Traits_>::RandomFill(std::initializer_list<RawType> choices) {
        Containers::RandomFill(*this, choices);
    }

    template<class T_, class Traits_>
    template<class Fn_>
    void ColumnSelection<T_, Traits_>::ForEach(Fn_ &&fn) {
        Containers::ForEach(*this, std::forward<Fn_>(fn));
    }

    template<class T_, class Traits_>
    template<class Fn_>
    void ColumnSelection<T_, Traits_>::ForEach(Fn_ &&fn) const {
        Containers::ForEach(*this, std::forward<Fn_>(fn));
    }

    template<class T_, class Traits_>
    template<class Fn_, class U_, std::enable_if_t<std::is_constructible_v<bool, const std::remove_const_t<U_> &>, int>>
    void ColumnSelection<T_, Traits_>::ForEachTrue(Fn_ &&fn) {
        Containers::ForEachTrue(*this, std::forward<Fn_>(fn));
    }

    template<class T_, class Traits_>
    template<class Fn_, class U_, std::enable_if_t<std::is_constructible_v<bool, const std::remove_const_t<U_> &>, int>>
    void ColumnSelection<T_, Traits_>::ForEachTrue(Fn_ &&fn) const {
        Containers::ForEachTrue(*this, std::forward<Fn_>(fn));
    }

    template<class T_, class Traits_>
    template<class URBG_, class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void ColumnSelection<T_, Traits_>::Shuffle(URBG_ &&rng) {
        Containers::Shuffle(*this, std::forward<URBG_>(rng));
    }

    template<class T_, class Traits_>
    template<class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void ColumnSelection<T_, Traits_>::Shuffle() {
        Containers::Shuffle(*this);
    }

    template<class T_, class Traits_>
    template<class... Args_, class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void ColumnSelection<T_, Traits_>::RandomFill(Args_ &&...args) {
        Containers::RandomFill(*this, std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class URBG_, class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void ColumnSelection<T_, Traits_>::RandomFill(std::initializer_list<RawType> choices, URBG_ &&rng) {
        Containers::RandomFill(*this, choices, std::forward<URBG_>(rng));
    }

    template<class T_, class Traits_>
    template<class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void ColumnSelection<T_, Traits_>::RandomFill(std::initializer_list<RawType> choices) {
        Containers::RandomFill(*this, choices);
    }

    template<class T_, class Traits_>
    template<class URBG_, class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridSelection<T_, Traits_>::Shuffle(URBG_ &&rng) {
        Containers::Shuffle(*this, std::forward<URBG_>(rng));
    }

    template<class T_, class Traits_>
    template<class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridSelection<T_, Traits_>::Shuffle() {
        Containers::Shuffle(*this);
    }

    template<class T_, class Traits_>
    template<class URBG_, class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridView<T_, Traits_>::RowRange::Shuffle(URBG_ &&rng) const {
        Containers::Shuffle<T_, Traits_>(*this, std::forward<URBG_>(rng));
    }

    template<class T_, class Traits_>
    template<class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridView<T_, Traits_>::RowRange::Shuffle() const {
        Containers::Shuffle<T_, Traits_>(*this);
    }

    template<class T_, class Traits_>
    template<class URBG_, class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridView<T_, Traits_>::ColumnRange::Shuffle(URBG_ &&rng) const {
        Containers::Shuffle<T_, Traits_>(*this, std::forward<URBG_>(rng));
    }

    template<class T_, class Traits_>
    template<class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridView<T_, Traits_>::ColumnRange::Shuffle() const {
        Containers::Shuffle<T_, Traits_>(*this);
    }

    template<class T_, class Traits_>
    template<class Fn_>
    void GridView<T_, Traits_>::ForEach(Fn_ &&fn) {
        Containers::ForEach(*this, std::forward<Fn_>(fn));
    }

    template<class T_, class Traits_>
    template<class Fn_>
    void GridView<T_, Traits_>::ForEach(Fn_ &&fn) const {
        Containers::ForEach(GridView<const T_, Traits_>(data, size, stride, origin), std::forward<Fn_>(fn));
    }

    template<class T_, class Traits_>
    template<class Fn_, class U_, std::enable_if_t<std::is_constructible_v<bool, const std::remove_const_t<U_> &>, int>>
    void GridView<T_, Traits_>::ForEachTrue(Fn_ &&fn) {
        Containers::ForEachTrue(*this, std::forward<Fn_>(fn));
    }

    template<class T_, class Traits_>
    template<class Fn_, class U_, std::enable_if_t<std::is_constructible_v<bool, const std::remove_const_t<U_> &>, int>>
    void GridView<T_, Traits_>::ForEachTrue(Fn_ &&fn) const {
        Containers::ForEachTrue(GridView<const T_, Traits_>(data, size, stride, origin), std::forward<Fn_>(fn));
    }

    template<class T_, class Traits_>
    template<class URBG_, class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridView<T_, Traits_>::Shuffle(URBG_ &&rng) {
        Containers::Shuffle(*this, std::forward<URBG_>(rng));
    }

    template<class T_, class Traits_>
    template<class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridView<T_, Traits_>::Shuffle() {
        Containers::Shuffle(*this);
    }

    template<class T_, class Traits_>
    template<class Fn_>
    void Grid<T_, Traits_>::ForEach(Fn_ &&fn) {
        Containers::ForEach(*this, std::forward<Fn_>(fn));
    }

    template<class T_, class Traits_>
    template<class Fn_>
    void Grid<T_, Traits_>::ForEach(Fn_ &&fn) const {
        Containers::ForEach(*this, std::forward<Fn_>(fn));
    }

    template<class T_, class Traits_>
    template<class Fn_, class U_, std::enable_if_t<std::is_constructible_v<bool, const std::remove_const_t<U_> &>, int>>
    void Grid<T_, Traits_>::ForEachTrue(Fn_ &&fn) {
        Containers::ForEachTrue(*this, std::forward<Fn_>(fn));
    }

    template<class T_, class Traits_>
    template<class Fn_, class U_, std::enable_if_t<std::is_constructible_v<bool, const std::remove_const_t<U_> &>, int>>
    void Grid<T_, Traits_>::ForEachTrue(Fn_ &&fn) const {
        Containers::ForEachTrue(*this, std::forward<Fn_>(fn));
    }

    template<class T_, class Traits_>
    template<class URBG_>
    void Grid<T_, Traits_>::Shuffle(URBG_ &&rng) {
        Containers::Shuffle(*this, std::forward<URBG_>(rng));
    }

    template<class T_, class Traits_>
    void Grid<T_, Traits_>::Shuffle() {
        Containers::Shuffle(*this);
    }

    template<class T_, class Traits_>
    template<class... Args_, class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridSelection<T_, Traits_>::RandomFill(Args_ &&...args) {
        Containers::RandomFill(*this, std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class URBG_, class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridSelection<T_, Traits_>::RandomFill(std::initializer_list<RawType> choices, URBG_ &&rng) {
        Containers::RandomFill(*this, choices, std::forward<URBG_>(rng));
    }

    template<class T_, class Traits_>
    template<class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridSelection<T_, Traits_>::RandomFill(std::initializer_list<RawType> choices) {
        Containers::RandomFill(*this, choices);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    RowSelection<T_, Traits_> GridView<T_, Traits_>::FindRows(Args_ &&...args) {
        return Containers::FindRows(*this, std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    RowSelection<const T_, Traits_> GridView<T_, Traits_>::FindRows(Args_ &&...args) const {
        return Containers::FindRows(GridView<const T_, Traits_>(data, size, stride, origin), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    ColumnSelection<T_, Traits_> GridView<T_, Traits_>::FindColumns(Args_ &&...args) {
        return Containers::FindColumns(*this, std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    ColumnSelection<const T_, Traits_> GridView<T_, Traits_>::FindColumns(Args_ &&...args) const {
        return Containers::FindColumns(GridView<const T_, Traits_>(data, size, stride, origin), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_, class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridView<T_, Traits_>::RandomFill(Args_ &&...args) {
        Containers::RandomFill(*this, std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class URBG_, class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridView<T_, Traits_>::RandomFill(std::initializer_list<std::remove_const_t<T_>> choices, URBG_ &&rng) {
        Containers::RandomFill(*this, choices, std::forward<URBG_>(rng));
    }

    template<class T_, class Traits_>
    template<class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridView<T_, Traits_>::RandomFill(std::initializer_list<std::remove_const_t<T_>> choices) {
        Containers::RandomFill(*this, choices);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    RowSelection<T_, Traits_> Grid<T_, Traits_>::FindRows(Args_ &&...args) {
        return Containers::FindRows(GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    RowSelection<const T_, Traits_> Grid<T_, Traits_>::FindRows(Args_ &&...args) const {
        return Containers::FindRows(GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    ColumnSelection<T_, Traits_> Grid<T_, Traits_>::FindColumns(Args_ &&...args) {
        return Containers::FindColumns(GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    ColumnSelection<const T_, Traits_> Grid<T_, Traits_>::FindColumns(Args_ &&...args) const {
        return Containers::FindColumns(GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    void Grid<T_, Traits_>::RandomFill(Args_ &&...args) {
        Containers::RandomFill(GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class URBG_>
    void Grid<T_, Traits_>::RandomFill(std::initializer_list<T_> choices, URBG_ &&rng) {
        Containers::RandomFill(GetView(), choices, std::forward<URBG_>(rng));
    }

    template<class T_, class Traits_>
    void Grid<T_, Traits_>::RandomFill(std::initializer_list<T_> choices) {
        Containers::RandomFill(GetView(), choices);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<T_, Traits_> GridView<T_, Traits_>::FloodFind(Args_ &&...args) {
        return Containers::FloodFind(*this, std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<const T_, Traits_> GridView<T_, Traits_>::FloodFind(Args_ &&...args) const {
        return Containers::FloodFind(GridView<const T_, Traits_>(data, size, stride, origin), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_, class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    size_t GridView<T_, Traits_>::FloodFill(Args_ &&...args) {
        return Containers::FloodFill(*this, std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<T_, Traits_> Grid<T_, Traits_>::FloodFind(Args_ &&...args) {
        return Containers::FloodFind(GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<const T_, Traits_> Grid<T_, Traits_>::FloodFind(Args_ &&...args) const {
        return Containers::FloodFind(GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    size_t Grid<T_, Traits_>::FloodFill(Args_ &&...args) {
        return Containers::FloodFill(GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridView<T_, Traits_>::ShiftUp(int amount, const std::remove_const_t<U_> &fillValue) {
        Containers::ShiftUp(*this, amount, fillValue);
    }

    template<class T_, class Traits_>
    template<class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridView<T_, Traits_>::ShiftDown(int amount, const std::remove_const_t<U_> &fillValue) {
        Containers::ShiftDown(*this, amount, fillValue);
    }

    template<class T_, class Traits_>
    template<class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridView<T_, Traits_>::ShiftLeft(int amount, const std::remove_const_t<U_> &fillValue) {
        Containers::ShiftLeft(*this, amount, fillValue);
    }

    template<class T_, class Traits_>
    template<class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridView<T_, Traits_>::ShiftRight(int amount, const std::remove_const_t<U_> &fillValue) {
        Containers::ShiftRight(*this, amount, fillValue);
    }

    template<class T_, class Traits_>
    template<class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridView<T_, Traits_>::RotateUp(int amount) {
        Containers::RotateUp(*this, amount);
    }

    template<class T_, class Traits_>
    template<class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridView<T_, Traits_>::RotateDown(int amount) {
        Containers::RotateDown(*this, amount);
    }

    template<class T_, class Traits_>
    template<class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridView<T_, Traits_>::RotateLeft(int amount) {
        Containers::RotateLeft(*this, amount);
    }

    template<class T_, class Traits_>
    template<class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridView<T_, Traits_>::RotateRight(int amount) {
        Containers::RotateRight(*this, amount);
    }

    template<class T_, class Traits_>
    template<class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridView<T_, Traits_>::RemoveRowWithShift(int row, ShiftDirection shift, const std::remove_const_t<U_> &fillValue) {
        Containers::RemoveRowWithShift(*this, row, shift, fillValue);
    }

    template<class T_, class Traits_>
    template<class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridView<T_, Traits_>::RemoveRowsWithShift(std::vector<int> rows, ShiftDirection shift, const std::remove_const_t<U_> &fillValue) {
        Containers::RemoveRowsWithShift(*this, std::move(rows), shift, fillValue);
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_, class U_,
             std::enable_if_t<!std::is_const_v<U_> &&
                              std::is_same_v<std::remove_const_t<U_>, std::remove_const_t<O_>>, int>>
    void GridView<T_, Traits_>::RemoveRowsWithShift(const RowSelection<O_, OTraits_> &selection, ShiftDirection shift, const std::remove_const_t<U_> &fillValue) {
        Containers::RemoveRowsWithShift(*this, selection, shift, fillValue);
    }

    template<class T_, class Traits_>
    template<class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridView<T_, Traits_>::RemoveColumnWithShift(int column, ShiftDirection shift, const std::remove_const_t<U_> &fillValue) {
        Containers::RemoveColumnWithShift(*this, column, shift, fillValue);
    }

    template<class T_, class Traits_>
    template<class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    void GridView<T_, Traits_>::RemoveColumnsWithShift(std::vector<int> columns, ShiftDirection shift, const std::remove_const_t<U_> &fillValue) {
        Containers::RemoveColumnsWithShift(*this, std::move(columns), shift, fillValue);
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_, class U_,
             std::enable_if_t<!std::is_const_v<U_> &&
                              std::is_same_v<std::remove_const_t<U_>, std::remove_const_t<O_>>, int>>
    void GridView<T_, Traits_>::RemoveColumnsWithShift(const ColumnSelection<O_, OTraits_> &selection, ShiftDirection shift, const std::remove_const_t<U_> &fillValue) {
        Containers::RemoveColumnsWithShift(*this, selection, shift, fillValue);
    }

    template<class T_, class Traits_>
    template<class... Args_, class U_, std::enable_if_t<!std::is_const_v<U_>, int>>
    size_t GridView<T_, Traits_>::RemoveWithShift(Args_ &&...args) {
        return Containers::RemoveWithShift(*this, std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    void Grid<T_, Traits_>::ShiftUp(int amount, const T_ &fillValue) {
        Containers::ShiftUp(GetView(), amount, fillValue);
    }

    template<class T_, class Traits_>
    void Grid<T_, Traits_>::ShiftDown(int amount, const T_ &fillValue) {
        Containers::ShiftDown(GetView(), amount, fillValue);
    }

    template<class T_, class Traits_>
    void Grid<T_, Traits_>::ShiftLeft(int amount, const T_ &fillValue) {
        Containers::ShiftLeft(GetView(), amount, fillValue);
    }

    template<class T_, class Traits_>
    void Grid<T_, Traits_>::ShiftRight(int amount, const T_ &fillValue) {
        Containers::ShiftRight(GetView(), amount, fillValue);
    }

    template<class T_, class Traits_>
    void Grid<T_, Traits_>::RotateUp(int amount) {
        Containers::RotateUp(GetView(), amount);
    }

    template<class T_, class Traits_>
    void Grid<T_, Traits_>::RotateDown(int amount) {
        Containers::RotateDown(GetView(), amount);
    }

    template<class T_, class Traits_>
    void Grid<T_, Traits_>::RotateLeft(int amount) {
        Containers::RotateLeft(GetView(), amount);
    }

    template<class T_, class Traits_>
    void Grid<T_, Traits_>::RotateRight(int amount) {
        Containers::RotateRight(GetView(), amount);
    }

    template<class T_, class Traits_>
    void Grid<T_, Traits_>::RemoveRowWithShift(int row, ShiftDirection shift, const T_ &fillValue) {
        Containers::RemoveRowWithShift(GetView(), row, shift, fillValue);
    }

    template<class T_, class Traits_>
    void Grid<T_, Traits_>::RemoveRowsWithShift(std::vector<int> rows, ShiftDirection shift, const T_ &fillValue) {
        Containers::RemoveRowsWithShift(GetView(), std::move(rows), shift, fillValue);
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_, std::enable_if_t<std::is_same_v<T_, std::remove_const_t<O_>>, int>>
    void Grid<T_, Traits_>::RemoveRowsWithShift(const RowSelection<O_, OTraits_> &selection, ShiftDirection shift, const T_ &fillValue) {
        Containers::RemoveRowsWithShift(GetView(), selection, shift, fillValue);
    }

    template<class T_, class Traits_>
    void Grid<T_, Traits_>::RemoveColumnWithShift(int column, ShiftDirection shift, const T_ &fillValue) {
        Containers::RemoveColumnWithShift(GetView(), column, shift, fillValue);
    }

    template<class T_, class Traits_>
    void Grid<T_, Traits_>::RemoveColumnsWithShift(std::vector<int> columns, ShiftDirection shift, const T_ &fillValue) {
        Containers::RemoveColumnsWithShift(GetView(), std::move(columns), shift, fillValue);
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_, std::enable_if_t<std::is_same_v<T_, std::remove_const_t<O_>>, int>>
    void Grid<T_, Traits_>::RemoveColumnsWithShift(const ColumnSelection<O_, OTraits_> &selection, ShiftDirection shift, const T_ &fillValue) {
        Containers::RemoveColumnsWithShift(GetView(), selection, shift, fillValue);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    size_t Grid<T_, Traits_>::RemoveWithShift(Args_ &&...args) {
        return Containers::RemoveWithShift(GetView(), std::forward<Args_>(args)...);
    }

    // ---- Member Callback Forwarders for Shift* / RemoveRow*WithShift / RemoveColumn*WithShift ----

    template<class T_, class Traits_>
    template<class Fn_, class U_,
             std::enable_if_t<!std::is_const_v<U_> && internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int>>
    void GridView<T_, Traits_>::ShiftUp(int amount, Fn_ &&cb) {
        Containers::ShiftUp(*this, amount, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class Fn_, class U_,
             std::enable_if_t<!std::is_const_v<U_> && internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int>>
    void GridView<T_, Traits_>::ShiftUp(int amount, const std::remove_const_t<U_> &fillValue, Fn_ &&cb) {
        Containers::ShiftUp(*this, amount, fillValue, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class Fn_, class U_,
             std::enable_if_t<!std::is_const_v<U_> && internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int>>
    void GridView<T_, Traits_>::ShiftDown(int amount, Fn_ &&cb) {
        Containers::ShiftDown(*this, amount, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class Fn_, class U_,
             std::enable_if_t<!std::is_const_v<U_> && internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int>>
    void GridView<T_, Traits_>::ShiftDown(int amount, const std::remove_const_t<U_> &fillValue, Fn_ &&cb) {
        Containers::ShiftDown(*this, amount, fillValue, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class Fn_, class U_,
             std::enable_if_t<!std::is_const_v<U_> && internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int>>
    void GridView<T_, Traits_>::ShiftLeft(int amount, Fn_ &&cb) {
        Containers::ShiftLeft(*this, amount, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class Fn_, class U_,
             std::enable_if_t<!std::is_const_v<U_> && internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int>>
    void GridView<T_, Traits_>::ShiftLeft(int amount, const std::remove_const_t<U_> &fillValue, Fn_ &&cb) {
        Containers::ShiftLeft(*this, amount, fillValue, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class Fn_, class U_,
             std::enable_if_t<!std::is_const_v<U_> && internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int>>
    void GridView<T_, Traits_>::ShiftRight(int amount, Fn_ &&cb) {
        Containers::ShiftRight(*this, amount, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class Fn_, class U_,
             std::enable_if_t<!std::is_const_v<U_> && internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int>>
    void GridView<T_, Traits_>::ShiftRight(int amount, const std::remove_const_t<U_> &fillValue, Fn_ &&cb) {
        Containers::ShiftRight(*this, amount, fillValue, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class Fn_, class U_,
             std::enable_if_t<!std::is_const_v<U_> && internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int>>
    void GridView<T_, Traits_>::RemoveRowWithShift(int row, ShiftDirection shift, Fn_ &&cb) {
        Containers::RemoveRowWithShift(*this, row, shift, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class Fn_, class U_,
             std::enable_if_t<!std::is_const_v<U_> && internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int>>
    void GridView<T_, Traits_>::RemoveRowWithShift(int row, ShiftDirection shift, const std::remove_const_t<U_> &fillValue, Fn_ &&cb) {
        Containers::RemoveRowWithShift(*this, row, shift, fillValue, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class Fn_, class U_,
             std::enable_if_t<!std::is_const_v<U_> && internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int>>
    void GridView<T_, Traits_>::RemoveRowsWithShift(std::vector<int> rows, ShiftDirection shift, Fn_ &&cb) {
        Containers::RemoveRowsWithShift(*this, std::move(rows), shift, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class Fn_, class U_,
             std::enable_if_t<!std::is_const_v<U_> && internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int>>
    void GridView<T_, Traits_>::RemoveRowsWithShift(std::vector<int> rows, ShiftDirection shift, const std::remove_const_t<U_> &fillValue, Fn_ &&cb) {
        Containers::RemoveRowsWithShift(*this, std::move(rows), shift, fillValue, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_, class Fn_, class U_,
             std::enable_if_t<!std::is_const_v<U_> &&
                              std::is_same_v<std::remove_const_t<U_>, std::remove_const_t<O_>> &&
                              internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int>>
    void GridView<T_, Traits_>::RemoveRowsWithShift(const RowSelection<O_, OTraits_> &selection, ShiftDirection shift, Fn_ &&cb) {
        Containers::RemoveRowsWithShift(*this, selection, shift, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_, class Fn_, class U_,
             std::enable_if_t<!std::is_const_v<U_> &&
                              std::is_same_v<std::remove_const_t<U_>, std::remove_const_t<O_>> &&
                              internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int>>
    void GridView<T_, Traits_>::RemoveRowsWithShift(const RowSelection<O_, OTraits_> &selection, ShiftDirection shift, const std::remove_const_t<U_> &fillValue, Fn_ &&cb) {
        Containers::RemoveRowsWithShift(*this, selection, shift, fillValue, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class Fn_, class U_,
             std::enable_if_t<!std::is_const_v<U_> && internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int>>
    void GridView<T_, Traits_>::RemoveColumnWithShift(int column, ShiftDirection shift, Fn_ &&cb) {
        Containers::RemoveColumnWithShift(*this, column, shift, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class Fn_, class U_,
             std::enable_if_t<!std::is_const_v<U_> && internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int>>
    void GridView<T_, Traits_>::RemoveColumnWithShift(int column, ShiftDirection shift, const std::remove_const_t<U_> &fillValue, Fn_ &&cb) {
        Containers::RemoveColumnWithShift(*this, column, shift, fillValue, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class Fn_, class U_,
             std::enable_if_t<!std::is_const_v<U_> && internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int>>
    void GridView<T_, Traits_>::RemoveColumnsWithShift(std::vector<int> columns, ShiftDirection shift, Fn_ &&cb) {
        Containers::RemoveColumnsWithShift(*this, std::move(columns), shift, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class Fn_, class U_,
             std::enable_if_t<!std::is_const_v<U_> && internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int>>
    void GridView<T_, Traits_>::RemoveColumnsWithShift(std::vector<int> columns, ShiftDirection shift, const std::remove_const_t<U_> &fillValue, Fn_ &&cb) {
        Containers::RemoveColumnsWithShift(*this, std::move(columns), shift, fillValue, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_, class Fn_, class U_,
             std::enable_if_t<!std::is_const_v<U_> &&
                              std::is_same_v<std::remove_const_t<U_>, std::remove_const_t<O_>> &&
                              internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int>>
    void GridView<T_, Traits_>::RemoveColumnsWithShift(const ColumnSelection<O_, OTraits_> &selection, ShiftDirection shift, Fn_ &&cb) {
        Containers::RemoveColumnsWithShift(*this, selection, shift, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_, class Fn_, class U_,
             std::enable_if_t<!std::is_const_v<U_> &&
                              std::is_same_v<std::remove_const_t<U_>, std::remove_const_t<O_>> &&
                              internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int>>
    void GridView<T_, Traits_>::RemoveColumnsWithShift(const ColumnSelection<O_, OTraits_> &selection, ShiftDirection shift, const std::remove_const_t<U_> &fillValue, Fn_ &&cb) {
        Containers::RemoveColumnsWithShift(*this, selection, shift, fillValue, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class Fn_, std::enable_if_t<internal::IsSlideCallback<Fn_, T_>::value, int>>
    void Grid<T_, Traits_>::ShiftUp(int amount, Fn_ &&cb) {
        Containers::ShiftUp(GetView(), amount, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class Fn_, std::enable_if_t<internal::IsSlideCallback<Fn_, T_>::value, int>>
    void Grid<T_, Traits_>::ShiftUp(int amount, const T_ &fillValue, Fn_ &&cb) {
        Containers::ShiftUp(GetView(), amount, fillValue, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class Fn_, std::enable_if_t<internal::IsSlideCallback<Fn_, T_>::value, int>>
    void Grid<T_, Traits_>::ShiftDown(int amount, Fn_ &&cb) {
        Containers::ShiftDown(GetView(), amount, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class Fn_, std::enable_if_t<internal::IsSlideCallback<Fn_, T_>::value, int>>
    void Grid<T_, Traits_>::ShiftDown(int amount, const T_ &fillValue, Fn_ &&cb) {
        Containers::ShiftDown(GetView(), amount, fillValue, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class Fn_, std::enable_if_t<internal::IsSlideCallback<Fn_, T_>::value, int>>
    void Grid<T_, Traits_>::ShiftLeft(int amount, Fn_ &&cb) {
        Containers::ShiftLeft(GetView(), amount, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class Fn_, std::enable_if_t<internal::IsSlideCallback<Fn_, T_>::value, int>>
    void Grid<T_, Traits_>::ShiftLeft(int amount, const T_ &fillValue, Fn_ &&cb) {
        Containers::ShiftLeft(GetView(), amount, fillValue, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class Fn_, std::enable_if_t<internal::IsSlideCallback<Fn_, T_>::value, int>>
    void Grid<T_, Traits_>::ShiftRight(int amount, Fn_ &&cb) {
        Containers::ShiftRight(GetView(), amount, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class Fn_, std::enable_if_t<internal::IsSlideCallback<Fn_, T_>::value, int>>
    void Grid<T_, Traits_>::ShiftRight(int amount, const T_ &fillValue, Fn_ &&cb) {
        Containers::ShiftRight(GetView(), amount, fillValue, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class Fn_, std::enable_if_t<internal::IsSlideCallback<Fn_, T_>::value, int>>
    void Grid<T_, Traits_>::RemoveRowWithShift(int row, ShiftDirection shift, Fn_ &&cb) {
        Containers::RemoveRowWithShift(GetView(), row, shift, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class Fn_, std::enable_if_t<internal::IsSlideCallback<Fn_, T_>::value, int>>
    void Grid<T_, Traits_>::RemoveRowWithShift(int row, ShiftDirection shift, const T_ &fillValue, Fn_ &&cb) {
        Containers::RemoveRowWithShift(GetView(), row, shift, fillValue, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class Fn_, std::enable_if_t<internal::IsSlideCallback<Fn_, T_>::value, int>>
    void Grid<T_, Traits_>::RemoveRowsWithShift(std::vector<int> rows, ShiftDirection shift, Fn_ &&cb) {
        Containers::RemoveRowsWithShift(GetView(), std::move(rows), shift, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class Fn_, std::enable_if_t<internal::IsSlideCallback<Fn_, T_>::value, int>>
    void Grid<T_, Traits_>::RemoveRowsWithShift(std::vector<int> rows, ShiftDirection shift, const T_ &fillValue, Fn_ &&cb) {
        Containers::RemoveRowsWithShift(GetView(), std::move(rows), shift, fillValue, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_, class Fn_,
             std::enable_if_t<std::is_same_v<T_, std::remove_const_t<O_>> &&
                              internal::IsSlideCallback<Fn_, T_>::value, int>>
    void Grid<T_, Traits_>::RemoveRowsWithShift(const RowSelection<O_, OTraits_> &selection, ShiftDirection shift, Fn_ &&cb) {
        Containers::RemoveRowsWithShift(GetView(), selection, shift, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_, class Fn_,
             std::enable_if_t<std::is_same_v<T_, std::remove_const_t<O_>> &&
                              internal::IsSlideCallback<Fn_, T_>::value, int>>
    void Grid<T_, Traits_>::RemoveRowsWithShift(const RowSelection<O_, OTraits_> &selection, ShiftDirection shift, const T_ &fillValue, Fn_ &&cb) {
        Containers::RemoveRowsWithShift(GetView(), selection, shift, fillValue, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class Fn_, std::enable_if_t<internal::IsSlideCallback<Fn_, T_>::value, int>>
    void Grid<T_, Traits_>::RemoveColumnWithShift(int column, ShiftDirection shift, Fn_ &&cb) {
        Containers::RemoveColumnWithShift(GetView(), column, shift, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class Fn_, std::enable_if_t<internal::IsSlideCallback<Fn_, T_>::value, int>>
    void Grid<T_, Traits_>::RemoveColumnWithShift(int column, ShiftDirection shift, const T_ &fillValue, Fn_ &&cb) {
        Containers::RemoveColumnWithShift(GetView(), column, shift, fillValue, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class Fn_, std::enable_if_t<internal::IsSlideCallback<Fn_, T_>::value, int>>
    void Grid<T_, Traits_>::RemoveColumnsWithShift(std::vector<int> columns, ShiftDirection shift, Fn_ &&cb) {
        Containers::RemoveColumnsWithShift(GetView(), std::move(columns), shift, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class Fn_, std::enable_if_t<internal::IsSlideCallback<Fn_, T_>::value, int>>
    void Grid<T_, Traits_>::RemoveColumnsWithShift(std::vector<int> columns, ShiftDirection shift, const T_ &fillValue, Fn_ &&cb) {
        Containers::RemoveColumnsWithShift(GetView(), std::move(columns), shift, fillValue, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_, class Fn_,
             std::enable_if_t<std::is_same_v<T_, std::remove_const_t<O_>> &&
                              internal::IsSlideCallback<Fn_, T_>::value, int>>
    void Grid<T_, Traits_>::RemoveColumnsWithShift(const ColumnSelection<O_, OTraits_> &selection, ShiftDirection shift, Fn_ &&cb) {
        Containers::RemoveColumnsWithShift(GetView(), selection, shift, std::forward<Fn_>(cb));
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_, class Fn_,
             std::enable_if_t<std::is_same_v<T_, std::remove_const_t<O_>> &&
                              internal::IsSlideCallback<Fn_, T_>::value, int>>
    void Grid<T_, Traits_>::RemoveColumnsWithShift(const ColumnSelection<O_, OTraits_> &selection, ShiftDirection shift, const T_ &fillValue, Fn_ &&cb) {
        Containers::RemoveColumnsWithShift(GetView(), selection, shift, fillValue, std::forward<Fn_>(cb));
    }

    // =========================================================================
    // Generate & Filtering
    // =========================================================================

    /// @cond INTERNAL
    namespace internal {

        template<class T_, class Traits_, class Pred_,
                 std::enable_if_t<std::is_invocable_r_v<bool, Pred_, GridView<const std::remove_const_t<T_>, Traits_>>, int> = 0>
        bool LineMatchesArgs(GridView<const std::remove_const_t<T_>, Traits_> line, Pred_ &&pred) {
            return pred(line);
        }

        template<class T_, class Traits_, class Pred_,
                 std::enable_if_t<!std::is_invocable_r_v<bool, Pred_, GridView<const std::remove_const_t<T_>, Traits_>> &&
                                  std::is_invocable_r_v<bool, Pred_, const std::remove_const_t<T_> &>, int> = 0>
        bool LineMatchesArgs(GridView<const std::remove_const_t<T_>, Traits_> line, Pred_ &&pred, MatchMode mode = MatchMode::All) {
            return LineMatchesPred(line, pred, mode);
        }

        template<class T_, class Traits_, class Val_,
                 std::enable_if_t<!std::is_invocable_v<Val_, GridView<const std::remove_const_t<T_>, Traits_>> &&
                                  !std::is_invocable_v<Val_, const std::remove_const_t<T_> &> &&
                                  std::is_convertible_v<Val_, const std::remove_const_t<T_> &>, int> = 0>
        bool LineMatchesArgs(GridView<const std::remove_const_t<T_>, Traits_> line, const Val_ &value, MatchMode mode = MatchMode::All) {
            const std::remove_const_t<T_> target = value;
            return LineMatchesPred(line, [&](const std::remove_const_t<T_> &cell) { return cell == target; }, mode);
        }

        /// Evaluates whether a list of row/column views should be rejected under mode using a view predicate,
        /// cell predicate `(Point, const T&)` / `(const T&)`, or value equality.
        template<class T_, class Traits_, class PredOrVal_, class MakeLineFn_>
        bool LineSelectionShouldReject(const std::vector<int> &indices, MakeLineFn_ &&makeLine, PredOrVal_ &&arg, MatchMode mode) {
            if(indices.empty()) {
                return false;
            }
            using RawT = std::remove_const_t<T_>;
            using ConstView = GridView<const RawT, Traits_>;

            if constexpr (std::is_invocable_r_v<bool, PredOrVal_ &, ConstView>) {
                switch(mode) {
                    case MatchMode::Any:
                        for(int idx : indices) {
                            if(arg(makeLine(idx))) return true;
                        }
                        return false;
                    case MatchMode::All:
                        for(int idx : indices) {
                            if(!arg(makeLine(idx))) return false;
                        }
                        return true;
                    case MatchMode::None:
                        for(int idx : indices) {
                            if(arg(makeLine(idx))) return false;
                        }
                        return true;
                }
                return false;
            }
            else if constexpr (std::is_invocable_r_v<bool, PredOrVal_ &, Geometry::Point, const RawT &> ||
                               std::is_invocable_r_v<bool, PredOrVal_ &, const RawT &>) {
                switch(mode) {
                    case MatchMode::Any:
                        for(int idx : indices) {
                            auto line = makeLine(idx);
                            for(int y = 0; y < line.GetHeight(); ++y) {
                                for(int x = 0; x < line.GetWidth(); ++x) {
                                    if(InvokeCellPred(arg, Geometry::Point{x, y}, line(x, y))) return true;
                                }
                            }
                        }
                        return false;
                    case MatchMode::All:
                        for(int idx : indices) {
                            auto line = makeLine(idx);
                            for(int y = 0; y < line.GetHeight(); ++y) {
                                for(int x = 0; x < line.GetWidth(); ++x) {
                                    if(!InvokeCellPred(arg, Geometry::Point{x, y}, line(x, y))) return false;
                                }
                            }
                        }
                        return true;
                    case MatchMode::None:
                        for(int idx : indices) {
                            auto line = makeLine(idx);
                            for(int y = 0; y < line.GetHeight(); ++y) {
                                for(int x = 0; x < line.GetWidth(); ++x) {
                                    if(InvokeCellPred(arg, Geometry::Point{x, y}, line(x, y))) return false;
                                }
                            }
                        }
                        return true;
                }
                return false;
            }
            else {
                auto eq = [&](const RawT &cell) { return cell == arg; };
                return LineSelectionShouldReject<T_, Traits_>(indices, makeLine, eq, mode);
            }
        }

    }
    /// @endcond

    /// Fills every element in view by invoking gen. Supports `gen(Point)`, `gen(int x, int y)`, or `gen()`.
    template<class T_, class Traits_, class Gen_,
             std::enable_if_t<!std::is_const_v<T_> && internal::IsGeneratorTo<Gen_, std::remove_const_t<T_>>::value, int> = 0>
    void Generate(GridView<T_, Traits_> view, Gen_ &&gen) {
        const int w = view.GetWidth();
        const int h = view.GetHeight();
        for(int y = 0; y < h; ++y) {
            for(int x = 0; x < w; ++x) {
                view(x, y) = internal::InvokeGenerate(gen, Geometry::Point{x, y});
            }
        }
    }

    /// Fills every element in grid by invoking gen. Supports `gen(Point)`, `gen(int x, int y)`, or `gen()`.
    template<class T_, class Traits_, class Gen_,
             std::enable_if_t<internal::IsGeneratorTo<Gen_, T_>::value, int> = 0>
    void Generate(Grid<T_, Traits_> &grid, Gen_ &&gen) {
        Generate(grid.GetView(), std::forward<Gen_>(gen));
    }

    /// Fills every selected cell by invoking gen. Supports `gen(Point)`, `gen(int x, int y)`, or `gen()`.
    template<class T_, class Traits_, class Gen_,
             std::enable_if_t<!std::is_const_v<T_> && internal::IsGeneratorTo<Gen_, std::remove_const_t<T_>>::value, int> = 0>
    void Generate(GridSelection<T_, Traits_> &selection, Gen_ &&gen) {
        const auto &pts = selection.GetPoints();
        for(size_t i = 0; i < pts.GetSize(); ++i) {
            selection[i] = internal::InvokeGenerate(gen, pts[i]);
        }
    }

    /// Fills every selected cell in a temporary GridSelection by invoking gen.
    template<class T_, class Traits_, class Gen_,
             std::enable_if_t<!std::is_const_v<T_> && internal::IsGeneratorTo<Gen_, std::remove_const_t<T_>>::value, int> = 0>
    void Generate(GridSelection<T_, Traits_> &&selection, Gen_ &&gen) {
        Generate(selection, std::forward<Gen_>(gen));
    }

    /// Fills every cell in all selected rows by invoking gen.
    template<class T_, class Traits_, class Gen_,
             std::enable_if_t<!std::is_const_v<T_> && internal::IsGeneratorTo<Gen_, std::remove_const_t<T_>>::value, int> = 0>
    void Generate(RowSelection<T_, Traits_> &selection, Gen_ &&gen) {
        const int w = selection.GetGridSize().Width;
        for(int r : selection.GetIndices()) {
            auto row = GridView<T_, Traits_>(selection.GetData() + std::ptrdiff_t(r) * selection.GetStride().Height,
                                             {w, 1}, selection.GetStride(),
                                             {selection.GetOrigin().X, selection.GetOrigin().Y + r});
            for(int x = 0; x < w; ++x) {
                row(x, 0) = internal::InvokeGenerate(gen, Geometry::Point{x, r});
            }
        }
    }

    /// Fills every cell in all selected rows of a temporary RowSelection by invoking gen.
    template<class T_, class Traits_, class Gen_,
             std::enable_if_t<!std::is_const_v<T_> && internal::IsGeneratorTo<Gen_, std::remove_const_t<T_>>::value, int> = 0>
    void Generate(RowSelection<T_, Traits_> &&selection, Gen_ &&gen) {
        Generate(selection, std::forward<Gen_>(gen));
    }

    /// Fills every cell in all selected columns by invoking gen.
    template<class T_, class Traits_, class Gen_,
             std::enable_if_t<!std::is_const_v<T_> && internal::IsGeneratorTo<Gen_, std::remove_const_t<T_>>::value, int> = 0>
    void Generate(ColumnSelection<T_, Traits_> &selection, Gen_ &&gen) {
        const int h = selection.GetGridSize().Height;
        for(int c : selection.GetIndices()) {
            auto col = GridView<T_, Traits_>(selection.GetData() + std::ptrdiff_t(c) * selection.GetStride().Width,
                                             {1, h}, selection.GetStride(),
                                             {selection.GetOrigin().X + c, selection.GetOrigin().Y});
            for(int y = 0; y < h; ++y) {
                col(0, y) = internal::InvokeGenerate(gen, Geometry::Point{c, y});
            }
        }
    }

    /// Fills every cell in all selected columns of a temporary ColumnSelection by invoking gen.
    template<class T_, class Traits_, class Gen_,
             std::enable_if_t<!std::is_const_v<T_> && internal::IsGeneratorTo<Gen_, std::remove_const_t<T_>>::value, int> = 0>
    void Generate(ColumnSelection<T_, Traits_> &&selection, Gen_ &&gen) {
        Generate(selection, std::forward<Gen_>(gen));
    }

    /// Returns a GridSelection retaining only cells of view for which pred returns true (discards non-matching cells).
    /// Supports predicates taking `(Point, const T&)` or `(const T&)`.
    template<class T_, class Traits_, class Pred_,
             std::enable_if_t<std::is_invocable_r_v<bool, Pred_ &, Geometry::Point, const std::remove_const_t<T_> &> ||
                              std::is_invocable_r_v<bool, Pred_ &, const std::remove_const_t<T_> &>, int> = 0>
    GridSelection<T_, Traits_> Filter(GridView<T_, Traits_> view, Pred_ &&pred) {
        using RawT = std::remove_const_t<T_>;
        const int w = view.GetWidth();
        const int h = view.GetHeight();
        std::vector<Geometry::Point> pts;
        for(int y = 0; y < h; ++y) {
            for(int x = 0; x < w; ++x) {
                const Geometry::Point p{x, y};
                if(internal::InvokeCellPred(pred, p, static_cast<const RawT &>(view(p)))) {
                    pts.push_back(p);
                }
            }
        }
        return GridSelection<T_, Traits_>(view.GetData(), view.GetSize(), view.GetStride(), std::move(pts));
    }

    /// Returns a GridSelection retaining only cells of view equal to value (discards non-matching cells).
    template<class T_, class Traits_, class Val_,
             std::enable_if_t<!std::is_invocable_v<Val_ &, Geometry::Point, const std::remove_const_t<T_> &> &&
                              !std::is_invocable_v<Val_ &, const std::remove_const_t<T_> &> &&
                              internal::IsEqualityComparable<std::remove_const_t<T_>, Val_>::value, int> = 0>
    GridSelection<T_, Traits_> Filter(GridView<T_, Traits_> view, const Val_ &value) {
        using RawT = std::remove_const_t<T_>;
        return Filter(view, [&](const RawT &cell) { return cell == value; });
    }

    /// Returns a GridSelection retaining only cells of grid matching pred or value.
    template<class T_, class Traits_, class Arg_>
    GridSelection<T_, Traits_> Filter(Grid<T_, Traits_> &grid, Arg_ &&arg) {
        return Filter(grid.GetView(), std::forward<Arg_>(arg));
    }

    /// Returns a const GridSelection retaining only cells of grid matching pred or value.
    template<class T_, class Traits_, class Arg_>
    GridSelection<const T_, Traits_> Filter(const Grid<T_, Traits_> &grid, Arg_ &&arg) {
        return Filter(grid.GetView(), std::forward<Arg_>(arg));
    }

    /// Returns a GridSelection retaining only empty cells of view (Traits::IsEmpty).
    template<class T_, class Traits_>
    GridSelection<T_, Traits_> KeepEmpty(GridView<T_, Traits_> view) {
        using RawT = std::remove_const_t<T_>;
        return Filter(view, [](const RawT &cell) { return Traits_::IsEmpty(cell); });
    }

    /// Returns a GridSelection retaining only empty cells of grid (Traits::IsEmpty).
    template<class T_, class Traits_>
    GridSelection<T_, Traits_> KeepEmpty(Grid<T_, Traits_> &grid) {
        return KeepEmpty(grid.GetView());
    }

    /// Returns a const GridSelection retaining only empty cells of grid (Traits::IsEmpty).
    template<class T_, class Traits_>
    GridSelection<const T_, Traits_> KeepEmpty(const Grid<T_, Traits_> &grid) {
        return KeepEmpty(grid.GetView());
    }

    /// Returns a GridSelection retaining only non-empty cells of view (!Traits::IsEmpty).
    template<class T_, class Traits_>
    GridSelection<T_, Traits_> KeepNotEmpty(GridView<T_, Traits_> view) {
        using RawT = std::remove_const_t<T_>;
        return Filter(view, [](const RawT &cell) { return !Traits_::IsEmpty(cell); });
    }

    /// Returns a GridSelection retaining only non-empty cells of grid (!Traits::IsEmpty).
    template<class T_, class Traits_>
    GridSelection<T_, Traits_> KeepNotEmpty(Grid<T_, Traits_> &grid) {
        return KeepNotEmpty(grid.GetView());
    }

    /// Returns a const GridSelection retaining only non-empty cells of grid (!Traits::IsEmpty).
    template<class T_, class Traits_>
    GridSelection<const T_, Traits_> KeepNotEmpty(const Grid<T_, Traits_> &grid) {
        return KeepNotEmpty(grid.GetView());
    }

    /// Returns a GridSelection removing cells of view for which pred returns true (retains non-matching cells).
    template<class T_, class Traits_, class Pred_,
             std::enable_if_t<std::is_invocable_r_v<bool, Pred_ &, Geometry::Point, const std::remove_const_t<T_> &> ||
                              std::is_invocable_r_v<bool, Pred_ &, const std::remove_const_t<T_> &>, int> = 0>
    GridSelection<T_, Traits_> Remove(GridView<T_, Traits_> view, Pred_ &&pred) {
        using RawT = std::remove_const_t<T_>;
        return Filter(view, [&](Geometry::Point p, const RawT &cell) {
            return !internal::InvokeCellPred(pred, p, cell);
        });
    }

    /// Returns a GridSelection removing cells of view equal to value (retains non-matching cells).
    template<class T_, class Traits_, class Val_,
             std::enable_if_t<!std::is_invocable_v<Val_ &, Geometry::Point, const std::remove_const_t<T_> &> &&
                              !std::is_invocable_v<Val_ &, const std::remove_const_t<T_> &> &&
                              internal::IsEqualityComparable<std::remove_const_t<T_>, Val_>::value, int> = 0>
    GridSelection<T_, Traits_> Remove(GridView<T_, Traits_> view, const Val_ &value) {
        using RawT = std::remove_const_t<T_>;
        return Filter(view, [&](const RawT &cell) { return !(cell == value); });
    }

    /// Returns a GridSelection removing cells of grid matching pred or value.
    template<class T_, class Traits_, class Arg_>
    GridSelection<T_, Traits_> Remove(Grid<T_, Traits_> &grid, Arg_ &&arg) {
        return Remove(grid.GetView(), std::forward<Arg_>(arg));
    }

    /// Returns a const GridSelection removing cells of grid matching pred or value.
    template<class T_, class Traits_, class Arg_>
    GridSelection<const T_, Traits_> Remove(const Grid<T_, Traits_> &grid, Arg_ &&arg) {
        return Remove(grid.GetView(), std::forward<Arg_>(arg));
    }

    /// Returns a GridSelection removing empty cells of view (retains non-empty cells).
    template<class T_, class Traits_>
    GridSelection<T_, Traits_> RemoveEmpty(GridView<T_, Traits_> view) {
        return KeepNotEmpty(view);
    }

    /// Returns a GridSelection removing empty cells of grid (retains non-empty cells).
    template<class T_, class Traits_>
    GridSelection<T_, Traits_> RemoveEmpty(Grid<T_, Traits_> &grid) {
        return KeepNotEmpty(grid.GetView());
    }

    /// Returns a const GridSelection removing empty cells of grid (retains non-empty cells).
    template<class T_, class Traits_>
    GridSelection<const T_, Traits_> RemoveEmpty(const Grid<T_, Traits_> &grid) {
        return KeepNotEmpty(grid.GetView());
    }

    /// Returns a GridSelection removing non-empty cells of view (retains empty cells).
    template<class T_, class Traits_>
    GridSelection<T_, Traits_> RemoveNotEmpty(GridView<T_, Traits_> view) {
        return KeepEmpty(view);
    }

    /// Returns a GridSelection removing non-empty cells of grid (retains empty cells).
    template<class T_, class Traits_>
    GridSelection<T_, Traits_> RemoveNotEmpty(Grid<T_, Traits_> &grid) {
        return KeepEmpty(grid.GetView());
    }

    /// Returns a const GridSelection removing non-empty cells of grid (retains empty cells).
    template<class T_, class Traits_>
    GridSelection<const T_, Traits_> RemoveNotEmpty(const Grid<T_, Traits_> &grid) {
        return KeepEmpty(grid.GetView());
    }

    /// Returns a GridSelection randomly retaining each cell of view with probability ratio.
    template<class T_, class Traits_, class Real_, class URBG_,
             std::enable_if_t<std::is_floating_point_v<Real_>, int> = 0>
    GridSelection<T_, Traits_> FilterRandomly(GridView<T_, Traits_> view, Real_ ratio, URBG_ &&rng) {
        GridSelection<T_, Traits_> sel(view);
        return std::move(sel).FilterRandomly(ratio, std::forward<URBG_>(rng));
    }

    template<class T_, class Traits_, class Real_,
             std::enable_if_t<std::is_floating_point_v<Real_>, int> = 0>
    GridSelection<T_, Traits_> FilterRandomly(GridView<T_, Traits_> view, Real_ ratio) {
        return FilterRandomly(view, ratio, internal::DefaultGridRng());
    }

    /// Returns a GridSelection randomly retaining up to count cells of view without replacement.
    template<class T_, class Traits_, class Int_, class URBG_,
             std::enable_if_t<std::is_integral_v<Int_> && !std::is_same_v<Int_, bool>, int> = 0>
    GridSelection<T_, Traits_> FilterRandomly(GridView<T_, Traits_> view, Int_ count, URBG_ &&rng) {
        GridSelection<T_, Traits_> sel(view);
        return std::move(sel).FilterRandomly(count, std::forward<URBG_>(rng));
    }

    template<class T_, class Traits_, class Int_,
             std::enable_if_t<std::is_integral_v<Int_> && !std::is_same_v<Int_, bool>, int> = 0>
    GridSelection<T_, Traits_> FilterRandomly(GridView<T_, Traits_> view, Int_ count) {
        return FilterRandomly(view, count, internal::DefaultGridRng());
    }

    // ---- Free-function filter overloads for GridSelection / RowSelection / ColumnSelection ----

    template<class T_, class Traits_, class... Args_>
    GridSelection<T_, Traits_> Filter(const GridSelection<T_, Traits_> &sel, Args_ &&...args) {
        return sel.Filter(std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    GridSelection<T_, Traits_> Filter(GridSelection<T_, Traits_> &&sel, Args_ &&...args) {
        return std::move(sel).Filter(std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    GridSelection<T_, Traits_> KeepEmpty(const GridSelection<T_, Traits_> &sel) {
        return sel.KeepEmpty();
    }

    template<class T_, class Traits_>
    GridSelection<T_, Traits_> KeepEmpty(GridSelection<T_, Traits_> &&sel) {
        return std::move(sel).KeepEmpty();
    }

    template<class T_, class Traits_>
    GridSelection<T_, Traits_> KeepNotEmpty(const GridSelection<T_, Traits_> &sel) {
        return sel.KeepNotEmpty();
    }

    template<class T_, class Traits_>
    GridSelection<T_, Traits_> KeepNotEmpty(GridSelection<T_, Traits_> &&sel) {
        return std::move(sel).KeepNotEmpty();
    }

    template<class T_, class Traits_, class... Args_>
    GridSelection<T_, Traits_> Remove(const GridSelection<T_, Traits_> &sel, Args_ &&...args) {
        return sel.Remove(std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    GridSelection<T_, Traits_> Remove(GridSelection<T_, Traits_> &&sel, Args_ &&...args) {
        return std::move(sel).Remove(std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    GridSelection<T_, Traits_> RemoveEmpty(const GridSelection<T_, Traits_> &sel) {
        return sel.RemoveEmpty();
    }

    template<class T_, class Traits_>
    GridSelection<T_, Traits_> RemoveEmpty(GridSelection<T_, Traits_> &&sel) {
        return std::move(sel).RemoveEmpty();
    }

    template<class T_, class Traits_>
    GridSelection<T_, Traits_> RemoveNotEmpty(const GridSelection<T_, Traits_> &sel) {
        return sel.RemoveNotEmpty();
    }

    template<class T_, class Traits_>
    GridSelection<T_, Traits_> RemoveNotEmpty(GridSelection<T_, Traits_> &&sel) {
        return std::move(sel).RemoveNotEmpty();
    }

    template<class T_, class Traits_, class... Args_>
    GridSelection<T_, Traits_> FilterRandomly(const GridSelection<T_, Traits_> &sel, Args_ &&...args) {
        return sel.FilterRandomly(std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    GridSelection<T_, Traits_> FilterRandomly(GridSelection<T_, Traits_> &&sel, Args_ &&...args) {
        return std::move(sel).FilterRandomly(std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    GridSelection<T_, Traits_> RejectFewer(const GridSelection<T_, Traits_> &sel, size_t minCount) {
        return sel.RejectFewer(minCount);
    }

    template<class T_, class Traits_>
    GridSelection<T_, Traits_> RejectFewer(GridSelection<T_, Traits_> &&sel, size_t minCount) {
        return std::move(sel).RejectFewer(minCount);
    }

    template<class T_, class Traits_>
    GridSelection<T_, Traits_> RejectOver(const GridSelection<T_, Traits_> &sel, size_t maxCount) {
        return sel.RejectOver(maxCount);
    }

    template<class T_, class Traits_>
    GridSelection<T_, Traits_> RejectOver(GridSelection<T_, Traits_> &&sel, size_t maxCount) {
        return std::move(sel).RejectOver(maxCount);
    }

    template<class T_, class Traits_, class... Args_>
    GridSelection<T_, Traits_> Reject(const GridSelection<T_, Traits_> &sel, Args_ &&...args) {
        return sel.Reject(std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    GridSelection<T_, Traits_> Reject(GridSelection<T_, Traits_> &&sel, Args_ &&...args) {
        return std::move(sel).Reject(std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    RowSelection<T_, Traits_> RejectFewer(const RowSelection<T_, Traits_> &sel, size_t minCount) {
        return sel.RejectFewer(minCount);
    }

    template<class T_, class Traits_>
    RowSelection<T_, Traits_> RejectFewer(RowSelection<T_, Traits_> &&sel, size_t minCount) {
        return std::move(sel).RejectFewer(minCount);
    }

    template<class T_, class Traits_>
    RowSelection<T_, Traits_> RejectOver(const RowSelection<T_, Traits_> &sel, size_t maxCount) {
        return sel.RejectOver(maxCount);
    }

    template<class T_, class Traits_>
    RowSelection<T_, Traits_> RejectOver(RowSelection<T_, Traits_> &&sel, size_t maxCount) {
        return std::move(sel).RejectOver(maxCount);
    }

    template<class T_, class Traits_, class... Args_>
    RowSelection<T_, Traits_> Reject(const RowSelection<T_, Traits_> &sel, Args_ &&...args) {
        return sel.Reject(std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    RowSelection<T_, Traits_> Reject(RowSelection<T_, Traits_> &&sel, Args_ &&...args) {
        return std::move(sel).Reject(std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    ColumnSelection<T_, Traits_> RejectFewer(const ColumnSelection<T_, Traits_> &sel, size_t minCount) {
        return sel.RejectFewer(minCount);
    }

    template<class T_, class Traits_>
    ColumnSelection<T_, Traits_> RejectFewer(ColumnSelection<T_, Traits_> &&sel, size_t minCount) {
        return std::move(sel).RejectFewer(minCount);
    }

    template<class T_, class Traits_>
    ColumnSelection<T_, Traits_> RejectOver(const ColumnSelection<T_, Traits_> &sel, size_t maxCount) {
        return sel.RejectOver(maxCount);
    }

    template<class T_, class Traits_>
    ColumnSelection<T_, Traits_> RejectOver(ColumnSelection<T_, Traits_> &&sel, size_t maxCount) {
        return std::move(sel).RejectOver(maxCount);
    }

    template<class T_, class Traits_, class... Args_>
    ColumnSelection<T_, Traits_> Reject(const ColumnSelection<T_, Traits_> &sel, Args_ &&...args) {
        return sel.Reject(std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    ColumnSelection<T_, Traits_> Reject(ColumnSelection<T_, Traits_> &&sel, Args_ &&...args) {
        return std::move(sel).Reject(std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    RowSelection<T_, Traits_> Filter(const RowSelection<T_, Traits_> &sel, Args_ &&...args) {
        return sel.Filter(std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    RowSelection<T_, Traits_> Filter(RowSelection<T_, Traits_> &&sel, Args_ &&...args) {
        return std::move(sel).Filter(std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    RowSelection<T_, Traits_> KeepEmpty(const RowSelection<T_, Traits_> &sel) {
        return sel.KeepEmpty();
    }

    template<class T_, class Traits_>
    RowSelection<T_, Traits_> KeepEmpty(RowSelection<T_, Traits_> &&sel) {
        return std::move(sel).KeepEmpty();
    }

    template<class T_, class Traits_>
    RowSelection<T_, Traits_> KeepNotEmpty(const RowSelection<T_, Traits_> &sel) {
        return sel.KeepNotEmpty();
    }

    template<class T_, class Traits_>
    RowSelection<T_, Traits_> KeepNotEmpty(RowSelection<T_, Traits_> &&sel) {
        return std::move(sel).KeepNotEmpty();
    }

    template<class T_, class Traits_, class... Args_>
    RowSelection<T_, Traits_> Remove(const RowSelection<T_, Traits_> &sel, Args_ &&...args) {
        return sel.Remove(std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    RowSelection<T_, Traits_> Remove(RowSelection<T_, Traits_> &&sel, Args_ &&...args) {
        return std::move(sel).Remove(std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    RowSelection<T_, Traits_> RemoveEmpty(const RowSelection<T_, Traits_> &sel) {
        return sel.RemoveEmpty();
    }

    template<class T_, class Traits_>
    RowSelection<T_, Traits_> RemoveEmpty(RowSelection<T_, Traits_> &&sel) {
        return std::move(sel).RemoveEmpty();
    }

    template<class T_, class Traits_>
    RowSelection<T_, Traits_> RemoveNotEmpty(const RowSelection<T_, Traits_> &sel) {
        return sel.RemoveNotEmpty();
    }

    template<class T_, class Traits_>
    RowSelection<T_, Traits_> RemoveNotEmpty(RowSelection<T_, Traits_> &&sel) {
        return std::move(sel).RemoveNotEmpty();
    }

    template<class T_, class Traits_, class... Args_>
    RowSelection<T_, Traits_> FilterRandomly(const RowSelection<T_, Traits_> &sel, Args_ &&...args) {
        return sel.FilterRandomly(std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    RowSelection<T_, Traits_> FilterRandomly(RowSelection<T_, Traits_> &&sel, Args_ &&...args) {
        return std::move(sel).FilterRandomly(std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    ColumnSelection<T_, Traits_> Filter(const ColumnSelection<T_, Traits_> &sel, Args_ &&...args) {
        return sel.Filter(std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    ColumnSelection<T_, Traits_> Filter(ColumnSelection<T_, Traits_> &&sel, Args_ &&...args) {
        return std::move(sel).Filter(std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    ColumnSelection<T_, Traits_> KeepEmpty(const ColumnSelection<T_, Traits_> &sel) {
        return sel.KeepEmpty();
    }

    template<class T_, class Traits_>
    ColumnSelection<T_, Traits_> KeepEmpty(ColumnSelection<T_, Traits_> &&sel) {
        return std::move(sel).KeepEmpty();
    }

    template<class T_, class Traits_>
    ColumnSelection<T_, Traits_> KeepNotEmpty(const ColumnSelection<T_, Traits_> &sel) {
        return sel.KeepNotEmpty();
    }

    template<class T_, class Traits_>
    ColumnSelection<T_, Traits_> KeepNotEmpty(ColumnSelection<T_, Traits_> &&sel) {
        return std::move(sel).KeepNotEmpty();
    }

    template<class T_, class Traits_, class... Args_>
    ColumnSelection<T_, Traits_> Remove(const ColumnSelection<T_, Traits_> &sel, Args_ &&...args) {
        return sel.Remove(std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    ColumnSelection<T_, Traits_> Remove(ColumnSelection<T_, Traits_> &&sel, Args_ &&...args) {
        return std::move(sel).Remove(std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    ColumnSelection<T_, Traits_> RemoveEmpty(const ColumnSelection<T_, Traits_> &sel) {
        return sel.RemoveEmpty();
    }

    template<class T_, class Traits_>
    ColumnSelection<T_, Traits_> RemoveEmpty(ColumnSelection<T_, Traits_> &&sel) {
        return std::move(sel).RemoveEmpty();
    }

    template<class T_, class Traits_>
    ColumnSelection<T_, Traits_> RemoveNotEmpty(const ColumnSelection<T_, Traits_> &sel) {
        return sel.RemoveNotEmpty();
    }

    template<class T_, class Traits_>
    ColumnSelection<T_, Traits_> RemoveNotEmpty(ColumnSelection<T_, Traits_> &&sel) {
        return std::move(sel).RemoveNotEmpty();
    }

    template<class T_, class Traits_, class... Args_>
    ColumnSelection<T_, Traits_> FilterRandomly(const ColumnSelection<T_, Traits_> &sel, Args_ &&...args) {
        return sel.FilterRandomly(std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    ColumnSelection<T_, Traits_> FilterRandomly(ColumnSelection<T_, Traits_> &&sel, Args_ &&...args) {
        return std::move(sel).FilterRandomly(std::forward<Args_>(args)...);
    }

    // ---- Member Forwarders for Generate & Filtering ----

    template<class T_, class Traits_>
    template<class Gen_, class U_,
             std::enable_if_t<!std::is_const_v<U_> && internal::IsGeneratorTo<Gen_, std::remove_const_t<T_>>::value, int>>
    void GridSelection<T_, Traits_>::Generate(Gen_ &&gen) {
        Containers::Generate(*this, std::forward<Gen_>(gen));
    }

    template<class T_, class Traits_>
    template<class Gen_, class U_,
             std::enable_if_t<!std::is_const_v<U_> && internal::IsGeneratorTo<Gen_, std::remove_const_t<T_>>::value, int>>
    void RowSelection<T_, Traits_>::Generate(Gen_ &&gen) {
        Containers::Generate(*this, std::forward<Gen_>(gen));
    }

    template<class T_, class Traits_>
    template<class... Args_>
    RowSelection<T_, Traits_> RowSelection<T_, Traits_>::Filter(Args_ &&...args) const & {
        RowSelection<T_, Traits_> copy = Duplicate();
        return std::move(copy).Filter(std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    RowSelection<T_, Traits_> RowSelection<T_, Traits_>::Filter(Args_ &&...args) && {
        indices.erase(std::remove_if(indices.begin(), indices.end(), [&](int r) {
            GridView<const RawType, Traits_> line(data + std::ptrdiff_t(r) * stride.Height, {size.Width, 1}, stride, {origin.X, origin.Y + r});
            return !internal::LineMatchesArgs<T_, Traits_>(line, std::forward<Args_>(args)...);
        }), indices.end());
        return std::move(*this);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    RowSelection<T_, Traits_> RowSelection<T_, Traits_>::Remove(Args_ &&...args) const & {
        RowSelection<T_, Traits_> copy = Duplicate();
        return std::move(copy).Remove(std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    RowSelection<T_, Traits_> RowSelection<T_, Traits_>::Remove(Args_ &&...args) && {
        indices.erase(std::remove_if(indices.begin(), indices.end(), [&](int r) {
            GridView<const RawType, Traits_> line(data + std::ptrdiff_t(r) * stride.Height, {size.Width, 1}, stride, {origin.X, origin.Y + r});
            return internal::LineMatchesArgs<T_, Traits_>(line, std::forward<Args_>(args)...);
        }), indices.end());
        return std::move(*this);
    }

    template<class T_, class Traits_>
    RowSelection<T_, Traits_> RowSelection<T_, Traits_>::KeepEmpty(MatchMode mode) const & {
        return Filter([](const RawType &cell) { return Traits_::IsEmpty(cell); }, mode);
    }

    template<class T_, class Traits_>
    RowSelection<T_, Traits_> RowSelection<T_, Traits_>::KeepEmpty(MatchMode mode) && {
        return std::move(*this).Filter([](const RawType &cell) { return Traits_::IsEmpty(cell); }, mode);
    }

    template<class T_, class Traits_>
    RowSelection<T_, Traits_> RowSelection<T_, Traits_>::KeepNotEmpty(MatchMode mode) const & {
        return Filter([](const RawType &cell) { return !Traits_::IsEmpty(cell); }, mode);
    }

    template<class T_, class Traits_>
    RowSelection<T_, Traits_> RowSelection<T_, Traits_>::KeepNotEmpty(MatchMode mode) && {
        return std::move(*this).Filter([](const RawType &cell) { return !Traits_::IsEmpty(cell); }, mode);
    }

    template<class T_, class Traits_>
    RowSelection<T_, Traits_> RowSelection<T_, Traits_>::RemoveEmpty(MatchMode mode) const & {
        return Remove([](const RawType &cell) { return Traits_::IsEmpty(cell); }, mode);
    }

    template<class T_, class Traits_>
    RowSelection<T_, Traits_> RowSelection<T_, Traits_>::RemoveEmpty(MatchMode mode) && {
        return std::move(*this).Remove([](const RawType &cell) { return Traits_::IsEmpty(cell); }, mode);
    }

    template<class T_, class Traits_>
    RowSelection<T_, Traits_> RowSelection<T_, Traits_>::RemoveNotEmpty(MatchMode mode) const & {
        return Remove([](const RawType &cell) { return !Traits_::IsEmpty(cell); }, mode);
    }

    template<class T_, class Traits_>
    RowSelection<T_, Traits_> RowSelection<T_, Traits_>::RemoveNotEmpty(MatchMode mode) && {
        return std::move(*this).Remove([](const RawType &cell) { return !Traits_::IsEmpty(cell); }, mode);
    }

    template<class T_, class Traits_>
    template<class PredOrVal_, std::enable_if_t<!std::is_same_v<std::decay_t<PredOrVal_>, bool>, int>>
    RowSelection<T_, Traits_> RowSelection<T_, Traits_>::Reject(PredOrVal_ &&arg, MatchMode mode) const & {
        RowSelection<T_, Traits_> copy = Duplicate();
        return std::move(copy).Reject(std::forward<PredOrVal_>(arg), mode);
    }

    template<class T_, class Traits_>
    template<class PredOrVal_, std::enable_if_t<!std::is_same_v<std::decay_t<PredOrVal_>, bool>, int>>
    RowSelection<T_, Traits_> RowSelection<T_, Traits_>::Reject(PredOrVal_ &&arg, MatchMode mode) && {
        auto makeLine = [&](int r) {
            return GridView<const RawType, Traits_>(data + std::ptrdiff_t(r) * stride.Height,
                                                    {size.Width, 1}, stride, {origin.X, origin.Y + r});
        };
        if(internal::LineSelectionShouldReject<T_, Traits_>(indices, makeLine, std::forward<PredOrVal_>(arg), mode)) {
            indices.clear();
        }
        return std::move(*this);
    }

    template<class T_, class Traits_>
    template<class Bool_, std::enable_if_t<std::is_same_v<std::decay_t<Bool_>, bool> &&
                                           internal::IsEqualityComparable<std::remove_const_t<T_>, Bool_>::value, int>>
    RowSelection<T_, Traits_> RowSelection<T_, Traits_>::Reject(Bool_ value, MatchMode mode) const & {
        RowSelection<T_, Traits_> copy = Duplicate();
        return std::move(copy).Reject(value, mode);
    }

    template<class T_, class Traits_>
    template<class Bool_, std::enable_if_t<std::is_same_v<std::decay_t<Bool_>, bool> &&
                                           internal::IsEqualityComparable<std::remove_const_t<T_>, Bool_>::value, int>>
    RowSelection<T_, Traits_> RowSelection<T_, Traits_>::Reject(Bool_ value, MatchMode mode) && {
        auto makeLine = [&](int r) {
            return GridView<const RawType, Traits_>(data + std::ptrdiff_t(r) * stride.Height,
                                                    {size.Width, 1}, stride, {origin.X, origin.Y + r});
        };
        if(internal::LineSelectionShouldReject<T_, Traits_>(indices, makeLine, value, mode)) {
            indices.clear();
        }
        return std::move(*this);
    }

    template<class T_, class Traits_>
    template<class Gen_, class U_,
             std::enable_if_t<!std::is_const_v<U_> && internal::IsGeneratorTo<Gen_, std::remove_const_t<T_>>::value, int>>
    void ColumnSelection<T_, Traits_>::Generate(Gen_ &&gen) {
        Containers::Generate(*this, std::forward<Gen_>(gen));
    }

    template<class T_, class Traits_>
    template<class... Args_>
    ColumnSelection<T_, Traits_> ColumnSelection<T_, Traits_>::Filter(Args_ &&...args) const & {
        ColumnSelection<T_, Traits_> copy = Duplicate();
        return std::move(copy).Filter(std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    ColumnSelection<T_, Traits_> ColumnSelection<T_, Traits_>::Filter(Args_ &&...args) && {
        indices.erase(std::remove_if(indices.begin(), indices.end(), [&](int c) {
            GridView<const RawType, Traits_> line(data + std::ptrdiff_t(c) * stride.Width, {1, size.Height}, stride, {origin.X + c, origin.Y});
            return !internal::LineMatchesArgs<T_, Traits_>(line, std::forward<Args_>(args)...);
        }), indices.end());
        return std::move(*this);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    ColumnSelection<T_, Traits_> ColumnSelection<T_, Traits_>::Remove(Args_ &&...args) const & {
        ColumnSelection<T_, Traits_> copy = Duplicate();
        return std::move(copy).Remove(std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    ColumnSelection<T_, Traits_> ColumnSelection<T_, Traits_>::Remove(Args_ &&...args) && {
        indices.erase(std::remove_if(indices.begin(), indices.end(), [&](int c) {
            GridView<const RawType, Traits_> line(data + std::ptrdiff_t(c) * stride.Width, {1, size.Height}, stride, {origin.X + c, origin.Y});
            return internal::LineMatchesArgs<T_, Traits_>(line, std::forward<Args_>(args)...);
        }), indices.end());
        return std::move(*this);
    }

    template<class T_, class Traits_>
    ColumnSelection<T_, Traits_> ColumnSelection<T_, Traits_>::KeepEmpty(MatchMode mode) const & {
        return Filter([](const RawType &cell) { return Traits_::IsEmpty(cell); }, mode);
    }

    template<class T_, class Traits_>
    ColumnSelection<T_, Traits_> ColumnSelection<T_, Traits_>::KeepEmpty(MatchMode mode) && {
        return std::move(*this).Filter([](const RawType &cell) { return Traits_::IsEmpty(cell); }, mode);
    }

    template<class T_, class Traits_>
    ColumnSelection<T_, Traits_> ColumnSelection<T_, Traits_>::KeepNotEmpty(MatchMode mode) const & {
        return Filter([](const RawType &cell) { return !Traits_::IsEmpty(cell); }, mode);
    }

    template<class T_, class Traits_>
    ColumnSelection<T_, Traits_> ColumnSelection<T_, Traits_>::KeepNotEmpty(MatchMode mode) && {
        return std::move(*this).Filter([](const RawType &cell) { return !Traits_::IsEmpty(cell); }, mode);
    }

    template<class T_, class Traits_>
    ColumnSelection<T_, Traits_> ColumnSelection<T_, Traits_>::RemoveEmpty(MatchMode mode) const & {
        return Remove([](const RawType &cell) { return Traits_::IsEmpty(cell); }, mode);
    }

    template<class T_, class Traits_>
    ColumnSelection<T_, Traits_> ColumnSelection<T_, Traits_>::RemoveEmpty(MatchMode mode) && {
        return std::move(*this).Remove([](const RawType &cell) { return Traits_::IsEmpty(cell); }, mode);
    }

    template<class T_, class Traits_>
    ColumnSelection<T_, Traits_> ColumnSelection<T_, Traits_>::RemoveNotEmpty(MatchMode mode) const & {
        return Remove([](const RawType &cell) { return !Traits_::IsEmpty(cell); }, mode);
    }

    template<class T_, class Traits_>
    ColumnSelection<T_, Traits_> ColumnSelection<T_, Traits_>::RemoveNotEmpty(MatchMode mode) && {
        return std::move(*this).Remove([](const RawType &cell) { return !Traits_::IsEmpty(cell); }, mode);
    }

    template<class T_, class Traits_>
    template<class PredOrVal_, std::enable_if_t<!std::is_same_v<std::decay_t<PredOrVal_>, bool>, int>>
    ColumnSelection<T_, Traits_> ColumnSelection<T_, Traits_>::Reject(PredOrVal_ &&arg, MatchMode mode) const & {
        ColumnSelection<T_, Traits_> copy = Duplicate();
        return std::move(copy).Reject(std::forward<PredOrVal_>(arg), mode);
    }

    template<class T_, class Traits_>
    template<class PredOrVal_, std::enable_if_t<!std::is_same_v<std::decay_t<PredOrVal_>, bool>, int>>
    ColumnSelection<T_, Traits_> ColumnSelection<T_, Traits_>::Reject(PredOrVal_ &&arg, MatchMode mode) && {
        auto makeLine = [&](int c) {
            return GridView<const RawType, Traits_>(data + std::ptrdiff_t(c) * stride.Width,
                                                    {1, size.Height}, stride, {origin.X + c, origin.Y});
        };
        if(internal::LineSelectionShouldReject<T_, Traits_>(indices, makeLine, std::forward<PredOrVal_>(arg), mode)) {
            indices.clear();
        }
        return std::move(*this);
    }

    template<class T_, class Traits_>
    template<class Bool_, std::enable_if_t<std::is_same_v<std::decay_t<Bool_>, bool> &&
                                           internal::IsEqualityComparable<std::remove_const_t<T_>, Bool_>::value, int>>
    ColumnSelection<T_, Traits_> ColumnSelection<T_, Traits_>::Reject(Bool_ value, MatchMode mode) const & {
        ColumnSelection<T_, Traits_> copy = Duplicate();
        return std::move(copy).Reject(value, mode);
    }

    template<class T_, class Traits_>
    template<class Bool_, std::enable_if_t<std::is_same_v<std::decay_t<Bool_>, bool> &&
                                           internal::IsEqualityComparable<std::remove_const_t<T_>, Bool_>::value, int>>
    ColumnSelection<T_, Traits_> ColumnSelection<T_, Traits_>::Reject(Bool_ value, MatchMode mode) && {
        auto makeLine = [&](int c) {
            return GridView<const RawType, Traits_>(data + std::ptrdiff_t(c) * stride.Width,
                                                    {1, size.Height}, stride, {origin.X + c, origin.Y});
        };
        if(internal::LineSelectionShouldReject<T_, Traits_>(indices, makeLine, value, mode)) {
            indices.clear();
        }
        return std::move(*this);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    RowSelection<T_, Traits_> GridView<T_, Traits_>::RowRange::Filter(Args_ &&...args) const {
        return Containers::FindRows(grid, std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    RowSelection<T_, Traits_> GridView<T_, Traits_>::RowRange::KeepEmpty(MatchMode mode) const {
        return Containers::FindRows(grid, [](const std::remove_const_t<T_> &cell) { return Traits_::IsEmpty(cell); }, mode);
    }

    template<class T_, class Traits_>
    RowSelection<T_, Traits_> GridView<T_, Traits_>::RowRange::KeepNotEmpty(MatchMode mode) const {
        return Containers::FindRows(grid, [](const std::remove_const_t<T_> &cell) { return !Traits_::IsEmpty(cell); }, mode);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    RowSelection<T_, Traits_> GridView<T_, Traits_>::RowRange::Remove(Args_ &&...args) const {
        std::vector<int> idx;
        idx.reserve(size_t(grid.GetHeight()));
        for(int y = 0; y < grid.GetHeight(); ++y) {
            GridView<const std::remove_const_t<T_>, Traits_> line(
                grid.GetData() + std::ptrdiff_t(y) * grid.GetStride().Height,
                {grid.GetWidth(), 1}, grid.GetStride(),
                {grid.GetOrigin().X, grid.GetOrigin().Y + y});
            if(!internal::LineMatchesArgs<T_, Traits_>(line, std::forward<Args_>(args)...)) {
                idx.push_back(y);
            }
        }
        return RowSelection<T_, Traits_>(grid, std::move(idx));
    }

    template<class T_, class Traits_>
    RowSelection<T_, Traits_> GridView<T_, Traits_>::RowRange::RemoveEmpty(MatchMode mode) const {
        return Remove([](const std::remove_const_t<T_> &cell) { return Traits_::IsEmpty(cell); }, mode);
    }

    template<class T_, class Traits_>
    RowSelection<T_, Traits_> GridView<T_, Traits_>::RowRange::RemoveNotEmpty(MatchMode mode) const {
        return Remove([](const std::remove_const_t<T_> &cell) { return !Traits_::IsEmpty(cell); }, mode);
    }

    template<class T_, class Traits_>
    template<class Real_, class URBG_, std::enable_if_t<std::is_floating_point_v<Real_>, int>>
    RowSelection<T_, Traits_> GridView<T_, Traits_>::RowRange::FilterRandomly(Real_ ratio, URBG_ &&rng) const {
        std::vector<int> idx;
        idx.reserve(size_t(grid.GetHeight()));
        for(int y = 0; y < grid.GetHeight(); ++y) { idx.push_back(y); }
        internal::FilterVectorRandomlyRatio(idx, double(ratio), rng);
        return RowSelection<T_, Traits_>(grid, std::move(idx));
    }

    template<class T_, class Traits_>
    template<class Real_, std::enable_if_t<std::is_floating_point_v<Real_>, int>>
    RowSelection<T_, Traits_> GridView<T_, Traits_>::RowRange::FilterRandomly(Real_ ratio) const {
        return FilterRandomly(ratio, internal::DefaultGridRng());
    }

    template<class T_, class Traits_>
    template<class Int_, class URBG_,
             std::enable_if_t<std::is_integral_v<Int_> && !std::is_same_v<Int_, bool>, int>>
    RowSelection<T_, Traits_> GridView<T_, Traits_>::RowRange::FilterRandomly(Int_ count, URBG_ &&rng) const {
        std::vector<int> idx;
        idx.reserve(size_t(grid.GetHeight()));
        for(int y = 0; y < grid.GetHeight(); ++y) { idx.push_back(y); }
        internal::FilterVectorRandomlyCount(idx, count <= 0 ? size_t(0) : size_t(count), rng);
        return RowSelection<T_, Traits_>(grid, std::move(idx));
    }

    template<class T_, class Traits_>
    template<class Int_,
             std::enable_if_t<std::is_integral_v<Int_> && !std::is_same_v<Int_, bool>, int>>
    RowSelection<T_, Traits_> GridView<T_, Traits_>::RowRange::FilterRandomly(Int_ count) const {
        return FilterRandomly(count, internal::DefaultGridRng());
    }

    template<class T_, class Traits_>
    template<class... Args_>
    ColumnSelection<T_, Traits_> GridView<T_, Traits_>::ColumnRange::Filter(Args_ &&...args) const {
        return Containers::FindColumns(grid, std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    ColumnSelection<T_, Traits_> GridView<T_, Traits_>::ColumnRange::KeepEmpty(MatchMode mode) const {
        return Containers::FindColumns(grid, [](const std::remove_const_t<T_> &cell) { return Traits_::IsEmpty(cell); }, mode);
    }

    template<class T_, class Traits_>
    ColumnSelection<T_, Traits_> GridView<T_, Traits_>::ColumnRange::KeepNotEmpty(MatchMode mode) const {
        return Containers::FindColumns(grid, [](const std::remove_const_t<T_> &cell) { return !Traits_::IsEmpty(cell); }, mode);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    ColumnSelection<T_, Traits_> GridView<T_, Traits_>::ColumnRange::Remove(Args_ &&...args) const {
        std::vector<int> idx;
        idx.reserve(size_t(grid.GetWidth()));
        for(int x = 0; x < grid.GetWidth(); ++x) {
            GridView<const std::remove_const_t<T_>, Traits_> line(
                grid.GetData() + std::ptrdiff_t(x) * grid.GetStride().Width,
                {1, grid.GetHeight()}, grid.GetStride(),
                {grid.GetOrigin().X + x, grid.GetOrigin().Y});
            if(!internal::LineMatchesArgs<T_, Traits_>(line, std::forward<Args_>(args)...)) {
                idx.push_back(x);
            }
        }
        return ColumnSelection<T_, Traits_>(grid, std::move(idx));
    }

    template<class T_, class Traits_>
    ColumnSelection<T_, Traits_> GridView<T_, Traits_>::ColumnRange::RemoveEmpty(MatchMode mode) const {
        return Remove([](const std::remove_const_t<T_> &cell) { return Traits_::IsEmpty(cell); }, mode);
    }

    template<class T_, class Traits_>
    ColumnSelection<T_, Traits_> GridView<T_, Traits_>::ColumnRange::RemoveNotEmpty(MatchMode mode) const {
        return Remove([](const std::remove_const_t<T_> &cell) { return !Traits_::IsEmpty(cell); }, mode);
    }

    template<class T_, class Traits_>
    template<class Real_, class URBG_, std::enable_if_t<std::is_floating_point_v<Real_>, int>>
    ColumnSelection<T_, Traits_> GridView<T_, Traits_>::ColumnRange::FilterRandomly(Real_ ratio, URBG_ &&rng) const {
        std::vector<int> idx;
        idx.reserve(size_t(grid.GetWidth()));
        for(int x = 0; x < grid.GetWidth(); ++x) { idx.push_back(x); }
        internal::FilterVectorRandomlyRatio(idx, double(ratio), rng);
        return ColumnSelection<T_, Traits_>(grid, std::move(idx));
    }

    template<class T_, class Traits_>
    template<class Real_, std::enable_if_t<std::is_floating_point_v<Real_>, int>>
    ColumnSelection<T_, Traits_> GridView<T_, Traits_>::ColumnRange::FilterRandomly(Real_ ratio) const {
        return FilterRandomly(ratio, internal::DefaultGridRng());
    }

    template<class T_, class Traits_>
    template<class Int_, class URBG_,
             std::enable_if_t<std::is_integral_v<Int_> && !std::is_same_v<Int_, bool>, int>>
    ColumnSelection<T_, Traits_> GridView<T_, Traits_>::ColumnRange::FilterRandomly(Int_ count, URBG_ &&rng) const {
        std::vector<int> idx;
        idx.reserve(size_t(grid.GetWidth()));
        for(int x = 0; x < grid.GetWidth(); ++x) { idx.push_back(x); }
        internal::FilterVectorRandomlyCount(idx, count <= 0 ? size_t(0) : size_t(count), rng);
        return ColumnSelection<T_, Traits_>(grid, std::move(idx));
    }

    template<class T_, class Traits_>
    template<class Int_,
             std::enable_if_t<std::is_integral_v<Int_> && !std::is_same_v<Int_, bool>, int>>
    ColumnSelection<T_, Traits_> GridView<T_, Traits_>::ColumnRange::FilterRandomly(Int_ count) const {
        return FilterRandomly(count, internal::DefaultGridRng());
    }

    template<class T_, class Traits_>
    template<class Gen_, class U_,
             std::enable_if_t<!std::is_const_v<U_> && internal::IsGeneratorTo<Gen_, std::remove_const_t<U_>>::value, int>>
    void GridView<T_, Traits_>::Generate(Gen_ &&gen) {
        Containers::Generate(*this, std::forward<Gen_>(gen));
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<T_, Traits_> GridView<T_, Traits_>::Filter(Args_ &&...args) {
        return Containers::Filter(*this, std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<const T_, Traits_> GridView<T_, Traits_>::Filter(Args_ &&...args) const {
        return Containers::Filter(GridView<const T_, Traits_>(data, size, stride, origin), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    GridSelection<T_, Traits_> GridView<T_, Traits_>::KeepEmpty() {
        return Containers::KeepEmpty(*this);
    }

    template<class T_, class Traits_>
    GridSelection<const T_, Traits_> GridView<T_, Traits_>::KeepEmpty() const {
        return Containers::KeepEmpty(GridView<const T_, Traits_>(data, size, stride, origin));
    }

    template<class T_, class Traits_>
    GridSelection<T_, Traits_> GridView<T_, Traits_>::KeepNotEmpty() {
        return Containers::KeepNotEmpty(*this);
    }

    template<class T_, class Traits_>
    GridSelection<const T_, Traits_> GridView<T_, Traits_>::KeepNotEmpty() const {
        return Containers::KeepNotEmpty(GridView<const T_, Traits_>(data, size, stride, origin));
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<T_, Traits_> GridView<T_, Traits_>::Remove(Args_ &&...args) {
        return Containers::Remove(*this, std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<const T_, Traits_> GridView<T_, Traits_>::Remove(Args_ &&...args) const {
        return Containers::Remove(GridView<const T_, Traits_>(data, size, stride, origin), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    GridSelection<T_, Traits_> GridView<T_, Traits_>::RemoveEmpty() {
        return Containers::RemoveEmpty(*this);
    }

    template<class T_, class Traits_>
    GridSelection<const T_, Traits_> GridView<T_, Traits_>::RemoveEmpty() const {
        return Containers::RemoveEmpty(GridView<const T_, Traits_>(data, size, stride, origin));
    }

    template<class T_, class Traits_>
    GridSelection<T_, Traits_> GridView<T_, Traits_>::RemoveNotEmpty() {
        return Containers::RemoveNotEmpty(*this);
    }

    template<class T_, class Traits_>
    GridSelection<const T_, Traits_> GridView<T_, Traits_>::RemoveNotEmpty() const {
        return Containers::RemoveNotEmpty(GridView<const T_, Traits_>(data, size, stride, origin));
    }

    template<class T_, class Traits_>
    template<class Real_, class URBG_, std::enable_if_t<std::is_floating_point_v<Real_>, int>>
    GridSelection<T_, Traits_> GridView<T_, Traits_>::FilterRandomly(Real_ ratio, URBG_ &&rng) {
        return Containers::FilterRandomly(*this, ratio, std::forward<URBG_>(rng));
    }

    template<class T_, class Traits_>
    template<class Real_, class URBG_, std::enable_if_t<std::is_floating_point_v<Real_>, int>>
    GridSelection<const T_, Traits_> GridView<T_, Traits_>::FilterRandomly(Real_ ratio, URBG_ &&rng) const {
        return Containers::FilterRandomly(GridView<const T_, Traits_>(data, size, stride, origin), ratio, std::forward<URBG_>(rng));
    }

    template<class T_, class Traits_>
    template<class Real_, std::enable_if_t<std::is_floating_point_v<Real_>, int>>
    GridSelection<T_, Traits_> GridView<T_, Traits_>::FilterRandomly(Real_ ratio) {
        return Containers::FilterRandomly(*this, ratio);
    }

    template<class T_, class Traits_>
    template<class Real_, std::enable_if_t<std::is_floating_point_v<Real_>, int>>
    GridSelection<const T_, Traits_> GridView<T_, Traits_>::FilterRandomly(Real_ ratio) const {
        return Containers::FilterRandomly(GridView<const T_, Traits_>(data, size, stride, origin), ratio);
    }

    template<class T_, class Traits_>
    template<class Int_, class URBG_,
             std::enable_if_t<std::is_integral_v<Int_> && !std::is_same_v<Int_, bool>, int>>
    GridSelection<T_, Traits_> GridView<T_, Traits_>::FilterRandomly(Int_ count, URBG_ &&rng) {
        return Containers::FilterRandomly(*this, count, std::forward<URBG_>(rng));
    }

    template<class T_, class Traits_>
    template<class Int_, class URBG_,
             std::enable_if_t<std::is_integral_v<Int_> && !std::is_same_v<Int_, bool>, int>>
    GridSelection<const T_, Traits_> GridView<T_, Traits_>::FilterRandomly(Int_ count, URBG_ &&rng) const {
        return Containers::FilterRandomly(GridView<const T_, Traits_>(data, size, stride, origin), count, std::forward<URBG_>(rng));
    }

    template<class T_, class Traits_>
    template<class Int_,
             std::enable_if_t<std::is_integral_v<Int_> && !std::is_same_v<Int_, bool>, int>>
    GridSelection<T_, Traits_> GridView<T_, Traits_>::FilterRandomly(Int_ count) {
        return Containers::FilterRandomly(*this, count);
    }

    template<class T_, class Traits_>
    template<class Int_,
             std::enable_if_t<std::is_integral_v<Int_> && !std::is_same_v<Int_, bool>, int>>
    GridSelection<const T_, Traits_> GridView<T_, Traits_>::FilterRandomly(Int_ count) const {
        return Containers::FilterRandomly(GridView<const T_, Traits_>(data, size, stride, origin), count);
    }

    template<class T_, class Traits_>
    template<class Gen_,
             std::enable_if_t<internal::IsGeneratorTo<Gen_, T_>::value, int>>
    void Grid<T_, Traits_>::Generate(Gen_ &&gen) {
        Containers::Generate(GetView(), std::forward<Gen_>(gen));
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<T_, Traits_> Grid<T_, Traits_>::Filter(Args_ &&...args) {
        return Containers::Filter(GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<const T_, Traits_> Grid<T_, Traits_>::Filter(Args_ &&...args) const {
        return Containers::Filter(GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    GridSelection<T_, Traits_> Grid<T_, Traits_>::KeepEmpty() {
        return Containers::KeepEmpty(GetView());
    }

    template<class T_, class Traits_>
    GridSelection<const T_, Traits_> Grid<T_, Traits_>::KeepEmpty() const {
        return Containers::KeepEmpty(GetView());
    }

    template<class T_, class Traits_>
    GridSelection<T_, Traits_> Grid<T_, Traits_>::KeepNotEmpty() {
        return Containers::KeepNotEmpty(GetView());
    }

    template<class T_, class Traits_>
    GridSelection<const T_, Traits_> Grid<T_, Traits_>::KeepNotEmpty() const {
        return Containers::KeepNotEmpty(GetView());
    }

    template<class T_, class Traits_>
    template<class Real_, class URBG_, std::enable_if_t<std::is_floating_point_v<Real_>, int>>
    GridSelection<T_, Traits_> Grid<T_, Traits_>::FilterRandomly(Real_ ratio, URBG_ &&rng) {
        return Containers::FilterRandomly(GetView(), ratio, std::forward<URBG_>(rng));
    }

    template<class T_, class Traits_>
    template<class Real_, class URBG_, std::enable_if_t<std::is_floating_point_v<Real_>, int>>
    GridSelection<const T_, Traits_> Grid<T_, Traits_>::FilterRandomly(Real_ ratio, URBG_ &&rng) const {
        return Containers::FilterRandomly(GetView(), ratio, std::forward<URBG_>(rng));
    }

    template<class T_, class Traits_>
    template<class Real_, std::enable_if_t<std::is_floating_point_v<Real_>, int>>
    GridSelection<T_, Traits_> Grid<T_, Traits_>::FilterRandomly(Real_ ratio) {
        return Containers::FilterRandomly(GetView(), ratio);
    }

    template<class T_, class Traits_>
    template<class Real_, std::enable_if_t<std::is_floating_point_v<Real_>, int>>
    GridSelection<const T_, Traits_> Grid<T_, Traits_>::FilterRandomly(Real_ ratio) const {
        return Containers::FilterRandomly(GetView(), ratio);
    }

    template<class T_, class Traits_>
    template<class Int_, class URBG_,
             std::enable_if_t<std::is_integral_v<Int_> && !std::is_same_v<Int_, bool>, int>>
    GridSelection<T_, Traits_> Grid<T_, Traits_>::FilterRandomly(Int_ count, URBG_ &&rng) {
        return Containers::FilterRandomly(GetView(), count, std::forward<URBG_>(rng));
    }

    template<class T_, class Traits_>
    template<class Int_, class URBG_,
             std::enable_if_t<std::is_integral_v<Int_> && !std::is_same_v<Int_, bool>, int>>
    GridSelection<const T_, Traits_> Grid<T_, Traits_>::FilterRandomly(Int_ count, URBG_ &&rng) const {
        return Containers::FilterRandomly(GetView(), count, std::forward<URBG_>(rng));
    }

    template<class T_, class Traits_>
    template<class Int_,
             std::enable_if_t<std::is_integral_v<Int_> && !std::is_same_v<Int_, bool>, int>>
    GridSelection<T_, Traits_> Grid<T_, Traits_>::FilterRandomly(Int_ count) {
        return Containers::FilterRandomly(GetView(), count);
    }

    template<class T_, class Traits_>
    template<class Int_,
             std::enable_if_t<std::is_integral_v<Int_> && !std::is_same_v<Int_, bool>, int>>
    GridSelection<const T_, Traits_> Grid<T_, Traits_>::FilterRandomly(Int_ count) const {
        return Containers::FilterRandomly(GetView(), count);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<T_, Traits_> Grid<T_, Traits_>::Remove(Args_ &&...args) {
        return Containers::Remove(GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<const T_, Traits_> Grid<T_, Traits_>::Remove(Args_ &&...args) const {
        return Containers::Remove(GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    GridSelection<T_, Traits_> Grid<T_, Traits_>::RemoveEmpty() {
        return Containers::RemoveEmpty(GetView());
    }

    template<class T_, class Traits_>
    GridSelection<const T_, Traits_> Grid<T_, Traits_>::RemoveEmpty() const {
        return Containers::RemoveEmpty(GetView());
    }

    template<class T_, class Traits_>
    GridSelection<T_, Traits_> Grid<T_, Traits_>::RemoveNotEmpty() {
        return Containers::RemoveNotEmpty(GetView());
    }

    template<class T_, class Traits_>
    GridSelection<const T_, Traits_> Grid<T_, Traits_>::RemoveNotEmpty() const {
        return Containers::RemoveNotEmpty(GetView());
    }

    // =========================================================================
    // Circle
    // =========================================================================

    /// Returns a GridSelection containing all in-bounds cells within radius of center under metric.
    /// Uses view.GetOrigin() when computing hexagonal distances/centers on sliced views.
    template<class T_, class Traits_>
    GridSelection<T_, Traits_> Circle(GridView<T_, Traits_> view, Geometry::Point center, float radius,
                                      DistanceMetric metric = DistanceMetric::Euclidean,
                                      bool includeOrigin = true,
                                      Connectivity connectivity = Traits_::DefaultConnectivity) {
        std::vector<Geometry::Point> pts;
        const int w = view.GetWidth();
        const int h = view.GetHeight();
        if(w == 0 || h == 0 || radius < 0.0f) {
            return GridSelection<T_, Traits_>(view.GetData(), view.GetSize(), view.GetStride(), std::move(pts));
        }

        const bool hexEuclid = (metric == DistanceMetric::Euclidean && IsHexConnectivity(connectivity));
        const int span = hexEuclid ? (int(std::ceil(radius / 0.8660254f)) + 1) : int(std::ceil(radius));
        const int minX = std::max(0, center.X - span);
        const int maxX = std::min(w - 1, center.X + span);
        const int minY = std::max(0, center.Y - span);
        const int maxY = std::min(h - 1, center.Y + span);

        const Geometry::Point origin = view.GetOrigin();
        const float limit = radius + 1e-5f;
        internal::DispatchDistanceFunc(center, origin, metric, connectivity, [&](auto distFn) {
            for(int y = minY; y <= maxY; ++y) {
                for(int x = minX; x <= maxX; ++x) {
                    const Geometry::Point p{x, y};
                    if(!includeOrigin && p == center) {
                        continue;
                    }
                    if(distFn(p) <= limit) {
                        pts.push_back(p);
                    }
                }
            }
        });
        return GridSelection<T_, Traits_>(view.GetData(), view.GetSize(), view.GetStride(), std::move(pts));
    }

    template<class T_, class Traits_>
    GridSelection<T_, Traits_> Circle(GridView<T_, Traits_> view, int x, int y, float radius,
                                      DistanceMetric metric = DistanceMetric::Euclidean,
                                      bool includeOrigin = true,
                                      Connectivity connectivity = Traits_::DefaultConnectivity) {
        return Circle(view, Geometry::Point{x, y}, radius, metric, includeOrigin, connectivity);
    }

    /// Returns a GridSelection containing all in-bounds cells within radius of fractional center under metric.
    /// Useful for half-cell offsets (e.g. `{2.5f, 2.5f}`). Uses view.GetOrigin() for hexagonal modes.
    template<class T_, class Traits_>
    GridSelection<T_, Traits_> Circle(GridView<T_, Traits_> view, Geometry::Pointf center, float radius,
                                      DistanceMetric metric = DistanceMetric::Euclidean,
                                      bool includeOrigin = true,
                                      Connectivity connectivity = Traits_::DefaultConnectivity) {
        std::vector<Geometry::Point> pts;
        const int w = view.GetWidth();
        const int h = view.GetHeight();
        if(w == 0 || h == 0 || radius < 0.0f) {
            return GridSelection<T_, Traits_>(view.GetData(), view.GetSize(), view.GetStride(), std::move(pts));
        }

        const bool hexEuclid = (metric == DistanceMetric::Euclidean && IsHexConnectivity(connectivity));
        const int span = hexEuclid ? (int(std::ceil(radius / 0.8660254f)) + 1) : int(std::ceil(radius));
        const int minX = std::max(0, int(std::floor(center.X)) - span);
        const int maxX = std::min(w - 1, int(std::ceil(center.X)) + span);
        const int minY = std::max(0, int(std::floor(center.Y)) - span);
        const int maxY = std::min(h - 1, int(std::ceil(center.Y)) + span);

        const Geometry::Point origin = view.GetOrigin();
        const float limit = radius + 1e-5f;
        internal::DispatchDistanceFunc(center, origin, metric, connectivity, [&](auto distFn) {
            for(int y = minY; y <= maxY; ++y) {
                for(int x = minX; x <= maxX; ++x) {
                    const Geometry::Point p{x, y};
                    if(!includeOrigin &&
                       std::abs(float(p.X) - center.X) <= 1e-5f &&
                       std::abs(float(p.Y) - center.Y) <= 1e-5f) {
                        continue;
                    }
                    if(distFn(p) <= limit) {
                        pts.push_back(p);
                    }
                }
            }
        });
        return GridSelection<T_, Traits_>(view.GetData(), view.GetSize(), view.GetStride(), std::move(pts));
    }

    template<class T_, class Traits_>
    GridSelection<T_, Traits_> Circle(GridView<T_, Traits_> view, float x, float y, float radius,
                                      DistanceMetric metric = DistanceMetric::Euclidean,
                                      bool includeOrigin = true,
                                      Connectivity connectivity = Traits_::DefaultConnectivity) {
        return Circle(view, Geometry::Pointf{x, y}, radius, metric, includeOrigin, connectivity);
    }

    template<class T_, class Traits_, class... Args_>
    GridSelection<T_, Traits_> Circle(Grid<T_, Traits_> &grid, Args_ &&...args) {
        return Circle(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    GridSelection<const T_, Traits_> Circle(const Grid<T_, Traits_> &grid, Args_ &&...args) {
        return Circle(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    GridSelection<T_, Traits_> GridView<T_, Traits_>::Circle(Geometry::Point center, float radius,
                                                             DistanceMetric metric, bool includeOrigin,
                                                             Connectivity connectivity) {
        return Containers::Circle(*this, center, radius, metric, includeOrigin, connectivity);
    }

    template<class T_, class Traits_>
    GridSelection<T_, Traits_> GridView<T_, Traits_>::Circle(int x, int y, float radius,
                                                             DistanceMetric metric, bool includeOrigin,
                                                             Connectivity connectivity) {
        return Containers::Circle(*this, Geometry::Point{x, y}, radius, metric, includeOrigin, connectivity);
    }

    template<class T_, class Traits_>
    GridSelection<const T_, Traits_> GridView<T_, Traits_>::Circle(Geometry::Point center, float radius,
                                                                   DistanceMetric metric, bool includeOrigin,
                                                                   Connectivity connectivity) const {
        return Containers::Circle(GridView<const T_, Traits_>(data, size, stride, origin), center, radius, metric, includeOrigin, connectivity);
    }

    template<class T_, class Traits_>
    GridSelection<const T_, Traits_> GridView<T_, Traits_>::Circle(int x, int y, float radius,
                                                                   DistanceMetric metric, bool includeOrigin,
                                                                   Connectivity connectivity) const {
        return Containers::Circle(GridView<const T_, Traits_>(data, size, stride, origin), Geometry::Point{x, y}, radius, metric, includeOrigin, connectivity);
    }

    template<class T_, class Traits_>
    GridSelection<T_, Traits_> GridView<T_, Traits_>::Circle(Geometry::Pointf center, float radius,
                                                             DistanceMetric metric, bool includeOrigin,
                                                             Connectivity connectivity) {
        return Containers::Circle(*this, center, radius, metric, includeOrigin, connectivity);
    }

    template<class T_, class Traits_>
    GridSelection<T_, Traits_> GridView<T_, Traits_>::Circle(float x, float y, float radius,
                                                             DistanceMetric metric, bool includeOrigin,
                                                             Connectivity connectivity) {
        return Containers::Circle(*this, Geometry::Pointf{x, y}, radius, metric, includeOrigin, connectivity);
    }

    template<class T_, class Traits_>
    GridSelection<const T_, Traits_> GridView<T_, Traits_>::Circle(Geometry::Pointf center, float radius,
                                                                   DistanceMetric metric, bool includeOrigin,
                                                                   Connectivity connectivity) const {
        return Containers::Circle(GridView<const T_, Traits_>(data, size, stride, origin), center, radius, metric, includeOrigin, connectivity);
    }

    template<class T_, class Traits_>
    GridSelection<const T_, Traits_> GridView<T_, Traits_>::Circle(float x, float y, float radius,
                                                                   DistanceMetric metric, bool includeOrigin,
                                                                   Connectivity connectivity) const {
        return Containers::Circle(GridView<const T_, Traits_>(data, size, stride, origin), Geometry::Pointf{x, y}, radius, metric, includeOrigin, connectivity);
    }

    template<class T_, class Traits_>
    GridSelection<T_, Traits_> Grid<T_, Traits_>::Circle(Geometry::Point center, float radius,
                                                         DistanceMetric metric, bool includeOrigin,
                                                         Connectivity connectivity) {
        return Containers::Circle(GetView(), center, radius, metric, includeOrigin, connectivity);
    }

    template<class T_, class Traits_>
    GridSelection<T_, Traits_> Grid<T_, Traits_>::Circle(int x, int y, float radius,
                                                         DistanceMetric metric, bool includeOrigin,
                                                         Connectivity connectivity) {
        return Containers::Circle(GetView(), Geometry::Point{x, y}, radius, metric, includeOrigin, connectivity);
    }

    template<class T_, class Traits_>
    GridSelection<const T_, Traits_> Grid<T_, Traits_>::Circle(Geometry::Point center, float radius,
                                                               DistanceMetric metric, bool includeOrigin,
                                                               Connectivity connectivity) const {
        return Containers::Circle(GetView(), center, radius, metric, includeOrigin, connectivity);
    }

    template<class T_, class Traits_>
    GridSelection<const T_, Traits_> Grid<T_, Traits_>::Circle(int x, int y, float radius,
                                                               DistanceMetric metric, bool includeOrigin,
                                                               Connectivity connectivity) const {
        return Containers::Circle(GetView(), Geometry::Point{x, y}, radius, metric, includeOrigin, connectivity);
    }

    template<class T_, class Traits_>
    GridSelection<T_, Traits_> Grid<T_, Traits_>::Circle(Geometry::Pointf center, float radius,
                                                         DistanceMetric metric, bool includeOrigin,
                                                         Connectivity connectivity) {
        return Containers::Circle(GetView(), center, radius, metric, includeOrigin, connectivity);
    }

    template<class T_, class Traits_>
    GridSelection<T_, Traits_> Grid<T_, Traits_>::Circle(float x, float y, float radius,
                                                         DistanceMetric metric, bool includeOrigin,
                                                         Connectivity connectivity) {
        return Containers::Circle(GetView(), Geometry::Pointf{x, y}, radius, metric, includeOrigin, connectivity);
    }

    template<class T_, class Traits_>
    GridSelection<const T_, Traits_> Grid<T_, Traits_>::Circle(Geometry::Pointf center, float radius,
                                                               DistanceMetric metric, bool includeOrigin,
                                                               Connectivity connectivity) const {
        return Containers::Circle(GetView(), center, radius, metric, includeOrigin, connectivity);
    }

    template<class T_, class Traits_>
    GridSelection<const T_, Traits_> Grid<T_, Traits_>::Circle(float x, float y, float radius,
                                                               DistanceMetric metric, bool includeOrigin,
                                                               Connectivity connectivity) const {
        return Containers::Circle(GetView(), Geometry::Pointf{x, y}, radius, metric, includeOrigin, connectivity);
    }

    // =========================================================================
    // VisibleCells (Field of View)
    // =========================================================================

    /// @cond INTERNAL
    namespace internal {

        inline float WrapAnglePi(float a) noexcept {
            static constexpr float Pi = 3.14159265358979323846f;
            static constexpr float TwoPi = 6.2831853071795864769f;
            while(a > Pi) { a -= TwoPi; }
            while(a < -Pi) { a += TwoPi; }
            return a;
        }

        inline float NormalizeAngle2Pi(float a) noexcept {
            static constexpr float TwoPi = 6.2831853071795864769f;
            while(a < 0.0f) { a += TwoPi; }
            while(a >= TwoPi) { a -= TwoPi; }
            return a;
        }

        inline bool IsInCone(float dx, float dy, float dirAngle, float coneAngle) noexcept {
            static constexpr float TwoPi = 6.2831853071795864769f;
            if(coneAngle >= TwoPi - 1e-5f) {
                return true;
            }
            if(coneAngle <= 0.0f) {
                return false;
            }
            return std::abs(WrapAnglePi(std::atan2(dy, dx) - dirAngle)) <= coneAngle * 0.5f + 1e-5f;
        }

        inline void AddBlockedInterval(std::vector<std::pair<float, float>> &intervals, float aMin, float aMax) {
            static constexpr float TwoPi = 6.2831853071795864769f;
            auto insertSimple = [&](float lo, float hi) {
                if(lo >= hi) {
                    return;
                }
                intervals.push_back({lo, hi});
                std::sort(intervals.begin(), intervals.end());
                size_t out = 0;
                for(size_t i = 0; i < intervals.size(); ++i) {
                    if(out > 0 && intervals[i].first <= intervals[out - 1].second + 1e-6f) {
                        if(intervals[i].second > intervals[out - 1].second) {
                            intervals[out - 1].second = intervals[i].second;
                        }
                    }
                    else {
                        intervals[out++] = intervals[i];
                    }
                }
                intervals.resize(out);
            };

            if(aMin < 0.0f) {
                insertSimple(0.0f, std::min(aMax, TwoPi));
                insertSimple(aMin + TwoPi, TwoPi);
            }
            else if(aMax > TwoPi) {
                insertSimple(aMin, TwoPi);
                insertSimple(0.0f, std::max(0.0f, aMax - TwoPi));
            }
            else {
                insertSimple(aMin, aMax);
            }
        }

        inline bool IsAngleBlocked(const std::vector<std::pair<float, float>> &intervals, float angle) noexcept {
            for(const auto &iv : intervals) {
                if(angle >= iv.first && angle <= iv.second) {
                    return true;
                }
            }
            return false;
        }

        template<class T_, class Traits_, class OpaquePred_, class DistFn_>
        void CastShadowOctant(GridView<T_, Traits_> view, Geometry::Point start, float maxDistance,
                              OpaquePred_ &isOpaque, DistFn_ &distFn, bool includeWalls,
                              bool useCone, float dirAngle, float coneAngle,
                              bool allowCornerCutting,
                              int minX, int minY, int bw, std::vector<uint8_t> &seen,
                              std::vector<Geometry::Point> &out,
                              int row, float startSlope, float endSlope,
                              int xx, int xy, int yx, int yy, int scanLimit) {
            using RawT = std::remove_const_t<T_>;
            if(allowCornerCutting ? (startSlope < endSlope) : (startSlope <= endSlope + 1e-6f)) {
                return;
            }
            const int w = view.GetWidth();
            const int h = view.GetHeight();
            const float limit = maxDistance + 1e-5f;
            float nextStartSlope = startSlope;

            for(int i = row; i <= scanLimit; ++i) {
                bool blocked = false;
                for(int dx = -i, dy = -i; dx <= 0; ++dx) {
                    const float lSlope = (float(dx) - 0.5f) / (float(dy) + 0.5f);
                    const float rSlope = (float(dx) + 0.5f) / (float(dy) - 0.5f);
                    if(startSlope < rSlope) {
                        continue;
                    }
                    if(endSlope > lSlope) {
                        break;
                    }

                    const int ax = start.X + dx * xx + dy * xy;
                    const int ay = start.Y + dx * yx + dy * yy;
                    if(ax < 0 || ay < 0 || ax >= w || ay >= h) {
                        continue;
                    }

                    const Geometry::Point p{ax, ay};
                    const float dist = distFn(p);
                    const bool opaque = InvokeCellPred(isOpaque, p, static_cast<const RawT &>(view(p)));

                    bool cornerBlocked = false;
                    if(!allowCornerCutting) {
                        const int offX = ax - start.X;
                        const int offY = ay - start.Y;
                        if(offX != 0 && offY != 0) {
                            const Geometry::Point sideX{ax - (offX > 0 ? 1 : -1), ay};
                            const Geometry::Point sideY{ax, ay - (offY > 0 ? 1 : -1)};
                            if(sideX.X >= 0 && sideX.Y >= 0 && sideX.X < w && sideX.Y < h &&
                               sideY.X >= 0 && sideY.Y >= 0 && sideY.X < w && sideY.Y < h &&
                               InvokeCellPred(isOpaque, sideX, static_cast<const RawT &>(view(sideX))) &&
                               InvokeCellPred(isOpaque, sideY, static_cast<const RawT &>(view(sideY)))) {
                                cornerBlocked = true;
                            }
                        }
                    }

                    if(!cornerBlocked && dist <= limit && (!useCone || IsInCone(float(ax - start.X), float(ay - start.Y), dirAngle, coneAngle))) {
                        if(!opaque || includeWalls) {
                            const size_t idx = size_t(ay - minY) * size_t(bw) + size_t(ax - minX);
                            if(!seen[idx]) {
                                seen[idx] = 1;
                                out.push_back(p);
                            }
                        }
                    }

                    const bool blocksLight = opaque || cornerBlocked;
                    if(blocked) {
                        if(blocksLight) {
                            nextStartSlope = rSlope;
                        }
                        else {
                            blocked = false;
                            startSlope = nextStartSlope;
                        }
                    }
                    else if(blocksLight && i < scanLimit) {
                        blocked = true;
                        CastShadowOctant(view, start, maxDistance, isOpaque, distFn, includeWalls,
                                         useCone, dirAngle, coneAngle, allowCornerCutting,
                                         minX, minY, bw, seen, out,
                                         i + 1, startSlope, lSlope,
                                         xx, xy, yx, yy, scanLimit);
                        nextStartSlope = rSlope;
                    }
                }
                if(blocked) {
                    break;
                }
            }
        }

        template<class T_, class Traits_, class OpaquePred_>
        GridSelection<T_, Traits_> VisibleCellsImpl(GridView<T_, Traits_> view, Geometry::Point start,
                                                    bool useCone, float dirAngle, float coneAngle,
                                                    float maxDistance, OpaquePred_ &&isOpaque,
                                                    DistanceMetric metric, bool includeWalls,
                                                    bool includeOrigin, Connectivity connectivity,
                                                    bool allowCornerCutting) {
            using RawT = std::remove_const_t<T_>;
            std::vector<Geometry::Point> pts;
            const int w = view.GetWidth();
            const int h = view.GetHeight();
            if(w == 0 || h == 0 || maxDistance < 0.0f || !view.IsInside(start)) {
                return GridSelection<T_, Traits_>(view.GetData(), view.GetSize(), view.GetStride(), std::move(pts));
            }

            if(includeOrigin && (!useCone || coneAngle > 0.0f)) {
                pts.push_back(start);
            }
            if(maxDistance <= 0.0f || (useCone && coneAngle <= 0.0f)) {
                return GridSelection<T_, Traits_>(view.GetData(), view.GetSize(), view.GetStride(), std::move(pts));
            }

            const Geometry::Point viewOrigin = view.GetOrigin();
            const float limit = maxDistance + 1e-5f;

            if(IsHexConnectivity(connectivity)) {
                // Distance-sorted angular-interval shadowcasting in hex world space
                struct HexCandidate {
                    Geometry::Point Pos;
                    float Dist;
                    float Angle;
                    float Dx;
                    float Dy;
                    bool Opaque;
                };

                const int span = (metric == DistanceMetric::Euclidean)
                                 ? (int(std::ceil(maxDistance / 0.8660254f)) + 1)
                                 : int(std::ceil(maxDistance));
                const int minX = std::max(0, start.X - span);
                const int maxX = std::min(w - 1, start.X + span);
                const int minY = std::max(0, start.Y - span);
                const int maxY = std::min(h - 1, start.Y + span);

                const Float2 startW = HexCenterWorld({start.X + viewOrigin.X, start.Y + viewOrigin.Y}, connectivity);
                std::vector<HexCandidate> cands;
                DispatchDistanceFunc(start, viewOrigin, metric, connectivity, [&](auto distFn) {
                    for(int y = minY; y <= maxY; ++y) {
                        for(int x = minX; x <= maxX; ++x) {
                            const Geometry::Point p{x, y};
                            if(p == start) {
                                continue;
                            }
                            if(distFn(p) > limit) {
                                continue;
                            }
                            const Float2 pw = HexCenterWorld({x + viewOrigin.X, y + viewOrigin.Y}, connectivity);
                            const float dx = pw.X - startW.X;
                            const float dy = pw.Y - startW.Y;
                            const float dist = std::sqrt(dx * dx + dy * dy);
                            const float ang = NormalizeAngle2Pi(std::atan2(dy, dx));
                            const bool opaque = InvokeCellPred(isOpaque, p, static_cast<const RawT &>(view(p)));
                            cands.push_back({p, dist, ang, dx, dy, opaque});
                        }
                    }
                });

                std::sort(cands.begin(), cands.end(), [](const HexCandidate &a, const HexCandidate &b) {
                    return a.Dist < b.Dist;
                });

                std::vector<std::pair<float, float>> blocked;
                for(const auto &c : cands) {
                    if(!IsAngleBlocked(blocked, c.Angle)) {
                        if((!c.Opaque || includeWalls) &&
                           (!useCone || IsInCone(c.Dx, c.Dy, dirAngle, coneAngle))) {
                            pts.push_back(c.Pos);
                        }
                    }
                    if(c.Opaque && c.Dist > 1e-5f) {
                        const float halfW = std::atan2(0.5f, c.Dist);
                        AddBlockedInterval(blocked, c.Angle - halfW, c.Angle + halfW);
                    }
                }

                return GridSelection<T_, Traits_>(view.GetData(), view.GetSize(), view.GetStride(), std::move(pts));
            }

            // Square grid: 8-octant recursive shadowcasting
            const int span = int(std::ceil(maxDistance));
            const int minX = std::max(0, start.X - span);
            const int maxX = std::min(w - 1, start.X + span);
            const int minY = std::max(0, start.Y - span);
            const int maxY = std::min(h - 1, start.Y + span);
            const int bw = maxX - minX + 1;
            const int bh = maxY - minY + 1;
            std::vector<uint8_t> seen(size_t(bw) * size_t(bh), 0);
            if(includeOrigin) {
                seen[size_t(start.Y - minY) * size_t(bw) + size_t(start.X - minX)] = 1;
            }

            static constexpr int octants[8][4] = {
                { 1,  0,  0,  1},
                { 0,  1,  1,  0},
                {-1,  0,  0,  1},
                { 0, -1,  1,  0},
                {-1,  0,  0, -1},
                { 0, -1, -1,  0},
                { 1,  0,  0, -1},
                { 0,  1, -1,  0}
            };
            DispatchDistanceFunc(start, viewOrigin, metric, connectivity, [&](auto distFn) {
                for(int oct = 0; oct < 8; ++oct) {
                    CastShadowOctant(view, start, maxDistance, isOpaque, distFn, includeWalls,
                                     useCone, dirAngle, coneAngle, allowCornerCutting,
                                     minX, minY, bw, seen, pts,
                                     1, 1.0f, 0.0f,
                                     octants[oct][0], octants[oct][1], octants[oct][2], octants[oct][3], span);
                }
            });

            return GridSelection<T_, Traits_>(view.GetData(), view.GetSize(), view.GetStride(), std::move(pts));
        }

    }
    /// @endcond

    /// Returns a GridSelection containing all cells visible in 360 degrees from origin using Traits::IsOpaque.
    template<class T_, class Traits_>
    GridSelection<T_, Traits_> VisibleCells(GridView<T_, Traits_> view, Geometry::Point origin, float maxDistance,
                                            DistanceMetric metric = DistanceMetric::Euclidean,
                                            bool includeWalls = true, bool includeOrigin = true,
                                            Connectivity connectivity = Traits_::DefaultConnectivity,
                                            bool allowCornerCutting = false) {
        using RawT = std::remove_const_t<T_>;
        return internal::VisibleCellsImpl(view, origin, false, 0.0f, 0.0f, maxDistance,
                                          [](const RawT &cell) { return Traits_::IsOpaque(cell); },
                                          metric, includeWalls, includeOrigin, connectivity, allowCornerCutting);
    }

    /// Returns a GridSelection containing all cells visible in 360 degrees from (x, y) using Traits::IsOpaque.
    template<class T_, class Traits_>
    GridSelection<T_, Traits_> VisibleCells(GridView<T_, Traits_> view, int x, int y, float maxDistance,
                                            DistanceMetric metric = DistanceMetric::Euclidean,
                                            bool includeWalls = true, bool includeOrigin = true,
                                            Connectivity connectivity = Traits_::DefaultConnectivity,
                                            bool allowCornerCutting = false) {
        return VisibleCells(view, Geometry::Point{x, y}, maxDistance, metric, includeWalls, includeOrigin,
                            connectivity, allowCornerCutting);
    }

    /// Returns a GridSelection containing all cells visible in 360 degrees from origin using a custom opacity predicate.
    template<class T_, class Traits_, class OpaquePred_,
             std::enable_if_t<std::is_invocable_r_v<bool, OpaquePred_ &, Geometry::Point, const std::remove_const_t<T_> &> ||
                              std::is_invocable_r_v<bool, OpaquePred_ &, const std::remove_const_t<T_> &>, int> = 0>
    GridSelection<T_, Traits_> VisibleCells(GridView<T_, Traits_> view, Geometry::Point origin, float maxDistance,
                                            OpaquePred_ &&isOpaque,
                                            DistanceMetric metric = DistanceMetric::Euclidean,
                                            bool includeWalls = true, bool includeOrigin = true,
                                            Connectivity connectivity = Traits_::DefaultConnectivity,
                                            bool allowCornerCutting = false) {
        return internal::VisibleCellsImpl(view, origin, false, 0.0f, 0.0f, maxDistance,
                                          std::forward<OpaquePred_>(isOpaque),
                                          metric, includeWalls, includeOrigin, connectivity, allowCornerCutting);
    }

    /// Returns a GridSelection containing all cells visible within a cone from origin (angles in radians).
    template<class T_, class Traits_>
    GridSelection<T_, Traits_> VisibleCells(GridView<T_, Traits_> view, Geometry::Point origin,
                                            float directionAngle, float coneAngle, float maxDistance,
                                            DistanceMetric metric = DistanceMetric::Euclidean,
                                            bool includeWalls = true, bool includeOrigin = true,
                                            Connectivity connectivity = Traits_::DefaultConnectivity,
                                            bool allowCornerCutting = false) {
        using RawT = std::remove_const_t<T_>;
        return internal::VisibleCellsImpl(view, origin, true, directionAngle, coneAngle, maxDistance,
                                          [](const RawT &cell) { return Traits_::IsOpaque(cell); },
                                          metric, includeWalls, includeOrigin, connectivity, allowCornerCutting);
    }

    /// Returns a GridSelection containing all cells visible within a cone from origin along direction vector.
    template<class T_, class Traits_>
    GridSelection<T_, Traits_> VisibleCells(GridView<T_, Traits_> view, Geometry::Point origin,
                                            Geometry::Pointf direction, float coneAngle, float maxDistance,
                                            DistanceMetric metric = DistanceMetric::Euclidean,
                                            bool includeWalls = true, bool includeOrigin = true,
                                            Connectivity connectivity = Traits_::DefaultConnectivity,
                                            bool allowCornerCutting = false) {
        const float dirAngle = std::atan2(direction.Y, direction.X);
        return VisibleCells(view, origin, dirAngle, coneAngle, maxDistance, metric, includeWalls, includeOrigin,
                            connectivity, allowCornerCutting);
    }

    /// Returns a GridSelection containing all cells visible within a cone from origin using a custom opacity predicate.
    template<class T_, class Traits_, class OpaquePred_,
             std::enable_if_t<std::is_invocable_r_v<bool, OpaquePred_ &, Geometry::Point, const std::remove_const_t<T_> &> ||
                              std::is_invocable_r_v<bool, OpaquePred_ &, const std::remove_const_t<T_> &>, int> = 0>
    GridSelection<T_, Traits_> VisibleCells(GridView<T_, Traits_> view, Geometry::Point origin,
                                            float directionAngle, float coneAngle, float maxDistance,
                                            OpaquePred_ &&isOpaque,
                                            DistanceMetric metric = DistanceMetric::Euclidean,
                                            bool includeWalls = true, bool includeOrigin = true,
                                            Connectivity connectivity = Traits_::DefaultConnectivity,
                                            bool allowCornerCutting = false) {
        return internal::VisibleCellsImpl(view, origin, true, directionAngle, coneAngle, maxDistance,
                                          std::forward<OpaquePred_>(isOpaque),
                                          metric, includeWalls, includeOrigin, connectivity, allowCornerCutting);
    }

    /// Returns a GridSelection containing all cells visible within a cone from origin along direction with custom opacity.
    template<class T_, class Traits_, class OpaquePred_,
             std::enable_if_t<std::is_invocable_r_v<bool, OpaquePred_ &, Geometry::Point, const std::remove_const_t<T_> &> ||
                              std::is_invocable_r_v<bool, OpaquePred_ &, const std::remove_const_t<T_> &>, int> = 0>
    GridSelection<T_, Traits_> VisibleCells(GridView<T_, Traits_> view, Geometry::Point origin,
                                            Geometry::Pointf direction, float coneAngle, float maxDistance,
                                            OpaquePred_ &&isOpaque,
                                            DistanceMetric metric = DistanceMetric::Euclidean,
                                            bool includeWalls = true, bool includeOrigin = true,
                                            Connectivity connectivity = Traits_::DefaultConnectivity,
                                            bool allowCornerCutting = false) {
        const float dirAngle = std::atan2(direction.Y, direction.X);
        return VisibleCells(view, origin, dirAngle, coneAngle, maxDistance, std::forward<OpaquePred_>(isOpaque),
                            metric, includeWalls, includeOrigin, connectivity, allowCornerCutting);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<T_, Traits_> GridView<T_, Traits_>::VisibleCells(Args_ &&...args) {
        return Containers::VisibleCells(*this, std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<const T_, Traits_> GridView<T_, Traits_>::VisibleCells(Args_ &&...args) const {
        return Containers::VisibleCells(GridView<const T_, Traits_>(data, size, stride, origin), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<T_, Traits_> Grid<T_, Traits_>::VisibleCells(Args_ &&...args) {
        return Containers::VisibleCells(GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<const T_, Traits_> Grid<T_, Traits_>::VisibleCells(Args_ &&...args) const {
        return Containers::VisibleCells(GetView(), std::forward<Args_>(args)...);
    }

    // =========================================================================
    // RayCast
    // =========================================================================

    /// @cond INTERNAL
    namespace internal {

        inline void RecordRayPoint(std::vector<Geometry::Point> &pts, RayPathMode pathMode,
                                   Geometry::Point p, bool isStart, bool isHit) {
            switch(pathMode) {
                case RayPathMode::None:
                    return;
                case RayPathMode::PathTaken:
                    if(!isStart && !isHit) { pts.push_back(p); }
                    return;
                case RayPathMode::PathIncludingStart:
                    if(!isHit) { pts.push_back(p); }
                    return;
                case RayPathMode::PathIncludingHit:
                    if(!isStart) { pts.push_back(p); }
                    return;
                case RayPathMode::PathIncludeAll:
                    pts.push_back(p);
                    return;
            }
        }

        template<class T_, class Traits_, class BlockPred_>
        RayHit<T_, Traits_> RayCastDDA(GridView<T_, Traits_> view, Geometry::Point start,
                                       float dirX, float dirY, bool dense, RayPathMode pathMode,
                                       float maxDistance, bool hasTarget, Geometry::Point target,
                                       BlockPred_ &isBlocking) {
            using RawT = std::remove_const_t<T_>;
            RayHit<T_, Traits_> result;
            result.Path = GridSelection<T_, Traits_>(view.GetData(), view.GetSize(), view.GetStride());
            if(!view.IsInside(start)) {
                return result;
            }

            std::vector<Geometry::Point> pts;
            const bool capped = maxDistance >= 0.0f && std::isfinite(maxDistance);
            const float limit = maxDistance + 1e-5f;

            int x = start.X;
            int y = start.Y;
            result.Point = start;
            result.Distance = 0.0f;
            RecordRayPoint(pts, pathMode, start, true, false);

            if((hasTarget && start == target) || (capped && maxDistance <= 0.0f)) {
                result.Path.GetPoints().Points = std::move(pts);
                return result;
            }

            const float len = std::sqrt(dirX * dirX + dirY * dirY);
            if(len <= 1e-6f) {
                result.Path.GetPoints().Points = std::move(pts);
                return result;
            }
            dirX /= len;
            dirY /= len;

            const int stepX = (dirX > 0.0f) ? 1 : (dirX < 0.0f ? -1 : 0);
            const int stepY = (dirY > 0.0f) ? 1 : (dirY < 0.0f ? -1 : 0);
            const float inf = std::numeric_limits<float>::infinity();
            const float tDeltaX = (stepX != 0) ? std::abs(1.0f / dirX) : inf;
            const float tDeltaY = (stepY != 0) ? std::abs(1.0f / dirY) : inf;
            float tMaxX = (stepX != 0) ? (0.5f * tDeltaX) : inf;
            float tMaxY = (stepY != 0) ? (0.5f * tDeltaY) : inf;

            auto visitCell = [&](Geometry::Point p) -> bool {
                if(!view.IsInside(p)) {
                    return true; // stop (out of bounds)
                }
                const float dx = float(p.X - start.X);
                const float dy = float(p.Y - start.Y);
                const float dist = std::sqrt(dx * dx + dy * dy);
                if(capped && dist > limit) {
                    return true; // stop (beyond maxDistance)
                }

                result.Point = p;
                result.Distance = dist;

                if(InvokeCellPred(isBlocking, p, static_cast<const RawT &>(view(p)))) {
                    result.Hit = true;
                    RecordRayPoint(pts, pathMode, p, false, true);
                    return true;
                }
                RecordRayPoint(pts, pathMode, p, false, false);
                if(hasTarget && p == target) {
                    return true;
                }
                return false;
            };

            const int maxSteps = view.GetWidth() * view.GetHeight() + 4;
            for(int iter = 0; iter < maxSteps; ++iter) {
                const float diff = tMaxX - tMaxY;
                if(dense && std::abs(diff) < 1e-6f && stepX != 0 && stepY != 0) {
                    // Exact vertex crossing in Dense (supercover) mode: visit both orthogonal neighbors before stepping diagonally
                    const Geometry::Point sideX{x + stepX, y};
                    const Geometry::Point sideY{x, y + stepY};
                    if(visitCell(sideX)) { break; }
                    if(visitCell(sideY)) { break; }
                    x += stepX;
                    y += stepY;
                    tMaxX += tDeltaX;
                    tMaxY += tDeltaY;
                }
                else if(tMaxX < tMaxY) {
                    x += stepX;
                    tMaxX += tDeltaX;
                }
                else {
                    y += stepY;
                    tMaxY += tDeltaY;
                }

                if(visitCell({x, y})) {
                    break;
                }
            }

            result.Path.GetPoints().Points = std::move(pts);
            return result;
        }

        template<class T_, class Traits_, class BlockPred_>
        RayHit<T_, Traits_> RayCastBresenham(GridView<T_, Traits_> view, Geometry::Point start,
                                             Geometry::Point end, RayPathMode pathMode,
                                             float maxDistance, BlockPred_ &isBlocking) {
            using RawT = std::remove_const_t<T_>;
            RayHit<T_, Traits_> result;
            result.Path = GridSelection<T_, Traits_>(view.GetData(), view.GetSize(), view.GetStride());
            if(!view.IsInside(start)) {
                return result;
            }

            std::vector<Geometry::Point> pts;
            const bool capped = maxDistance >= 0.0f && std::isfinite(maxDistance);
            const float limit = maxDistance + 1e-5f;

            int x0 = start.X;
            int y0 = start.Y;
            const int x1 = end.X;
            const int y1 = end.Y;
            const int dx = std::abs(x1 - x0);
            const int sx = (x0 < x1) ? 1 : -1;
            const int dy = -std::abs(y1 - y0);
            const int sy = (y0 < y1) ? 1 : -1;
            int err = dx + dy;

            result.Point = start;
            result.Distance = 0.0f;
            RecordRayPoint(pts, pathMode, start, true, false);

            while(!(x0 == x1 && y0 == y1)) {
                const int e2 = 2 * err;
                if(e2 >= dy) { err += dy; x0 += sx; }
                if(e2 <= dx) { err += dx; y0 += sy; }

                const Geometry::Point p{x0, y0};
                if(!view.IsInside(p)) {
                    break;
                }
                const float fdx = float(p.X - start.X);
                const float fdy = float(p.Y - start.Y);
                const float dist = std::sqrt(fdx * fdx + fdy * fdy);
                if(capped && dist > limit) {
                    break;
                }

                result.Point = p;
                result.Distance = dist;

                if(InvokeCellPred(isBlocking, p, static_cast<const RawT &>(view(p)))) {
                    result.Hit = true;
                    RecordRayPoint(pts, pathMode, p, false, true);
                    break;
                }
                RecordRayPoint(pts, pathMode, p, false, false);
            }

            result.Path.GetPoints().Points = std::move(pts);
            return result;
        }

    }
    /// @endcond

    /// Casts a ray from start toward end using a custom blocking predicate.
    /// Negative maxDistance (default) traces up to target cell end.
    template<class T_, class Traits_, class BlockPred_,
             std::enable_if_t<std::is_invocable_r_v<bool, BlockPred_ &, Geometry::Point, const std::remove_const_t<T_> &> ||
                              std::is_invocable_r_v<bool, BlockPred_ &, const std::remove_const_t<T_> &>, int> = 0>
    RayHit<T_, Traits_> RayCast(GridView<T_, Traits_> view, Geometry::Point start, Geometry::Point end,
                                BlockPred_ &&isBlocking,
                                RayCastMode mode = RayCastMode::Minimal,
                                RayPathMode pathMode = RayPathMode::PathIncludeAll,
                                float maxDistance = -1.0f) {
        if(mode == RayCastMode::Dense) {
            return internal::RayCastDDA(view, start, float(end.X - start.X), float(end.Y - start.Y),
                                        true, pathMode, maxDistance, true, end, isBlocking);
        }
        return internal::RayCastBresenham(view, start, end, pathMode, maxDistance, isBlocking);
    }

    /// Casts a ray from start toward end using Traits::IsOpaque as the blocking condition.
    /// Negative maxDistance (default) traces up to target cell end.
    template<class T_, class Traits_>
    RayHit<T_, Traits_> RayCast(GridView<T_, Traits_> view, Geometry::Point start, Geometry::Point end,
                                RayCastMode mode = RayCastMode::Minimal,
                                RayPathMode pathMode = RayPathMode::PathIncludeAll,
                                float maxDistance = -1.0f) {
        using RawT = std::remove_const_t<T_>;
        return RayCast(view, start, end, [](const RawT &cell) { return Traits_::IsOpaque(cell); },
                       mode, pathMode, maxDistance);
    }

    /// Casts a ray from start along angle (radians) using a custom blocking predicate.
    template<class T_, class Traits_, class BlockPred_,
             std::enable_if_t<std::is_invocable_r_v<bool, BlockPred_ &, Geometry::Point, const std::remove_const_t<T_> &> ||
                              std::is_invocable_r_v<bool, BlockPred_ &, const std::remove_const_t<T_> &>, int> = 0>
    RayHit<T_, Traits_> RayCast(GridView<T_, Traits_> view, Geometry::Point start, float angle,
                                BlockPred_ &&isBlocking,
                                RayCastMode mode = RayCastMode::Minimal,
                                RayPathMode pathMode = RayPathMode::PathIncludeAll,
                                float maxDistance = std::numeric_limits<float>::infinity()) {
        return internal::RayCastDDA(view, start, std::cos(angle), std::sin(angle),
                                    mode == RayCastMode::Dense, pathMode, maxDistance, false, {-1, -1}, isBlocking);
    }

    /// Casts a ray from start along angle (radians) using Traits::IsOpaque as the blocking condition.
    template<class T_, class Traits_>
    RayHit<T_, Traits_> RayCast(GridView<T_, Traits_> view, Geometry::Point start, float angle,
                                RayCastMode mode = RayCastMode::Minimal,
                                RayPathMode pathMode = RayPathMode::PathIncludeAll,
                                float maxDistance = std::numeric_limits<float>::infinity()) {
        using RawT = std::remove_const_t<T_>;
        return RayCast(view, start, angle, [](const RawT &cell) { return Traits_::IsOpaque(cell); },
                       mode, pathMode, maxDistance);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    RayHit<T_, Traits_> GridView<T_, Traits_>::RayCast(Args_ &&...args) {
        return Containers::RayCast(*this, std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    RayHit<const T_, Traits_> GridView<T_, Traits_>::RayCast(Args_ &&...args) const {
        return Containers::RayCast(GridView<const T_, Traits_>(data, size, stride, origin), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    RayHit<T_, Traits_> Grid<T_, Traits_>::RayCast(Args_ &&...args) {
        return Containers::RayCast(GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    RayHit<const T_, Traits_> Grid<T_, Traits_>::RayCast(Args_ &&...args) const {
        return Containers::RayCast(GetView(), std::forward<Args_>(args)...);
    }

    // =========================================================================
    // FindPath (A*)
    // =========================================================================

    /// @cond INTERNAL
    namespace internal {

        /// Dispatches a MoveCost callable in (from, to) form.
        /// Supports `(fromPos, fromVal, toPos, toVal)`, `(fromVal, toVal)`, and `(fromPos, toPos)`.
        template<class CostFn_, class RawT_>
        float InvokeMoveCost(CostFn_ &moveCost,
                             Geometry::Point fromPos, const RawT_ &fromVal,
                             Geometry::Point toPos, const RawT_ &toVal) {
            if constexpr (std::is_invocable_v<CostFn_ &, Geometry::Point, const RawT_ &, Geometry::Point, const RawT_ &>) {
                return float(moveCost(fromPos, fromVal, toPos, toVal));
            }
            else if constexpr (std::is_invocable_v<CostFn_ &, const RawT_ &, const RawT_ &>) {
                return float(moveCost(fromVal, toVal));
            }
            else {
                return float(moveCost(fromPos, toPos));
            }
        }

        template<class T_, class Traits_, class WalkPred_, class CostFn_>
        GridSelection<T_, Traits_> FindPathImpl(GridView<T_, Traits_> view,
                                                Geometry::Point start, Geometry::Point goal,
                                                WalkPred_ &&isWalkable, CostFn_ &&moveCost,
                                                Connectivity connectivity, bool allowCornerCutting,
                                                float *totalCost = nullptr) {
            using RawT = std::remove_const_t<T_>;
            const float inf = std::numeric_limits<float>::infinity();
            if(totalCost != nullptr) {
                *totalCost = inf;
            }
            if(!view.IsInside(start) || !view.IsInside(goal)) {
                return GridSelection<T_, Traits_>(view.GetData(), view.GetSize(), view.GetStride());
            }
            if(start == goal) {
                if(totalCost != nullptr) {
                    *totalCost = 0.0f;
                }
                return GridSelection<T_, Traits_>(view.GetData(), view.GetSize(), view.GetStride(),
                                                  std::vector<Geometry::Point>{start});
            }
            if(!InvokeCellPred(isWalkable, goal, static_cast<const RawT &>(view(goal)))) {
                return GridSelection<T_, Traits_>(view.GetData(), view.GetSize(), view.GetStride());
            }

            const int w = view.GetWidth();
            const int h = view.GetHeight();
            const size_t total = size_t(w) * size_t(h);
            const Geometry::Point viewOrigin = view.GetOrigin();
            static constexpr float Sqrt2 = 1.4142135623730950488f;

            std::vector<float> gScore(total, inf);
            std::vector<int> cameFrom(total, -1);
            std::vector<uint8_t> closed(total, 0);

            struct Node {
                float F;
                Geometry::Point Pos;
                bool operator>(const Node &other) const noexcept { return F > other.F; }
            };
            std::priority_queue<Node, std::vector<Node>, std::greater<Node>> open;

            const size_t startIdx = size_t(start.Y) * size_t(w) + size_t(start.X);
            const size_t goalIdx = size_t(goal.Y) * size_t(w) + size_t(goal.X);
            gScore[startIdx] = 0.0f;

            bool found = false;
            DispatchDistanceFunc(goal, viewOrigin, DistanceMetric::Walking, connectivity, [&](auto hDistFn) {
                open.push({hDistFn(start), start});

                while(!open.empty()) {
                    const Node top = open.top();
                    open.pop();
                    const Geometry::Point curr = top.Pos;
                    const size_t currIdx = size_t(curr.Y) * size_t(w) + size_t(curr.X);
                    if(closed[currIdx]) {
                        continue;
                    }
                    if(currIdx == goalIdx) {
                        found = true;
                        break;
                    }
                    closed[currIdx] = 1;

                    const RawT &currVal = static_cast<const RawT &>(view(curr));
                    int dirCount = 0;
                    const auto *dirs = GetNeighborOffsets(connectivity, curr, viewOrigin, dirCount);
                    for(int i = 0; i < dirCount; ++i) {
                        const int dx = dirs[i].X;
                        const int dy = dirs[i].Y;
                        const Geometry::Point next{curr.X + dx, curr.Y + dy};
                        if(next.X < 0 || next.Y < 0 || next.X >= w || next.Y >= h) {
                            continue;
                        }
                        const size_t nextIdx = size_t(next.Y) * size_t(w) + size_t(next.X);
                        if(closed[nextIdx]) {
                            continue;
                        }
                        const RawT &nextVal = static_cast<const RawT &>(view(next));
                        if(!InvokeCellPred(isWalkable, next, nextVal)) {
                            continue;
                        }
                        if(connectivity == Connectivity::Eight && !allowCornerCutting && dx != 0 && dy != 0) {
                            // Prevent squeezing diagonally between two blocked orthogonal shoulder tiles
                            const Geometry::Point sideX{curr.X + dx, curr.Y};
                            const Geometry::Point sideY{curr.X, curr.Y + dy};
                            if(!InvokeCellPred(isWalkable, sideX, static_cast<const RawT &>(view(sideX))) ||
                               !InvokeCellPred(isWalkable, sideY, static_cast<const RawT &>(view(sideY)))) {
                                continue;
                            }
                        }

                        const float tileCost = InvokeMoveCost(moveCost, curr, currVal, next, nextVal);
                        if(tileCost < 0.0f || !std::isfinite(tileCost)) {
                            continue; // Negative or non-finite move cost blocks movement completely
                        }
                        const float stepScale = (connectivity == Connectivity::Eight && dx != 0 && dy != 0) ? Sqrt2 : 1.0f;
                        const float tentativeG = gScore[currIdx] + tileCost * stepScale;
                        if(tentativeG < gScore[nextIdx]) {
                            cameFrom[nextIdx] = int(currIdx);
                            gScore[nextIdx] = tentativeG;
                            open.push({tentativeG + hDistFn(next), next});
                        }
                    }
                }
            });

            if(!found) {
                return GridSelection<T_, Traits_>(view.GetData(), view.GetSize(), view.GetStride());
            }

            if(totalCost != nullptr) {
                *totalCost = gScore[goalIdx];
            }

            std::vector<Geometry::Point> path;
            for(int idx = int(goalIdx); idx != -1; idx = cameFrom[size_t(idx)]) {
                path.push_back({idx % w, idx / w});
            }
            std::reverse(path.begin(), path.end());
            return GridSelection<T_, Traits_>(view.GetData(), view.GetSize(), view.GetStride(), std::move(path));
        }

    }
    /// @endcond

    /// Finds the shortest walkable path from start to goal using A* with Traits::IsWalkable and Traits::MoveCost(from, to).
    /// A negative or non-finite move cost blocks movement along that edge.
    /// Returns a GridSelection ordered start -> goal (empty if unreachable).
    template<class T_, class Traits_>
    GridSelection<T_, Traits_> FindPath(GridView<T_, Traits_> view, Geometry::Point start, Geometry::Point goal,
                                        Connectivity connectivity = Traits_::DefaultConnectivity,
                                        bool allowCornerCutting = false) {
        using RawT = std::remove_const_t<T_>;
        return internal::FindPathImpl(view, start, goal,
                                      [](const RawT &cell) { return Traits_::IsWalkable(cell); },
                                      [](const RawT &from, const RawT &to) { return internal::DefaultTraitsMoveCost<Traits_>(from, to); },
                                      connectivity, allowCornerCutting);
    }

    /// Finds the shortest walkable path from start to goal using A*, writing the accumulated path cost into totalCost
    /// (0.0f when start == goal, +infinity when unreachable).
    template<class T_, class Traits_>
    GridSelection<T_, Traits_> FindPath(GridView<T_, Traits_> view, Geometry::Point start, Geometry::Point goal,
                                        float &totalCost,
                                        Connectivity connectivity = Traits_::DefaultConnectivity,
                                        bool allowCornerCutting = false) {
        using RawT = std::remove_const_t<T_>;
        return internal::FindPathImpl(view, start, goal,
                                      [](const RawT &cell) { return Traits_::IsWalkable(cell); },
                                      [](const RawT &from, const RawT &to) { return internal::DefaultTraitsMoveCost<Traits_>(from, to); },
                                      connectivity, allowCornerCutting, &totalCost);
    }

    /// Finds the shortest walkable path from (startX, startY) to (goalX, goalY) using A*.
    template<class T_, class Traits_>
    GridSelection<T_, Traits_> FindPath(GridView<T_, Traits_> view,
                                        int startX, int startY, int goalX, int goalY,
                                        Connectivity connectivity = Traits_::DefaultConnectivity,
                                        bool allowCornerCutting = false) {
        return FindPath(view, Geometry::Point{startX, startY}, Geometry::Point{goalX, goalY},
                        connectivity, allowCornerCutting);
    }

    /// Finds the shortest walkable path from (startX, startY) to (goalX, goalY) using A*, writing the accumulated path cost into totalCost
    /// (0.0f when start == goal, +infinity when unreachable).
    template<class T_, class Traits_>
    GridSelection<T_, Traits_> FindPath(GridView<T_, Traits_> view,
                                        int startX, int startY, int goalX, int goalY,
                                        float &totalCost,
                                        Connectivity connectivity = Traits_::DefaultConnectivity,
                                        bool allowCornerCutting = false) {
        return FindPath(view, Geometry::Point{startX, startY}, Geometry::Point{goalX, goalY},
                        totalCost, connectivity, allowCornerCutting);
    }

    /// Finds the shortest walkable path from start to goal using A* with a custom walkability predicate.
    template<class T_, class Traits_, class WalkPred_,
             std::enable_if_t<std::is_invocable_r_v<bool, WalkPred_ &, Geometry::Point, const std::remove_const_t<T_> &> ||
                              std::is_invocable_r_v<bool, WalkPred_ &, const std::remove_const_t<T_> &>, int> = 0>
    GridSelection<T_, Traits_> FindPath(GridView<T_, Traits_> view, Geometry::Point start, Geometry::Point goal,
                                        WalkPred_ &&isWalkable,
                                        Connectivity connectivity = Traits_::DefaultConnectivity,
                                        bool allowCornerCutting = false) {
        using RawT = std::remove_const_t<T_>;
        return internal::FindPathImpl(view, start, goal,
                                      std::forward<WalkPred_>(isWalkable),
                                      [](const RawT &from, const RawT &to) { return internal::DefaultTraitsMoveCost<Traits_>(from, to); },
                                      connectivity, allowCornerCutting);
    }

    /// Finds the shortest walkable path from start to goal using A* with a custom walkability predicate,
    /// writing the accumulated path cost into totalCost (0.0f when start == goal, +infinity when unreachable).
    template<class T_, class Traits_, class WalkPred_,
             std::enable_if_t<std::is_invocable_r_v<bool, WalkPred_ &, Geometry::Point, const std::remove_const_t<T_> &> ||
                              std::is_invocable_r_v<bool, WalkPred_ &, const std::remove_const_t<T_> &>, int> = 0>
    GridSelection<T_, Traits_> FindPath(GridView<T_, Traits_> view, Geometry::Point start, Geometry::Point goal,
                                        WalkPred_ &&isWalkable, float &totalCost,
                                        Connectivity connectivity = Traits_::DefaultConnectivity,
                                        bool allowCornerCutting = false) {
        using RawT = std::remove_const_t<T_>;
        return internal::FindPathImpl(view, start, goal,
                                      std::forward<WalkPred_>(isWalkable),
                                      [](const RawT &from, const RawT &to) { return internal::DefaultTraitsMoveCost<Traits_>(from, to); },
                                      connectivity, allowCornerCutting, &totalCost);
    }

    /// Finds the shortest walkable path from start to goal using A* with custom walkability and (from, to) move cost callables.
    /// moveCost may accept `(fromPos, fromVal, toPos, toVal)`, `(fromVal, toVal)`, or `(fromPos, toPos)`.
    /// Returning a negative or non-finite value blocks traversal along that edge.
    template<class T_, class Traits_, class WalkPred_, class CostFn_,
             std::enable_if_t<(std::is_invocable_r_v<bool, WalkPred_ &, Geometry::Point, const std::remove_const_t<T_> &> ||
                               std::is_invocable_r_v<bool, WalkPred_ &, const std::remove_const_t<T_> &>) &&
                              !std::is_same_v<std::decay_t<CostFn_>, Connectivity> &&
                              !std::is_same_v<std::decay_t<CostFn_>, float>, int> = 0>
    GridSelection<T_, Traits_> FindPath(GridView<T_, Traits_> view, Geometry::Point start, Geometry::Point goal,
                                        WalkPred_ &&isWalkable, CostFn_ &&moveCost,
                                        Connectivity connectivity = Traits_::DefaultConnectivity,
                                        bool allowCornerCutting = false) {
        return internal::FindPathImpl(view, start, goal,
                                      std::forward<WalkPred_>(isWalkable),
                                      std::forward<CostFn_>(moveCost),
                                      connectivity, allowCornerCutting);
    }

    /// Finds the shortest walkable path from start to goal using A* with custom walkability and (from, to) move cost callables,
    /// writing the accumulated path cost into totalCost (0.0f when start == goal, +infinity when unreachable).
    template<class T_, class Traits_, class WalkPred_, class CostFn_,
             std::enable_if_t<(std::is_invocable_r_v<bool, WalkPred_ &, Geometry::Point, const std::remove_const_t<T_> &> ||
                               std::is_invocable_r_v<bool, WalkPred_ &, const std::remove_const_t<T_> &>) &&
                              !std::is_same_v<std::decay_t<CostFn_>, Connectivity> &&
                              !std::is_same_v<std::decay_t<CostFn_>, float>, int> = 0>
    GridSelection<T_, Traits_> FindPath(GridView<T_, Traits_> view, Geometry::Point start, Geometry::Point goal,
                                        WalkPred_ &&isWalkable, CostFn_ &&moveCost, float &totalCost,
                                        Connectivity connectivity = Traits_::DefaultConnectivity,
                                        bool allowCornerCutting = false) {
        return internal::FindPathImpl(view, start, goal,
                                      std::forward<WalkPred_>(isWalkable),
                                      std::forward<CostFn_>(moveCost),
                                      connectivity, allowCornerCutting, &totalCost);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<T_, Traits_> GridView<T_, Traits_>::FindPath(Args_ &&...args) {
        return Containers::FindPath(*this, std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<const T_, Traits_> GridView<T_, Traits_>::FindPath(Args_ &&...args) const {
        return Containers::FindPath(GridView<const T_, Traits_>(data, size, stride, origin), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<T_, Traits_> Grid<T_, Traits_>::FindPath(Args_ &&...args) {
        return Containers::FindPath(GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<const T_, Traits_> Grid<T_, Traits_>::FindPath(Args_ &&...args) const {
        return Containers::FindPath(GetView(), std::forward<Args_>(args)...);
    }

    // =========================================================================
    // ReachableCells (single-pass Dijkstra)
    // =========================================================================

    /// @cond INTERNAL
    namespace internal {

        template<class T_, class Traits_, class WalkPred_, class CostFn_>
        GridSelection<T_, Traits_> ReachableCellsImpl(GridView<T_, Traits_> view,
                                                      Geometry::Point origin, float maxCost,
                                                      WalkPred_ &&isWalkable, CostFn_ &&moveCost,
                                                      Connectivity connectivity,
                                                      bool includeOrigin, bool allowCornerCutting) {
            using RawT = std::remove_const_t<T_>;
            if(!view.IsInside(origin) || maxCost < 0.0f || std::isnan(maxCost)) {
                return GridSelection<T_, Traits_>(view.GetData(), view.GetSize(), view.GetStride());
            }

            const int w = view.GetWidth();
            const int h = view.GetHeight();
            const size_t total = size_t(w) * size_t(h);
            const Geometry::Point viewOrigin = view.GetOrigin();
            const float inf = std::numeric_limits<float>::infinity();
            static constexpr float Sqrt2 = 1.4142135623730950488f;

            std::vector<float> gScore(total, inf);
            std::vector<uint8_t> closed(total, 0);

            struct Node {
                float G;
                Geometry::Point Pos;
                bool operator>(const Node &other) const noexcept { return G > other.G; }
            };
            std::priority_queue<Node, std::vector<Node>, std::greater<Node>> open;

            const size_t startIdx = size_t(origin.Y) * size_t(w) + size_t(origin.X);
            gScore[startIdx] = 0.0f;
            open.push({0.0f, origin});

            std::vector<Geometry::Point> result;
            while(!open.empty()) {
                const Node top = open.top();
                open.pop();
                const Geometry::Point curr = top.Pos;
                const size_t currIdx = size_t(curr.Y) * size_t(w) + size_t(curr.X);
                if(closed[currIdx]) {
                    continue;
                }
                closed[currIdx] = 1;
                if(includeOrigin || currIdx != startIdx) {
                    result.push_back(curr);
                }

                const RawT &currVal = static_cast<const RawT &>(view(curr));
                int dirCount = 0;
                const auto *dirs = GetNeighborOffsets(connectivity, curr, viewOrigin, dirCount);
                for(int i = 0; i < dirCount; ++i) {
                    const int dx = dirs[i].X;
                    const int dy = dirs[i].Y;
                    const Geometry::Point next{curr.X + dx, curr.Y + dy};
                    if(next.X < 0 || next.Y < 0 || next.X >= w || next.Y >= h) {
                        continue;
                    }
                    const size_t nextIdx = size_t(next.Y) * size_t(w) + size_t(next.X);
                    if(closed[nextIdx]) {
                        continue;
                    }
                    const RawT &nextVal = static_cast<const RawT &>(view(next));
                    if(!InvokeCellPred(isWalkable, next, nextVal)) {
                        continue;
                    }
                    if(connectivity == Connectivity::Eight && !allowCornerCutting && dx != 0 && dy != 0) {
                        // Prevent squeezing diagonally between two blocked orthogonal shoulder tiles
                        const Geometry::Point sideX{curr.X + dx, curr.Y};
                        const Geometry::Point sideY{curr.X, curr.Y + dy};
                        if(!InvokeCellPred(isWalkable, sideX, static_cast<const RawT &>(view(sideX))) ||
                           !InvokeCellPred(isWalkable, sideY, static_cast<const RawT &>(view(sideY)))) {
                            continue;
                        }
                    }

                    const float tileCost = InvokeMoveCost(moveCost, curr, currVal, next, nextVal);
                    if(tileCost < 0.0f || !std::isfinite(tileCost)) {
                        continue; // Negative or non-finite move cost blocks movement completely
                    }
                    const float stepScale = (connectivity == Connectivity::Eight && dx != 0 && dy != 0) ? Sqrt2 : 1.0f;
                    const float tentativeG = gScore[currIdx] + tileCost * stepScale;
                    if(tentativeG <= maxCost && tentativeG < gScore[nextIdx]) {
                        gScore[nextIdx] = tentativeG;
                        open.push({tentativeG, next});
                    }
                }
            }

            return GridSelection<T_, Traits_>(view.GetData(), view.GetSize(), view.GetStride(), std::move(result));
        }

    }
    /// @endcond

    /// Returns a GridSelection containing all cells reachable from origin within maxCost using single-pass Dijkstra
    /// with Traits::IsWalkable and Traits::MoveCost(from, to). Negative or non-finite move costs block movement.
    /// Does not require the origin tile itself to be walkable so an occupied starting tile still expands.
    template<class T_, class Traits_>
    GridSelection<T_, Traits_> ReachableCells(GridView<T_, Traits_> view, Geometry::Point origin, float maxCost,
                                              Connectivity connectivity = Traits_::DefaultConnectivity,
                                              bool includeOrigin = true,
                                              bool allowCornerCutting = false) {
        using RawT = std::remove_const_t<T_>;
        return internal::ReachableCellsImpl(view, origin, maxCost,
                                            [](const RawT &cell) { return Traits_::IsWalkable(cell); },
                                            [](const RawT &from, const RawT &to) { return internal::DefaultTraitsMoveCost<Traits_>(from, to); },
                                            connectivity, includeOrigin, allowCornerCutting);
    }

    /// Returns a GridSelection containing all cells reachable from (x, y) within maxCost using single-pass Dijkstra.
    template<class T_, class Traits_>
    GridSelection<T_, Traits_> ReachableCells(GridView<T_, Traits_> view, int x, int y, float maxCost,
                                              Connectivity connectivity = Traits_::DefaultConnectivity,
                                              bool includeOrigin = true,
                                              bool allowCornerCutting = false) {
        return ReachableCells(view, Geometry::Point{x, y}, maxCost,
                              connectivity, includeOrigin, allowCornerCutting);
    }

    /// Returns a GridSelection containing all cells reachable from origin within maxCost using a custom walkability predicate.
    template<class T_, class Traits_, class WalkPred_,
             std::enable_if_t<std::is_invocable_r_v<bool, WalkPred_ &, Geometry::Point, const std::remove_const_t<T_> &> ||
                              std::is_invocable_r_v<bool, WalkPred_ &, const std::remove_const_t<T_> &>, int> = 0>
    GridSelection<T_, Traits_> ReachableCells(GridView<T_, Traits_> view, Geometry::Point origin, float maxCost,
                                              WalkPred_ &&isWalkable,
                                              Connectivity connectivity = Traits_::DefaultConnectivity,
                                              bool includeOrigin = true,
                                              bool allowCornerCutting = false) {
        using RawT = std::remove_const_t<T_>;
        return internal::ReachableCellsImpl(view, origin, maxCost,
                                            std::forward<WalkPred_>(isWalkable),
                                            [](const RawT &from, const RawT &to) { return internal::DefaultTraitsMoveCost<Traits_>(from, to); },
                                            connectivity, includeOrigin, allowCornerCutting);
    }

    /// Returns a GridSelection containing all cells reachable from origin within maxCost using custom walkability and (from, to) move cost callables.
    /// moveCost may accept `(fromPos, fromVal, toPos, toVal)`, `(fromVal, toVal)`, or `(fromPos, toPos)`.
    /// Returning a negative or non-finite value blocks traversal along that edge.
    template<class T_, class Traits_, class WalkPred_, class CostFn_,
             std::enable_if_t<(std::is_invocable_r_v<bool, WalkPred_ &, Geometry::Point, const std::remove_const_t<T_> &> ||
                               std::is_invocable_r_v<bool, WalkPred_ &, const std::remove_const_t<T_> &>) &&
                              !std::is_same_v<std::decay_t<CostFn_>, Connectivity>, int> = 0>
    GridSelection<T_, Traits_> ReachableCells(GridView<T_, Traits_> view, Geometry::Point origin, float maxCost,
                                              WalkPred_ &&isWalkable, CostFn_ &&moveCost,
                                              Connectivity connectivity = Traits_::DefaultConnectivity,
                                              bool includeOrigin = true,
                                              bool allowCornerCutting = false) {
        return internal::ReachableCellsImpl(view, origin, maxCost,
                                            std::forward<WalkPred_>(isWalkable),
                                            std::forward<CostFn_>(moveCost),
                                            connectivity, includeOrigin, allowCornerCutting);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<T_, Traits_> GridView<T_, Traits_>::ReachableCells(Args_ &&...args) {
        return Containers::ReachableCells(*this, std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<const T_, Traits_> GridView<T_, Traits_>::ReachableCells(Args_ &&...args) const {
        return Containers::ReachableCells(GridView<const T_, Traits_>(data, size, stride, origin), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<T_, Traits_> Grid<T_, Traits_>::ReachableCells(Args_ &&...args) {
        return Containers::ReachableCells(GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<const T_, Traits_> Grid<T_, Traits_>::ReachableCells(Args_ &&...args) const {
        return Containers::ReachableCells(GetView(), std::forward<Args_>(args)...);
    }

    // =========================================================================
    // Min / Max / MinMax / MinLocation / MaxLocation
    // =========================================================================

    /// Returns `{min, max}` of a GridView in a single pass using `comp(a, b)`. Asserts non-empty view.
    template<class T_, class Traits_, class Comp_>
    std::pair<std::remove_const_t<T_>, std::remove_const_t<T_>> MinMax(GridView<T_, Traits_> view, Comp_ &&comp) {
        ASSERT(view.GetTotalSize() > 0, "Cannot compute MinMax of an empty GridView");
        const int w = view.GetWidth();
        const int h = view.GetHeight();
        std::remove_const_t<T_> minVal = view(0, 0);
        std::remove_const_t<T_> maxVal = minVal;
        for(int y = 0; y < h; ++y) {
            for(int x = 0; x < w; ++x) {
                if(y == 0 && x == 0) {
                    continue;
                }
                const auto &v = view(x, y);
                if(comp(v, minVal)) {
                    minVal = v;
                }
                else if(comp(maxVal, v)) {
                    maxVal = v;
                }
            }
        }
        return {minVal, maxVal};
    }

    /// Returns `{min, max}` of a GridView in a single pass using operator<. Asserts non-empty view.
    template<class T_, class Traits_>
    std::pair<std::remove_const_t<T_>, std::remove_const_t<T_>> MinMax(GridView<T_, Traits_> view) {
        return MinMax(view, std::less<>{});
    }

    /// Returns the coordinate of the minimum element in a GridView using `comp(a, b)`. Asserts non-empty view.
    template<class T_, class Traits_, class Comp_>
    Geometry::Point MinLocation(GridView<T_, Traits_> view, Comp_ &&comp) {
        ASSERT(view.GetTotalSize() > 0, "Cannot compute MinLocation of an empty GridView");
        const int w = view.GetWidth();
        const int h = view.GetHeight();
        Geometry::Point best{0, 0};
        for(int y = 0; y < h; ++y) {
            for(int x = 0; x < w; ++x) {
                if(y == 0 && x == 0) {
                    continue;
                }
                if(comp(view(x, y), view(best))) {
                    best = {x, y};
                }
            }
        }
        return best;
    }

    /// Returns the coordinate of the minimum element in a GridView using operator<. Asserts non-empty view.
    template<class T_, class Traits_>
    Geometry::Point MinLocation(GridView<T_, Traits_> view) {
        return MinLocation(view, std::less<>{});
    }

    /// Returns the coordinate of the maximum element in a GridView using `comp(a, b)`. Asserts non-empty view.
    template<class T_, class Traits_, class Comp_>
    Geometry::Point MaxLocation(GridView<T_, Traits_> view, Comp_ &&comp) {
        ASSERT(view.GetTotalSize() > 0, "Cannot compute MaxLocation of an empty GridView");
        const int w = view.GetWidth();
        const int h = view.GetHeight();
        Geometry::Point best{0, 0};
        for(int y = 0; y < h; ++y) {
            for(int x = 0; x < w; ++x) {
                if(y == 0 && x == 0) {
                    continue;
                }
                if(comp(view(best), view(x, y))) {
                    best = {x, y};
                }
            }
        }
        return best;
    }

    /// Returns the coordinate of the maximum element in a GridView using operator<. Asserts non-empty view.
    template<class T_, class Traits_>
    Geometry::Point MaxLocation(GridView<T_, Traits_> view) {
        return MaxLocation(view, std::less<>{});
    }

    /// Returns the minimum element in a GridView using `comp(a, b)`. Asserts non-empty view.
    template<class T_, class Traits_, class Comp_>
    std::remove_const_t<T_> Min(GridView<T_, Traits_> view, Comp_ &&comp) {
        return view(MinLocation(view, std::forward<Comp_>(comp)));
    }

    /// Returns the minimum element in a GridView using operator<. Asserts non-empty view.
    template<class T_, class Traits_>
    std::remove_const_t<T_> Min(GridView<T_, Traits_> view) {
        return Min(view, std::less<>{});
    }

    /// Returns the maximum element in a GridView using `comp(a, b)`. Asserts non-empty view.
    template<class T_, class Traits_, class Comp_>
    std::remove_const_t<T_> Max(GridView<T_, Traits_> view, Comp_ &&comp) {
        return view(MaxLocation(view, std::forward<Comp_>(comp)));
    }

    /// Returns the maximum element in a GridView using operator<. Asserts non-empty view.
    template<class T_, class Traits_>
    std::remove_const_t<T_> Max(GridView<T_, Traits_> view) {
        return Max(view, std::less<>{});
    }

    // --- Grid overloads ---
    template<class T_, class Traits_, class Comp_>
    std::pair<T_, T_> MinMax(const Grid<T_, Traits_> &grid, Comp_ &&comp) {
        return MinMax(grid.GetView(), std::forward<Comp_>(comp));
    }

    template<class T_, class Traits_>
    std::pair<T_, T_> MinMax(const Grid<T_, Traits_> &grid) {
        return MinMax(grid.GetView(), std::less<>{});
    }

    template<class T_, class Traits_, class Comp_>
    Geometry::Point MinLocation(const Grid<T_, Traits_> &grid, Comp_ &&comp) {
        return MinLocation(grid.GetView(), std::forward<Comp_>(comp));
    }

    template<class T_, class Traits_>
    Geometry::Point MinLocation(const Grid<T_, Traits_> &grid) {
        return MinLocation(grid.GetView(), std::less<>{});
    }

    template<class T_, class Traits_, class Comp_>
    Geometry::Point MaxLocation(const Grid<T_, Traits_> &grid, Comp_ &&comp) {
        return MaxLocation(grid.GetView(), std::forward<Comp_>(comp));
    }

    template<class T_, class Traits_>
    Geometry::Point MaxLocation(const Grid<T_, Traits_> &grid) {
        return MaxLocation(grid.GetView(), std::less<>{});
    }

    template<class T_, class Traits_, class Comp_>
    T_ Min(const Grid<T_, Traits_> &grid, Comp_ &&comp) {
        return Min(grid.GetView(), std::forward<Comp_>(comp));
    }

    template<class T_, class Traits_>
    T_ Min(const Grid<T_, Traits_> &grid) {
        return Min(grid.GetView(), std::less<>{});
    }

    template<class T_, class Traits_, class Comp_>
    T_ Max(const Grid<T_, Traits_> &grid, Comp_ &&comp) {
        return Max(grid.GetView(), std::forward<Comp_>(comp));
    }

    template<class T_, class Traits_>
    T_ Max(const Grid<T_, Traits_> &grid) {
        return Max(grid.GetView(), std::less<>{});
    }

    // --- GridSelection overloads ---
    template<class T_, class Traits_, class Comp_>
    std::pair<std::remove_const_t<T_>, std::remove_const_t<T_>> MinMax(const GridSelection<T_, Traits_> &selection, Comp_ &&comp) {
        ASSERT(!selection.IsEmpty(), "Cannot compute MinMax of an empty GridSelection");
        std::remove_const_t<T_> minVal = selection[0];
        std::remove_const_t<T_> maxVal = minVal;
        for(size_t i = 1; i < selection.GetCount(); ++i) {
            const auto &v = selection[i];
            if(comp(v, minVal)) {
                minVal = v;
            }
            else if(comp(maxVal, v)) {
                maxVal = v;
            }
        }
        return {minVal, maxVal};
    }

    template<class T_, class Traits_>
    std::pair<std::remove_const_t<T_>, std::remove_const_t<T_>> MinMax(const GridSelection<T_, Traits_> &selection) {
        return MinMax(selection, std::less<>{});
    }

    template<class T_, class Traits_, class Comp_>
    Geometry::Point MinLocation(const GridSelection<T_, Traits_> &selection, Comp_ &&comp) {
        ASSERT(!selection.IsEmpty(), "Cannot compute MinLocation of an empty GridSelection");
        const auto &pts = selection.GetPoints();
        size_t bestIdx = 0;
        for(size_t i = 1; i < pts.GetSize(); ++i) {
            if(comp(selection[i], selection[bestIdx])) {
                bestIdx = i;
            }
        }
        return pts[bestIdx];
    }

    template<class T_, class Traits_>
    Geometry::Point MinLocation(const GridSelection<T_, Traits_> &selection) {
        return MinLocation(selection, std::less<>{});
    }

    template<class T_, class Traits_, class Comp_>
    Geometry::Point MaxLocation(const GridSelection<T_, Traits_> &selection, Comp_ &&comp) {
        ASSERT(!selection.IsEmpty(), "Cannot compute MaxLocation of an empty GridSelection");
        const auto &pts = selection.GetPoints();
        size_t bestIdx = 0;
        for(size_t i = 1; i < pts.GetSize(); ++i) {
            if(comp(selection[bestIdx], selection[i])) {
                bestIdx = i;
            }
        }
        return pts[bestIdx];
    }

    template<class T_, class Traits_>
    Geometry::Point MaxLocation(const GridSelection<T_, Traits_> &selection) {
        return MaxLocation(selection, std::less<>{});
    }

    template<class T_, class Traits_, class Comp_>
    std::remove_const_t<T_> Min(const GridSelection<T_, Traits_> &selection, Comp_ &&comp) {
        ASSERT(!selection.IsEmpty(), "Cannot compute Min of an empty GridSelection");
        std::remove_const_t<T_> best = selection[0];
        for(size_t i = 1; i < selection.GetCount(); ++i) {
            if(comp(selection[i], best)) {
                best = selection[i];
            }
        }
        return best;
    }

    template<class T_, class Traits_>
    std::remove_const_t<T_> Min(const GridSelection<T_, Traits_> &selection) {
        return Min(selection, std::less<>{});
    }

    template<class T_, class Traits_, class Comp_>
    std::remove_const_t<T_> Max(const GridSelection<T_, Traits_> &selection, Comp_ &&comp) {
        ASSERT(!selection.IsEmpty(), "Cannot compute Max of an empty GridSelection");
        std::remove_const_t<T_> best = selection[0];
        for(size_t i = 1; i < selection.GetCount(); ++i) {
            if(comp(best, selection[i])) {
                best = selection[i];
            }
        }
        return best;
    }

    template<class T_, class Traits_>
    std::remove_const_t<T_> Max(const GridSelection<T_, Traits_> &selection) {
        return Max(selection, std::less<>{});
    }

    // --- RowSelection overloads ---
    template<class T_, class Traits_, class Comp_>
    std::pair<std::remove_const_t<T_>, std::remove_const_t<T_>> MinMax(const RowSelection<T_, Traits_> &selection, Comp_ &&comp) {
        ASSERT(selection.GetTotalSize() > 0, "Cannot compute MinMax of an empty RowSelection");
        const int w = selection.GetGridSize().Width;
        bool initialized = false;
        std::remove_const_t<T_> minVal{};
        std::remove_const_t<T_> maxVal{};
        for(int r : selection.GetIndices()) {
            const auto *rowData = selection.GetData() + std::ptrdiff_t(r) * selection.GetStride().Height;
            for(int x = 0; x < w; ++x) {
                const auto &v = rowData[std::ptrdiff_t(x) * selection.GetStride().Width];
                if(!initialized) {
                    minVal = v;
                    maxVal = v;
                    initialized = true;
                }
                else if(comp(v, minVal)) {
                    minVal = v;
                }
                else if(comp(maxVal, v)) {
                    maxVal = v;
                }
            }
        }
        return {minVal, maxVal};
    }

    template<class T_, class Traits_>
    std::pair<std::remove_const_t<T_>, std::remove_const_t<T_>> MinMax(const RowSelection<T_, Traits_> &selection) {
        return MinMax(selection, std::less<>{});
    }

    template<class T_, class Traits_, class Comp_>
    Geometry::Point MinLocation(const RowSelection<T_, Traits_> &selection, Comp_ &&comp) {
        ASSERT(selection.GetTotalSize() > 0, "Cannot compute MinLocation of an empty RowSelection");
        const int w = selection.GetGridSize().Width;
        const auto s = selection.GetStride();
        const auto *base = selection.GetData();
        bool initialized = false;
        Geometry::Point best{0, 0};
        for(int r : selection.GetIndices()) {
            const auto *rowData = base + std::ptrdiff_t(r) * s.Height;
            for(int x = 0; x < w; ++x) {
                const auto &v = rowData[std::ptrdiff_t(x) * s.Width];
                if(!initialized) {
                    best = {x, r};
                    initialized = true;
                }
                else if(comp(v, base[std::ptrdiff_t(best.Y) * s.Height + std::ptrdiff_t(best.X) * s.Width])) {
                    best = {x, r};
                }
            }
        }
        return best;
    }

    template<class T_, class Traits_>
    Geometry::Point MinLocation(const RowSelection<T_, Traits_> &selection) {
        return MinLocation(selection, std::less<>{});
    }

    template<class T_, class Traits_, class Comp_>
    Geometry::Point MaxLocation(const RowSelection<T_, Traits_> &selection, Comp_ &&comp) {
        ASSERT(selection.GetTotalSize() > 0, "Cannot compute MaxLocation of an empty RowSelection");
        const int w = selection.GetGridSize().Width;
        const auto s = selection.GetStride();
        const auto *base = selection.GetData();
        bool initialized = false;
        Geometry::Point best{0, 0};
        for(int r : selection.GetIndices()) {
            const auto *rowData = base + std::ptrdiff_t(r) * s.Height;
            for(int x = 0; x < w; ++x) {
                const auto &v = rowData[std::ptrdiff_t(x) * s.Width];
                if(!initialized) {
                    best = {x, r};
                    initialized = true;
                }
                else if(comp(base[std::ptrdiff_t(best.Y) * s.Height + std::ptrdiff_t(best.X) * s.Width], v)) {
                    best = {x, r};
                }
            }
        }
        return best;
    }

    template<class T_, class Traits_>
    Geometry::Point MaxLocation(const RowSelection<T_, Traits_> &selection) {
        return MaxLocation(selection, std::less<>{});
    }

    template<class T_, class Traits_, class Comp_>
    std::remove_const_t<T_> Min(const RowSelection<T_, Traits_> &selection, Comp_ &&comp) {
        const auto p = MinLocation(selection, std::forward<Comp_>(comp));
        return selection.GetData()[std::ptrdiff_t(p.Y) * selection.GetStride().Height + std::ptrdiff_t(p.X) * selection.GetStride().Width];
    }

    template<class T_, class Traits_>
    std::remove_const_t<T_> Min(const RowSelection<T_, Traits_> &selection) {
        return Min(selection, std::less<>{});
    }

    template<class T_, class Traits_, class Comp_>
    std::remove_const_t<T_> Max(const RowSelection<T_, Traits_> &selection, Comp_ &&comp) {
        const auto p = MaxLocation(selection, std::forward<Comp_>(comp));
        return selection.GetData()[std::ptrdiff_t(p.Y) * selection.GetStride().Height + std::ptrdiff_t(p.X) * selection.GetStride().Width];
    }

    template<class T_, class Traits_>
    std::remove_const_t<T_> Max(const RowSelection<T_, Traits_> &selection) {
        return Max(selection, std::less<>{});
    }

    // --- ColumnSelection overloads ---
    template<class T_, class Traits_, class Comp_>
    std::pair<std::remove_const_t<T_>, std::remove_const_t<T_>> MinMax(const ColumnSelection<T_, Traits_> &selection, Comp_ &&comp) {
        ASSERT(selection.GetTotalSize() > 0, "Cannot compute MinMax of an empty ColumnSelection");
        const int h = selection.GetGridSize().Height;
        bool initialized = false;
        std::remove_const_t<T_> minVal{};
        std::remove_const_t<T_> maxVal{};
        for(int c : selection.GetIndices()) {
            const auto *colData = selection.GetData() + std::ptrdiff_t(c) * selection.GetStride().Width;
            for(int y = 0; y < h; ++y) {
                const auto &v = colData[std::ptrdiff_t(y) * selection.GetStride().Height];
                if(!initialized) {
                    minVal = v;
                    maxVal = v;
                    initialized = true;
                }
                else if(comp(v, minVal)) {
                    minVal = v;
                }
                else if(comp(maxVal, v)) {
                    maxVal = v;
                }
            }
        }
        return {minVal, maxVal};
    }

    template<class T_, class Traits_>
    std::pair<std::remove_const_t<T_>, std::remove_const_t<T_>> MinMax(const ColumnSelection<T_, Traits_> &selection) {
        return MinMax(selection, std::less<>{});
    }

    template<class T_, class Traits_, class Comp_>
    Geometry::Point MinLocation(const ColumnSelection<T_, Traits_> &selection, Comp_ &&comp) {
        ASSERT(selection.GetTotalSize() > 0, "Cannot compute MinLocation of an empty ColumnSelection");
        const int h = selection.GetGridSize().Height;
        const auto s = selection.GetStride();
        const auto *base = selection.GetData();
        bool initialized = false;
        Geometry::Point best{0, 0};
        for(int c : selection.GetIndices()) {
            const auto *colData = base + std::ptrdiff_t(c) * s.Width;
            for(int y = 0; y < h; ++y) {
                const auto &v = colData[std::ptrdiff_t(y) * s.Height];
                if(!initialized) {
                    best = {c, y};
                    initialized = true;
                }
                else if(comp(v, base[std::ptrdiff_t(best.Y) * s.Height + std::ptrdiff_t(best.X) * s.Width])) {
                    best = {c, y};
                }
            }
        }
        return best;
    }

    template<class T_, class Traits_>
    Geometry::Point MinLocation(const ColumnSelection<T_, Traits_> &selection) {
        return MinLocation(selection, std::less<>{});
    }

    template<class T_, class Traits_, class Comp_>
    Geometry::Point MaxLocation(const ColumnSelection<T_, Traits_> &selection, Comp_ &&comp) {
        ASSERT(selection.GetTotalSize() > 0, "Cannot compute MaxLocation of an empty ColumnSelection");
        const int h = selection.GetGridSize().Height;
        const auto s = selection.GetStride();
        const auto *base = selection.GetData();
        bool initialized = false;
        Geometry::Point best{0, 0};
        for(int c : selection.GetIndices()) {
            const auto *colData = base + std::ptrdiff_t(c) * s.Width;
            for(int y = 0; y < h; ++y) {
                const auto &v = colData[std::ptrdiff_t(y) * s.Height];
                if(!initialized) {
                    best = {c, y};
                    initialized = true;
                }
                else if(comp(base[std::ptrdiff_t(best.Y) * s.Height + std::ptrdiff_t(best.X) * s.Width], v)) {
                    best = {c, y};
                }
            }
        }
        return best;
    }

    template<class T_, class Traits_>
    Geometry::Point MaxLocation(const ColumnSelection<T_, Traits_> &selection) {
        return MaxLocation(selection, std::less<>{});
    }

    template<class T_, class Traits_, class Comp_>
    std::remove_const_t<T_> Min(const ColumnSelection<T_, Traits_> &selection, Comp_ &&comp) {
        const auto p = MinLocation(selection, std::forward<Comp_>(comp));
        return selection.GetData()[std::ptrdiff_t(p.Y) * selection.GetStride().Height + std::ptrdiff_t(p.X) * selection.GetStride().Width];
    }

    template<class T_, class Traits_>
    std::remove_const_t<T_> Min(const ColumnSelection<T_, Traits_> &selection) {
        return Min(selection, std::less<>{});
    }

    template<class T_, class Traits_, class Comp_>
    std::remove_const_t<T_> Max(const ColumnSelection<T_, Traits_> &selection, Comp_ &&comp) {
        const auto p = MaxLocation(selection, std::forward<Comp_>(comp));
        return selection.GetData()[std::ptrdiff_t(p.Y) * selection.GetStride().Height + std::ptrdiff_t(p.X) * selection.GetStride().Width];
    }

    template<class T_, class Traits_>
    std::remove_const_t<T_> Max(const ColumnSelection<T_, Traits_> &selection) {
        return Max(selection, std::less<>{});
    }

    // --- Inline member forwarders ---
    template<class T_, class Traits_>
    T_ Grid<T_, Traits_>::Min() const { return Containers::Min(*this); }

    template<class T_, class Traits_>
    template<class Comp_>
    T_ Grid<T_, Traits_>::Min(Comp_ &&comp) const { return Containers::Min(*this, std::forward<Comp_>(comp)); }

    template<class T_, class Traits_>
    T_ Grid<T_, Traits_>::Max() const { return Containers::Max(*this); }

    template<class T_, class Traits_>
    template<class Comp_>
    T_ Grid<T_, Traits_>::Max(Comp_ &&comp) const { return Containers::Max(*this, std::forward<Comp_>(comp)); }

    template<class T_, class Traits_>
    std::pair<T_, T_> Grid<T_, Traits_>::MinMax() const { return Containers::MinMax(*this); }

    template<class T_, class Traits_>
    template<class Comp_>
    std::pair<T_, T_> Grid<T_, Traits_>::MinMax(Comp_ &&comp) const { return Containers::MinMax(*this, std::forward<Comp_>(comp)); }

    template<class T_, class Traits_>
    Geometry::Point Grid<T_, Traits_>::MinLocation() const { return Containers::MinLocation(*this); }

    template<class T_, class Traits_>
    template<class Comp_>
    Geometry::Point Grid<T_, Traits_>::MinLocation(Comp_ &&comp) const { return Containers::MinLocation(*this, std::forward<Comp_>(comp)); }

    template<class T_, class Traits_>
    Geometry::Point Grid<T_, Traits_>::MaxLocation() const { return Containers::MaxLocation(*this); }

    template<class T_, class Traits_>
    template<class Comp_>
    Geometry::Point Grid<T_, Traits_>::MaxLocation(Comp_ &&comp) const { return Containers::MaxLocation(*this, std::forward<Comp_>(comp)); }

    template<class T_, class Traits_>
    std::remove_const_t<T_> GridView<T_, Traits_>::Min() const {
        return Containers::Min(GridView<const T_, Traits_>(data, size, stride, origin));
    }

    template<class T_, class Traits_>
    template<class Comp_>
    std::remove_const_t<T_> GridView<T_, Traits_>::Min(Comp_ &&comp) const {
        return Containers::Min(GridView<const T_, Traits_>(data, size, stride, origin), std::forward<Comp_>(comp));
    }

    template<class T_, class Traits_>
    std::remove_const_t<T_> GridView<T_, Traits_>::Max() const {
        return Containers::Max(GridView<const T_, Traits_>(data, size, stride, origin));
    }

    template<class T_, class Traits_>
    template<class Comp_>
    std::remove_const_t<T_> GridView<T_, Traits_>::Max(Comp_ &&comp) const {
        return Containers::Max(GridView<const T_, Traits_>(data, size, stride, origin), std::forward<Comp_>(comp));
    }

    template<class T_, class Traits_>
    std::pair<std::remove_const_t<T_>, std::remove_const_t<T_>> GridView<T_, Traits_>::MinMax() const {
        return Containers::MinMax(GridView<const T_, Traits_>(data, size, stride, origin));
    }

    template<class T_, class Traits_>
    template<class Comp_>
    std::pair<std::remove_const_t<T_>, std::remove_const_t<T_>> GridView<T_, Traits_>::MinMax(Comp_ &&comp) const {
        return Containers::MinMax(GridView<const T_, Traits_>(data, size, stride, origin), std::forward<Comp_>(comp));
    }

    template<class T_, class Traits_>
    Geometry::Point GridView<T_, Traits_>::MinLocation() const {
        return Containers::MinLocation(GridView<const T_, Traits_>(data, size, stride, origin));
    }

    template<class T_, class Traits_>
    template<class Comp_>
    Geometry::Point GridView<T_, Traits_>::MinLocation(Comp_ &&comp) const {
        return Containers::MinLocation(GridView<const T_, Traits_>(data, size, stride, origin), std::forward<Comp_>(comp));
    }

    template<class T_, class Traits_>
    Geometry::Point GridView<T_, Traits_>::MaxLocation() const {
        return Containers::MaxLocation(GridView<const T_, Traits_>(data, size, stride, origin));
    }

    template<class T_, class Traits_>
    template<class Comp_>
    Geometry::Point GridView<T_, Traits_>::MaxLocation(Comp_ &&comp) const {
        return Containers::MaxLocation(GridView<const T_, Traits_>(data, size, stride, origin), std::forward<Comp_>(comp));
    }

    template<class T_, class Traits_>
    typename GridSelection<T_, Traits_>::RawType GridSelection<T_, Traits_>::Min() const { return Containers::Min(*this); }

    template<class T_, class Traits_>
    template<class Comp_>
    typename GridSelection<T_, Traits_>::RawType GridSelection<T_, Traits_>::Min(Comp_ &&comp) const { return Containers::Min(*this, std::forward<Comp_>(comp)); }

    template<class T_, class Traits_>
    typename GridSelection<T_, Traits_>::RawType GridSelection<T_, Traits_>::Max() const { return Containers::Max(*this); }

    template<class T_, class Traits_>
    template<class Comp_>
    typename GridSelection<T_, Traits_>::RawType GridSelection<T_, Traits_>::Max(Comp_ &&comp) const { return Containers::Max(*this, std::forward<Comp_>(comp)); }

    template<class T_, class Traits_>
    std::pair<typename GridSelection<T_, Traits_>::RawType, typename GridSelection<T_, Traits_>::RawType> GridSelection<T_, Traits_>::MinMax() const { return Containers::MinMax(*this); }

    template<class T_, class Traits_>
    template<class Comp_>
    std::pair<typename GridSelection<T_, Traits_>::RawType, typename GridSelection<T_, Traits_>::RawType> GridSelection<T_, Traits_>::MinMax(Comp_ &&comp) const { return Containers::MinMax(*this, std::forward<Comp_>(comp)); }

    template<class T_, class Traits_>
    Geometry::Point GridSelection<T_, Traits_>::MinLocation() const { return Containers::MinLocation(*this); }

    template<class T_, class Traits_>
    template<class Comp_>
    Geometry::Point GridSelection<T_, Traits_>::MinLocation(Comp_ &&comp) const { return Containers::MinLocation(*this, std::forward<Comp_>(comp)); }

    template<class T_, class Traits_>
    Geometry::Point GridSelection<T_, Traits_>::MaxLocation() const { return Containers::MaxLocation(*this); }

    template<class T_, class Traits_>
    template<class Comp_>
    Geometry::Point GridSelection<T_, Traits_>::MaxLocation(Comp_ &&comp) const { return Containers::MaxLocation(*this, std::forward<Comp_>(comp)); }

    template<class T_, class Traits_>
    typename RowSelection<T_, Traits_>::RawType RowSelection<T_, Traits_>::Min() const { return Containers::Min(*this); }

    template<class T_, class Traits_>
    template<class Comp_>
    typename RowSelection<T_, Traits_>::RawType RowSelection<T_, Traits_>::Min(Comp_ &&comp) const { return Containers::Min(*this, std::forward<Comp_>(comp)); }

    template<class T_, class Traits_>
    typename RowSelection<T_, Traits_>::RawType RowSelection<T_, Traits_>::Max() const { return Containers::Max(*this); }

    template<class T_, class Traits_>
    template<class Comp_>
    typename RowSelection<T_, Traits_>::RawType RowSelection<T_, Traits_>::Max(Comp_ &&comp) const { return Containers::Max(*this, std::forward<Comp_>(comp)); }

    template<class T_, class Traits_>
    std::pair<typename RowSelection<T_, Traits_>::RawType, typename RowSelection<T_, Traits_>::RawType> RowSelection<T_, Traits_>::MinMax() const { return Containers::MinMax(*this); }

    template<class T_, class Traits_>
    template<class Comp_>
    std::pair<typename RowSelection<T_, Traits_>::RawType, typename RowSelection<T_, Traits_>::RawType> RowSelection<T_, Traits_>::MinMax(Comp_ &&comp) const { return Containers::MinMax(*this, std::forward<Comp_>(comp)); }

    template<class T_, class Traits_>
    Geometry::Point RowSelection<T_, Traits_>::MinLocation() const { return Containers::MinLocation(*this); }

    template<class T_, class Traits_>
    template<class Comp_>
    Geometry::Point RowSelection<T_, Traits_>::MinLocation(Comp_ &&comp) const { return Containers::MinLocation(*this, std::forward<Comp_>(comp)); }

    template<class T_, class Traits_>
    Geometry::Point RowSelection<T_, Traits_>::MaxLocation() const { return Containers::MaxLocation(*this); }

    template<class T_, class Traits_>
    template<class Comp_>
    Geometry::Point RowSelection<T_, Traits_>::MaxLocation(Comp_ &&comp) const { return Containers::MaxLocation(*this, std::forward<Comp_>(comp)); }

    template<class T_, class Traits_>
    typename ColumnSelection<T_, Traits_>::RawType ColumnSelection<T_, Traits_>::Min() const { return Containers::Min(*this); }

    template<class T_, class Traits_>
    template<class Comp_>
    typename ColumnSelection<T_, Traits_>::RawType ColumnSelection<T_, Traits_>::Min(Comp_ &&comp) const { return Containers::Min(*this, std::forward<Comp_>(comp)); }

    template<class T_, class Traits_>
    typename ColumnSelection<T_, Traits_>::RawType ColumnSelection<T_, Traits_>::Max() const { return Containers::Max(*this); }

    template<class T_, class Traits_>
    template<class Comp_>
    typename ColumnSelection<T_, Traits_>::RawType ColumnSelection<T_, Traits_>::Max(Comp_ &&comp) const { return Containers::Max(*this, std::forward<Comp_>(comp)); }

    template<class T_, class Traits_>
    std::pair<typename ColumnSelection<T_, Traits_>::RawType, typename ColumnSelection<T_, Traits_>::RawType> ColumnSelection<T_, Traits_>::MinMax() const { return Containers::MinMax(*this); }

    template<class T_, class Traits_>
    template<class Comp_>
    std::pair<typename ColumnSelection<T_, Traits_>::RawType, typename ColumnSelection<T_, Traits_>::RawType> ColumnSelection<T_, Traits_>::MinMax(Comp_ &&comp) const { return Containers::MinMax(*this, std::forward<Comp_>(comp)); }

    template<class T_, class Traits_>
    Geometry::Point ColumnSelection<T_, Traits_>::MinLocation() const { return Containers::MinLocation(*this); }

    template<class T_, class Traits_>
    template<class Comp_>
    Geometry::Point ColumnSelection<T_, Traits_>::MinLocation(Comp_ &&comp) const { return Containers::MinLocation(*this, std::forward<Comp_>(comp)); }

    template<class T_, class Traits_>
    Geometry::Point ColumnSelection<T_, Traits_>::MaxLocation() const { return Containers::MaxLocation(*this); }

    template<class T_, class Traits_>
    template<class Comp_>
    Geometry::Point ColumnSelection<T_, Traits_>::MaxLocation(Comp_ &&comp) const { return Containers::MaxLocation(*this, std::forward<Comp_>(comp)); }

    // =========================================================================
    // Free-Function Overloads for Grid<T_, Traits_> (template deduction convenience)
    // =========================================================================

    /// Returns a GridSelection containing valid in-bounds neighbors of the requested cell.
    template<class T_, class Traits_, class... Args_>
    GridSelection<T_, Traits_> Neighbors(GridView<T_, Traits_> view, Args_ &&...args) {
        return view.Neighbors(std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    GridSelection<T_, Traits_> Neighbors(Grid<T_, Traits_> &grid, Args_ &&...args) {
        return grid.GetView().Neighbors(std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    GridSelection<const T_, Traits_> Neighbors(const Grid<T_, Traits_> &grid, Args_ &&...args) {
        return grid.GetView().Neighbors(std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    RowSelection<T_, Traits_> FindRows(Grid<T_, Traits_> &grid, Args_ &&...args) {
        return FindRows(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    RowSelection<const T_, Traits_> FindRows(const Grid<T_, Traits_> &grid, Args_ &&...args) {
        return FindRows(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    ColumnSelection<T_, Traits_> FindColumns(Grid<T_, Traits_> &grid, Args_ &&...args) {
        return FindColumns(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    ColumnSelection<const T_, Traits_> FindColumns(const Grid<T_, Traits_> &grid, Args_ &&...args) {
        return FindColumns(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    void RandomFill(Grid<T_, Traits_> &grid, Args_ &&...args) {
        RandomFill(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class URBG_>
    void RandomFill(Grid<T_, Traits_> &grid, std::initializer_list<T_> choices, URBG_ &&rng) {
        RandomFill(grid.GetView(), choices, std::forward<URBG_>(rng));
    }

    template<class T_, class Traits_>
    void RandomFill(Grid<T_, Traits_> &grid, std::initializer_list<T_> choices) {
        RandomFill(grid.GetView(), choices);
    }

    template<class T_, class Traits_, class... Args_>
    GridSelection<T_, Traits_> FilterRandomly(Grid<T_, Traits_> &grid, Args_ &&...args) {
        return FilterRandomly(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    GridSelection<const T_, Traits_> FilterRandomly(const Grid<T_, Traits_> &grid, Args_ &&...args) {
        return FilterRandomly(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    GridSelection<T_, Traits_> FloodFind(Grid<T_, Traits_> &grid, Args_ &&...args) {
        return FloodFind(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    GridSelection<const T_, Traits_> FloodFind(const Grid<T_, Traits_> &grid, Args_ &&...args) {
        return FloodFind(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    size_t FloodFill(Grid<T_, Traits_> &grid, Args_ &&...args) {
        return FloodFill(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    void ShiftUp(Grid<T_, Traits_> &grid, Args_ &&...args) {
        ShiftUp(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    void ShiftDown(Grid<T_, Traits_> &grid, Args_ &&...args) {
        ShiftDown(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    void ShiftLeft(Grid<T_, Traits_> &grid, Args_ &&...args) {
        ShiftLeft(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    void ShiftRight(Grid<T_, Traits_> &grid, Args_ &&...args) {
        ShiftRight(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    void RotateUp(Grid<T_, Traits_> &grid, Args_ &&...args) {
        RotateUp(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    void RotateDown(Grid<T_, Traits_> &grid, Args_ &&...args) {
        RotateDown(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    void RotateLeft(Grid<T_, Traits_> &grid, Args_ &&...args) {
        RotateLeft(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    void RotateRight(Grid<T_, Traits_> &grid, Args_ &&...args) {
        RotateRight(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    void RemoveRowWithShift(Grid<T_, Traits_> &grid, Args_ &&...args) {
        RemoveRowWithShift(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    void RemoveRowsWithShift(Grid<T_, Traits_> &grid, Args_ &&...args) {
        RemoveRowsWithShift(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    void RemoveColumnWithShift(Grid<T_, Traits_> &grid, Args_ &&...args) {
        RemoveColumnWithShift(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    void RemoveColumnsWithShift(Grid<T_, Traits_> &grid, Args_ &&...args) {
        RemoveColumnsWithShift(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    size_t RemoveWithShift(Grid<T_, Traits_> &grid, Args_ &&...args) {
        return RemoveWithShift(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    GridSelection<T_, Traits_> VisibleCells(Grid<T_, Traits_> &grid, Args_ &&...args) {
        return VisibleCells(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    GridSelection<const T_, Traits_> VisibleCells(const Grid<T_, Traits_> &grid, Args_ &&...args) {
        return VisibleCells(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    RayHit<T_, Traits_> RayCast(Grid<T_, Traits_> &grid, Args_ &&...args) {
        return RayCast(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    RayHit<const T_, Traits_> RayCast(const Grid<T_, Traits_> &grid, Args_ &&...args) {
        return RayCast(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    GridSelection<T_, Traits_> FindPath(Grid<T_, Traits_> &grid, Args_ &&...args) {
        return FindPath(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    GridSelection<const T_, Traits_> FindPath(const Grid<T_, Traits_> &grid, Args_ &&...args) {
        return FindPath(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    GridSelection<T_, Traits_> ReachableCells(Grid<T_, Traits_> &grid, Args_ &&...args) {
        return ReachableCells(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    GridSelection<const T_, Traits_> ReachableCells(const Grid<T_, Traits_> &grid, Args_ &&...args) {
        return ReachableCells(grid.GetView(), std::forward<Args_>(args)...);
    }

    // =========================================================================
    // NeighborMask / NeighborMasks (Autotiling / LBP Bitmasks)
    // =========================================================================

    /// Computes a clockwise neighbor bitmask (`NeighborBit::Four`/`Eight`/`HexPointy`/`HexFlat`)
    /// for `pos` using a custom predicate `(center, neighbor)`, `(neighborPos, neighbor)`, or `(neighbor)`.
    /// Returns `0` if `pos` is out of bounds.
    template<class T_, class Traits_, class Pred_,
             std::enable_if_t<internal::IsNeighborMaskPredicate<Pred_, std::remove_const_t<T_>>::value, int> = 0>
    uint8_t NeighborMask(GridView<T_, Traits_> view, Geometry::Point pos, Pred_ &&pred,
                         Connectivity connectivity = Traits_::DefaultConnectivity,
                         bool outOfBoundsMatches = false) {
        if(!view.IsInside(pos)) {
            return 0;
        }
        const auto &center = view(pos);
        int dirCount = 0;
        const auto *dirs = internal::GetClockwiseNeighborOffsets(connectivity, pos, view.GetOrigin(), dirCount);
        uint8_t mask = 0;
        for(int i = 0; i < dirCount; ++i) {
            const Geometry::Point np{pos.X + dirs[i].X, pos.Y + dirs[i].Y};
            const bool match = view.IsInside(np)
                ? internal::InvokeNeighborMaskPred(pred, center, np, view(np))
                : outOfBoundsMatches;
            if(match) {
                mask |= static_cast<uint8_t>(1u << i);
            }
        }
        return mask;
    }

    /// Computes a clockwise neighbor bitmask for `(x, y)` using a custom predicate.
    template<class T_, class Traits_, class Pred_,
             std::enable_if_t<internal::IsNeighborMaskPredicate<Pred_, std::remove_const_t<T_>>::value, int> = 0>
    uint8_t NeighborMask(GridView<T_, Traits_> view, int x, int y, Pred_ &&pred,
                         Connectivity connectivity = Traits_::DefaultConnectivity,
                         bool outOfBoundsMatches = false) {
        return NeighborMask(view, Geometry::Point{x, y}, std::forward<Pred_>(pred), connectivity, outOfBoundsMatches);
    }

    /// Computes a clockwise neighbor bitmask for `pos` matching neighbors equal to `view(pos)`.
    /// Returns `0` if `pos` is out of bounds.
    template<class T_, class Traits_>
    uint8_t NeighborMask(GridView<T_, Traits_> view, Geometry::Point pos,
                         Connectivity connectivity = Traits_::DefaultConnectivity,
                         bool outOfBoundsMatches = false) {
        using RawT = std::remove_const_t<T_>;
        return NeighborMask(view, pos,
                            [](const RawT &center, const RawT &neighbor) { return neighbor == center; },
                            connectivity, outOfBoundsMatches);
    }

    /// Computes a clockwise neighbor bitmask for `(x, y)` matching neighbors equal to `view(x, y)`.
    template<class T_, class Traits_>
    uint8_t NeighborMask(GridView<T_, Traits_> view, int x, int y,
                         Connectivity connectivity = Traits_::DefaultConnectivity,
                         bool outOfBoundsMatches = false) {
        return NeighborMask(view, Geometry::Point{x, y}, connectivity, outOfBoundsMatches);
    }

    /// Computes a `Grid<uint8_t>` of clockwise neighbor bitmasks for every cell using a custom predicate.
    template<class T_, class Traits_, class Pred_,
             std::enable_if_t<internal::IsNeighborMaskPredicate<Pred_, std::remove_const_t<T_>>::value, int> = 0>
    Grid<uint8_t> NeighborMasks(GridView<T_, Traits_> view, Pred_ &&pred,
                                Connectivity connectivity = Traits_::DefaultConnectivity,
                                bool outOfBoundsMatches = false) {
        const int w = view.GetWidth();
        const int h = view.GetHeight();
        Grid<uint8_t> result(w, h, 0);
        for(int y = 0; y < h; ++y) {
            for(int x = 0; x < w; ++x) {
                result(x, y) = NeighborMask(view, Geometry::Point{x, y}, pred, connectivity, outOfBoundsMatches);
            }
        }
        return result;
    }

    /// Computes a `Grid<uint8_t>` of clockwise neighbor bitmasks for every cell matching equal neighbors.
    template<class T_, class Traits_>
    Grid<uint8_t> NeighborMasks(GridView<T_, Traits_> view,
                                Connectivity connectivity = Traits_::DefaultConnectivity,
                                bool outOfBoundsMatches = false) {
        using RawT = std::remove_const_t<T_>;
        return NeighborMasks(view,
                             [](const RawT &center, const RawT &neighbor) { return neighbor == center; },
                             connectivity, outOfBoundsMatches);
    }

    template<class T_, class Traits_, class... Args_>
    uint8_t NeighborMask(const Grid<T_, Traits_> &grid, Args_ &&...args) {
        return NeighborMask(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    Grid<uint8_t> NeighborMasks(const Grid<T_, Traits_> &grid, Args_ &&...args) {
        return NeighborMasks(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    uint8_t GridView<T_, Traits_>::NeighborMask(Args_ &&...args) const {
        return Containers::NeighborMask(GridView<const T_, Traits_>(data, size, stride, origin), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    Grid<uint8_t> GridView<T_, Traits_>::NeighborMasks(Args_ &&...args) const {
        return Containers::NeighborMasks(GridView<const T_, Traits_>(data, size, stride, origin), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    uint8_t Grid<T_, Traits_>::NeighborMask(Args_ &&...args) const {
        return Containers::NeighborMask(GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    Grid<uint8_t> Grid<T_, Traits_>::NeighborMasks(Args_ &&...args) const {
        return Containers::NeighborMasks(GetView(), std::forward<Args_>(args)...);
    }

    // =========================================================================
    // Morphological Operations (Erode, Dilate, Open, Close, HitOrMiss)
    // =========================================================================

    /// @cond INTERNAL
    namespace internal {

        enum class MorphOpKind {
            Erode,
            Dilate,
            Open,
            Close
        };

        template<class Pred_, class RawT_>
        struct IsMorphCellPred : std::bool_constant<
            !std::is_same_v<std::decay_t<Pred_>, Connectivity> &&
            !std::is_same_v<std::decay_t<Pred_>, Geometry::Size> &&
            !std::is_same_v<std::decay_t<Pred_>, Geometry::Point> &&
            !std::is_arithmetic_v<std::decay_t<Pred_>> &&
            !IsGrid<std::decay_t<Pred_>>::value &&
            !IsGridView<std::decay_t<Pred_>>::value &&
            !IsGridSelection<std::decay_t<Pred_>>::value &&
            (std::is_invocable_r_v<bool, Pred_ &, Geometry::Point, const RawT_ &> ||
             std::is_invocable_r_v<bool, Pred_ &, const RawT_ &>)
        > {};

        inline std::vector<GridOffset> BuildMorphBoxOffsets(int kw, int kh) {
            std::vector<GridOffset> offsets;
            if(kw <= 0 || kh <= 0) {
                return offsets;
            }
            const int cx = kw / 2;
            const int cy = kh / 2;
            offsets.reserve(size_t(kw) * kh);
            for(int dy = -cy; dy < kh - cy; ++dy) {
                for(int dx = -cx; dx < kw - cx; ++dx) {
                    offsets.push_back({dx, dy});
                }
            }
            return offsets;
        }

        inline std::vector<GridOffset> BuildMorphCircleOffsets(float radius) {
            std::vector<GridOffset> offsets;
            if(radius < 0.0f) {
                return offsets;
            }
            const int r = int(std::floor(radius));
            const float r2 = radius * radius + 1e-6f;
            for(int dy = -r; dy <= r; ++dy) {
                for(int dx = -r; dx <= r; ++dx) {
                    if(float(dx * dx + dy * dy) <= r2) {
                        offsets.push_back({dx, dy});
                    }
                }
            }
            return offsets;
        }

        template<class K_, class KTraits_>
        Geometry::Point SelectionBoundingBoxCenter(const GridSelection<K_, KTraits_> &sel) {
            const auto &pts = sel.GetPoints();
            if(pts.IsEmpty()) {
                return {0, 0};
            }
            int minX = pts[0].X, maxX = pts[0].X;
            int minY = pts[0].Y, maxY = pts[0].Y;
            for(const auto &p : pts) {
                minX = std::min(minX, p.X);
                maxX = std::max(maxX, p.X);
                minY = std::min(minY, p.Y);
                maxY = std::max(maxY, p.Y);
            }
            return {(minX + maxX) / 2, (minY + maxY) / 2};
        }

        template<class H_, class HTraits_, class M_, class MTraits_>
        Geometry::Point SelectionUnionBoundingBoxCenter(const GridSelection<H_, HTraits_> &hit,
                                                        const GridSelection<M_, MTraits_> &miss) {
            const auto &hPts = hit.GetPoints();
            const auto &mPts = miss.GetPoints();
            if(hPts.IsEmpty()) {
                return SelectionBoundingBoxCenter(miss);
            }
            if(mPts.IsEmpty()) {
                return SelectionBoundingBoxCenter(hit);
            }
            int minX = hPts[0].X, maxX = hPts[0].X;
            int minY = hPts[0].Y, maxY = hPts[0].Y;
            auto expand = [&](const auto &pts) {
                for(const auto &p : pts) {
                    minX = std::min(minX, p.X);
                    maxX = std::max(maxX, p.X);
                    minY = std::min(minY, p.Y);
                    maxY = std::max(maxY, p.Y);
                }
            };
            expand(hPts);
            expand(mPts);
            return {(minX + maxX) / 2, (minY + maxY) / 2};
        }

        template<class K_, class KTraits_>
        std::vector<GridOffset> BuildSelectionMorphOffsets(const GridSelection<K_, KTraits_> &kernel,
                                                           Geometry::Point center) {
            std::vector<GridOffset> offsets;
            offsets.reserve(kernel.GetCount());
            for(const auto &p : kernel.GetPoints()) {
                offsets.push_back({p.X - center.X, p.Y - center.Y});
            }
            return offsets;
        }

        template<class K_, class KTraits_>
        void BuildSelectionHitMissOffsets(const GridSelection<K_, KTraits_> &kernel,
                                          Geometry::Point center,
                                          std::vector<GridOffset> &hits,
                                          std::vector<GridOffset> &misses) {
            using RawK = std::remove_const_t<K_>;
            const auto *kData = kernel.GetData();
            const auto kStride = kernel.GetStride();
            for(const auto &p : kernel.GetPoints()) {
                ASSERT(kernel.IsInside(p), "Kernel selection point out of bounds");
                const RawK &cell = static_cast<const RawK &>(kData[p.X * kStride.Width + p.Y * kStride.Height]);
                GridOffset off{p.X - center.X, p.Y - center.Y};
                if(!KTraits_::IsEmpty(cell)) {
                    hits.push_back(off);
                }
                else {
                    misses.push_back(off);
                }
            }
        }

        template<class K_, class KTraits_>
        std::vector<GridOffset> BuildViewMorphOffsets(GridView<K_, KTraits_> kernel,
                                                      Geometry::Point center) {
            std::vector<GridOffset> offsets;
            const int kw = kernel.GetWidth();
            const int kh = kernel.GetHeight();
            for(int y = 0; y < kh; ++y) {
                for(int x = 0; x < kw; ++x) {
                    if(!KTraits_::IsEmpty(kernel(x, y))) {
                        offsets.push_back({x - center.X, y - center.Y});
                    }
                }
            }
            return offsets;
        }

        template<class K_, class KTraits_>
        void BuildViewHitMissOffsets(GridView<K_, KTraits_> kernel,
                                     Geometry::Point center,
                                     std::vector<GridOffset> &hits,
                                     std::vector<GridOffset> &misses) {
            const int kw = kernel.GetWidth();
            const int kh = kernel.GetHeight();
            for(int y = 0; y < kh; ++y) {
                for(int x = 0; x < kw; ++x) {
                    GridOffset off{x - center.X, y - center.Y};
                    if(!KTraits_::IsEmpty(kernel(x, y))) {
                        hits.push_back(off);
                    }
                    else {
                        misses.push_back(off);
                    }
                }
            }
        }

        inline std::vector<uint8_t> ErodeMaskOffsets(const std::vector<uint8_t> &mask, int w, int h,
                                                     const std::vector<GridOffset> &offsets,
                                                     bool outOfBounds) {
            std::vector<uint8_t> out(size_t(w) * h, 0);
            if(w <= 0 || h <= 0 || offsets.empty()) {
                return out;
            }
            for(int y = 0; y < h; ++y) {
                for(int x = 0; x < w; ++x) {
                    bool allMatch = true;
                    for(const auto &d : offsets) {
                        const int nx = x + d.X;
                        const int ny = y + d.Y;
                        const bool val = (nx >= 0 && nx < w && ny >= 0 && ny < h)
                                             ? (mask[size_t(ny) * w + nx] != 0)
                                             : outOfBounds;
                        if(!val) {
                            allMatch = false;
                            break;
                        }
                    }
                    out[size_t(y) * w + x] = allMatch ? 1 : 0;
                }
            }
            return out;
        }

        inline std::vector<uint8_t> DilateMaskOffsets(const std::vector<uint8_t> &mask, int w, int h,
                                                      const std::vector<GridOffset> &offsets,
                                                      bool outOfBounds) {
            std::vector<uint8_t> out(size_t(w) * h, 0);
            if(w <= 0 || h <= 0 || offsets.empty()) {
                return out;
            }
            for(int y = 0; y < h; ++y) {
                for(int x = 0; x < w; ++x) {
                    bool anyMatch = false;
                    // Subtract offset for exact duality with erosion under asymmetric kernels
                    for(const auto &d : offsets) {
                        const int nx = x - d.X;
                        const int ny = y - d.Y;
                        const bool val = (nx >= 0 && nx < w && ny >= 0 && ny < h)
                                             ? (mask[size_t(ny) * w + nx] != 0)
                                             : outOfBounds;
                        if(val) {
                            anyMatch = true;
                            break;
                        }
                    }
                    out[size_t(y) * w + x] = anyMatch ? 1 : 0;
                }
            }
            return out;
        }

        inline std::vector<uint8_t> ErodeMaskConnectivity(const std::vector<uint8_t> &mask, int w, int h,
                                                          Geometry::Point origin, Connectivity conn,
                                                          bool outOfBounds) {
            std::vector<uint8_t> out(size_t(w) * h, 0);
            if(w <= 0 || h <= 0) {
                return out;
            }
            for(int y = 0; y < h; ++y) {
                for(int x = 0; x < w; ++x) {
                    if(!mask[size_t(y) * w + x]) {
                        continue;
                    }
                    int count = 0;
                    const GridOffset *offsets = GetNeighborOffsets(conn, {x, y}, origin, count);
                    bool allMatch = true;
                    for(int i = 0; i < count; ++i) {
                        const int nx = x + offsets[i].X;
                        const int ny = y + offsets[i].Y;
                        const bool val = (nx >= 0 && nx < w && ny >= 0 && ny < h)
                                             ? (mask[size_t(ny) * w + nx] != 0)
                                             : outOfBounds;
                        if(!val) {
                            allMatch = false;
                            break;
                        }
                    }
                    out[size_t(y) * w + x] = allMatch ? 1 : 0;
                }
            }
            return out;
        }

        inline std::vector<uint8_t> DilateMaskConnectivity(const std::vector<uint8_t> &mask, int w, int h,
                                                           Geometry::Point origin, Connectivity conn,
                                                           bool outOfBounds) {
            std::vector<uint8_t> out(size_t(w) * h, 0);
            if(w <= 0 || h <= 0) {
                return out;
            }
            for(int y = 0; y < h; ++y) {
                for(int x = 0; x < w; ++x) {
                    if(mask[size_t(y) * w + x]) {
                        out[size_t(y) * w + x] = 1;
                        continue;
                    }
                    int count = 0;
                    const GridOffset *offsets = GetNeighborOffsets(conn, {x, y}, origin, count);
                    bool anyMatch = false;
                    for(int i = 0; i < count; ++i) {
                        const int nx = x + offsets[i].X;
                        const int ny = y + offsets[i].Y;
                        const bool val = (nx >= 0 && nx < w && ny >= 0 && ny < h)
                                             ? (mask[size_t(ny) * w + nx] != 0)
                                             : outOfBounds;
                        if(val) {
                            anyMatch = true;
                            break;
                        }
                    }
                    out[size_t(y) * w + x] = anyMatch ? 1 : 0;
                }
            }
            return out;
        }

        inline std::vector<uint8_t> HitOrMissMaskOffsets(const std::vector<uint8_t> &mask, int w, int h,
                                                         const std::vector<GridOffset> &hits,
                                                         const std::vector<GridOffset> &misses,
                                                         bool outOfBounds) {
            std::vector<uint8_t> out(size_t(w) * h, 0);
            if(w <= 0 || h <= 0 || (hits.empty() && misses.empty())) {
                return out;
            }
            for(int y = 0; y < h; ++y) {
                for(int x = 0; x < w; ++x) {
                    bool match = true;
                    for(const auto &d : hits) {
                        const int nx = x + d.X;
                        const int ny = y + d.Y;
                        const bool val = (nx >= 0 && nx < w && ny >= 0 && ny < h)
                                             ? (mask[size_t(ny) * w + nx] != 0)
                                             : outOfBounds;
                        if(!val) {
                            match = false;
                            break;
                        }
                    }
                    if(match) {
                        for(const auto &d : misses) {
                            const int nx = x + d.X;
                            const int ny = y + d.Y;
                            const bool val = (nx >= 0 && nx < w && ny >= 0 && ny < h)
                                                 ? (mask[size_t(ny) * w + nx] != 0)
                                                 : outOfBounds;
                            if(val) {
                                match = false;
                                break;
                            }
                        }
                    }
                    out[size_t(y) * w + x] = match ? 1 : 0;
                }
            }
            return out;
        }

        template<MorphOpKind Op_>
        std::vector<uint8_t> ApplyMorphOffsets(const std::vector<uint8_t> &mask, int w, int h,
                                               const std::vector<GridOffset> &offsets, bool outOfBounds) {
            if constexpr (Op_ == MorphOpKind::Erode) {
                return ErodeMaskOffsets(mask, w, h, offsets, outOfBounds);
            }
            else if constexpr (Op_ == MorphOpKind::Dilate) {
                return DilateMaskOffsets(mask, w, h, offsets, outOfBounds);
            }
            else if constexpr (Op_ == MorphOpKind::Open) {
                auto tmp = ErodeMaskOffsets(mask, w, h, offsets, outOfBounds);
                return DilateMaskOffsets(tmp, w, h, offsets, outOfBounds);
            }
            else {
                auto tmp = DilateMaskOffsets(mask, w, h, offsets, outOfBounds);
                return ErodeMaskOffsets(tmp, w, h, offsets, outOfBounds);
            }
        }

        template<MorphOpKind Op_>
        std::vector<uint8_t> ApplyMorphConnectivity(const std::vector<uint8_t> &mask, int w, int h,
                                                    Geometry::Point origin, Connectivity conn, bool outOfBounds) {
            if constexpr (Op_ == MorphOpKind::Erode) {
                return ErodeMaskConnectivity(mask, w, h, origin, conn, outOfBounds);
            }
            else if constexpr (Op_ == MorphOpKind::Dilate) {
                return DilateMaskConnectivity(mask, w, h, origin, conn, outOfBounds);
            }
            else if constexpr (Op_ == MorphOpKind::Open) {
                auto tmp = ErodeMaskConnectivity(mask, w, h, origin, conn, outOfBounds);
                return DilateMaskConnectivity(tmp, w, h, origin, conn, outOfBounds);
            }
            else {
                auto tmp = DilateMaskConnectivity(mask, w, h, origin, conn, outOfBounds);
                return ErodeMaskConnectivity(tmp, w, h, origin, conn, outOfBounds);
            }
        }

        template<MorphOpKind Op_>
        std::vector<uint8_t> DispatchMorphMask(const std::vector<uint8_t> &mask, int w, int h,
                                               Geometry::Point origin, Connectivity defaultConn) {
            return ApplyMorphConnectivity<Op_>(mask, w, h, origin, defaultConn, false);
        }

        template<MorphOpKind Op_>
        std::vector<uint8_t> DispatchMorphMask(const std::vector<uint8_t> &mask, int w, int h,
                                               Geometry::Point origin, Connectivity defaultConn,
                                               bool outOfBounds) {
            return ApplyMorphConnectivity<Op_>(mask, w, h, origin, defaultConn, outOfBounds);
        }

        template<MorphOpKind Op_>
        std::vector<uint8_t> DispatchMorphMask(const std::vector<uint8_t> &mask, int w, int h,
                                               Geometry::Point origin, Connectivity,
                                               Connectivity conn, bool outOfBounds = false) {
            return ApplyMorphConnectivity<Op_>(mask, w, h, origin, conn, outOfBounds);
        }

        template<MorphOpKind Op_, class Real_,
                 std::enable_if_t<std::is_floating_point_v<Real_>, int> = 0>
        std::vector<uint8_t> DispatchMorphMask(const std::vector<uint8_t> &mask, int w, int h,
                                               Geometry::Point, Connectivity,
                                               Real_ radius, bool outOfBounds = false) {
            return ApplyMorphOffsets<Op_>(mask, w, h, BuildMorphCircleOffsets(float(radius)), outOfBounds);
        }

        template<MorphOpKind Op_, class Int_,
                 std::enable_if_t<std::is_integral_v<Int_> && !std::is_same_v<Int_, bool>, int> = 0>
        std::vector<uint8_t> DispatchMorphMask(const std::vector<uint8_t> &mask, int w, int h,
                                               Geometry::Point, Connectivity,
                                               Int_ size, bool outOfBounds = false) {
            return ApplyMorphOffsets<Op_>(mask, w, h, BuildMorphBoxOffsets(int(size), int(size)), outOfBounds);
        }

        template<MorphOpKind Op_>
        std::vector<uint8_t> DispatchMorphMask(const std::vector<uint8_t> &mask, int w, int h,
                                               Geometry::Point, Connectivity,
                                               Geometry::Size size, bool outOfBounds = false) {
            return ApplyMorphOffsets<Op_>(mask, w, h, BuildMorphBoxOffsets(size.Width, size.Height), outOfBounds);
        }

        template<MorphOpKind Op_, class K_, class KTraits_>
        std::vector<uint8_t> DispatchMorphMask(const std::vector<uint8_t> &mask, int w, int h,
                                               Geometry::Point, Connectivity,
                                               const GridSelection<K_, KTraits_> &kernel,
                                               Geometry::Point center, bool outOfBounds = false) {
            return ApplyMorphOffsets<Op_>(mask, w, h, BuildSelectionMorphOffsets(kernel, center), outOfBounds);
        }

        template<MorphOpKind Op_, class K_, class KTraits_>
        std::vector<uint8_t> DispatchMorphMask(const std::vector<uint8_t> &mask, int w, int h,
                                               Geometry::Point, Connectivity,
                                               const GridSelection<K_, KTraits_> &kernel,
                                               bool outOfBounds = false) {
            const Geometry::Point center = SelectionBoundingBoxCenter(kernel);
            return ApplyMorphOffsets<Op_>(mask, w, h, BuildSelectionMorphOffsets(kernel, center), outOfBounds);
        }

        template<MorphOpKind Op_, class K_, class KTraits_>
        std::vector<uint8_t> DispatchMorphMask(const std::vector<uint8_t> &mask, int w, int h,
                                               Geometry::Point, Connectivity,
                                               GridView<K_, KTraits_> kernel,
                                               Geometry::Point center, bool outOfBounds = false) {
            return ApplyMorphOffsets<Op_>(mask, w, h, BuildViewMorphOffsets(kernel, center), outOfBounds);
        }

        template<MorphOpKind Op_, class K_, class KTraits_>
        std::vector<uint8_t> DispatchMorphMask(const std::vector<uint8_t> &mask, int w, int h,
                                               Geometry::Point, Connectivity,
                                               GridView<K_, KTraits_> kernel,
                                               bool outOfBounds = false) {
            const Geometry::Point center{kernel.GetWidth() / 2, kernel.GetHeight() / 2};
            return ApplyMorphOffsets<Op_>(mask, w, h, BuildViewMorphOffsets(kernel, center), outOfBounds);
        }

        template<MorphOpKind Op_, class K_, class KTraits_>
        std::vector<uint8_t> DispatchMorphMask(const std::vector<uint8_t> &mask, int w, int h,
                                               Geometry::Point origin, Connectivity defaultConn,
                                               const Grid<K_, KTraits_> &kernel,
                                               Geometry::Point center, bool outOfBounds = false) {
            return DispatchMorphMask<Op_>(mask, w, h, origin, defaultConn, kernel.GetView(), center, outOfBounds);
        }

        template<MorphOpKind Op_, class K_, class KTraits_>
        std::vector<uint8_t> DispatchMorphMask(const std::vector<uint8_t> &mask, int w, int h,
                                               Geometry::Point origin, Connectivity defaultConn,
                                               const Grid<K_, KTraits_> &kernel,
                                               bool outOfBounds = false) {
            return DispatchMorphMask<Op_>(mask, w, h, origin, defaultConn, kernel.GetView(), outOfBounds);
        }

        template<class K_, class KTraits_>
        std::vector<uint8_t> DispatchHitOrMissMask(const std::vector<uint8_t> &mask, int w, int h,
                                                   const GridSelection<K_, KTraits_> &kernel,
                                                   Geometry::Point center, bool outOfBounds = false) {
            std::vector<GridOffset> hits, misses;
            BuildSelectionHitMissOffsets(kernel, center, hits, misses);
            return HitOrMissMaskOffsets(mask, w, h, hits, misses, outOfBounds);
        }

        template<class K_, class KTraits_>
        std::vector<uint8_t> DispatchHitOrMissMask(const std::vector<uint8_t> &mask, int w, int h,
                                                   const GridSelection<K_, KTraits_> &kernel,
                                                   bool outOfBounds = false) {
            const Geometry::Point center = SelectionBoundingBoxCenter(kernel);
            return DispatchHitOrMissMask(mask, w, h, kernel, center, outOfBounds);
        }

        template<class H_, class HTraits_, class M_, class MTraits_>
        std::vector<uint8_t> DispatchHitOrMissMask(const std::vector<uint8_t> &mask, int w, int h,
                                                   const GridSelection<H_, HTraits_> &hitKernel,
                                                   const GridSelection<M_, MTraits_> &missKernel,
                                                   Geometry::Point center, bool outOfBounds = false) {
            auto hits = BuildSelectionMorphOffsets(hitKernel, center);
            auto misses = BuildSelectionMorphOffsets(missKernel, center);
            return HitOrMissMaskOffsets(mask, w, h, hits, misses, outOfBounds);
        }

        template<class H_, class HTraits_, class M_, class MTraits_>
        std::vector<uint8_t> DispatchHitOrMissMask(const std::vector<uint8_t> &mask, int w, int h,
                                                   const GridSelection<H_, HTraits_> &hitKernel,
                                                   const GridSelection<M_, MTraits_> &missKernel,
                                                   bool outOfBounds = false) {
            const Geometry::Point center = SelectionUnionBoundingBoxCenter(hitKernel, missKernel);
            return DispatchHitOrMissMask(mask, w, h, hitKernel, missKernel, center, outOfBounds);
        }

        template<class K_, class KTraits_>
        std::vector<uint8_t> DispatchHitOrMissMask(const std::vector<uint8_t> &mask, int w, int h,
                                                   GridView<K_, KTraits_> kernel,
                                                   Geometry::Point center, bool outOfBounds = false) {
            std::vector<GridOffset> hits, misses;
            BuildViewHitMissOffsets(kernel, center, hits, misses);
            return HitOrMissMaskOffsets(mask, w, h, hits, misses, outOfBounds);
        }

        template<class K_, class KTraits_>
        std::vector<uint8_t> DispatchHitOrMissMask(const std::vector<uint8_t> &mask, int w, int h,
                                                   GridView<K_, KTraits_> kernel,
                                                   bool outOfBounds = false) {
            const Geometry::Point center{kernel.GetWidth() / 2, kernel.GetHeight() / 2};
            return DispatchHitOrMissMask(mask, w, h, kernel, center, outOfBounds);
        }

        template<class K_, class KTraits_>
        std::vector<uint8_t> DispatchHitOrMissMask(const std::vector<uint8_t> &mask, int w, int h,
                                                   const Grid<K_, KTraits_> &kernel,
                                                   Geometry::Point center, bool outOfBounds = false) {
            return DispatchHitOrMissMask(mask, w, h, kernel.GetView(), center, outOfBounds);
        }

        template<class K_, class KTraits_>
        std::vector<uint8_t> DispatchHitOrMissMask(const std::vector<uint8_t> &mask, int w, int h,
                                                   const Grid<K_, KTraits_> &kernel,
                                                   bool outOfBounds = false) {
            return DispatchHitOrMissMask(mask, w, h, kernel.GetView(), outOfBounds);
        }

        template<class T_, class Traits_>
        std::vector<uint8_t> SelectionToBinaryMask(const GridSelection<T_, Traits_> &sel) {
            const int w = sel.GetGridSize().Width;
            const int h = sel.GetGridSize().Height;
            std::vector<uint8_t> mask(size_t(w) * h, 0);
            for(const auto &pt : sel.GetPoints()) {
                if(pt.X >= 0 && pt.X < w && pt.Y >= 0 && pt.Y < h) {
                    mask[size_t(pt.Y) * w + pt.X] = 1;
                }
            }
            return mask;
        }

        template<class T_, class Traits_>
        std::vector<uint8_t> ViewToBinaryMask(GridView<T_, Traits_> view) {
            const int w = view.GetWidth();
            const int h = view.GetHeight();
            std::vector<uint8_t> mask(size_t(w) * h, 0);
            for(int y = 0; y < h; ++y) {
                for(int x = 0; x < w; ++x) {
                    mask[size_t(y) * w + x] = Traits_::IsEmpty(view(x, y)) ? 0 : 1;
                }
            }
            return mask;
        }

        template<class T_, class Traits_, class Pred_>
        std::vector<uint8_t> ViewToBinaryMaskPred(GridView<T_, Traits_> view, Pred_ &&pred) {
            const int w = view.GetWidth();
            const int h = view.GetHeight();
            std::vector<uint8_t> mask(size_t(w) * h, 0);
            for(int y = 0; y < h; ++y) {
                for(int x = 0; x < w; ++x) {
                    mask[size_t(y) * w + x] = InvokeCellPred(pred, Geometry::Point{x, y}, view(x, y)) ? 1 : 0;
                }
            }
            return mask;
        }

        template<class T_, class Traits_>
        GridSelection<T_, Traits_> BinaryMaskToSelection(const std::vector<uint8_t> &mask,
                                                         T_ *data, Geometry::Size size, Geometry::Size stride) {
            std::vector<Geometry::Point> pts;
            const int w = size.Width;
            const int h = size.Height;
            for(int y = 0; y < h; ++y) {
                for(int x = 0; x < w; ++x) {
                    if(mask[size_t(y) * w + x]) {
                        pts.push_back({x, y});
                    }
                }
            }
            return GridSelection<T_, Traits_>(data, size, stride, std::move(pts));
        }

        template<MorphOpKind Op_, class T_, class Traits_, class First_, class... Rest_>
        GridSelection<T_, Traits_> RunViewMorph(GridView<T_, Traits_> view, First_ &&first, Rest_ &&...rest) {
            using RawT = std::remove_const_t<T_>;
            if constexpr (IsMorphCellPred<First_, RawT>::value) {
                auto mask = ViewToBinaryMaskPred(view, std::forward<First_>(first));
                auto out = DispatchMorphMask<Op_>(mask, view.GetWidth(), view.GetHeight(),
                                                  view.GetOrigin(), Traits_::DefaultConnectivity,
                                                  std::forward<Rest_>(rest)...);
                return BinaryMaskToSelection<T_, Traits_>(out, view.GetData(), view.GetSize(), view.GetStride());
            }
            else {
                auto mask = ViewToBinaryMask(view);
                auto out = DispatchMorphMask<Op_>(mask, view.GetWidth(), view.GetHeight(),
                                                  view.GetOrigin(), Traits_::DefaultConnectivity,
                                                  std::forward<First_>(first), std::forward<Rest_>(rest)...);
                return BinaryMaskToSelection<T_, Traits_>(out, view.GetData(), view.GetSize(), view.GetStride());
            }
        }

        template<class T_, class Traits_, class First_, class... Rest_>
        GridSelection<T_, Traits_> RunViewHitOrMiss(GridView<T_, Traits_> view, First_ &&first, Rest_ &&...rest) {
            using RawT = std::remove_const_t<T_>;
            if constexpr (IsMorphCellPred<First_, RawT>::value) {
                auto mask = ViewToBinaryMaskPred(view, std::forward<First_>(first));
                auto out = DispatchHitOrMissMask(mask, view.GetWidth(), view.GetHeight(),
                                                 std::forward<Rest_>(rest)...);
                return BinaryMaskToSelection<T_, Traits_>(out, view.GetData(), view.GetSize(), view.GetStride());
            }
            else {
                auto mask = ViewToBinaryMask(view);
                auto out = DispatchHitOrMissMask(mask, view.GetWidth(), view.GetHeight(),
                                                 std::forward<First_>(first), std::forward<Rest_>(rest)...);
                return BinaryMaskToSelection<T_, Traits_>(out, view.GetData(), view.GetSize(), view.GetStride());
            }
        }

    }
    /// @endcond

    // ---- Free functions: GridSelection ----

    template<class T_, class Traits_, class... Args_>
    GridSelection<T_, Traits_> Erode(const GridSelection<T_, Traits_> &sel, Args_ &&...args) {
        auto mask = internal::SelectionToBinaryMask(sel);
        auto out = internal::DispatchMorphMask<internal::MorphOpKind::Erode>(
            mask, sel.GetGridSize().Width, sel.GetGridSize().Height,
            Geometry::Point{0, 0}, Traits_::DefaultConnectivity, std::forward<Args_>(args)...);
        return internal::BinaryMaskToSelection<T_, Traits_>(out, const_cast<T_ *>(sel.GetData()), sel.GetGridSize(), sel.GetStride());
    }

    template<class T_, class Traits_, class... Args_>
    GridSelection<T_, Traits_> Dilate(const GridSelection<T_, Traits_> &sel, Args_ &&...args) {
        auto mask = internal::SelectionToBinaryMask(sel);
        auto out = internal::DispatchMorphMask<internal::MorphOpKind::Dilate>(
            mask, sel.GetGridSize().Width, sel.GetGridSize().Height,
            Geometry::Point{0, 0}, Traits_::DefaultConnectivity, std::forward<Args_>(args)...);
        return internal::BinaryMaskToSelection<T_, Traits_>(out, const_cast<T_ *>(sel.GetData()), sel.GetGridSize(), sel.GetStride());
    }

    template<class T_, class Traits_, class... Args_>
    GridSelection<T_, Traits_> Open(const GridSelection<T_, Traits_> &sel, Args_ &&...args) {
        auto mask = internal::SelectionToBinaryMask(sel);
        auto out = internal::DispatchMorphMask<internal::MorphOpKind::Open>(
            mask, sel.GetGridSize().Width, sel.GetGridSize().Height,
            Geometry::Point{0, 0}, Traits_::DefaultConnectivity, std::forward<Args_>(args)...);
        return internal::BinaryMaskToSelection<T_, Traits_>(out, const_cast<T_ *>(sel.GetData()), sel.GetGridSize(), sel.GetStride());
    }

    template<class T_, class Traits_, class... Args_>
    GridSelection<T_, Traits_> Close(const GridSelection<T_, Traits_> &sel, Args_ &&...args) {
        auto mask = internal::SelectionToBinaryMask(sel);
        auto out = internal::DispatchMorphMask<internal::MorphOpKind::Close>(
            mask, sel.GetGridSize().Width, sel.GetGridSize().Height,
            Geometry::Point{0, 0}, Traits_::DefaultConnectivity, std::forward<Args_>(args)...);
        return internal::BinaryMaskToSelection<T_, Traits_>(out, const_cast<T_ *>(sel.GetData()), sel.GetGridSize(), sel.GetStride());
    }

    template<class T_, class Traits_, class... Args_>
    GridSelection<T_, Traits_> HitOrMiss(const GridSelection<T_, Traits_> &sel, Args_ &&...args) {
        auto mask = internal::SelectionToBinaryMask(sel);
        auto out = internal::DispatchHitOrMissMask(
            mask, sel.GetGridSize().Width, sel.GetGridSize().Height, std::forward<Args_>(args)...);
        return internal::BinaryMaskToSelection<T_, Traits_>(out, const_cast<T_ *>(sel.GetData()), sel.GetGridSize(), sel.GetStride());
    }

    // ---- Free functions: GridView ----

    template<class T_, class Traits_>
    GridSelection<T_, Traits_> Erode(GridView<T_, Traits_> view) {
        auto mask = internal::ViewToBinaryMask(view);
        auto out = internal::DispatchMorphMask<internal::MorphOpKind::Erode>(
            mask, view.GetWidth(), view.GetHeight(), view.GetOrigin(), Traits_::DefaultConnectivity);
        return internal::BinaryMaskToSelection<T_, Traits_>(out, view.GetData(), view.GetSize(), view.GetStride());
    }

    template<class T_, class Traits_, class First_, class... Rest_>
    GridSelection<T_, Traits_> Erode(GridView<T_, Traits_> view, First_ &&first, Rest_ &&...rest) {
        return internal::RunViewMorph<internal::MorphOpKind::Erode>(view, std::forward<First_>(first), std::forward<Rest_>(rest)...);
    }

    template<class T_, class Traits_>
    GridSelection<T_, Traits_> Dilate(GridView<T_, Traits_> view) {
        auto mask = internal::ViewToBinaryMask(view);
        auto out = internal::DispatchMorphMask<internal::MorphOpKind::Dilate>(
            mask, view.GetWidth(), view.GetHeight(), view.GetOrigin(), Traits_::DefaultConnectivity);
        return internal::BinaryMaskToSelection<T_, Traits_>(out, view.GetData(), view.GetSize(), view.GetStride());
    }

    template<class T_, class Traits_, class First_, class... Rest_>
    GridSelection<T_, Traits_> Dilate(GridView<T_, Traits_> view, First_ &&first, Rest_ &&...rest) {
        return internal::RunViewMorph<internal::MorphOpKind::Dilate>(view, std::forward<First_>(first), std::forward<Rest_>(rest)...);
    }

    template<class T_, class Traits_>
    GridSelection<T_, Traits_> Open(GridView<T_, Traits_> view) {
        auto mask = internal::ViewToBinaryMask(view);
        auto out = internal::DispatchMorphMask<internal::MorphOpKind::Open>(
            mask, view.GetWidth(), view.GetHeight(), view.GetOrigin(), Traits_::DefaultConnectivity);
        return internal::BinaryMaskToSelection<T_, Traits_>(out, view.GetData(), view.GetSize(), view.GetStride());
    }

    template<class T_, class Traits_, class First_, class... Rest_>
    GridSelection<T_, Traits_> Open(GridView<T_, Traits_> view, First_ &&first, Rest_ &&...rest) {
        return internal::RunViewMorph<internal::MorphOpKind::Open>(view, std::forward<First_>(first), std::forward<Rest_>(rest)...);
    }

    template<class T_, class Traits_>
    GridSelection<T_, Traits_> Close(GridView<T_, Traits_> view) {
        auto mask = internal::ViewToBinaryMask(view);
        auto out = internal::DispatchMorphMask<internal::MorphOpKind::Close>(
            mask, view.GetWidth(), view.GetHeight(), view.GetOrigin(), Traits_::DefaultConnectivity);
        return internal::BinaryMaskToSelection<T_, Traits_>(out, view.GetData(), view.GetSize(), view.GetStride());
    }

    template<class T_, class Traits_, class First_, class... Rest_>
    GridSelection<T_, Traits_> Close(GridView<T_, Traits_> view, First_ &&first, Rest_ &&...rest) {
        return internal::RunViewMorph<internal::MorphOpKind::Close>(view, std::forward<First_>(first), std::forward<Rest_>(rest)...);
    }

    template<class T_, class Traits_, class First_, class... Rest_>
    GridSelection<T_, Traits_> HitOrMiss(GridView<T_, Traits_> view, First_ &&first, Rest_ &&...rest) {
        return internal::RunViewHitOrMiss(view, std::forward<First_>(first), std::forward<Rest_>(rest)...);
    }

    // ---- Free functions: Grid ----

    template<class T_, class Traits_, class... Args_>
    GridSelection<T_, Traits_> Erode(Grid<T_, Traits_> &grid, Args_ &&...args) {
        return Erode(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    GridSelection<const T_, Traits_> Erode(const Grid<T_, Traits_> &grid, Args_ &&...args) {
        return Erode(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    GridSelection<T_, Traits_> Dilate(Grid<T_, Traits_> &grid, Args_ &&...args) {
        return Dilate(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    GridSelection<const T_, Traits_> Dilate(const Grid<T_, Traits_> &grid, Args_ &&...args) {
        return Dilate(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    GridSelection<T_, Traits_> Open(Grid<T_, Traits_> &grid, Args_ &&...args) {
        return Open(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    GridSelection<const T_, Traits_> Open(const Grid<T_, Traits_> &grid, Args_ &&...args) {
        return Open(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    GridSelection<T_, Traits_> Close(Grid<T_, Traits_> &grid, Args_ &&...args) {
        return Close(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    GridSelection<const T_, Traits_> Close(const Grid<T_, Traits_> &grid, Args_ &&...args) {
        return Close(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    GridSelection<T_, Traits_> HitOrMiss(Grid<T_, Traits_> &grid, Args_ &&...args) {
        return HitOrMiss(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    GridSelection<const T_, Traits_> HitOrMiss(const Grid<T_, Traits_> &grid, Args_ &&...args) {
        return HitOrMiss(grid.GetView(), std::forward<Args_>(args)...);
    }

    // ---- Member forwarders: GridSelection, GridView, Grid ----

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<T_, Traits_> GridSelection<T_, Traits_>::Erode(Args_ &&...args) const {
        return Containers::Erode(*this, std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<T_, Traits_> GridSelection<T_, Traits_>::Dilate(Args_ &&...args) const {
        return Containers::Dilate(*this, std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<T_, Traits_> GridSelection<T_, Traits_>::Open(Args_ &&...args) const {
        return Containers::Open(*this, std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<T_, Traits_> GridSelection<T_, Traits_>::Close(Args_ &&...args) const {
        return Containers::Close(*this, std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<T_, Traits_> GridSelection<T_, Traits_>::HitOrMiss(Args_ &&...args) const {
        return Containers::HitOrMiss(*this, std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<T_, Traits_> GridView<T_, Traits_>::Erode(Args_ &&...args) {
        return Containers::Erode(*this, std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<const T_, Traits_> GridView<T_, Traits_>::Erode(Args_ &&...args) const {
        return Containers::Erode(GridView<const T_, Traits_>(data, size, stride, origin), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<T_, Traits_> GridView<T_, Traits_>::Dilate(Args_ &&...args) {
        return Containers::Dilate(*this, std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<const T_, Traits_> GridView<T_, Traits_>::Dilate(Args_ &&...args) const {
        return Containers::Dilate(GridView<const T_, Traits_>(data, size, stride, origin), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<T_, Traits_> GridView<T_, Traits_>::Open(Args_ &&...args) {
        return Containers::Open(*this, std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<const T_, Traits_> GridView<T_, Traits_>::Open(Args_ &&...args) const {
        return Containers::Open(GridView<const T_, Traits_>(data, size, stride, origin), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<T_, Traits_> GridView<T_, Traits_>::Close(Args_ &&...args) {
        return Containers::Close(*this, std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<const T_, Traits_> GridView<T_, Traits_>::Close(Args_ &&...args) const {
        return Containers::Close(GridView<const T_, Traits_>(data, size, stride, origin), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<T_, Traits_> GridView<T_, Traits_>::HitOrMiss(Args_ &&...args) {
        return Containers::HitOrMiss(*this, std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<const T_, Traits_> GridView<T_, Traits_>::HitOrMiss(Args_ &&...args) const {
        return Containers::HitOrMiss(GridView<const T_, Traits_>(data, size, stride, origin), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<T_, Traits_> Grid<T_, Traits_>::Erode(Args_ &&...args) {
        return Containers::Erode(GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<const T_, Traits_> Grid<T_, Traits_>::Erode(Args_ &&...args) const {
        return Containers::Erode(GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<T_, Traits_> Grid<T_, Traits_>::Dilate(Args_ &&...args) {
        return Containers::Dilate(GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<const T_, Traits_> Grid<T_, Traits_>::Dilate(Args_ &&...args) const {
        return Containers::Dilate(GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<T_, Traits_> Grid<T_, Traits_>::Open(Args_ &&...args) {
        return Containers::Open(GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<const T_, Traits_> Grid<T_, Traits_>::Open(Args_ &&...args) const {
        return Containers::Open(GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<T_, Traits_> Grid<T_, Traits_>::Close(Args_ &&...args) {
        return Containers::Close(GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<const T_, Traits_> Grid<T_, Traits_>::Close(Args_ &&...args) const {
        return Containers::Close(GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<T_, Traits_> Grid<T_, Traits_>::HitOrMiss(Args_ &&...args) {
        return Containers::HitOrMiss(GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<const T_, Traits_> Grid<T_, Traits_>::HitOrMiss(Args_ &&...args) const {
        return Containers::HitOrMiss(GetView(), std::forward<Args_>(args)...);
    }

    // =========================================================================
    // Pattern Search
    // =========================================================================

    /// @cond INTERNAL
    namespace internal {

        template<class Pred_, class RawT_, class RawP_>
        bool InvokePatternPred(Pred_ &pred, Geometry::Point gridPos, const RawT_ &cell, const RawP_ &patCell) {
            if constexpr (std::is_invocable_r_v<bool, Pred_ &, Geometry::Point, const RawT_ &, const RawP_ &>) {
                return pred(gridPos, cell, patCell);
            }
            else {
                return pred(cell, patCell);
            }
        }

    }
    /// @endcond

    /// Searches view for occurrences of pattern using a custom predicate `(Point, const T&, const P&)` or `(const T&, const P&)`.
    /// Returns a GridSelection of matching top-left anchor coordinates in row-major order.
    template<class T_, class Traits_, class P_, class PTraits_, class Pred_,
             std::enable_if_t<std::is_invocable_r_v<bool, Pred_ &, Geometry::Point, const std::remove_const_t<T_> &, const std::remove_const_t<P_> &> ||
                              std::is_invocable_r_v<bool, Pred_ &, const std::remove_const_t<T_> &, const std::remove_const_t<P_> &>, int> = 0>
    GridSelection<T_, Traits_> SearchPattern(GridView<T_, Traits_> view, GridView<P_, PTraits_> pattern, Pred_ &&pred) {
        const int vw = view.GetWidth();
        const int vh = view.GetHeight();
        const int pw = pattern.GetWidth();
        const int ph = pattern.GetHeight();
        std::vector<Geometry::Point> matches;
        if(pw <= 0 || ph <= 0 || pw > vw || ph > vh) {
            return GridSelection<T_, Traits_>(view.GetData(), view.GetSize(), view.GetStride(), std::move(matches));
        }

        const int maxY = vh - ph;
        const int maxX = vw - pw;
        for(int y = 0; y <= maxY; ++y) {
            for(int x = 0; x <= maxX; ++x) {
                bool ok = true;
                for(int py = 0; py < ph && ok; ++py) {
                    for(int px = 0; px < pw; ++px) {
                        const Geometry::Point pos{x + px, y + py};
                        if(!internal::InvokePatternPred(pred, pos, view(pos), pattern(px, py))) {
                            ok = false;
                            break;
                        }
                    }
                }
                if(ok) {
                    matches.push_back({x, y});
                }
            }
        }
        return GridSelection<T_, Traits_>(view.GetData(), view.GetSize(), view.GetStride(), std::move(matches));
    }

    /// Searches view for exact occurrences of pattern (`viewCell == patCell`).
    /// Returns a GridSelection of matching top-left anchor coordinates in row-major order.
    template<class T_, class Traits_, class P_, class PTraits_>
    GridSelection<T_, Traits_> SearchPattern(GridView<T_, Traits_> view, GridView<P_, PTraits_> pattern) {
        using RawT = std::remove_const_t<T_>;
        using RawP = std::remove_const_t<P_>;
        return SearchPattern(view, pattern, [](const RawT &a, const RawP &b) { return a == b; });
    }

    /// Searches view for occurrences of a Grid pattern using a custom predicate.
    template<class T_, class Traits_, class P_, class PTraits_, class Pred_,
             std::enable_if_t<std::is_invocable_r_v<bool, Pred_ &, Geometry::Point, const std::remove_const_t<T_> &, const P_ &> ||
                              std::is_invocable_r_v<bool, Pred_ &, const std::remove_const_t<T_> &, const P_ &>, int> = 0>
    GridSelection<T_, Traits_> SearchPattern(GridView<T_, Traits_> view, const Grid<P_, PTraits_> &pattern, Pred_ &&pred) {
        return SearchPattern(view, pattern.GetView(), std::forward<Pred_>(pred));
    }

    /// Searches view for exact occurrences of a Grid pattern.
    template<class T_, class Traits_, class P_, class PTraits_>
    GridSelection<T_, Traits_> SearchPattern(GridView<T_, Traits_> view, const Grid<P_, PTraits_> &pattern) {
        return SearchPattern(view, pattern.GetView());
    }

    /// Searches view for occurrences of a GridSelection pattern (unselected cells are don't-care),
    /// normalized to its bounding box, using a custom predicate `(Point, const T&, const P&)` or `(const T&, const P&)`.
    /// Returns a GridSelection of matching top-left anchor coordinates in row-major order.
    template<class T_, class Traits_, class P_, class PTraits_, class Pred_,
             std::enable_if_t<std::is_invocable_r_v<bool, Pred_ &, Geometry::Point, const std::remove_const_t<T_> &, const std::remove_const_t<P_> &> ||
                              std::is_invocable_r_v<bool, Pred_ &, const std::remove_const_t<T_> &, const std::remove_const_t<P_> &>, int> = 0>
    GridSelection<T_, Traits_> SearchPattern(GridView<T_, Traits_> view, const GridSelection<P_, PTraits_> &pattern, Pred_ &&pred) {
        using RawP = std::remove_const_t<P_>;
        const auto &pts = pattern.GetPoints();
        std::vector<Geometry::Point> matches;
        if(pts.IsEmpty() || view.GetWidth() <= 0 || view.GetHeight() <= 0) {
            return GridSelection<T_, Traits_>(view.GetData(), view.GetSize(), view.GetStride(), std::move(matches));
        }

        int minX = pts[0].X, maxX = pts[0].X;
        int minY = pts[0].Y, maxY = pts[0].Y;
        for(const auto &p : pts) {
            minX = std::min(minX, p.X);
            maxX = std::max(maxX, p.X);
            minY = std::min(minY, p.Y);
            maxY = std::max(maxY, p.Y);
        }

        const int pw = maxX - minX + 1;
        const int ph = maxY - minY + 1;
        const int vw = view.GetWidth();
        const int vh = view.GetHeight();
        if(pw > vw || ph > vh) {
            return GridSelection<T_, Traits_>(view.GetData(), view.GetSize(), view.GetStride(), std::move(matches));
        }

        const auto *pData = pattern.GetData();
        const auto pStride = pattern.GetStride();
        struct PatEntry {
            int DX;
            int DY;
            const RawP *Val;
        };
        std::vector<PatEntry> entries;
        entries.reserve(pts.GetSize());
        for(const auto &p : pts) {
            ASSERT(pattern.IsInside(p), "Pattern selection point out of bounds");
            entries.push_back({
                p.X - minX,
                p.Y - minY,
                &static_cast<const RawP &>(pData[p.X * pStride.Width + p.Y * pStride.Height])
            });
        }

        const int limitY = vh - ph;
        const int limitX = vw - pw;
        for(int y = 0; y <= limitY; ++y) {
            for(int x = 0; x <= limitX; ++x) {
                bool ok = true;
                for(const auto &e : entries) {
                    const Geometry::Point pos{x + e.DX, y + e.DY};
                    if(!internal::InvokePatternPred(pred, pos, view(pos), *e.Val)) {
                        ok = false;
                        break;
                    }
                }
                if(ok) {
                    matches.push_back({x, y});
                }
            }
        }
        return GridSelection<T_, Traits_>(view.GetData(), view.GetSize(), view.GetStride(), std::move(matches));
    }

    /// Searches view for exact occurrences of a GridSelection pattern (unselected cells are don't-care).
    template<class T_, class Traits_, class P_, class PTraits_>
    GridSelection<T_, Traits_> SearchPattern(GridView<T_, Traits_> view, const GridSelection<P_, PTraits_> &pattern) {
        using RawT = std::remove_const_t<T_>;
        using RawP = std::remove_const_t<P_>;
        return SearchPattern(view, pattern, [](const RawT &a, const RawP &b) { return a == b; });
    }

    template<class T_, class Traits_, class... Args_>
    GridSelection<T_, Traits_> SearchPattern(Grid<T_, Traits_> &grid, Args_ &&...args) {
        return SearchPattern(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_, class... Args_>
    GridSelection<const T_, Traits_> SearchPattern(const Grid<T_, Traits_> &grid, Args_ &&...args) {
        return SearchPattern(grid.GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<T_, Traits_> GridView<T_, Traits_>::SearchPattern(Args_ &&...args) {
        return Containers::SearchPattern(*this, std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<const T_, Traits_> GridView<T_, Traits_>::SearchPattern(Args_ &&...args) const {
        return Containers::SearchPattern(GridView<const T_, Traits_>(data, size, stride, origin), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<T_, Traits_> Grid<T_, Traits_>::SearchPattern(Args_ &&...args) {
        return Containers::SearchPattern(GetView(), std::forward<Args_>(args)...);
    }

    template<class T_, class Traits_>
    template<class... Args_>
    GridSelection<const T_, Traits_> Grid<T_, Traits_>::SearchPattern(Args_ &&...args) const {
        return Containers::SearchPattern(GetView(), std::forward<Args_>(args)...);
    }

}
