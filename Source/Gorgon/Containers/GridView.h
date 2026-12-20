#pragma once

#include "GridIterator.h"

#include "../Utils/Assert.h"
#include "../Geometry/Size.h"
#include "../Geometry/Point.h"
#include "../Geometry/Rectangle.h"

#include <cstddef>
#include <iterator>
#include <type_traits>

namespace Gorgon::Containers {
    template<class T_>
    class Grid;

    /**
     * GridView is a lightweight view of a 2D grid of values. It does not own the data,
     * but provides access to it in a 2D manner. GridView is used in all algorithms that
     * operate on a grid of values, and can be constructed from a Grid or from raw data.
     */
    template<class T_>
    class GridView {
    public:
        /// The type of the values in the grid.
        using ValueType = T_;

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
            operator typename GridView<const U_>::RowIterator() const {
                return typename GridView<const U_>::RowIterator(GridView<const U_>(grid), row);
            }

            /// Returns a GridView representing the current row by value.
            GridView operator*() const {
                ASSERT(row >= 0 && row < grid.size.Height, "Row index out of bounds");
                return {grid.data + row * grid.stride.Height, {grid.size.Width, 1}, grid.stride};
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
            operator typename GridView<const U_>::ColumnIterator() const {
                return typename GridView<const U_>::ColumnIterator(GridView<const U_>(grid), column);
            }

            /// Returns a GridView representing the current column by value.
            GridView operator*() const {
                ASSERT(column >= 0 && column < grid.size.Width, "Column index out of bounds");
                return {grid.data + column * grid.stride.Width, {1, grid.size.Height}, grid.stride};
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
                return {grid.data + row * grid.stride.Height, {grid.size.Width, 1}, grid.stride};
            }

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
                return {grid.data + column * grid.stride.Width, {1, grid.size.Height}, grid.stride};
            }

        private:
            GridView grid;
        };

        /// Default constructor. Creates an empty view with null data pointer.
        GridView() = default;

        /// Construct a GridView from raw data, size, and stride. If you have a Grid,
        /// use it directly or use Grid::Slice() to get a GridView of a sub-region.
        GridView(T_ *data, Geometry::Size size, Geometry::Size stride) :
            data(data),
            size(size),
            stride(stride)
        { }

        /// Allows grid view to be implicitly converted to a const view to be used in algorithms that do not modify the grid.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        operator GridView<const U_>() const {
            return GridView<const U_>(data, size, stride);
        }

        /// Swaps the contents of two grid views.
        void Swap(GridView<T_> &other) noexcept {
            using std::swap;

            swap(this->data, other.data);
            swap(this->size, other.size);
            swap(this->stride, other.stride);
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

        /// Returns the element at the given x and y coordinates. This function will return T_() if the given coordinates
        /// are out of bounds. Use operator() if you want to avoid bounds checking.
        T_ Get(int x, int y) const {
            if(x<0 || y<0 || x>=size.Width || y>=size.Height) {
                return T_();
            }

            return data[x * stride.Width + y * stride.Height];
        }

        /// Returns the element at the given x and y coordinates. This function will return T_() if the given coordinates
        /// are out of bounds. Use operator() if you want to avoid bounds checking.
        T_ Get(Geometry::Point p) const {
            return Get(p.X, p.Y);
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
        GridView<T_> Slice(Geometry::Rectangle rect) {
            ASSERT(rect.X >= 0 && rect.Y >= 0 && rect.Width >= 0 && rect.Height >= 0 &&
                   rect.X + rect.Width <= size.Width && rect.Y + rect.Height <= size.Height,
                   "Slice rectangle out of bounds");
            return {data + rect.X * stride.Width + rect.Y * stride.Height, {rect.Width, rect.Height}, stride};
        }

        /// Returns a view of a sub-region of this view. The returned view does not own the data.
        GridView<T_> Slice(int x, int y, int width, int height) {
            return Slice({x, y, width, height});
        }

        /// Returns a const view of a sub-region of this view. The returned view does not own the data.
        GridView<const T_> Slice(Geometry::Rectangle rect) const {
            ASSERT(rect.X >= 0 && rect.Y >= 0 && rect.Width >= 0 && rect.Height >= 0 &&
                   rect.X + rect.Width <= size.Width && rect.Y + rect.Height <= size.Height,
                   "Slice rectangle out of bounds");
            return {data + rect.X * stride.Width + rect.Y * stride.Height, {rect.Width, rect.Height}, stride};
        }

        /// Returns a const view of a sub-region of this view. The returned view does not own the data.
        GridView<const T_> Slice(int x, int y, int width, int height) const {
            return Slice({x, y, width, height});
        }

        /// Returns a view of the given row of this view.
        GridView<T_> GetRow(int row) {
            ASSERT(row >= 0 && row < size.Height, "Row index out of bounds");
            return {data + row * stride.Height, {size.Width, 1}, stride};
        }

        /// Returns a const view of the given row of this view.
        GridView<const T_> GetRow(int row) const {
            ASSERT(row >= 0 && row < size.Height, "Row index out of bounds");
            return {data + row * stride.Height, {size.Width, 1}, stride};
        }

        /// Returns a view of the given column of this view.
        GridView<T_> GetColumn(int column) {
            ASSERT(column >= 0 && column < size.Width, "Column index out of bounds");
            return {data + column * stride.Width, {1, size.Height}, stride};
        }

        /// Returns a const view of the given column of this view.
        GridView<const T_> GetColumn(int column) const {
            ASSERT(column >= 0 && column < size.Width, "Column index out of bounds");
            return {data + column * stride.Width, {1, size.Height}, stride};
        }

        /// Materializes this view into a new owning Grid by copying all elements in row-major order.
        Grid<std::remove_const_t<T_>> ToGrid() const;

        /// Returns a range for iterating over all rows as GridView values: `for(auto row : view.Rows())`.
        RowRange Rows() {
            return RowRange(*this);
        }

        /// Returns a range for iterating over all rows as const GridView values: `for(auto row : view.Rows())`.
        typename GridView<const T_>::RowRange Rows() const {
            return typename GridView<const T_>::RowRange(GridView<const T_>(data, size, stride));
        }

        /// Returns a range for iterating over all columns as GridView values: `for(auto col : view.Columns())`.
        ColumnRange Columns() {
            return ColumnRange(*this);
        }

        /// Returns a range for iterating over all columns as const GridView values: `for(auto col : view.Columns())`.
        typename GridView<const T_>::ColumnRange Columns() const {
            return typename GridView<const T_>::ColumnRange(GridView<const T_>(data, size, stride));
        }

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
    };

    /// Swaps the contents of two grid views.
    template<class T_>
    void swap(GridView<T_> &a, GridView<T_> &b) noexcept {
        a.Swap(b);
    }

}

#include "Grid.h"
