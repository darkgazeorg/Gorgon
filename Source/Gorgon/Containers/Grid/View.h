#pragma once

#include "Internal.h"
#include "Iterator.h"
#include "Selection.h"

#include "../../Utils/Assert.h"
#include "../../Geometry/Bounds.h"
#include "../../Geometry/Size.h"
#include "../../Geometry/Point.h"
#include "../../Geometry/Rectangle.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <iterator>
#include <type_traits>
#include <utility>
#include <vector>

namespace Gorgon::Containers {

    /**
     * GridView is a lightweight view of a 2D grid of values. It does not own the data,
     * but provides access to it in a 2D manner. GridView is used in all algorithms that
     * operate on a grid of values, and can be constructed from a Grid or from raw data.
     */
    template<class T_, class Traits_>
    class GridView {
    public:
        /// The type of the values in the grid.
        using ValueType = T_;
        /// Traits controlling empty value, walkability, opacity, and default connectivity.
        using Traits = Traits_;

        /**
         * Random access iterator over the rows of a GridView. Each dereference returns
         * a lightweight GridView representing a single row by value (no view is cached).
         * Use `for(auto row : view.Rows())` for range-based iteration.
         */
        class RowIterator {
        public:
            /**
             * Proxy returned by operator->() to allow member access on temporary row GridViews.
             */
            struct ArrowProxy {
                /// The row GridView value.
                GridView view;

                /// Returns a const pointer to the wrapped row view.
                const GridView *operator->() const { return &view; }

                /// Returns a pointer to the wrapped row view.
                GridView *operator->() { return &view; }
            };

            /// Standard iterator traits for STL compatibility.
            using iterator_category = std::random_access_iterator_tag;
            /// Value type returned by this iterator.
            using value_type        = GridView;
            /// Signed integer type representing iterator distance.
            using difference_type   = std::ptrdiff_t;
            /// Proxy pointer type for operator->().
            using pointer           = ArrowProxy;
            /// Reference type returned by operator*(). Returned by value since row views are lightweight proxies.
            using reference         = GridView;

            /// Default constructor. Creates an uninitialized row iterator.
            RowIterator() = default;

            /// Constructs a RowIterator over the given GridView starting at the specified row index.
            RowIterator(const GridView &grid, int row = 0) : grid(grid), row(row) { }

            /// Allows converting a mutable RowIterator to a const RowIterator.
            template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
            operator typename GridView<const U_, Traits_>::RowIterator() const {
                return typename GridView<const U_, Traits_>::RowIterator(GridView<const U_, Traits_>(grid), row);
            }

            /// Returns a GridView representing the current row by value.
            GridView operator*() const {
                ASSERT(row >= 0 && row < grid.size.Height, "Row index out of bounds");
                return {grid.data + row * grid.stride.Height, {grid.size.Width, 1}, grid.stride, {grid.origin.X, grid.origin.Y + row}};
            }

            /// Returns a proxy allowing member access on the current row GridView.
            ArrowProxy operator->() const {
                return {operator*()};
            }

            /// Returns a GridView for the row at offset n from the current row.
            GridView operator[](difference_type n) const {
                return *(*this + n);
            }

            /// Returns the current row index.
            int GetRow() const {
                return row;
            }

            /// Advances the iterator to the next row.
            RowIterator &operator++() {
                ++row;
                return *this;
            }

            /// Advances the iterator to the next row and returns the previous state.
            RowIterator operator++(int) {
                RowIterator tmp = *this;
                ++(*this);
                return tmp;
            }

            /// Moves the iterator to the previous row.
            RowIterator &operator--() {
                --row;
                return *this;
            }

            /// Moves the iterator to the previous row and returns the previous state.
            RowIterator operator--(int) {
                RowIterator tmp = *this;
                --(*this);
                return tmp;
            }

            /// Advances the iterator by n rows.
            RowIterator &operator+=(difference_type n) {
                row += int(n);
                return *this;
            }

            /// Moves the iterator backward by n rows.
            RowIterator &operator-=(difference_type n) {
                row -= int(n);
                return *this;
            }

            /// Returns an iterator advanced by n rows.
            RowIterator operator+(difference_type n) const {
                RowIterator tmp = *this;
                tmp += n;
                return tmp;
            }

            /// Returns an iterator advanced by n rows.
            friend RowIterator operator+(difference_type n, const RowIterator &it) {
                return it + n;
            }

            /// Returns an iterator moved backward by n rows.
            RowIterator operator-(difference_type n) const {
                RowIterator tmp = *this;
                tmp -= n;
                return tmp;
            }

            /// Returns the row distance between two iterators.
            difference_type operator-(const RowIterator &other) const {
                return difference_type(row) - other.row;
            }

            /// Compares two row iterators for equality.
            bool operator==(const RowIterator &other) const {
                return grid.data == other.grid.data && grid.stride == other.grid.stride && row == other.row;
            }

            /// Compares two row iterators for inequality.
            bool operator!=(const RowIterator &other) const {
                return !(*this == other);
            }

            /// Checks whether this iterator precedes another row iterator.
            bool operator<(const RowIterator &other) const {
                return row < other.row;
            }

            /// Checks whether this iterator precedes or equals another row iterator.
            bool operator<=(const RowIterator &other) const {
                return row <= other.row;
            }

            /// Checks whether this iterator follows another row iterator.
            bool operator>(const RowIterator &other) const {
                return row > other.row;
            }

            /// Checks whether this iterator follows or equals another row iterator.
            bool operator>=(const RowIterator &other) const {
                return row >= other.row;
            }

        private:
            GridView grid;
            int row = 0;
        };

        /**
         * Random access iterator over the columns of a GridView. Each dereference returns
         * a lightweight GridView representing a single column by value (no view is cached).
         * Use `for(auto col : view.Columns())` for range-based iteration.
         */
        class ColumnIterator {
        public:
            /**
             * Proxy returned by operator->() to allow member access on temporary column GridViews.
             */
            struct ArrowProxy {
                /// The column GridView value.
                GridView view;

                /// Returns a const pointer to the wrapped column view.
                const GridView *operator->() const { return &view; }

                /// Returns a pointer to the wrapped column view.
                GridView *operator->() { return &view; }
            };

            /// Standard iterator traits for STL compatibility.
            using iterator_category = std::random_access_iterator_tag;
            /// Value type returned by this iterator.
            using value_type        = GridView;
            /// Signed integer type representing iterator distance.
            using difference_type   = std::ptrdiff_t;
            /// Proxy pointer type for operator->().
            using pointer           = ArrowProxy;
            /// Reference type returned by operator*(). Returned by value since column views are lightweight proxies.
            using reference         = GridView;

            /// Default constructor. Creates an uninitialized column iterator.
            ColumnIterator() = default;

            /// Constructs a ColumnIterator over the given GridView starting at the specified column index.
            ColumnIterator(const GridView &grid, int column = 0) : grid(grid), column(column) { }

            /// Allows converting a mutable ColumnIterator to a const ColumnIterator.
            template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
            operator typename GridView<const U_, Traits_>::ColumnIterator() const {
                return typename GridView<const U_, Traits_>::ColumnIterator(GridView<const U_, Traits_>(grid), column);
            }

            /// Returns a GridView representing the current column by value.
            GridView operator*() const {
                ASSERT(column >= 0 && column < grid.size.Width, "Column index out of bounds");
                return {grid.data + column * grid.stride.Width, {1, grid.size.Height}, grid.stride, {grid.origin.X + column, grid.origin.Y}};
            }

            /// Returns a proxy allowing member access on the current column GridView.
            ArrowProxy operator->() const {
                return {operator*()};
            }

            /// Returns a GridView for the column at offset n from the current column.
            GridView operator[](difference_type n) const {
                return *(*this + n);
            }

            /// Returns the current column index.
            int GetColumn() const {
                return column;
            }

            /// Advances the iterator to the next column.
            ColumnIterator &operator++() {
                ++column;
                return *this;
            }

            /// Advances the iterator to the next column and returns the previous state.
            ColumnIterator operator++(int) {
                ColumnIterator tmp = *this;
                ++(*this);
                return tmp;
            }

            /// Moves the iterator to the previous column.
            ColumnIterator &operator--() {
                --column;
                return *this;
            }

            /// Moves the iterator to the previous column and returns the previous state.
            ColumnIterator operator--(int) {
                ColumnIterator tmp = *this;
                --(*this);
                return tmp;
            }

            /// Advances the iterator by n columns.
            ColumnIterator &operator+=(difference_type n) {
                column += int(n);
                return *this;
            }

            /// Moves the iterator backward by n columns.
            ColumnIterator &operator-=(difference_type n) {
                column -= int(n);
                return *this;
            }

            /// Returns an iterator advanced by n columns.
            ColumnIterator operator+(difference_type n) const {
                ColumnIterator tmp = *this;
                tmp += n;
                return tmp;
            }

            /// Returns an iterator advanced by n columns.
            friend ColumnIterator operator+(difference_type n, const ColumnIterator &it) {
                return it + n;
            }

            /// Returns an iterator moved backward by n columns.
            ColumnIterator operator-(difference_type n) const {
                ColumnIterator tmp = *this;
                tmp -= n;
                return tmp;
            }

            /// Returns the column distance between two iterators.
            difference_type operator-(const ColumnIterator &other) const {
                return difference_type(column) - other.column;
            }

            /// Compares two column iterators for equality.
            bool operator==(const ColumnIterator &other) const {
                return grid.data == other.grid.data && grid.stride == other.grid.stride && column == other.column;
            }

            /// Compares two column iterators for inequality.
            bool operator!=(const ColumnIterator &other) const {
                return !(*this == other);
            }

            /// Checks whether this iterator precedes another column iterator.
            bool operator<(const ColumnIterator &other) const {
                return column < other.column;
            }

            /// Checks whether this iterator precedes or equals another column iterator.
            bool operator<=(const ColumnIterator &other) const {
                return column <= other.column;
            }

            /// Checks whether this iterator follows another column iterator.
            bool operator>(const ColumnIterator &other) const {
                return column > other.column;
            }

            /// Checks whether this iterator follows or equals another column iterator.
            bool operator>=(const ColumnIterator &other) const {
                return column >= other.column;
            }

        private:
            GridView grid;
            int column = 0;
        };

        /**
         * Lightweight range adapter for iterating over the rows of a GridView.
         * Stores the GridView by value so it remains safe even when returned from temporaries.
         */
        class RowRange {
        public:
            /// Constructs a RowRange covering all rows of the given GridView.
            explicit RowRange(const GridView &grid) : grid(grid) { }

            /// Returns a RowIterator pointing to the first row.
            RowIterator begin() const { return RowIterator(grid, 0); }

            /// Returns a RowIterator pointing past the last row.
            RowIterator end() const { return RowIterator(grid, grid.GetHeight()); }

            /// Returns the number of rows in the range.
            int GetCount() const { return grid.GetHeight(); }

            /// Returns a GridView for the specified row index.
            GridView operator[](int row) const {
                ASSERT(row >= 0 && row < grid.size.Height, "Row index out of bounds");
                return {grid.data + row * grid.stride.Height, {grid.size.Width, 1}, grid.stride, {grid.origin.X, grid.origin.Y + row}};
            }

            /// Randomly shuffles entire rows in place using the given RNG.
            template<class URBG_, class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
            void Shuffle(URBG_ &&rng) const;

            /// Randomly shuffles entire rows in place using the default RNG.
            template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
            void Shuffle() const;

            /**
             * Retains only rows matching the given view predicate, cell predicate, or value.
             *
             * Overloads:
             * - `(ViewPred &&pred)` — pred takes `GridView<const T_, Traits_>`
             * - `(CellPred &&pred, MatchMode mode = MatchMode::All)` — pred takes `(const T_ &)` or `(Point, const T_ &)`
             * - `(const Val &value, MatchMode mode = MatchMode::All)`
             */
            template<class... Args_>
            RowSelection<T_, Traits_> Filter(Args_ &&...args) const;

            /// Retains only rows considered empty by Traits::IsEmpty under mode.
            RowSelection<T_, Traits_> KeepEmpty(MatchMode mode = MatchMode::All) const;

            /// Retains only rows containing non-empty cells under mode.
            RowSelection<T_, Traits_> KeepNotEmpty(MatchMode mode = MatchMode::Any) const;

            /**
             * Removes rows matching the given view predicate, cell predicate, or value.
             *
             * Overloads:
             * - `(ViewPred &&pred)` — pred takes `GridView<const T_, Traits_>`
             * - `(CellPred &&pred, MatchMode mode = MatchMode::All)` — pred takes `(const T_ &)` or `(Point, const T_ &)`
             * - `(const Val &value, MatchMode mode = MatchMode::All)`
             */
            template<class... Args_>
            RowSelection<T_, Traits_> Remove(Args_ &&...args) const;

            /// Removes rows considered empty by Traits::IsEmpty under mode.
            RowSelection<T_, Traits_> RemoveEmpty(MatchMode mode = MatchMode::All) const;

            /// Removes rows containing non-empty cells under mode.
            RowSelection<T_, Traits_> RemoveNotEmpty(MatchMode mode = MatchMode::Any) const;

            /// Randomly retains each row independently with probability ratio (clamped to [0, 1]).
            template<class Real_, class URBG_, std::enable_if_t<std::is_floating_point_v<Real_>, int> = 0>
            RowSelection<T_, Traits_> FilterRandomly(Real_ ratio, URBG_ &&rng) const;
            template<class Real_, std::enable_if_t<std::is_floating_point_v<Real_>, int> = 0>
            RowSelection<T_, Traits_> FilterRandomly(Real_ ratio) const;

            /// Randomly retains up to count rows uniformly without replacement, preserving order.
            template<class Int_, class URBG_,
                     std::enable_if_t<std::is_integral_v<Int_> && !std::is_same_v<Int_, bool>, int> = 0>
            RowSelection<T_, Traits_> FilterRandomly(Int_ count, URBG_ &&rng) const;
            template<class Int_,
                     std::enable_if_t<std::is_integral_v<Int_> && !std::is_same_v<Int_, bool>, int> = 0>
            RowSelection<T_, Traits_> FilterRandomly(Int_ count) const;

        private:
            GridView grid;
        };

        /**
         * Lightweight range adapter for iterating over the columns of a GridView.
         * Stores the GridView by value so it remains safe even when returned from temporaries.
         */
        class ColumnRange {
        public:
            /// Constructs a ColumnRange covering all columns of the given GridView.
            explicit ColumnRange(const GridView &grid) : grid(grid) { }

            /// Returns a ColumnIterator pointing to the first column.
            ColumnIterator begin() const { return ColumnIterator(grid, 0); }

            /// Returns a ColumnIterator pointing past the last column.
            ColumnIterator end() const { return ColumnIterator(grid, grid.GetWidth()); }

            /// Returns the number of columns in the range.
            int GetCount() const { return grid.GetWidth(); }

            /// Returns a GridView for the specified column index.
            GridView operator[](int column) const {
                ASSERT(column >= 0 && column < grid.size.Width, "Column index out of bounds");
                return {grid.data + column * grid.stride.Width, {1, grid.size.Height}, grid.stride, {grid.origin.X + column, grid.origin.Y}};
            }

            /// Randomly shuffles entire columns in place using the given RNG.
            template<class URBG_, class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
            void Shuffle(URBG_ &&rng) const;

            /// Randomly shuffles entire columns in place using the default RNG.
            template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
            void Shuffle() const;

            /**
             * Retains only columns matching the given view predicate, cell predicate, or value.
             *
             * Overloads:
             * - `(ViewPred &&pred)` — pred takes `GridView<const T_, Traits_>`
             * - `(CellPred &&pred, MatchMode mode = MatchMode::All)` — pred takes `(const T_ &)` or `(Point, const T_ &)`
             * - `(const Val &value, MatchMode mode = MatchMode::All)`
             */
            template<class... Args_>
            ColumnSelection<T_, Traits_> Filter(Args_ &&...args) const;

            /// Retains only columns considered empty by Traits::IsEmpty under mode.
            ColumnSelection<T_, Traits_> KeepEmpty(MatchMode mode = MatchMode::All) const;

            /// Retains only columns containing non-empty cells under mode.
            ColumnSelection<T_, Traits_> KeepNotEmpty(MatchMode mode = MatchMode::Any) const;

            /**
             * Removes columns matching the given view predicate, cell predicate, or value.
             *
             * Overloads:
             * - `(ViewPred &&pred)` — pred takes `GridView<const T_, Traits_>`
             * - `(CellPred &&pred, MatchMode mode = MatchMode::All)` — pred takes `(const T_ &)` or `(Point, const T_ &)`
             * - `(const Val &value, MatchMode mode = MatchMode::All)`
             */
            template<class... Args_>
            ColumnSelection<T_, Traits_> Remove(Args_ &&...args) const;

            /// Removes columns considered empty by Traits::IsEmpty under mode.
            ColumnSelection<T_, Traits_> RemoveEmpty(MatchMode mode = MatchMode::All) const;

            /// Removes columns containing non-empty cells under mode.
            ColumnSelection<T_, Traits_> RemoveNotEmpty(MatchMode mode = MatchMode::Any) const;

            /// Randomly retains each column independently with probability ratio (clamped to [0, 1]).
            template<class Real_, class URBG_, std::enable_if_t<std::is_floating_point_v<Real_>, int> = 0>
            ColumnSelection<T_, Traits_> FilterRandomly(Real_ ratio, URBG_ &&rng) const;
            template<class Real_, std::enable_if_t<std::is_floating_point_v<Real_>, int> = 0>
            ColumnSelection<T_, Traits_> FilterRandomly(Real_ ratio) const;

            /// Randomly retains up to count columns uniformly without replacement, preserving order.
            template<class Int_, class URBG_,
                     std::enable_if_t<std::is_integral_v<Int_> && !std::is_same_v<Int_, bool>, int> = 0>
            ColumnSelection<T_, Traits_> FilterRandomly(Int_ count, URBG_ &&rng) const;
            template<class Int_,
                     std::enable_if_t<std::is_integral_v<Int_> && !std::is_same_v<Int_, bool>, int> = 0>
            ColumnSelection<T_, Traits_> FilterRandomly(Int_ count) const;

        private:
            GridView grid;
        };

        /// Default constructor. Creates an empty view with null data pointer.
        GridView() = default;

        /// Construct a GridView from raw data, size, stride, and optional origin in the parent grid.
        /// If you have a Grid, use it directly or use Grid::Slice() to get a GridView of a sub-region.
        GridView(T_ *data, Geometry::Size size, Geometry::Size stride, Geometry::Point origin = {0, 0}) :
            data(data),
            size(size),
            stride(stride),
            origin(origin)
        { }

        /// Allows grid view to be implicitly converted to a const view with the same traits.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        operator GridView<const U_, Traits_>() const {
            return GridView<const U_, Traits_>(data, size, stride, origin);
        }

        /// Allows converting a mutable view to a mutable GridView with different traits (e.g. plain GridView<T_>).
        template<class OtherTraits_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> && !std::is_same_v<OtherTraits_, Traits_>, int> = 0>
        operator GridView<U_, OtherTraits_>() {
            return GridView<U_, OtherTraits_>(data, size, stride, origin);
        }

        /// Allows converting any view to a const GridView with different traits (e.g. plain GridView<const T_>).
        template<class OtherTraits_, class RawT_ = std::remove_const_t<T_>,
                 std::enable_if_t<!std::is_same_v<OtherTraits_, Traits_>, int> = 0>
        operator GridView<const RawT_, OtherTraits_>() const {
            return GridView<const RawT_, OtherTraits_>(data, size, stride, origin);
        }

        /// Swaps the contents of two grid views.
        void Swap(GridView<T_, Traits_> &other) noexcept {
            using std::swap;

            swap(this->data, other.data);
            swap(this->size, other.size);
            swap(this->stride, other.stride);
            swap(this->origin, other.origin);
        }

        /// Returns true if the given x and y coordinates are inside the grid.
        bool IsInside(int x, int y) const {
            return x>=0 && y>=0 && x<size.Width && y<size.Height;
        }

        /// Returns true if the given point is inside the grid.
        bool IsInside(Geometry::Point p) const {
            return IsInside(p.X, p.Y);
        }

        /// Returns the element at the given x and y coordinates. This function does not perform any bounds checking
        /// during release builds. Use Get() if you want bounds checking.
        T_ &operator()(int x, int y) {
            ASSERT(x>=0 && y>=0 && x<size.Width && y<size.Height, "Index out of bounds");
            return data[x * stride.Width + y * stride.Height];
        }

        /// Returns the element at the given x and y coordinates. This function does not perform any bounds checking
        /// during release builds. Use Get() if you want bounds checking.
        T_ &operator()(Geometry::Point p) {
            return operator()(p.X, p.Y);
        }

        /// Returns the element at the given x and y coordinates. This function does not perform any bounds checking
        /// during release builds. Use Get() if you want bounds checking.
        const T_ &operator()(int x, int y) const {
            ASSERT(x>=0 && y>=0 && x<size.Width && y<size.Height, "Index out of bounds");
            return data[x * stride.Width + y * stride.Height];
        }

        /// Returns the element at the given x and y coordinates. This function does not perform any bounds checking
        /// during release builds. Use Get() if you want bounds checking.
        const T_ &operator()(Geometry::Point p) const {
            return operator()(p.X, p.Y);
        }

        /// Returns the element at the given x and y coordinates. This function will return defaultValue if the given coordinates
        /// are out of bounds. Use operator() if you want to avoid bounds checking.
        std::remove_const_t<T_> Get(int x, int y, const std::remove_const_t<T_> &defaultValue = Traits_::EmptyValue()) const {
            if(x<0 || y<0 || x>=size.Width || y>=size.Height) {
                return defaultValue;
            }

            return data[x * stride.Width + y * stride.Height];
        }

        /// Returns the element at the given x and y coordinates. This function will return defaultValue if the given coordinates
        /// are out of bounds. Use operator() if you want to avoid bounds checking.
        std::remove_const_t<T_> Get(Geometry::Point p, const std::remove_const_t<T_> &defaultValue = Traits_::EmptyValue()) const {
            return Get(p.X, p.Y, defaultValue);
        }

        /// Returns the underlying raw data pointer.
        T_ *GetData() {
            return data;
        }

        /// Returns a const pointer to the underlying raw data.
        const T_ *GetData() const {
            return data;
        }

        /// Returns the stride in elements for the X (Width) and Y (Height) axes.
        Geometry::Size GetStride() const {
            return stride;
        }

        /// Returns the origin (top-left coordinates) of this view within its parent grid.
        Geometry::Point GetOrigin() const {
            return origin;
        }

        /// Returns the bounds of this view within its parent grid.
        Geometry::Bounds GetBounds() const {
            return Geometry::Bounds(origin, size);
        }

        /// Rebinds this view's region ({origin, size}) onto target, supporting different element types and traits.
        /// Debug ASSERTs verify the region fits within target.
        template<class O_, class OTraits_>
        GridView<O_, OTraits_> On(GridView<O_, OTraits_> target) const {
            ASSERT(origin.X >= 0 && origin.Y >= 0 &&
                   origin.X + size.Width <= target.GetWidth() &&
                   origin.Y + size.Height <= target.GetHeight(),
                   "Target GridView bounds do not contain this view's region");
            return target.Slice(origin.X, origin.Y, size.Width, size.Height);
        }

        /// Rebinds this view's region ({origin, size}) onto target Grid.
        template<class O_, class OTraits_>
        GridView<O_, OTraits_> On(Grid<O_, OTraits_> &target) const;

        /// Rebinds this view's region ({origin, size}) onto a const target Grid.
        template<class O_, class OTraits_>
        GridView<const O_, OTraits_> On(const Grid<O_, OTraits_> &target) const;

        /// Rebinds this view in place to the same region ({origin, size}) on target.
        /// Requires the same underlying element type and compatible constness (traits may differ).
        /// Debug ASSERTs verify the region fits within target.
        template<class O_, class OTraits_,
                 std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>> &&
                                  (!std::is_const_v<O_> || std::is_const_v<T_>), int> = 0>
        void Rebind(GridView<O_, OTraits_> target) {
            ASSERT(origin.X >= 0 && origin.Y >= 0 &&
                   origin.X + size.Width <= target.GetWidth() &&
                   origin.Y + size.Height <= target.GetHeight(),
                   "Target GridView bounds do not contain this view's region");
            auto sliced = target.Slice(origin.X, origin.Y, size.Width, size.Height);
            data = sliced.GetData();
            size = sliced.GetSize();
            stride = sliced.GetStride();
            origin = sliced.GetOrigin();
        }

        /// Rebinds this view in place to the same region ({origin, size}) on target Grid.
        template<class O_, class OTraits_,
                 std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, O_>, int> = 0>
        void Rebind(Grid<O_, OTraits_> &target);

        /// Rebinds this const view in place to the same region ({origin, size}) on a const target Grid.
        template<class O_, class OTraits_,
                 std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, O_> && std::is_const_v<T_>, int> = 0>
        void Rebind(const Grid<O_, OTraits_> &target);

        /// Returns true if this view and other have the same underlying value type, stride,
        /// and parent grid base pointer (computed from data, origin, and stride).
        template<class O_, class OTraits_>
        bool IsCompatible(const GridView<O_, OTraits_> &other) const {
            using RawT = std::remove_const_t<T_>;
            using RawO = std::remove_const_t<O_>;
            if constexpr (!std::is_same_v<RawT, RawO>) {
                return false;
            }
            else {
                if(!data || !other.GetData() || stride != other.GetStride()) {
                    return false;
                }
                const RawT *baseA = data - std::ptrdiff_t(origin.X) * stride.Width - std::ptrdiff_t(origin.Y) * stride.Height;
                const auto oOrigin = other.GetOrigin();
                const RawT *baseB = other.GetData() - std::ptrdiff_t(oOrigin.X) * stride.Width - std::ptrdiff_t(oOrigin.Y) * stride.Height;
                return baseA == baseB;
            }
        }

        /// Fills every element in this view with the given value.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void Fill(const std::remove_const_t<U_> &value) {
            const size_t total = GetTotalSize();
            if(total == 0) {
                return;
            }

            if(stride.Width == 1 && stride.Height == size.Width) {
                // A continuous view, single linear fill
                std::fill(data, data + total, value);
            }
            else {
                for(int y = 0; y < size.Height; ++y) {
                    T_ *rowPtr = data + y * stride.Height;
                    for(int x = 0; x < size.Width; ++x) {
                        rowPtr[x * stride.Width] = value;
                    }
                }
            }
        }

        /// Fills every element in this view with Traits::EmptyValue().
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void Clear() {
            Fill(Traits_::EmptyValue());
        }

        /// Copies elements from source into this view placed so source's top-left lands at destination.
        /// Portions falling outside either view are clipped. Safe for overlapping regions of the same buffer.
        template<class O_, class OTraits_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> &&
                                  std::is_assignable_v<std::remove_const_t<U_> &, const O_ &>, int> = 0>
        void CopyFrom(GridView<O_, OTraits_> source, Geometry::Point destination = {0, 0}) {
            using RawT = std::remove_const_t<U_>;
            using RawO = std::remove_const_t<O_>;

            const int srcStartX = std::max(0, -destination.X);
            const int srcStartY = std::max(0, -destination.Y);
            const int srcEndX   = std::min(source.GetWidth(), size.Width - destination.X);
            const int srcEndY   = std::min(source.GetHeight(), size.Height - destination.Y);

            if(srcStartX >= srcEndX || srcStartY >= srcEndY) {
                return;
            }

            const int copyW = srcEndX - srcStartX;
            const int copyH = srcEndY - srcStartY;
            const int dstStartX = srcStartX + destination.X;
            const int dstStartY = srcStartY + destination.Y;

            const auto srcStride = source.GetStride();
            const RawO *srcBase = source.GetData() + srcStartX * srcStride.Width + srcStartY * srcStride.Height;
            RawT *dstBase = data + dstStartX * stride.Width + dstStartY * stride.Height;

            if constexpr (std::is_same_v<RawT, RawO>) {
                // Same underlying type: buffer through temporary vector if regions overlap
                const RawT *srcLast = srcBase + (copyW - 1) * srcStride.Width + (copyH - 1) * srcStride.Height;
                const RawT *dstLast = dstBase + (copyW - 1) * stride.Width + (copyH - 1) * stride.Height;

                std::less<const RawT *> ptrLess;
                const RawT *srcMin = ptrLess(srcBase, srcLast) ? srcBase : srcLast;
                const RawT *srcMax = ptrLess(srcBase, srcLast) ? srcLast : srcBase;
                const RawT *dstMin = ptrLess(dstBase, dstLast) ? dstBase : dstLast;
                const RawT *dstMax = ptrLess(dstBase, dstLast) ? dstLast : dstBase;

                if(!ptrLess(srcMax, dstMin) && !ptrLess(dstMax, srcMin)) {
                    internal::GridStorage<RawT> temp;
                    temp.reserve(size_t(copyW) * copyH);
                    for(int y = 0; y < copyH; ++y) {
                        const RawT *sRow = srcBase + y * srcStride.Height;
                        for(int x = 0; x < copyW; ++x) {
                            temp.push_back(sRow[x * srcStride.Width]);
                        }
                    }
                    size_t idx = 0;
                    for(int y = 0; y < copyH; ++y) {
                        RawT *dRow = dstBase + y * stride.Height;
                        for(int x = 0; x < copyW; ++x) {
                            dRow[x * stride.Width] = std::move(temp[idx++]);
                        }
                    }
                    return;
                }
            }

            if(stride.Width == 1 && srcStride.Width == 1) {
                if(stride.Height == copyW && srcStride.Height == copyW) {
                    // Both regions are continuous, single linear copy
                    std::copy(srcBase, srcBase + size_t(copyW) * copyH, dstBase);
                }
                else {
                    // Unit X-stride on both views, copy row by row
                    for(int y = 0; y < copyH; ++y) {
                        const RawO *sRow = srcBase + y * srcStride.Height;
                        RawT *dRow = dstBase + y * stride.Height;
                        std::copy(sRow, sRow + copyW, dRow);
                    }
                }
            }
            else {
                for(int y = 0; y < copyH; ++y) {
                    const RawO *sRow = srcBase + y * srcStride.Height;
                    RawT *dRow = dstBase + y * stride.Height;
                    for(int x = 0; x < copyW; ++x) {
                        dRow[x * stride.Width] = sRow[x * srcStride.Width];
                    }
                }
            }
        }

        /// Copies elements from source into this view placed so source's top-left lands at (x, y).
        /// Portions falling outside either view are clipped. Safe for overlapping regions of the same buffer.
        template<class O_, class OTraits_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> &&
                                  std::is_assignable_v<std::remove_const_t<U_> &, const O_ &>, int> = 0>
        void CopyFrom(GridView<O_, OTraits_> source, int x, int y) {
            CopyFrom(source, Geometry::Point{x, y});
        }

        /// Copies elements from a Grid into this view placed so source's top-left lands at destination.
        /// Portions falling outside either grid are clipped. Safe for overlapping regions of the same buffer.
        template<class O_, class OTraits_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> &&
                                  std::is_assignable_v<std::remove_const_t<U_> &, const O_ &>, int> = 0>
        void CopyFrom(const Grid<O_, OTraits_> &source, Geometry::Point destination = {0, 0});

        /// Copies elements from a Grid into this view placed so source's top-left lands at (x, y).
        /// Portions falling outside either grid are clipped. Safe for overlapping regions of the same buffer.
        template<class O_, class OTraits_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> &&
                                  std::is_assignable_v<std::remove_const_t<U_> &, const O_ &>, int> = 0>
        void CopyFrom(const Grid<O_, OTraits_> &source, int x, int y);

        /// Copies and converts elements from source into this view placed so source's top-left lands at destination.
        /// Supports converters taking `(Geometry::Point srcPos, const O_&)`, `(int x, int y, const O_&)`, or `(const O_&)`.
        template<class O_, class OTraits_, class Conv_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> &&
                                  internal::IsCellConverterTo<Conv_, O_, std::remove_const_t<U_>>::value, int> = 0>
        void CopyFrom(GridView<O_, OTraits_> source, Geometry::Point destination, Conv_ &&conv) {
            using RawT = std::remove_const_t<U_>;
            using RawO = std::remove_const_t<O_>;

            const int srcStartX = std::max(0, -destination.X);
            const int srcStartY = std::max(0, -destination.Y);
            const int srcEndX   = std::min(source.GetWidth(), size.Width - destination.X);
            const int srcEndY   = std::min(source.GetHeight(), size.Height - destination.Y);

            if(srcStartX >= srcEndX || srcStartY >= srcEndY) {
                return;
            }

            const int copyW = srcEndX - srcStartX;
            const int copyH = srcEndY - srcStartY;
            const int dstStartX = srcStartX + destination.X;
            const int dstStartY = srcStartY + destination.Y;

            const auto srcStride = source.GetStride();
            const RawO *srcBase = source.GetData() + srcStartX * srcStride.Width + srcStartY * srcStride.Height;
            RawT *dstBase = data + dstStartX * stride.Width + dstStartY * stride.Height;

            if constexpr (std::is_same_v<RawT, RawO>) {
                // Same underlying type: buffer converted values if regions overlap
                const RawT *srcLast = srcBase + (copyW - 1) * srcStride.Width + (copyH - 1) * srcStride.Height;
                const RawT *dstLast = dstBase + (copyW - 1) * stride.Width + (copyH - 1) * stride.Height;

                std::less<const RawT *> ptrLess;
                const RawT *srcMin = ptrLess(srcBase, srcLast) ? srcBase : srcLast;
                const RawT *srcMax = ptrLess(srcBase, srcLast) ? srcLast : srcBase;
                const RawT *dstMin = ptrLess(dstBase, dstLast) ? dstBase : dstLast;
                const RawT *dstMax = ptrLess(dstBase, dstLast) ? dstLast : dstBase;

                if(!ptrLess(srcMax, dstMin) && !ptrLess(dstMax, srcMin)) {
                    internal::GridStorage<RawT> temp;
                    temp.reserve(size_t(copyW) * copyH);
                    for(int y = 0; y < copyH; ++y) {
                        const RawO *sRow = srcBase + y * srcStride.Height;
                        for(int x = 0; x < copyW; ++x) {
                            temp.push_back(internal::InvokeCellConverter(
                                conv, Geometry::Point{srcStartX + x, srcStartY + y}, sRow[x * srcStride.Width]));
                        }
                    }
                    size_t idx = 0;
                    for(int y = 0; y < copyH; ++y) {
                        RawT *dRow = dstBase + y * stride.Height;
                        for(int x = 0; x < copyW; ++x) {
                            dRow[x * stride.Width] = std::move(temp[idx++]);
                        }
                    }
                    return;
                }
            }

            for(int y = 0; y < copyH; ++y) {
                const RawO *sRow = srcBase + y * srcStride.Height;
                RawT *dRow = dstBase + y * stride.Height;
                for(int x = 0; x < copyW; ++x) {
                    dRow[x * stride.Width] = internal::InvokeCellConverter(
                        conv, Geometry::Point{srcStartX + x, srcStartY + y}, sRow[x * srcStride.Width]);
                }
            }
        }

        /// Copies and converts elements from source into this view placed at (0, 0).
        /// Supports converters taking `(Geometry::Point srcPos, const O_&)`, `(int x, int y, const O_&)`, or `(const O_&)`.
        template<class O_, class OTraits_, class Conv_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> &&
                                  internal::IsCellConverterTo<Conv_, O_, std::remove_const_t<U_>>::value, int> = 0>
        void CopyFrom(GridView<O_, OTraits_> source, Conv_ &&conv) {
            CopyFrom(source, Geometry::Point{0, 0}, std::forward<Conv_>(conv));
        }

        /// Copies and converts elements from source into this view placed so source's top-left lands at (x, y).
        /// Supports converters taking `(Geometry::Point srcPos, const O_&)`, `(int x, int y, const O_&)`, or `(const O_&)`.
        template<class O_, class OTraits_, class Conv_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> &&
                                  internal::IsCellConverterTo<Conv_, O_, std::remove_const_t<U_>>::value, int> = 0>
        void CopyFrom(GridView<O_, OTraits_> source, int x, int y, Conv_ &&conv) {
            CopyFrom(source, Geometry::Point{x, y}, std::forward<Conv_>(conv));
        }

        /// Copies and converts elements from a Grid into this view placed at (0, 0).
        template<class O_, class OTraits_, class Conv_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> &&
                                  internal::IsCellConverterTo<Conv_, O_, std::remove_const_t<U_>>::value, int> = 0>
        void CopyFrom(const Grid<O_, OTraits_> &source, Conv_ &&conv);

        /// Copies and converts elements from a Grid into this view placed so source's top-left lands at destination.
        template<class O_, class OTraits_, class Conv_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> &&
                                  internal::IsCellConverterTo<Conv_, O_, std::remove_const_t<U_>>::value, int> = 0>
        void CopyFrom(const Grid<O_, OTraits_> &source, Geometry::Point destination, Conv_ &&conv);

        /// Copies and converts elements from a Grid into this view placed so source's top-left lands at (x, y).
        template<class O_, class OTraits_, class Conv_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> &&
                                  internal::IsCellConverterTo<Conv_, O_, std::remove_const_t<U_>>::value, int> = 0>
        void CopyFrom(const Grid<O_, OTraits_> &source, int x, int y, Conv_ &&conv);

        /// Compares two grid views for size and element-wise equality.
        template<class O_, class OTraits_, std::enable_if_t<internal::IsEqualityComparable<T_, O_>::value, int> = 0>
        bool operator==(const GridView<O_, OTraits_> &other) const {
            if(size != other.GetSize()) {
                return false;
            }

            const size_t total = GetTotalSize();
            if(total == 0) {
                return true;
            }

            const auto oStride = other.GetStride();
            if(stride.Width == 1 && stride.Height == size.Width &&
               oStride.Width == 1 && oStride.Height == size.Width) {
                // Both views are continuous, single linear comparison
                return std::equal(data, data + total, other.GetData());
            }

            for(int y = 0; y < size.Height; ++y) {
                const T_ *rowA = data + y * stride.Height;
                const O_ *rowB = other.GetData() + y * oStride.Height;
                for(int x = 0; x < size.Width; ++x) {
                    if(!(rowA[x * stride.Width] == rowB[x * oStride.Width])) {
                        return false;
                    }
                }
            }
            return true;
        }

        /// Compares two grid views for inequality.
        template<class O_, class OTraits_, std::enable_if_t<internal::IsEqualityComparable<T_, O_>::value, int> = 0>
        bool operator!=(const GridView<O_, OTraits_> &other) const {
            return !(*this == other);
        }

        /// Returns an O(1) zero-copy transposed view swapping X and Y axes, strides, and origin.
        GridView<T_, Traits_> TransposedView() {
            return {data, {size.Height, size.Width}, {stride.Height, stride.Width}, {origin.Y, origin.X}};
        }

        /// Returns an O(1) zero-copy const transposed view swapping X and Y axes, strides, and origin.
        GridView<const T_, Traits_> TransposedView() const {
            return {data, {size.Height, size.Width}, {stride.Height, stride.Width}, {origin.Y, origin.X}};
        }

        /// Flips the contents of this view horizontally (mirrors left and right) in place.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void FlipHorizontal() {
            const int halfW = size.Width / 2;
            using std::swap;
            for(int y = 0; y < size.Height; ++y) {
                T_ *rowPtr = data + y * stride.Height;
                for(int x = 0; x < halfW; ++x) {
                    swap(rowPtr[x * stride.Width], rowPtr[(size.Width - 1 - x) * stride.Width]);
                }
            }
        }

        /// Flips the contents of this view vertically (mirrors top and bottom) in place.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void FlipVertical() {
            const int halfH = size.Height / 2;
            using std::swap;
            for(int y = 0; y < halfH; ++y) {
                T_ *topRow = data + y * stride.Height;
                T_ *botRow = data + (size.Height - 1 - y) * stride.Height;
                for(int x = 0; x < size.Width; ++x) {
                    swap(topRow[x * stride.Width], botRow[x * stride.Width]);
                }
            }
        }

        /// Rotates the contents of this view 180 degrees in place.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void Rotate180() {
            const size_t total = GetTotalSize();
            if(total <= 1) {
                return;
            }

            if(stride.Width == 1 && stride.Height == size.Width) {
                // A continuous view, single linear reverse
                std::reverse(data, data + total);
                return;
            }

            const size_t half = total / 2;
            using std::swap;
            for(size_t i = 0; i < half; ++i) {
                const int x1 = int(i % size.Width);
                const int y1 = int(i / size.Width);
                const int x2 = size.Width - 1 - x1;
                const int y2 = size.Height - 1 - y1;
                swap(data[x1 * stride.Width + y1 * stride.Height],
                     data[x2 * stride.Width + y2 * stride.Height]);
            }
        }

        /// Returns the size of the grid.
        Geometry::Size GetSize() const {
            return size;
        }

        /// Returns the width of the grid.
        int GetWidth() const {
            return size.Width;
        }

        /// Returns the height of the grid.
        int GetHeight() const {
            return size.Height;
        }

        /// Returns the total number of elements in the grid.
        size_t GetTotalSize() const {
            return size_t(size.Width) * size.Height;
        }

        /// Returns a view of a sub-region of this view. The returned view does not own the data.
        GridView<T_, Traits_> Slice(Geometry::Rectangle rect) {
            ASSERT(rect.X >= 0 && rect.Y >= 0 && rect.Width >= 0 && rect.Height >= 0 &&
                   rect.X + rect.Width <= size.Width && rect.Y + rect.Height <= size.Height,
                   "Slice rectangle out of bounds");
            return {data + rect.X * stride.Width + rect.Y * stride.Height, {rect.Width, rect.Height}, stride, {origin.X + rect.X, origin.Y + rect.Y}};
        }

        /// Returns a view of a sub-region of this view. The returned view does not own the data.
        GridView<T_, Traits_> Slice(int x, int y, int width, int height) {
            return Slice({x, y, width, height});
        }

        /// Returns a const view of a sub-region of this view. The returned view does not own the data.
        GridView<const T_, Traits_> Slice(Geometry::Rectangle rect) const {
            ASSERT(rect.X >= 0 && rect.Y >= 0 && rect.Width >= 0 && rect.Height >= 0 &&
                   rect.X + rect.Width <= size.Width && rect.Y + rect.Height <= size.Height,
                   "Slice rectangle out of bounds");
            return {data + rect.X * stride.Width + rect.Y * stride.Height, {rect.Width, rect.Height}, stride, {origin.X + rect.X, origin.Y + rect.Y}};
        }

        /// Returns a const view of a sub-region of this view. The returned view does not own the data.
        GridView<const T_, Traits_> Slice(int x, int y, int width, int height) const {
            return Slice({x, y, width, height});
        }

        /// Returns a view of the given row of this view.
        GridView<T_, Traits_> GetRow(int row) {
            ASSERT(row >= 0 && row < size.Height, "Row index out of bounds");
            return {data + row * stride.Height, {size.Width, 1}, stride, {origin.X, origin.Y + row}};
        }

        /// Returns a const view of the given row of this view.
        GridView<const T_, Traits_> GetRow(int row) const {
            ASSERT(row >= 0 && row < size.Height, "Row index out of bounds");
            return {data + row * stride.Height, {size.Width, 1}, stride, {origin.X, origin.Y + row}};
        }

        /// Returns a view of the given column of this view.
        GridView<T_, Traits_> GetColumn(int column) {
            ASSERT(column >= 0 && column < size.Width, "Column index out of bounds");
            return {data + column * stride.Width, {1, size.Height}, stride, {origin.X + column, origin.Y}};
        }

        /// Returns a const view of the given column of this view.
        GridView<const T_, Traits_> GetColumn(int column) const {
            ASSERT(column >= 0 && column < size.Width, "Column index out of bounds");
            return {data + column * stride.Width, {1, size.Height}, stride, {origin.X + column, origin.Y}};
        }

        /// Materializes this view into a new owning Grid preserving this view's traits.
        Grid<std::remove_const_t<T_>, Traits_> ToGrid() const;

        /// Materializes this view into a new owning Grid of type DestT_ by converting each element directly.
        template<class DestT_, std::enable_if_t<std::is_constructible_v<DestT_, const T_ &>, int> = 0>
        Grid<DestT_> ToGrid() const;

        /// Materializes this view into a new owning Grid using the given converter callable.
        /// Supports converters taking `(Geometry::Point srcPos, const T_&)`, `(int x, int y, const T_&)`, or `(const T_&)`.
        template<class Conv_, std::enable_if_t<internal::CellConverterTraits<Conv_, T_>::IsValid, int> = 0>
        Grid<std::decay_t<typename internal::CellConverterTraits<Conv_, T_>::ReturnType>> ToGrid(Conv_ &&conv) const;

        /// Materializes this view into a new owning Grid of type DestT_ using the given converter callable.
        /// Supports converters taking `(Geometry::Point srcPos, const T_&)`, `(int x, int y, const T_&)`, or `(const T_&)`.
        template<class DestT_, class Conv_,
                 std::enable_if_t<internal::IsCellConstructibleConverterTo<Conv_, T_, DestT_>::value, int> = 0>
        Grid<DestT_> ToGrid(Conv_ &&conv) const;

        /// Converts this view into a GridSelection containing all cells in row-major order.
        /// Note: GridSelection is heavier in memory and slower than GridView.
        GridSelection<T_, Traits_> ToSelection() {
            return GridSelection<T_, Traits_>(*this);
        }

        /// Converts this view into a const GridSelection containing all cells in row-major order.
        /// Note: GridSelection is heavier in memory and slower than GridView.
        GridSelection<const T_, Traits_> ToSelection() const {
            return GridSelection<const T_, Traits_>(GridView<const T_, Traits_>(data, size, stride, origin));
        }

        /// Returns a GridSelection containing the valid in-bounds neighbors of p in row-major order.
        /// Note: GridSelection is heavier in memory and slower than GridView.
        GridSelection<T_, Traits_> Neighbors(Geometry::Point p, Connectivity connectivity = Traits_::DefaultConnectivity) {
            int dirCount = 0;
            const auto *dirs = internal::GetNeighborOffsets(connectivity, p, origin, dirCount);
            std::vector<Geometry::Point> pts;
            pts.reserve(size_t(dirCount));
            for(int i = 0; i < dirCount; ++i) {
                const Geometry::Point np{p.X + dirs[i].X, p.Y + dirs[i].Y};
                if(IsInside(np)) {
                    pts.push_back(np);
                }
            }
            return GridSelection<T_, Traits_>(data, size, stride, std::move(pts));
        }

        /// Returns a GridSelection containing the valid in-bounds neighbors of (x, y) in row-major order.
        GridSelection<T_, Traits_> Neighbors(int x, int y, Connectivity connectivity = Traits_::DefaultConnectivity) {
            return Neighbors(Geometry::Point{x, y}, connectivity);
        }

        /// Returns a const GridSelection containing the valid in-bounds neighbors of p in row-major order.
        /// Note: GridSelection is heavier in memory and slower than GridView.
        GridSelection<const T_, Traits_> Neighbors(Geometry::Point p, Connectivity connectivity = Traits_::DefaultConnectivity) const {
            int dirCount = 0;
            const auto *dirs = internal::GetNeighborOffsets(connectivity, p, origin, dirCount);
            std::vector<Geometry::Point> pts;
            pts.reserve(size_t(dirCount));
            for(int i = 0; i < dirCount; ++i) {
                const Geometry::Point np{p.X + dirs[i].X, p.Y + dirs[i].Y};
                if(IsInside(np)) {
                    pts.push_back(np);
                }
            }
            return GridSelection<const T_, Traits_>(data, size, stride, std::move(pts));
        }

        /// Returns a const GridSelection containing the valid in-bounds neighbors of (x, y) in row-major order.
        GridSelection<const T_, Traits_> Neighbors(int x, int y, Connectivity connectivity = Traits_::DefaultConnectivity) const {
            return Neighbors(Geometry::Point{x, y}, connectivity);
        }

        /**
         * Returns a clockwise neighbor bitmask (`NeighborBit::Four`/`Eight`/`HexPointy`/`HexFlat`)
         * for cell `pos`, or `0` if `pos` is out of bounds.
         *
         * Overloads:
         * - `NeighborMask(Point pos, Connectivity conn = Traits_::DefaultConnectivity, bool outOfBoundsMatches = false)`
         * - `NeighborMask(int x, int y, Connectivity conn = Traits_::DefaultConnectivity, bool outOfBoundsMatches = false)`
         * - `NeighborMask(Point pos, Pred &&pred, Connectivity conn = Traits_::DefaultConnectivity, bool outOfBoundsMatches = false)`
         * - `NeighborMask(int x, int y, Pred &&pred, Connectivity conn = Traits_::DefaultConnectivity, bool outOfBoundsMatches = false)`
         */
        template<class... Args_>
        uint8_t NeighborMask(Args_ &&...args) const;

        /**
         * Computes a `Grid<uint8_t>` of clockwise neighbor bitmasks for every cell in this view.
         *
         * Overloads:
         * - `NeighborMasks(Connectivity conn = Traits_::DefaultConnectivity, bool outOfBoundsMatches = false)`
         * - `NeighborMasks(Pred &&pred, Connectivity conn = Traits_::DefaultConnectivity, bool outOfBoundsMatches = false)`
         */
        template<class... Args_>
        Grid<uint8_t> NeighborMasks(Args_ &&...args) const;

        /**
         * Returns a GridSelection containing the morphological erosion of truthy/matching cells in this view.
         * Optionally accepts a leading cell predicate `(Point, const T&)` or `(const T&)` (defaults to `!Traits_::IsEmpty(cell)`).
         * Supports Connectivity, circular radius (float/double), box size (int / Geometry::Size), GridSelection kernel, or Grid/GridView kernel.
         */
        template<class... Args_>
        GridSelection<T_, Traits_> Erode(Args_ &&...args);

        /// Const overload returning a const GridSelection of eroded cells.
        template<class... Args_>
        GridSelection<const T_, Traits_> Erode(Args_ &&...args) const;

        /// Returns a GridSelection containing the morphological dilation of truthy/matching cells in this view.
        template<class... Args_>
        GridSelection<T_, Traits_> Dilate(Args_ &&...args);

        /// Const overload returning a const GridSelection of dilated cells.
        template<class... Args_>
        GridSelection<const T_, Traits_> Dilate(Args_ &&...args) const;

        /// Returns a GridSelection containing the morphological opening (Erode then Dilate) of truthy/matching cells.
        template<class... Args_>
        GridSelection<T_, Traits_> Open(Args_ &&...args);

        /// Const overload returning a const GridSelection of opened cells.
        template<class... Args_>
        GridSelection<const T_, Traits_> Open(Args_ &&...args) const;

        /// Returns a GridSelection containing the morphological closing (Dilate then Erode) of truthy/matching cells.
        template<class... Args_>
        GridSelection<T_, Traits_> Close(Args_ &&...args);

        /// Const overload returning a const GridSelection of closed cells.
        template<class... Args_>
        GridSelection<const T_, Traits_> Close(Args_ &&...args) const;

        /// Returns a GridSelection of positions matching a morphological hit-or-miss structuring element.
        template<class... Args_>
        GridSelection<T_, Traits_> HitOrMiss(Args_ &&...args);

        /// Const overload returning a const GridSelection of hit-or-miss matches.
        template<class... Args_>
        GridSelection<const T_, Traits_> HitOrMiss(Args_ &&...args) const;

        /**
         * Searches for occurrences of pattern (Grid, GridView, or GridSelection with don't-care unselected cells)
         * and returns a GridSelection of matching top-left anchor coordinates in row-major order.
         * Optionally accepts a custom predicate `(const T&, const P&)` or `(Point gridPos, const T&, const P&)`.
         */
        template<class... Args_>
        GridSelection<T_, Traits_> SearchPattern(Args_ &&...args);

        /// Const overload returning a const GridSelection of matching top-left anchor coordinates.
        template<class... Args_>
        GridSelection<const T_, Traits_> SearchPattern(Args_ &&...args) const;

        /// Returns a GridSelection containing all in-bounds cells within radius of center under metric.
        GridSelection<T_, Traits_> Circle(Geometry::Point center, float radius,
                                          DistanceMetric metric = DistanceMetric::Euclidean,
                                          bool includeOrigin = true,
                                          Connectivity connectivity = Traits_::DefaultConnectivity);

        /// Returns a GridSelection containing all in-bounds cells within radius of (x, y) under metric.
        GridSelection<T_, Traits_> Circle(int x, int y, float radius,
                                          DistanceMetric metric = DistanceMetric::Euclidean,
                                          bool includeOrigin = true,
                                          Connectivity connectivity = Traits_::DefaultConnectivity);

        /// Returns a const GridSelection containing all in-bounds cells within radius of center under metric.
        GridSelection<const T_, Traits_> Circle(Geometry::Point center, float radius,
                                                DistanceMetric metric = DistanceMetric::Euclidean,
                                                bool includeOrigin = true,
                                                Connectivity connectivity = Traits_::DefaultConnectivity) const;

        /// Returns a const GridSelection containing all in-bounds cells within radius of (x, y) under metric.
        GridSelection<const T_, Traits_> Circle(int x, int y, float radius,
                                                DistanceMetric metric = DistanceMetric::Euclidean,
                                                bool includeOrigin = true,
                                                Connectivity connectivity = Traits_::DefaultConnectivity) const;

        /// Returns a GridSelection containing all in-bounds cells within radius of fractional center under metric.
        GridSelection<T_, Traits_> Circle(Geometry::Pointf center, float radius,
                                          DistanceMetric metric = DistanceMetric::Euclidean,
                                          bool includeOrigin = true,
                                          Connectivity connectivity = Traits_::DefaultConnectivity);

        /// Returns a GridSelection containing all in-bounds cells within radius of fractional (x, y) under metric.
        GridSelection<T_, Traits_> Circle(float x, float y, float radius,
                                          DistanceMetric metric = DistanceMetric::Euclidean,
                                          bool includeOrigin = true,
                                          Connectivity connectivity = Traits_::DefaultConnectivity);

        /// Returns a const GridSelection containing all in-bounds cells within radius of fractional center under metric.
        GridSelection<const T_, Traits_> Circle(Geometry::Pointf center, float radius,
                                                DistanceMetric metric = DistanceMetric::Euclidean,
                                                bool includeOrigin = true,
                                                Connectivity connectivity = Traits_::DefaultConnectivity) const;

        /// Returns a const GridSelection containing all in-bounds cells within radius of fractional (x, y) under metric.
        GridSelection<const T_, Traits_> Circle(float x, float y, float radius,
                                                DistanceMetric metric = DistanceMetric::Euclidean,
                                                bool includeOrigin = true,
                                                Connectivity connectivity = Traits_::DefaultConnectivity) const;

        /**
         * Returns a GridSelection containing cells visible from origin (360-degree or cone FOV).
         * Uses 8-octant recursive shadowcasting on square grids and angular-interval shadowcasting on hex grids.
         *
         * Overloads:
         * - `(Point origin, float maxDistance, DistanceMetric metric = Euclidean, bool includeWalls = true, bool includeOrigin = true, Connectivity connectivity = Traits_::DefaultConnectivity, bool allowCornerCutting = false)`
         * - `(int x, int y, float maxDistance, DistanceMetric metric = Euclidean, bool includeWalls = true, bool includeOrigin = true, Connectivity connectivity = Traits_::DefaultConnectivity, bool allowCornerCutting = false)`
         * - `(Point origin, float maxDistance, OpaquePred &&isOpaque, DistanceMetric metric = Euclidean, bool includeWalls = true, bool includeOrigin = true, Connectivity connectivity = Traits_::DefaultConnectivity, bool allowCornerCutting = false)`
         * - `(Point origin, float directionAngle, float coneAngle, float maxDistance, DistanceMetric metric = Euclidean, bool includeWalls = true, bool includeOrigin = true, Connectivity connectivity = Traits_::DefaultConnectivity, bool allowCornerCutting = false)`
         * - `(Point origin, Pointf direction, float coneAngle, float maxDistance, DistanceMetric metric = Euclidean, bool includeWalls = true, bool includeOrigin = true, Connectivity connectivity = Traits_::DefaultConnectivity, bool allowCornerCutting = false)`
         * - `(Point origin, float directionAngle, float coneAngle, float maxDistance, OpaquePred &&isOpaque, DistanceMetric metric = Euclidean, bool includeWalls = true, bool includeOrigin = true, Connectivity connectivity = Traits_::DefaultConnectivity, bool allowCornerCutting = false)`
         * - `(Point origin, Pointf direction, float coneAngle, float maxDistance, OpaquePred &&isOpaque, DistanceMetric metric = Euclidean, bool includeWalls = true, bool includeOrigin = true, Connectivity connectivity = Traits_::DefaultConnectivity, bool allowCornerCutting = false)`
         */
        template<class... Args_>
        GridSelection<T_, Traits_> VisibleCells(Args_ &&...args);

        /// Const overload of VisibleCells. See mutable VisibleCells for the full overload list.
        template<class... Args_>
        GridSelection<const T_, Traits_> VisibleCells(Args_ &&...args) const;

        /**
         * Casts a ray from start toward end or along angle, returning a RayHit with hit info and path.
         *
         * Overloads:
         * - `(Point start, Point end, BlockPred &&isBlocking, RayCastMode mode = Minimal, RayPathMode pathMode = PathIncludeAll, float maxDistance = -1.0f)`
         * - `(Point start, Point end, RayCastMode mode = Minimal, RayPathMode pathMode = PathIncludeAll, float maxDistance = -1.0f)`
         * - `(Point start, float angle, BlockPred &&isBlocking, RayCastMode mode = Minimal, RayPathMode pathMode = PathIncludeAll, float maxDistance = inf)`
         * - `(Point start, float angle, RayCastMode mode = Minimal, RayPathMode pathMode = PathIncludeAll, float maxDistance = inf)`
         */
        template<class... Args_>
        RayHit<T_, Traits_> RayCast(Args_ &&...args);

        /// Const overload of RayCast. See mutable RayCast for the full overload list.
        template<class... Args_>
        RayHit<const T_, Traits_> RayCast(Args_ &&...args) const;

        /**
         * Finds the shortest walkable path from start to goal using A*.
         * Returns a GridSelection ordered start -> goal (empty if unreachable).
         * Overloads accepting `float &totalCost` set it to `0.0f` when `start == goal` and `+infinity` when unreachable.
         *
         * Overloads:
         * - `(Point start, Point goal, Connectivity connectivity = Traits_::DefaultConnectivity, bool allowCornerCutting = false)`
         * - `(Point start, Point goal, float &totalCost, Connectivity connectivity = Traits_::DefaultConnectivity, bool allowCornerCutting = false)`
         * - `(int startX, int startY, int goalX, int goalY, Connectivity connectivity = Traits_::DefaultConnectivity, bool allowCornerCutting = false)`
         * - `(int startX, int startY, int goalX, int goalY, float &totalCost, Connectivity connectivity = Traits_::DefaultConnectivity, bool allowCornerCutting = false)`
         * - `(Point start, Point goal, WalkPred &&isWalkable, Connectivity connectivity = Traits_::DefaultConnectivity, bool allowCornerCutting = false)`
         * - `(Point start, Point goal, WalkPred &&isWalkable, float &totalCost, Connectivity connectivity = Traits_::DefaultConnectivity, bool allowCornerCutting = false)`
         * - `(Point start, Point goal, WalkPred &&isWalkable, CostFn &&moveCost, Connectivity connectivity = Traits_::DefaultConnectivity, bool allowCornerCutting = false)`
         * - `(Point start, Point goal, WalkPred &&isWalkable, CostFn &&moveCost, float &totalCost, Connectivity connectivity = Traits_::DefaultConnectivity, bool allowCornerCutting = false)`
         */
        template<class... Args_>
        GridSelection<T_, Traits_> FindPath(Args_ &&...args);

        /// Const overload of FindPath. See mutable FindPath for the full overload list.
        template<class... Args_>
        GridSelection<const T_, Traits_> FindPath(Args_ &&...args) const;

        /**
         * Returns a GridSelection containing all cells reachable from origin within maxCost using single-pass Dijkstra.
         * Handles weighted and fractional movement costs accurately (negative or non-finite costs block movement).
         *
         * Overloads:
         * - `(Point origin, float maxCost, Connectivity connectivity = Traits_::DefaultConnectivity, bool includeOrigin = true, bool allowCornerCutting = false)`
         * - `(int x, int y, float maxCost, Connectivity connectivity = Traits_::DefaultConnectivity, bool includeOrigin = true, bool allowCornerCutting = false)`
         * - `(Point origin, float maxCost, WalkPred &&isWalkable, Connectivity connectivity = Traits_::DefaultConnectivity, bool includeOrigin = true, bool allowCornerCutting = false)`
         * - `(Point origin, float maxCost, WalkPred &&isWalkable, CostFn &&moveCost, Connectivity connectivity = Traits_::DefaultConnectivity, bool includeOrigin = true, bool allowCornerCutting = false)`
         */
        template<class... Args_>
        GridSelection<T_, Traits_> ReachableCells(Args_ &&...args);

        /// Const overload of ReachableCells. See mutable ReachableCells for the full overload list.
        template<class... Args_>
        GridSelection<const T_, Traits_> ReachableCells(Args_ &&...args) const;

        /// Returns a range for iterating over all rows as GridView values: `for(auto row : view.Rows())`.
        RowRange Rows() {
            return RowRange(*this);
        }

        /// Returns a range for iterating over all rows as const GridView values: `for(auto row : view.Rows())`.
        typename GridView<const T_, Traits_>::RowRange Rows() const {
            return typename GridView<const T_, Traits_>::RowRange(GridView<const T_, Traits_>(data, size, stride, origin));
        }

        /// Returns a range for iterating over all columns as GridView values: `for(auto col : view.Columns())`.
        ColumnRange Columns() {
            return ColumnRange(*this);
        }

        /// Returns a range for iterating over all columns as const GridView values: `for(auto col : view.Columns())`.
        typename GridView<const T_, Traits_>::ColumnRange Columns() const {
            return typename GridView<const T_, Traits_>::ColumnRange(GridView<const T_, Traits_>(data, size, stride, origin));
        }

        /// Calls fn for every element in this view. Supports `(Point, T&)`, `(int x, int y, T&)`, or `(T&)`.
        template<class Fn_>
        void ForEach(Fn_ &&fn);

        /// Calls fn for every element in this const view.
        template<class Fn_>
        void ForEach(Fn_ &&fn) const;

        /// Calls fn for every truthy (set) element in this view. Supports `(int x, int y)`, `(Point)`, `(Point, T&)`, `(int x, int y, T&)`, or `(T&)`.
        template<class Fn_, class U_ = T_, std::enable_if_t<std::is_constructible_v<bool, const std::remove_const_t<U_> &>, int> = 0>
        void ForEachTrue(Fn_ &&fn);

        /// Calls fn for every truthy (set) element in this const view.
        template<class Fn_, class U_ = T_, std::enable_if_t<std::is_constructible_v<bool, const std::remove_const_t<U_> &>, int> = 0>
        void ForEachTrue(Fn_ &&fn) const;

        /// Returns the minimum element in this view using operator<. Asserts non-empty view.
        std::remove_const_t<T_> Min() const;

        /// Returns the minimum element in this view using the given comparator `comp(a, b)`. Asserts non-empty view.
        template<class Comp_>
        std::remove_const_t<T_> Min(Comp_ &&comp) const;

        /// Returns the maximum element in this view using operator<. Asserts non-empty view.
        std::remove_const_t<T_> Max() const;

        /// Returns the maximum element in this view using the given comparator `comp(a, b)`. Asserts non-empty view.
        template<class Comp_>
        std::remove_const_t<T_> Max(Comp_ &&comp) const;

        /// Returns `{min, max}` in a single pass using operator<. Asserts non-empty view.
        std::pair<std::remove_const_t<T_>, std::remove_const_t<T_>> MinMax() const;

        /// Returns `{min, max}` in a single pass using the given comparator `comp(a, b)`. Asserts non-empty view.
        template<class Comp_>
        std::pair<std::remove_const_t<T_>, std::remove_const_t<T_>> MinMax(Comp_ &&comp) const;

        /// Returns the coordinate of the minimum element in this view using operator<. Asserts non-empty view.
        Geometry::Point MinLocation() const;

        /// Returns the coordinate of the minimum element in this view using `comp(a, b)`. Asserts non-empty view.
        template<class Comp_>
        Geometry::Point MinLocation(Comp_ &&comp) const;

        /// Returns the coordinate of the maximum element in this view using operator<. Asserts non-empty view.
        Geometry::Point MaxLocation() const;

        /// Returns the coordinate of the maximum element in this view using `comp(a, b)`. Asserts non-empty view.
        template<class Comp_>
        Geometry::Point MaxLocation(Comp_ &&comp) const;

        /// Randomly shuffles all elements in this view using the given RNG.
        template<class URBG_, class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void Shuffle(URBG_ &&rng);

        /// Randomly shuffles all elements in this view using the default RNG.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void Shuffle();

        /**
         * Returns a RowSelection containing all rows matching the given view predicate, cell predicate, or value.
         *
         * Overloads:
         * - `(ViewPred &&pred)` — pred takes `GridView<const T_, Traits_>`
         * - `(CellPred &&pred, MatchMode mode = MatchMode::All)` — pred takes `(const T_ &)` or `(Point, const T_ &)`
         * - `(const Val &value, MatchMode mode = MatchMode::All)`
         */
        template<class... Args_>
        RowSelection<T_, Traits_> FindRows(Args_ &&...args);

        /// Const overload of FindRows. See mutable FindRows for the full overload list.
        template<class... Args_>
        RowSelection<const T_, Traits_> FindRows(Args_ &&...args) const;

        /**
         * Returns a ColumnSelection containing all columns matching the given view predicate, cell predicate, or value.
         *
         * Overloads:
         * - `(ViewPred &&pred)` — pred takes `GridView<const T_, Traits_>`
         * - `(CellPred &&pred, MatchMode mode = MatchMode::All)` — pred takes `(const T_ &)` or `(Point, const T_ &)`
         * - `(const Val &value, MatchMode mode = MatchMode::All)`
         */
        template<class... Args_>
        ColumnSelection<T_, Traits_> FindColumns(Args_ &&...args);

        /// Const overload of FindColumns. See mutable FindColumns for the full overload list.
        template<class... Args_>
        ColumnSelection<const T_, Traits_> FindColumns(Args_ &&...args) const;

        /// Fills every element in this view by invoking gen. Supports `gen(Point)`, `gen(int x, int y)`, or `gen()`.
        template<class Gen_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> && internal::IsGeneratorTo<Gen_, std::remove_const_t<U_>>::value, int> = 0>
        void Generate(Gen_ &&gen);

        /**
         * Returns a GridSelection retaining only cells matching pred or value (discards non-matching cells).
         *
         * Overloads:
         * - `(Pred &&pred)` — pred takes `(Point, const T_ &)` or `(const T_ &)`
         * - `(const Val &value)`
         */
        template<class... Args_>
        GridSelection<T_, Traits_> Filter(Args_ &&...args);

        /// Const overload of Filter. See mutable Filter for the full overload list.
        template<class... Args_>
        GridSelection<const T_, Traits_> Filter(Args_ &&...args) const;

        /// Returns a GridSelection retaining only cells considered empty by Traits::IsEmpty.
        GridSelection<T_, Traits_> KeepEmpty();

        /// Returns a const GridSelection retaining only cells considered empty by Traits::IsEmpty.
        GridSelection<const T_, Traits_> KeepEmpty() const;

        /// Returns a GridSelection retaining only cells not considered empty by Traits::IsEmpty.
        GridSelection<T_, Traits_> KeepNotEmpty();

        /// Returns a const GridSelection retaining only cells not considered empty by Traits::IsEmpty.
        GridSelection<const T_, Traits_> KeepNotEmpty() const;

        /**
         * Returns a GridSelection removing cells matching pred or value (retains non-matching cells).
         *
         * Overloads:
         * - `(Pred &&pred)` — pred takes `(Point, const T_ &)` or `(const T_ &)`
         * - `(const Val &value)`
         */
        template<class... Args_>
        GridSelection<T_, Traits_> Remove(Args_ &&...args);

        /// Const overload of Remove. See mutable Remove for the full overload list.
        template<class... Args_>
        GridSelection<const T_, Traits_> Remove(Args_ &&...args) const;

        /// Returns a GridSelection removing cells considered empty by Traits::IsEmpty.
        GridSelection<T_, Traits_> RemoveEmpty();

        /// Returns a const GridSelection removing cells considered empty by Traits::IsEmpty.
        GridSelection<const T_, Traits_> RemoveEmpty() const;

        /// Returns a GridSelection removing cells not considered empty by Traits::IsEmpty.
        GridSelection<T_, Traits_> RemoveNotEmpty();

        /// Returns a const GridSelection removing cells not considered empty by Traits::IsEmpty.
        GridSelection<const T_, Traits_> RemoveNotEmpty() const;

        /// Returns a GridSelection randomly retaining each cell with probability ratio (clamped to [0, 1]).
        template<class Real_, class URBG_, std::enable_if_t<std::is_floating_point_v<Real_>, int> = 0>
        GridSelection<T_, Traits_> FilterRandomly(Real_ ratio, URBG_ &&rng);
        template<class Real_, class URBG_, std::enable_if_t<std::is_floating_point_v<Real_>, int> = 0>
        GridSelection<const T_, Traits_> FilterRandomly(Real_ ratio, URBG_ &&rng) const;
        template<class Real_, std::enable_if_t<std::is_floating_point_v<Real_>, int> = 0>
        GridSelection<T_, Traits_> FilterRandomly(Real_ ratio);
        template<class Real_, std::enable_if_t<std::is_floating_point_v<Real_>, int> = 0>
        GridSelection<const T_, Traits_> FilterRandomly(Real_ ratio) const;

        /// Returns a GridSelection randomly retaining up to count cells uniformly without replacement.
        template<class Int_, class URBG_,
                 std::enable_if_t<std::is_integral_v<Int_> && !std::is_same_v<Int_, bool>, int> = 0>
        GridSelection<T_, Traits_> FilterRandomly(Int_ count, URBG_ &&rng);
        template<class Int_, class URBG_,
                 std::enable_if_t<std::is_integral_v<Int_> && !std::is_same_v<Int_, bool>, int> = 0>
        GridSelection<const T_, Traits_> FilterRandomly(Int_ count, URBG_ &&rng) const;
        template<class Int_,
                 std::enable_if_t<std::is_integral_v<Int_> && !std::is_same_v<Int_, bool>, int> = 0>
        GridSelection<T_, Traits_> FilterRandomly(Int_ count);
        template<class Int_,
                 std::enable_if_t<std::is_integral_v<Int_> && !std::is_same_v<Int_, bool>, int> = 0>
        GridSelection<const T_, Traits_> FilterRandomly(Int_ count) const;

        /**
         * Fills this view randomly using a generator, range, or choice vector.
         *
         * Overloads:
         * - `(Gen &&gen)`
         * - `(const T_ &minVal, const T_ &maxVal, URBG &&rng)`
         * - `(const T_ &minVal, const T_ &maxVal)`
         * - `(const std::vector<T_> &choices, URBG &&rng)`
         * - `(const std::vector<T_> &choices)`
         * - `(std::initializer_list<T_> choices, URBG &&rng)`
         * - `(std::initializer_list<T_> choices)`
         */
        template<class... Args_, class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void RandomFill(Args_ &&...args);

        /// Fills this view by sampling uniformly from an initializer list using the given RNG.
        template<class URBG_, class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void RandomFill(std::initializer_list<std::remove_const_t<T_>> choices, URBG_ &&rng);

        /// Fills this view by sampling uniformly from an initializer list using the default RNG.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void RandomFill(std::initializer_list<std::remove_const_t<T_>> choices);

        /**
         * Finds the connected region containing the start cell using iterative BFS.
         *
         * Overloads:
         * - `(Point start, Pred &&pred, Connectivity connectivity = Traits_::DefaultConnectivity)`
         * - `(int x, int y, Pred &&pred, Connectivity connectivity = Traits_::DefaultConnectivity)`
         * - `(Point start, Connectivity connectivity = Traits_::DefaultConnectivity)`
         * - `(int x, int y, Connectivity connectivity = Traits_::DefaultConnectivity)`
         */
        template<class... Args_>
        GridSelection<T_, Traits_> FloodFind(Args_ &&...args);

        /// Const overload of FloodFind. See mutable FloodFind for the full overload list.
        template<class... Args_>
        GridSelection<const T_, Traits_> FloodFind(Args_ &&...args) const;

        /**
         * Flood-fills the connected region containing the start cell and returns the filled count.
         *
         * Overloads:
         * - `(Point start, const T_ &newValue, Pred &&pred, Connectivity connectivity = Traits_::DefaultConnectivity)`
         * - `(int x, int y, const T_ &newValue, Pred &&pred, Connectivity connectivity = Traits_::DefaultConnectivity)`
         * - `(Point start, const T_ &newValue, Connectivity connectivity = Traits_::DefaultConnectivity)`
         * - `(int x, int y, const T_ &newValue, Connectivity connectivity = Traits_::DefaultConnectivity)`
         */
        template<class... Args_, class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        size_t FloodFill(Args_ &&...args);

        /// Shifts all elements upward by amount rows, filling vacated bottom rows with fillValue.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void ShiftUp(int amount = 1, const std::remove_const_t<U_> &fillValue = Traits_::EmptyValue());

        /// Shifts all elements upward with a per-cell slide callback (default fillValue).
        template<class Fn_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> && internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int> = 0>
        void ShiftUp(int amount, Fn_ &&cb);

        /// Shifts all elements upward with explicit fillValue and a per-cell slide callback.
        template<class Fn_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> && internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int> = 0>
        void ShiftUp(int amount, const std::remove_const_t<U_> &fillValue, Fn_ &&cb);

        /// Shifts all elements downward by amount rows, filling vacated top rows with fillValue.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void ShiftDown(int amount = 1, const std::remove_const_t<U_> &fillValue = Traits_::EmptyValue());

        /// Shifts all elements downward with a per-cell slide callback (default fillValue).
        template<class Fn_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> && internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int> = 0>
        void ShiftDown(int amount, Fn_ &&cb);

        /// Shifts all elements downward with explicit fillValue and a per-cell slide callback.
        template<class Fn_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> && internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int> = 0>
        void ShiftDown(int amount, const std::remove_const_t<U_> &fillValue, Fn_ &&cb);

        /// Shifts all elements leftward by amount columns, filling vacated right columns with fillValue.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void ShiftLeft(int amount = 1, const std::remove_const_t<U_> &fillValue = Traits_::EmptyValue());

        /// Shifts all elements leftward with a per-cell slide callback (default fillValue).
        template<class Fn_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> && internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int> = 0>
        void ShiftLeft(int amount, Fn_ &&cb);

        /// Shifts all elements leftward with explicit fillValue and a per-cell slide callback.
        template<class Fn_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> && internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int> = 0>
        void ShiftLeft(int amount, const std::remove_const_t<U_> &fillValue, Fn_ &&cb);

        /// Shifts all elements rightward by amount columns, filling vacated left columns with fillValue.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void ShiftRight(int amount = 1, const std::remove_const_t<U_> &fillValue = Traits_::EmptyValue());

        /// Shifts all elements rightward with a per-cell slide callback (default fillValue).
        template<class Fn_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> && internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int> = 0>
        void ShiftRight(int amount, Fn_ &&cb);

        /// Shifts all elements rightward with explicit fillValue and a per-cell slide callback.
        template<class Fn_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> && internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int> = 0>
        void ShiftRight(int amount, const std::remove_const_t<U_> &fillValue, Fn_ &&cb);

        /// Rotates all rows upward by amount with wrap-around.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void RotateUp(int amount = 1);

        /// Rotates all rows downward by amount with wrap-around.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void RotateDown(int amount = 1);

        /// Rotates all columns leftward by amount with wrap-around.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void RotateLeft(int amount = 1);

        /// Rotates all columns rightward by amount with wrap-around.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void RotateRight(int amount = 1);

        /// Removes a single row and shifts remaining rows in the given direction (Up or Down).
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void RemoveRowWithShift(int row, ShiftDirection shift = ShiftDirection::Down,
                                const std::remove_const_t<U_> &fillValue = Traits_::EmptyValue());

        /// Removes a single row with a per-cell slide callback (default fillValue).
        template<class Fn_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> && internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int> = 0>
        void RemoveRowWithShift(int row, ShiftDirection shift, Fn_ &&cb);

        /// Removes a single row with explicit fillValue and a per-cell slide callback.
        template<class Fn_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> && internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int> = 0>
        void RemoveRowWithShift(int row, ShiftDirection shift, const std::remove_const_t<U_> &fillValue, Fn_ &&cb);

        /// Removes multiple rows in a single pass and shifts remaining rows (Up or Down).
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void RemoveRowsWithShift(std::vector<int> rows, ShiftDirection shift = ShiftDirection::Down,
                                 const std::remove_const_t<U_> &fillValue = Traits_::EmptyValue());

        /// Removes multiple rows with a per-cell slide callback (default fillValue).
        template<class Fn_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> && internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int> = 0>
        void RemoveRowsWithShift(std::vector<int> rows, ShiftDirection shift, Fn_ &&cb);

        /// Removes multiple rows with explicit fillValue and a per-cell slide callback.
        template<class Fn_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> && internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int> = 0>
        void RemoveRowsWithShift(std::vector<int> rows, ShiftDirection shift, const std::remove_const_t<U_> &fillValue, Fn_ &&cb);

        /// Removes all rows referenced by selection and shifts remaining rows (Up or Down).
        template<class O_, class OTraits_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> &&
                                  std::is_same_v<std::remove_const_t<U_>, std::remove_const_t<O_>>, int> = 0>
        void RemoveRowsWithShift(const RowSelection<O_, OTraits_> &selection, ShiftDirection shift = ShiftDirection::Down,
                                 const std::remove_const_t<U_> &fillValue = Traits_::EmptyValue());

        /// Removes all rows referenced by selection with a per-cell slide callback (default fillValue).
        template<class O_, class OTraits_, class Fn_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> &&
                                  std::is_same_v<std::remove_const_t<U_>, std::remove_const_t<O_>> &&
                                  internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int> = 0>
        void RemoveRowsWithShift(const RowSelection<O_, OTraits_> &selection, ShiftDirection shift, Fn_ &&cb);

        /// Removes all rows referenced by selection with explicit fillValue and a per-cell slide callback.
        template<class O_, class OTraits_, class Fn_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> &&
                                  std::is_same_v<std::remove_const_t<U_>, std::remove_const_t<O_>> &&
                                  internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int> = 0>
        void RemoveRowsWithShift(const RowSelection<O_, OTraits_> &selection, ShiftDirection shift,
                                 const std::remove_const_t<U_> &fillValue, Fn_ &&cb);

        /// Removes a single column and shifts remaining columns in the given direction (Left or Right).
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void RemoveColumnWithShift(int column, ShiftDirection shift = ShiftDirection::Left,
                                   const std::remove_const_t<U_> &fillValue = Traits_::EmptyValue());

        /// Removes a single column with a per-cell slide callback (default fillValue).
        template<class Fn_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> && internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int> = 0>
        void RemoveColumnWithShift(int column, ShiftDirection shift, Fn_ &&cb);

        /// Removes a single column with explicit fillValue and a per-cell slide callback.
        template<class Fn_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> && internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int> = 0>
        void RemoveColumnWithShift(int column, ShiftDirection shift, const std::remove_const_t<U_> &fillValue, Fn_ &&cb);

        /// Removes multiple columns in a single pass and shifts remaining columns (Left or Right).
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void RemoveColumnsWithShift(std::vector<int> columns, ShiftDirection shift = ShiftDirection::Left,
                                    const std::remove_const_t<U_> &fillValue = Traits_::EmptyValue());

        /// Removes multiple columns with a per-cell slide callback (default fillValue).
        template<class Fn_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> && internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int> = 0>
        void RemoveColumnsWithShift(std::vector<int> columns, ShiftDirection shift, Fn_ &&cb);

        /// Removes multiple columns with explicit fillValue and a per-cell slide callback.
        template<class Fn_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> && internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int> = 0>
        void RemoveColumnsWithShift(std::vector<int> columns, ShiftDirection shift, const std::remove_const_t<U_> &fillValue, Fn_ &&cb);

        /// Removes all columns referenced by selection and shifts remaining columns (Left or Right).
        template<class O_, class OTraits_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> &&
                                  std::is_same_v<std::remove_const_t<U_>, std::remove_const_t<O_>>, int> = 0>
        void RemoveColumnsWithShift(const ColumnSelection<O_, OTraits_> &selection, ShiftDirection shift = ShiftDirection::Left,
                                    const std::remove_const_t<U_> &fillValue = Traits_::EmptyValue());

        /// Removes all columns referenced by selection with a per-cell slide callback (default fillValue).
        template<class O_, class OTraits_, class Fn_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> &&
                                  std::is_same_v<std::remove_const_t<U_>, std::remove_const_t<O_>> &&
                                  internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int> = 0>
        void RemoveColumnsWithShift(const ColumnSelection<O_, OTraits_> &selection, ShiftDirection shift, Fn_ &&cb);

        /// Removes all columns referenced by selection with explicit fillValue and a per-cell slide callback.
        template<class O_, class OTraits_, class Fn_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> &&
                                  std::is_same_v<std::remove_const_t<U_>, std::remove_const_t<O_>> &&
                                  internal::IsSlideCallback<Fn_, std::remove_const_t<U_>>::value, int> = 0>
        void RemoveColumnsWithShift(const ColumnSelection<O_, OTraits_> &selection, ShiftDirection shift,
                                    const std::remove_const_t<U_> &fillValue, Fn_ &&cb);

        /**
         * Removes cells matching a selection, predicate, or value and shifts remaining cells.
         *
         * Overloads:
         * - `(const GridSelection<O_, OTraits_> &selection, ShiftDirection shift = Down, const T_ &fillValue = Traits_::EmptyValue())`
         * - `(const RowSelection<O_, OTraits_> &selection, ShiftDirection shift = Down, const T_ &fillValue = Traits_::EmptyValue())`
         * - `(const ColumnSelection<O_, OTraits_> &selection, ShiftDirection shift = Left, const T_ &fillValue = Traits_::EmptyValue())`
         * - `(Pred &&pred, ShiftDirection shift = Down, const T_ &fillValue = Traits_::EmptyValue())`
         * - `(const Val &valueToRemove, ShiftDirection shift = Down, const T_ &fillValue = Traits_::EmptyValue())`
         */
        template<class... Args_, class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        size_t RemoveWithShift(Args_ &&...args);

        /// Returns an iterator to the beginning of the grid data.
        GridIterator<T_> begin() { return {data, size, stride, {0, 0}}; }

        /// Returns an iterator to the beginning of the grid data.
        GridIterator<const T_> begin() const { return {data, size, stride, {0, 0}}; }

        /// Returns an iterator to the end of the grid data.
        GridIterator<T_> end() { return {data, size, stride, {0, size.Width == 0 ? 0: size.Height}}; }

        /// Returns an iterator to the end of the grid data.
        GridIterator<const T_> end() const { return {data, size, stride, {0, size.Width == 0 ? 0: size.Height}}; }

    private:
        T_ *data = nullptr;
        Geometry::Size size = {0, 0};
        Geometry::Size stride = {0, 0};
        Geometry::Point origin = {0, 0};
    };

    /// Swaps the contents of two grid views.
    template<class T_, class Traits_>
    void swap(GridView<T_, Traits_> &a, GridView<T_, Traits_> &b) noexcept {
        a.Swap(b);
    }

    template<class T_, class Traits_>
    GridSelection<T_, Traits_>::GridSelection(const GridView<T_, Traits_> &view, Geometry::PointList<Geometry::Point> points) :
        data(const_cast<T_ *>(view.GetData())),
        size(view.GetSize()),
        stride(view.GetStride()),
        points(std::move(points))
    { }

    template<class T_, class Traits_>
    GridSelection<T_, Traits_>::GridSelection(const GridView<T_, Traits_> &view) :
        data(const_cast<T_ *>(view.GetData())),
        size(view.GetSize()),
        stride(view.GetStride())
    {
        points.Points.reserve(view.GetTotalSize());
        for(int y = 0; y < size.Height; ++y) {
            for(int x = 0; x < size.Width; ++x) {
                points.Push({x, y});
            }
        }
    }

    template<class ElemT_, class Traits_>
    struct RowSelectionIterator<ElemT_, Traits_>::ArrowProxy {
        GridView<ElemT_, Traits_> view;
        const GridView<ElemT_, Traits_> *operator->() const { return &view; }
        GridView<ElemT_, Traits_> *operator->() { return &view; }
    };

    template<class ElemT_, class Traits_>
    GridView<ElemT_, Traits_> RowSelectionIterator<ElemT_, Traits_>::operator*() const {
        ASSERT(cursor < count, "Row selection iterator out of bounds");
        const int r = indices[cursor];
        ASSERT(r >= 0 && r < size.Height, "Selected row out of grid bounds");
        return GridView<ElemT_, Traits_>(data + std::ptrdiff_t(r) * stride.Height, {size.Width, 1}, stride, {origin.X, origin.Y + r});
    }

    template<class ElemT_, class Traits_>
    typename RowSelectionIterator<ElemT_, Traits_>::ArrowProxy RowSelectionIterator<ElemT_, Traits_>::operator->() const {
        return {operator*()};
    }

    template<class ElemT_, class Traits_>
    GridView<ElemT_, Traits_> RowSelectionIterator<ElemT_, Traits_>::operator[](difference_type n) const {
        return *(*this + n);
    }

    template<class ElemT_, class Traits_>
    struct ColumnSelectionIterator<ElemT_, Traits_>::ArrowProxy {
        GridView<ElemT_, Traits_> view;
        const GridView<ElemT_, Traits_> *operator->() const { return &view; }
        GridView<ElemT_, Traits_> *operator->() { return &view; }
    };

    template<class ElemT_, class Traits_>
    GridView<ElemT_, Traits_> ColumnSelectionIterator<ElemT_, Traits_>::operator*() const {
        ASSERT(cursor < count, "Column selection iterator out of bounds");
        const int c = indices[cursor];
        ASSERT(c >= 0 && c < size.Width, "Selected column out of grid bounds");
        return GridView<ElemT_, Traits_>(data + std::ptrdiff_t(c) * stride.Width, {1, size.Height}, stride, {origin.X + c, origin.Y});
    }

    template<class ElemT_, class Traits_>
    typename ColumnSelectionIterator<ElemT_, Traits_>::ArrowProxy ColumnSelectionIterator<ElemT_, Traits_>::operator->() const {
        return {operator*()};
    }

    template<class ElemT_, class Traits_>
    GridView<ElemT_, Traits_> ColumnSelectionIterator<ElemT_, Traits_>::operator[](difference_type n) const {
        return *(*this + n);
    }

    template<class T_, class Traits_>
    RowSelection<T_, Traits_>::RowSelection(const GridView<T_, Traits_> &view, std::vector<int> indices) :
        data(const_cast<T_ *>(view.GetData())),
        size(view.GetSize()),
        stride(view.GetStride()),
        origin(view.GetOrigin()),
        indices(std::move(indices))
    { }

    template<class T_, class Traits_>
    GridView<T_, Traits_> RowSelection<T_, Traits_>::operator[](size_t pos) {
        ASSERT(pos < indices.size(), "Row selection index out of bounds");
        const int r = indices[pos];
        ASSERT(r >= 0 && r < size.Height, "Selected row out of grid bounds");
        return GridView<T_, Traits_>(data + std::ptrdiff_t(r) * stride.Height, {size.Width, 1}, stride, {origin.X, origin.Y + r});
    }

    template<class T_, class Traits_>
    GridView<const T_, Traits_> RowSelection<T_, Traits_>::operator[](size_t pos) const {
        ASSERT(pos < indices.size(), "Row selection index out of bounds");
        const int r = indices[pos];
        ASSERT(r >= 0 && r < size.Height, "Selected row out of grid bounds");
        return GridView<const T_, Traits_>(data + std::ptrdiff_t(r) * stride.Height, {size.Width, 1}, stride, {origin.X, origin.Y + r});
    }

    template<class T_, class Traits_>
    ColumnSelection<T_, Traits_>::ColumnSelection(const GridView<T_, Traits_> &view, std::vector<int> indices) :
        data(const_cast<T_ *>(view.GetData())),
        size(view.GetSize()),
        stride(view.GetStride()),
        origin(view.GetOrigin()),
        indices(std::move(indices))
    { }

    template<class T_, class Traits_>
    GridView<T_, Traits_> ColumnSelection<T_, Traits_>::operator[](size_t pos) {
        ASSERT(pos < indices.size(), "Column selection index out of bounds");
        const int c = indices[pos];
        ASSERT(c >= 0 && c < size.Width, "Selected column out of grid bounds");
        return GridView<T_, Traits_>(data + std::ptrdiff_t(c) * stride.Width, {1, size.Height}, stride, {origin.X + c, origin.Y});
    }

    template<class T_, class Traits_>
    GridView<const T_, Traits_> ColumnSelection<T_, Traits_>::operator[](size_t pos) const {
        ASSERT(pos < indices.size(), "Column selection index out of bounds");
        const int c = indices[pos];
        ASSERT(c >= 0 && c < size.Width, "Selected column out of grid bounds");
        return GridView<const T_, Traits_>(data + std::ptrdiff_t(c) * stride.Width, {1, size.Height}, stride, {origin.X + c, origin.Y});
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_>
    GridSelection<O_, OTraits_> GridSelection<T_, Traits_>::On(GridView<O_, OTraits_> target) const & {
        if(!points.IsEmpty()) {
            ASSERT(size == target.GetSize() || size == Geometry::Size(0, 0),
                   "Target grid dimensions must match selection grid dimensions");
            for(const auto &pt : points) {
                ASSERT(target.IsInside(pt), "Selected point out of target grid bounds");
                (void)pt;
            }
        }
        return GridSelection<O_, OTraits_>(target.GetData(), target.GetSize(), target.GetStride(), points.Duplicate());
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_>
    GridSelection<O_, OTraits_> GridSelection<T_, Traits_>::On(GridView<O_, OTraits_> target) && {
        if(!points.IsEmpty()) {
            ASSERT(size == target.GetSize() || size == Geometry::Size(0, 0),
                   "Target grid dimensions must match selection grid dimensions");
            for(const auto &pt : points) {
                ASSERT(target.IsInside(pt), "Selected point out of target grid bounds");
                (void)pt;
            }
        }
        return GridSelection<O_, OTraits_>(target.GetData(), target.GetSize(), target.GetStride(), std::move(points));
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_>
    RowSelection<O_, OTraits_> RowSelection<T_, Traits_>::On(GridView<O_, OTraits_> target) const & {
        if(!indices.empty()) {
            ASSERT(size.Height == target.GetHeight(), "Target grid height must match row selection height");
            for(int r : indices) {
                ASSERT(r >= 0 && r < target.GetHeight(), "Selected row out of target grid bounds");
                (void)r;
            }
        }
        return RowSelection<O_, OTraits_>(target.GetData(), target.GetSize(), target.GetStride(), target.GetOrigin(), indices);
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_>
    RowSelection<O_, OTraits_> RowSelection<T_, Traits_>::On(GridView<O_, OTraits_> target) && {
        if(!indices.empty()) {
            ASSERT(size.Height == target.GetHeight(), "Target grid height must match row selection height");
            for(int r : indices) {
                ASSERT(r >= 0 && r < target.GetHeight(), "Selected row out of target grid bounds");
                (void)r;
            }
        }
        return RowSelection<O_, OTraits_>(target.GetData(), target.GetSize(), target.GetStride(), target.GetOrigin(), std::move(indices));
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_>
    ColumnSelection<O_, OTraits_> ColumnSelection<T_, Traits_>::On(GridView<O_, OTraits_> target) const & {
        if(!indices.empty()) {
            ASSERT(size.Width == target.GetWidth(), "Target grid width must match column selection width");
            for(int c : indices) {
                ASSERT(c >= 0 && c < target.GetWidth(), "Selected column out of target grid bounds");
                (void)c;
            }
        }
        return ColumnSelection<O_, OTraits_>(target.GetData(), target.GetSize(), target.GetStride(), target.GetOrigin(), indices);
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_>
    ColumnSelection<O_, OTraits_> ColumnSelection<T_, Traits_>::On(GridView<O_, OTraits_> target) && {
        if(!indices.empty()) {
            ASSERT(size.Width == target.GetWidth(), "Target grid width must match column selection width");
            for(int c : indices) {
                ASSERT(c >= 0 && c < target.GetWidth(), "Selected column out of target grid bounds");
                (void)c;
            }
        }
        return ColumnSelection<O_, OTraits_>(target.GetData(), target.GetSize(), target.GetStride(), target.GetOrigin(), std::move(indices));
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>> &&
                              (!std::is_const_v<O_> || std::is_const_v<T_>), int>>
    void GridSelection<T_, Traits_>::Rebind(GridView<O_, OTraits_> target) {
        if(!points.IsEmpty()) {
            ASSERT(size == target.GetSize() || size == Geometry::Size(0, 0),
                   "Target grid dimensions must match selection grid dimensions");
            for(const auto &pt : points) {
                ASSERT(target.IsInside(pt), "Selected point out of target grid bounds");
                (void)pt;
            }
        }
        data = target.GetData();
        size = target.GetSize();
        stride = target.GetStride();
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>> &&
                              (!std::is_const_v<O_> || std::is_const_v<T_>), int>>
    void RowSelection<T_, Traits_>::Rebind(GridView<O_, OTraits_> target) {
        if(!indices.empty()) {
            ASSERT(size.Height == target.GetHeight(), "Target grid height must match row selection height");
            for(int r : indices) {
                ASSERT(r >= 0 && r < target.GetHeight(), "Selected row out of target grid bounds");
                (void)r;
            }
        }
        data = target.GetData();
        size = target.GetSize();
        stride = target.GetStride();
        origin = target.GetOrigin();
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>> &&
                              (!std::is_const_v<O_> || std::is_const_v<T_>), int>>
    void ColumnSelection<T_, Traits_>::Rebind(GridView<O_, OTraits_> target) {
        if(!indices.empty()) {
            ASSERT(size.Width == target.GetWidth(), "Target grid width must match column selection width");
            for(int c : indices) {
                ASSERT(c >= 0 && c < target.GetWidth(), "Selected column out of target grid bounds");
                (void)c;
            }
        }
        data = target.GetData();
        size = target.GetSize();
        stride = target.GetStride();
        origin = target.GetOrigin();
    }

    /// Returns a GridView translated by (x, y) cells using its stride and updating its origin.
    /// Caller must ensure the resulting view remains within the underlying buffer.
    template<class T_, class Traits_>
    GridView<T_, Traits_> Translate(GridView<T_, Traits_> view, int x, int y) {
        const auto stride = view.GetStride();
        const auto origin = view.GetOrigin();
        T_ *newData = view.GetData() ? (view.GetData() + std::ptrdiff_t(x) * stride.Width + std::ptrdiff_t(y) * stride.Height) : nullptr;
        return GridView<T_, Traits_>(newData, view.GetSize(), stride, {origin.X + x, origin.Y + y});
    }

    /// Returns a GridView translated by offset cells using its stride and updating its origin.
    /// Caller must ensure the resulting view remains within the underlying buffer.
    template<class T_, class Traits_>
    GridView<T_, Traits_> Translate(GridView<T_, Traits_> view, Geometry::Point offset) {
        return Translate(view, offset.X, offset.Y);
    }

    /// Returns a GridView translated by (x, y) cells and clipped to [0, parentSize).
    /// Useful for sliding-window scans stopping on `GetTotalSize() > 0` or `GetTotalSize() == initialSize`.
    template<class T_, class Traits_>
    GridView<T_, Traits_> Translate(GridView<T_, Traits_> view, int x, int y, Geometry::Size parentSize) {
        const auto stride = view.GetStride();
        const auto origin = view.GetOrigin();
        if(!view.GetData() || view.GetTotalSize() == 0) {
            return GridView<T_, Traits_>(nullptr, {0, 0}, stride, {origin.X + x, origin.Y + y});
        }

        const int x0 = std::max(0, origin.X + x);
        const int y0 = std::max(0, origin.Y + y);
        const int x1 = std::min(parentSize.Width, origin.X + x + view.GetWidth());
        const int y1 = std::min(parentSize.Height, origin.Y + y + view.GetHeight());
        if(x0 >= x1 || y0 >= y1) {
            return GridView<T_, Traits_>(nullptr, {0, 0}, stride, {x0, y0});
        }

        const int dataDx = x0 - origin.X;
        const int dataDy = y0 - origin.Y;
        T_ *newData = view.GetData() + std::ptrdiff_t(dataDx) * stride.Width + std::ptrdiff_t(dataDy) * stride.Height;
        return GridView<T_, Traits_>(newData, {x1 - x0, y1 - y0}, stride, {x0, y0});
    }

    /// Returns a GridView translated by offset cells and clipped to [0, parentSize).
    template<class T_, class Traits_>
    GridView<T_, Traits_> Translate(GridView<T_, Traits_> view, Geometry::Point offset, Geometry::Size parentSize) {
        return Translate(view, offset.X, offset.Y, parentSize);
    }

    /// Returns a GridView covering the overlapping region of two compatible GridViews.
    /// Returns an empty GridView if the views are empty, disjoint, or incompatible.
    /// Result element type is const if either input view is const; preserves left's traits.
    template<class T_, class Traits_, class O_, class OTraits_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>>, int> = 0>
    auto Intersect(GridView<T_, Traits_> left, GridView<O_, OTraits_> right) {
        using RawT = std::remove_const_t<T_>;
        using ResultT = std::conditional_t<std::is_const_v<T_> || std::is_const_v<O_>, const RawT, RawT>;

        if(left.GetTotalSize() == 0 || right.GetTotalSize() == 0 || !left.IsCompatible(right)) {
            return GridView<ResultT, Traits_>{};
        }

        const auto lOrigin = left.GetOrigin();
        const auto rOrigin = right.GetOrigin();
        const int x0 = std::max(lOrigin.X, rOrigin.X);
        const int y0 = std::max(lOrigin.Y, rOrigin.Y);
        const int x1 = std::min(lOrigin.X + left.GetWidth(), rOrigin.X + right.GetWidth());
        const int y1 = std::min(lOrigin.Y + left.GetHeight(), rOrigin.Y + right.GetHeight());
        if(x0 >= x1 || y0 >= y1) {
            return GridView<ResultT, Traits_>{};
        }

        const auto stride = left.GetStride();
        ResultT *resData = const_cast<ResultT *>(left.GetData()) +
                           std::ptrdiff_t(x0 - lOrigin.X) * stride.Width +
                           std::ptrdiff_t(y0 - lOrigin.Y) * stride.Height;
        return GridView<ResultT, Traits_>(resData, {x1 - x0, y1 - y0}, stride, {x0, y0});
    }

    /// Returns a GridSelection containing all cells of left that do not overlap with right.
    template<class T_, class Traits_, class O_, class OTraits_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>>, int> = 0>
    GridSelection<T_, Traits_> Difference(GridView<T_, Traits_> left, GridView<O_, OTraits_> right) {
        if(left.GetTotalSize() == 0 || right.GetTotalSize() == 0 || !left.IsCompatible(right)) {
            return GridSelection<T_, Traits_>(left);
        }

        const auto lOrigin = left.GetOrigin();
        const auto rOrigin = right.GetOrigin();
        const int x0 = std::max(lOrigin.X, rOrigin.X);
        const int y0 = std::max(lOrigin.Y, rOrigin.Y);
        const int x1 = std::min(lOrigin.X + left.GetWidth(), rOrigin.X + right.GetWidth());
        const int y1 = std::min(lOrigin.Y + left.GetHeight(), rOrigin.Y + right.GetHeight());
        if(x0 >= x1 || y0 >= y1) {
            return GridSelection<T_, Traits_>(left);
        }

        // Convert overlap bounds to left-local coordinates
        const int lx0 = x0 - lOrigin.X;
        const int ly0 = y0 - lOrigin.Y;
        const int lx1 = x1 - lOrigin.X;
        const int ly1 = y1 - lOrigin.Y;

        std::vector<Geometry::Point> pts;
        pts.reserve(left.GetTotalSize() - size_t(lx1 - lx0) * (ly1 - ly0));

        for(int y = 0; y < left.GetHeight(); ++y) {
            for(int x = 0; x < left.GetWidth(); ++x) {
                if(x < lx0 || x >= lx1 || y < ly0 || y >= ly1) {
                    pts.push_back({x, y});
                }
            }
        }
        return GridSelection<T_, Traits_>(left.GetData(), left.GetSize(), left.GetStride(), std::move(pts));
    }

    /// Returns a GridSelection containing the deduplicated union of cells from two compatible GridViews.
    /// Result element type is const if either view is const; preserves left's traits.
    template<class T_, class Traits_, class O_, class OTraits_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>>, int> = 0>
    auto Union(GridView<T_, Traits_> left, GridView<O_, OTraits_> right) {
        using RawT = std::remove_const_t<T_>;
        using ResultT = std::conditional_t<std::is_const_v<T_> || std::is_const_v<O_>, const RawT, RawT>;

        if(left.GetTotalSize() == 0) {
            return GridSelection<ResultT, Traits_>(GridView<ResultT, Traits_>(
                const_cast<ResultT *>(right.GetData()), right.GetSize(), right.GetStride(), right.GetOrigin()));
        }
        if(right.GetTotalSize() == 0) {
            return GridSelection<ResultT, Traits_>(GridView<ResultT, Traits_>(
                const_cast<ResultT *>(left.GetData()), left.GetSize(), left.GetStride(), left.GetOrigin()));
        }

        ASSERT(left.IsCompatible(right), "Cannot take union of incompatible GridViews");

        const auto stride = left.GetStride();
        const auto lOrigin = left.GetOrigin();
        const auto rOrigin = right.GetOrigin();
        const int minX = std::min(lOrigin.X, rOrigin.X);
        const int minY = std::min(lOrigin.Y, rOrigin.Y);
        const int maxX = std::max(lOrigin.X + left.GetWidth(), rOrigin.X + right.GetWidth());
        const int maxY = std::max(lOrigin.Y + left.GetHeight(), rOrigin.Y + right.GetHeight());

        ResultT *basePtr = const_cast<ResultT *>(left.GetData()) -
                           std::ptrdiff_t(lOrigin.X) * stride.Width -
                           std::ptrdiff_t(lOrigin.Y) * stride.Height;
        ResultT *resData = basePtr + std::ptrdiff_t(minX) * stride.Width + std::ptrdiff_t(minY) * stride.Height;
        const Geometry::Size resSize{maxX - minX, maxY - minY};

        const int lEndX = lOrigin.X + left.GetWidth();
        const int lEndY = lOrigin.Y + left.GetHeight();

        std::vector<Geometry::Point> pts;
        pts.reserve(left.GetTotalSize() + right.GetTotalSize());
        for(int y = 0; y < left.GetHeight(); ++y) {
            for(int x = 0; x < left.GetWidth(); ++x) {
                pts.push_back({lOrigin.X + x - minX, lOrigin.Y + y - minY});
            }
        }
        for(int y = 0; y < right.GetHeight(); ++y) {
            const int py = rOrigin.Y + y;
            for(int x = 0; x < right.GetWidth(); ++x) {
                const int px = rOrigin.X + x;
                if(px < lOrigin.X || px >= lEndX || py < lOrigin.Y || py >= lEndY) {
                    pts.push_back({px - minX, py - minY});
                }
            }
        }
        return GridSelection<ResultT, Traits_>(resData, resSize, stride, std::move(pts));
    }

}

#include "Grid.h"
