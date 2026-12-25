#pragma once

#include "GridIterator.h"
#include "GridSelection.h"

#include "../Utils/Assert.h"
#include "../Geometry/Size.h"
#include "../Geometry/Point.h"
#include "../Geometry/Rectangle.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <type_traits>
#include <utility>
#include <vector>

namespace Gorgon::Containers {
    template<class T_>
    class Grid;

    /// @cond INTERNAL
    namespace internal {
        /// Detects whether two types support `a == b` convertible to bool.
        template<class A_, class B_, class = void>
        struct IsEqualityComparable : std::false_type {};

        template<class A_, class B_>
        struct IsEqualityComparable<A_, B_, std::void_t<decltype(static_cast<bool>(std::declval<const A_ &>() == std::declval<const B_ &>()))>>
            : std::true_type {};

        /// Extracts the return type and validity of a cell converter callable.
        /// Priority order: (Geometry::Point, const RawSrc&), (int, int, const RawSrc&), (const RawSrc&).
        template<class Conv_, class RawSrc_,
                 bool TakesPoint_ = std::is_invocable_v<Conv_ &, Geometry::Point, const RawSrc_ &>,
                 bool TakesXY_    = std::is_invocable_v<Conv_ &, int, int, const RawSrc_ &>,
                 bool TakesVal_   = std::is_invocable_v<Conv_ &, const RawSrc_ &>>
        struct CellConverterTraitsImpl {
            using ReturnType = void;
            static constexpr bool IsValid = false;
        };

        template<class Conv_, class RawSrc_, bool TakesXY_, bool TakesVal_>
        struct CellConverterTraitsImpl<Conv_, RawSrc_, true, TakesXY_, TakesVal_> {
            using ReturnType = std::invoke_result_t<Conv_ &, Geometry::Point, const RawSrc_ &>;
            static constexpr bool IsValid = !std::is_void_v<ReturnType>;
        };

        template<class Conv_, class RawSrc_, bool TakesVal_>
        struct CellConverterTraitsImpl<Conv_, RawSrc_, false, true, TakesVal_> {
            using ReturnType = std::invoke_result_t<Conv_ &, int, int, const RawSrc_ &>;
            static constexpr bool IsValid = !std::is_void_v<ReturnType>;
        };

        template<class Conv_, class RawSrc_>
        struct CellConverterTraitsImpl<Conv_, RawSrc_, false, false, true> {
            using ReturnType = std::invoke_result_t<Conv_ &, const RawSrc_ &>;
            static constexpr bool IsValid = !std::is_void_v<ReturnType>;
        };

        template<class Conv_, class SrcT_>
        using CellConverterTraits = CellConverterTraitsImpl<std::remove_reference_t<Conv_>, std::remove_const_t<SrcT_>>;

        /// True when conv can convert SrcT_ to a value assignable to DstT_&.
        template<class Conv_, class SrcT_, class DstT_, bool Valid_ = CellConverterTraits<Conv_, SrcT_>::IsValid>
        struct IsCellConverterTo : std::false_type {};

        template<class Conv_, class SrcT_, class DstT_>
        struct IsCellConverterTo<Conv_, SrcT_, DstT_, true>
            : std::is_assignable<DstT_ &, typename CellConverterTraits<Conv_, SrcT_>::ReturnType> {};

        /// True when conv can convert SrcT_ to a value used to construct DstT_.
        template<class Conv_, class SrcT_, class DstT_, bool Valid_ = CellConverterTraits<Conv_, SrcT_>::IsValid>
        struct IsCellConstructibleConverterTo : std::false_type {};

        template<class Conv_, class SrcT_, class DstT_>
        struct IsCellConstructibleConverterTo<Conv_, SrcT_, DstT_, true>
            : std::is_constructible<DstT_, typename CellConverterTraits<Conv_, SrcT_>::ReturnType> {};

        /// Invokes a cell converter callable with the highest-priority supported signature.
        template<class Conv_, class RawSrc_>
        decltype(auto) InvokeCellConverter(Conv_ &conv, Geometry::Point srcPos, const RawSrc_ &val) {
            if constexpr (std::is_invocable_v<Conv_ &, Geometry::Point, const RawSrc_ &>) {
                return conv(srcPos, val);
            }
            else if constexpr (std::is_invocable_v<Conv_ &, int, int, const RawSrc_ &>) {
                return conv(srcPos.X, srcPos.Y, val);
            }
            else {
                return conv(val);
            }
        }

        /// Result of resolving the relative 2D offset between two GridViews sharing a stride lattice.
        struct GridViewRelativeOffset {
            bool valid = false;
            bool overlaps = false;
            int dx = 0;
            int dy = 0;
        };

        /// Resolves (dx, dy) of view B relative to view A on a shared row-major or column-major stride lattice.
        /// Uses uintptr_t arithmetic to avoid UB on unrelated buffers.
        template<class T_, class O_>
        GridViewRelativeOffset ResolveGridViewOverlap(const T_ *dataA, Geometry::Size sizeA,
                                                      const O_ *dataB, Geometry::Size sizeB,
                                                      Geometry::Size stride) {
            using RawT = std::remove_const_t<T_>;
            if(!dataA || !dataB) {
                return {};
            }

            const std::uintptr_t addrA = reinterpret_cast<std::uintptr_t>(dataA);
            const std::uintptr_t addrB = reinterpret_cast<std::uintptr_t>(dataB);
            const std::uintptr_t byteDiff = (addrB >= addrA) ? (addrB - addrA) : (addrA - addrB);
            if(byteDiff % sizeof(RawT) != 0) {
                return {};
            }

            const std::ptrdiff_t mag = static_cast<std::ptrdiff_t>(byteDiff / sizeof(RawT));
            const std::ptrdiff_t diff = (addrB >= addrA) ? mag : -mag;

            const std::ptrdiff_t sx = stride.Width;
            const std::ptrdiff_t sy = stride.Height;

            auto checkCandidate = [&](std::ptrdiff_t dx, std::ptrdiff_t dy) -> bool {
                return dx > -static_cast<std::ptrdiff_t>(sizeB.Width) &&
                       dx < static_cast<std::ptrdiff_t>(sizeA.Width) &&
                       dy > -static_cast<std::ptrdiff_t>(sizeB.Height) &&
                       dy < static_cast<std::ptrdiff_t>(sizeA.Height);
            };

            if(sx > 0 && sy >= sx && sy % sx == 0) {
                // Row-major (or standard sliced) layout
                if(diff % sx != 0) {
                    return {};
                }
                const std::ptrdiff_t linear = diff / sx;
                const std::ptrdiff_t majorDim = sy / sx;
                std::ptrdiff_t q = linear / majorDim;
                std::ptrdiff_t r = linear % majorDim;
                if(r < 0) {
                    r += majorDim;
                    --q;
                }
                if(checkCandidate(r, q)) {
                    return {true, true, int(r), int(q)};
                }
                if(checkCandidate(r - majorDim, q + 1)) {
                    return {true, true, int(r - majorDim), int(q + 1)};
                }
                return {true, false, 0, 0};
            }

            if(sy > 0 && sx >= sy && sx % sy == 0) {
                // Column-major / transposed layout
                if(diff % sy != 0) {
                    return {};
                }
                const std::ptrdiff_t linear = diff / sy;
                const std::ptrdiff_t majorDim = sx / sy;
                std::ptrdiff_t q = linear / majorDim;
                std::ptrdiff_t r = linear % majorDim;
                if(r < 0) {
                    r += majorDim;
                    --q;
                }
                if(checkCandidate(q, r)) {
                    return {true, true, int(q), int(r)};
                }
                if(checkCandidate(q + 1, r - majorDim)) {
                    return {true, true, int(q + 1), int(r - majorDim)};
                }
                return {true, false, 0, 0};
            }

            return {};
        }

        /// Decomposes a non-negative element delta into non-negative (dx, dy) on a shared stride lattice.
        inline bool DecomposeNonNegativeOffset(std::ptrdiff_t diff, Geometry::Size stride, int &dx, int &dy) {
            const std::ptrdiff_t sx = stride.Width;
            const std::ptrdiff_t sy = stride.Height;

            if(sx > 0 && sy >= sx && sy % sx == 0) {
                if(diff % sx != 0) {
                    return false;
                }
                const std::ptrdiff_t linear = diff / sx;
                const std::ptrdiff_t majorDim = sy / sx;
                dx = int(linear % majorDim);
                dy = int(linear / majorDim);
                return true;
            }

            if(sy > 0 && sx >= sy && sx % sy == 0) {
                if(diff % sy != 0) {
                    return false;
                }
                const std::ptrdiff_t linear = diff / sy;
                const std::ptrdiff_t majorDim = sx / sy;
                dy = int(linear % majorDim);
                dx = int(linear / majorDim);
                return true;
            }

            return false;
        }
    }
    /// @endcond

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

            /// Randomly shuffles entire rows in place using the given RNG.
            template<class URBG_, class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
            void Shuffle(URBG_ &&rng) const;

            /// Randomly shuffles entire rows in place using the default RNG.
            template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
            void Shuffle() const;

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

            /// Randomly shuffles entire columns in place using the given RNG.
            template<class URBG_, class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
            void Shuffle(URBG_ &&rng) const;

            /// Randomly shuffles entire columns in place using the default RNG.
            template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
            void Shuffle() const;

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

        /// Returns the element at the given x and y coordinates. This function will return defaultValue if the given coordinates
        /// are out of bounds. Use operator() if you want to avoid bounds checking.
        std::remove_const_t<T_> Get(int x, int y, const std::remove_const_t<T_> &defaultValue = std::remove_const_t<T_>{}) const {
            if(x<0 || y<0 || x>=size.Width || y>=size.Height) {
                return defaultValue;
            }

            return data[x * stride.Width + y * stride.Height];
        }

        /// Returns the element at the given x and y coordinates. This function will return defaultValue if the given coordinates
        /// are out of bounds. Use operator() if you want to avoid bounds checking.
        std::remove_const_t<T_> Get(Geometry::Point p, const std::remove_const_t<T_> &defaultValue = std::remove_const_t<T_>{}) const {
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

        /// Returns true if this view and other have the same underlying value type, stride,
        /// and stride-lattice / channel alignment (so they can be combined with Intersect,
        /// Union, or Difference). Note that GridView does not track allocation bounds, so
        /// callers must still ensure both views actually reference the same backing buffer.
        template<class O_>
        bool IsCompatible(const GridView<O_> &other) const {
            if constexpr (!std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>>) {
                return false;
            }
            else {
                if(!data || !other.GetData() || stride != other.GetStride()) {
                    return false;
                }
                return internal::ResolveGridViewOverlap(data, size, other.GetData(), other.GetSize(), stride).valid;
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

        /// Copies elements from source into this view placed so source's top-left lands at destination.
        /// Portions falling outside either view are clipped. Safe for overlapping regions of the same buffer.
        template<class O_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> &&
                                  std::is_assignable_v<std::remove_const_t<U_> &, const O_ &>, int> = 0>
        void CopyFrom(GridView<O_> source, Geometry::Point destination = {0, 0}) {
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
                    std::vector<RawT> temp;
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
        template<class O_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> &&
                                  std::is_assignable_v<std::remove_const_t<U_> &, const O_ &>, int> = 0>
        void CopyFrom(GridView<O_> source, int x, int y) {
            CopyFrom(source, Geometry::Point{x, y});
        }

        /// Copies elements from a Grid into this view placed so source's top-left lands at destination.
        /// Portions falling outside either grid are clipped. Safe for overlapping regions of the same buffer.
        template<class O_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> &&
                                  std::is_assignable_v<std::remove_const_t<U_> &, const O_ &>, int> = 0>
        void CopyFrom(const Grid<O_> &source, Geometry::Point destination = {0, 0});

        /// Copies elements from a Grid into this view placed so source's top-left lands at (x, y).
        /// Portions falling outside either grid are clipped. Safe for overlapping regions of the same buffer.
        template<class O_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> &&
                                  std::is_assignable_v<std::remove_const_t<U_> &, const O_ &>, int> = 0>
        void CopyFrom(const Grid<O_> &source, int x, int y);

        /// Copies and converts elements from source into this view placed so source's top-left lands at destination.
        /// Supports converters taking `(Geometry::Point srcPos, const O_&)`, `(int x, int y, const O_&)`, or `(const O_&)`.
        template<class O_, class Conv_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> &&
                                  internal::IsCellConverterTo<Conv_, O_, std::remove_const_t<U_>>::value, int> = 0>
        void CopyFrom(GridView<O_> source, Geometry::Point destination, Conv_ &&conv) {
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
                    std::vector<RawT> temp;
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
        template<class O_, class Conv_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> &&
                                  internal::IsCellConverterTo<Conv_, O_, std::remove_const_t<U_>>::value, int> = 0>
        void CopyFrom(GridView<O_> source, Conv_ &&conv) {
            CopyFrom(source, Geometry::Point{0, 0}, std::forward<Conv_>(conv));
        }

        /// Copies and converts elements from source into this view placed so source's top-left lands at (x, y).
        /// Supports converters taking `(Geometry::Point srcPos, const O_&)`, `(int x, int y, const O_&)`, or `(const O_&)`.
        template<class O_, class Conv_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> &&
                                  internal::IsCellConverterTo<Conv_, O_, std::remove_const_t<U_>>::value, int> = 0>
        void CopyFrom(GridView<O_> source, int x, int y, Conv_ &&conv) {
            CopyFrom(source, Geometry::Point{x, y}, std::forward<Conv_>(conv));
        }

        /// Copies and converts elements from a Grid into this view placed at (0, 0).
        template<class O_, class Conv_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> &&
                                  internal::IsCellConverterTo<Conv_, O_, std::remove_const_t<U_>>::value, int> = 0>
        void CopyFrom(const Grid<O_> &source, Conv_ &&conv);

        /// Copies and converts elements from a Grid into this view placed so source's top-left lands at destination.
        template<class O_, class Conv_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> &&
                                  internal::IsCellConverterTo<Conv_, O_, std::remove_const_t<U_>>::value, int> = 0>
        void CopyFrom(const Grid<O_> &source, Geometry::Point destination, Conv_ &&conv);

        /// Copies and converts elements from a Grid into this view placed so source's top-left lands at (x, y).
        template<class O_, class Conv_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> &&
                                  internal::IsCellConverterTo<Conv_, O_, std::remove_const_t<U_>>::value, int> = 0>
        void CopyFrom(const Grid<O_> &source, int x, int y, Conv_ &&conv);

        /// Compares two grid views for size and element-wise equality.
        template<class O_, std::enable_if_t<internal::IsEqualityComparable<T_, O_>::value, int> = 0>
        bool operator==(const GridView<O_> &other) const {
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
        template<class O_, std::enable_if_t<internal::IsEqualityComparable<T_, O_>::value, int> = 0>
        bool operator!=(const GridView<O_> &other) const {
            return !(*this == other);
        }

        /// Returns an O(1) zero-copy transposed view swapping X and Y axes and strides.
        GridView<T_> TransposedView() {
            return {data, {size.Height, size.Width}, {stride.Height, stride.Width}};
        }

        /// Returns an O(1) zero-copy const transposed view swapping X and Y axes and strides.
        GridView<const T_> TransposedView() const {
            return {data, {size.Height, size.Width}, {stride.Height, stride.Width}};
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
        GridSelection<T_> ToSelection() {
            return GridSelection<T_>(*this);
        }

        /// Converts this view into a const GridSelection containing all cells in row-major order.
        /// Note: GridSelection is heavier in memory and slower than GridView.
        GridSelection<const T_> ToSelection() const {
            return GridSelection<const T_>(GridView<const T_>(data, size, stride));
        }

        /// Returns a GridSelection containing the valid in-bounds neighbors of p in row-major order.
        /// Note: GridSelection is heavier in memory and slower than GridView.
        GridSelection<T_> Neighbors(Geometry::Point p, Connectivity connectivity = Connectivity::Four) {
            std::vector<Geometry::Point> pts;
            pts.reserve(connectivity == Connectivity::Eight ? 8 : 4);
            for(int dy = -1; dy <= 1; ++dy) {
                for(int dx = -1; dx <= 1; ++dx) {
                    if(dx == 0 && dy == 0) {
                        continue;
                    }
                    if(connectivity == Connectivity::Four && dx != 0 && dy != 0) {
                        continue;
                    }
                    const Geometry::Point np{p.X + dx, p.Y + dy};
                    if(IsInside(np)) {
                        pts.push_back(np);
                    }
                }
            }
            return GridSelection<T_>(data, size, stride, std::move(pts));
        }

        /// Returns a GridSelection containing the valid in-bounds neighbors of (x, y) in row-major order.
        GridSelection<T_> Neighbors(int x, int y, Connectivity connectivity = Connectivity::Four) {
            return Neighbors(Geometry::Point{x, y}, connectivity);
        }

        /// Returns a const GridSelection containing the valid in-bounds neighbors of p in row-major order.
        /// Note: GridSelection is heavier in memory and slower than GridView.
        GridSelection<const T_> Neighbors(Geometry::Point p, Connectivity connectivity = Connectivity::Four) const {
            std::vector<Geometry::Point> pts;
            pts.reserve(connectivity == Connectivity::Eight ? 8 : 4);
            for(int dy = -1; dy <= 1; ++dy) {
                for(int dx = -1; dx <= 1; ++dx) {
                    if(dx == 0 && dy == 0) {
                        continue;
                    }
                    if(connectivity == Connectivity::Four && dx != 0 && dy != 0) {
                        continue;
                    }
                    const Geometry::Point np{p.X + dx, p.Y + dy};
                    if(IsInside(np)) {
                        pts.push_back(np);
                    }
                }
            }
            return GridSelection<const T_>(data, size, stride, std::move(pts));
        }

        /// Returns a const GridSelection containing the valid in-bounds neighbors of (x, y) in row-major order.
        GridSelection<const T_> Neighbors(int x, int y, Connectivity connectivity = Connectivity::Four) const {
            return Neighbors(Geometry::Point{x, y}, connectivity);
        }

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

        /// Calls fn for every element in this view. Supports `(Point, T&)`, `(int x, int y, T&)`, or `(T&)`.
        template<class Fn_>
        void ForEach(Fn_ &&fn);

        /// Calls fn for every element in this const view.
        template<class Fn_>
        void ForEach(Fn_ &&fn) const;

        /// Randomly shuffles all elements in this view using the given RNG.
        template<class URBG_, class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void Shuffle(URBG_ &&rng);

        /// Randomly shuffles all elements in this view using the default RNG.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void Shuffle();

        /// Returns indices of all rows matching the given view predicate, cell predicate, or value.
        template<class... Args_>
        std::vector<int> FindRows(Args_ &&...args) const;

        /// Returns indices of all columns matching the given view predicate, cell predicate, or value.
        template<class... Args_>
        std::vector<int> FindColumns(Args_ &&...args) const;

        /// Fills this view randomly using a generator, range, or choice vector.
        template<class... Args_, class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void RandomFill(Args_ &&...args);

        /// Fills this view by sampling uniformly from an initializer list using the given RNG.
        template<class URBG_, class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void RandomFill(std::initializer_list<std::remove_const_t<T_>> choices, URBG_ &&rng);

        /// Fills this view by sampling uniformly from an initializer list using the default RNG.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void RandomFill(std::initializer_list<std::remove_const_t<T_>> choices);

        /// Finds the connected region containing the start cell using iterative BFS.
        template<class... Args_>
        GridSelection<T_> FloodFind(Args_ &&...args);

        /// Finds the connected region containing the start cell as a const GridSelection.
        template<class... Args_>
        GridSelection<const T_> FloodFind(Args_ &&...args) const;

        /// Flood-fills the connected region containing the start cell and returns the filled count.
        template<class... Args_, class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        size_t FloodFill(Args_ &&...args);

        /// Shifts all elements upward by amount rows, filling vacated bottom rows with fillValue.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void ShiftUp(int amount = 1, const std::remove_const_t<U_> &fillValue = std::remove_const_t<U_>{});

        /// Shifts all elements downward by amount rows, filling vacated top rows with fillValue.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void ShiftDown(int amount = 1, const std::remove_const_t<U_> &fillValue = std::remove_const_t<U_>{});

        /// Shifts all elements leftward by amount columns, filling vacated right columns with fillValue.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void ShiftLeft(int amount = 1, const std::remove_const_t<U_> &fillValue = std::remove_const_t<U_>{});

        /// Shifts all elements rightward by amount columns, filling vacated left columns with fillValue.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void ShiftRight(int amount = 1, const std::remove_const_t<U_> &fillValue = std::remove_const_t<U_>{});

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
                                const std::remove_const_t<U_> &fillValue = std::remove_const_t<U_>{});

        /// Removes multiple rows in a single pass and shifts remaining rows (Up or Down).
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void RemoveRowsWithShift(std::vector<int> rows, ShiftDirection shift = ShiftDirection::Down,
                                 const std::remove_const_t<U_> &fillValue = std::remove_const_t<U_>{});

        /// Removes a single column and shifts remaining columns in the given direction (Left or Right).
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void RemoveColumnWithShift(int column, ShiftDirection shift = ShiftDirection::Left,
                                   const std::remove_const_t<U_> &fillValue = std::remove_const_t<U_>{});

        /// Removes multiple columns in a single pass and shifts remaining columns (Left or Right).
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void RemoveColumnsWithShift(std::vector<int> columns, ShiftDirection shift = ShiftDirection::Left,
                                    const std::remove_const_t<U_> &fillValue = std::remove_const_t<U_>{});

        /// Removes cells matching a selection, predicate, or value and shifts remaining cells.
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
    };

    /// Swaps the contents of two grid views.
    template<class T_>
    void swap(GridView<T_> &a, GridView<T_> &b) noexcept {
        a.Swap(b);
    }

    template<class T_>
    GridSelection<T_>::GridSelection(const GridView<T_> &view, Geometry::PointList<Geometry::Point> points) :
        data(const_cast<T_ *>(view.GetData())),
        size(view.GetSize()),
        stride(view.GetStride()),
        points(std::move(points))
    { }

    template<class T_>
    GridSelection<T_>::GridSelection(const GridView<T_> &view) :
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

    /// Returns a GridView translated by (x, y) cells using its stride.
    /// Caller must ensure the resulting view remains within the underlying buffer.
    template<class T_>
    GridView<T_> Translate(GridView<T_> view, int x, int y) {
        const auto stride = view.GetStride();
        return GridView<T_>(view.GetData() + x * stride.Width + y * stride.Height, view.GetSize(), stride);
    }

    /// Returns a GridView translated by offset cells using its stride.
    /// Caller must ensure the resulting view remains within the underlying buffer.
    template<class T_>
    GridView<T_> Translate(GridView<T_> view, Geometry::Point offset) {
        return Translate(view, offset.X, offset.Y);
    }

    /// Returns a GridView covering the overlapping region of two GridViews sharing the same buffer and stride.
    /// Returns an empty GridView if the views are empty, disjoint, or incompatible.
    /// Result element type is const if either input view is const.
    template<class T_, class O_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>>, int> = 0>
    auto Intersect(GridView<T_> left, GridView<O_> right) {
        using RawT = std::remove_const_t<T_>;
        using ResultT = std::conditional_t<std::is_const_v<T_> || std::is_const_v<O_>, const RawT, RawT>;

        if(left.GetTotalSize() == 0 || right.GetTotalSize() == 0 || left.GetStride() != right.GetStride()) {
            return GridView<ResultT>{};
        }

        const auto rel = internal::ResolveGridViewOverlap(
            left.GetData(), left.GetSize(), right.GetData(), right.GetSize(), left.GetStride());
        if(!rel.valid || !rel.overlaps) {
            return GridView<ResultT>{};
        }

        const int x0 = std::max(0, rel.dx);
        const int y0 = std::max(0, rel.dy);
        const int x1 = std::min(left.GetWidth(), rel.dx + right.GetWidth());
        const int y1 = std::min(left.GetHeight(), rel.dy + right.GetHeight());
        if(x0 >= x1 || y0 >= y1) {
            return GridView<ResultT>{};
        }

        const auto stride = left.GetStride();
        ResultT *resData = const_cast<ResultT *>(left.GetData()) + x0 * stride.Width + y0 * stride.Height;
        return GridView<ResultT>(resData, {x1 - x0, y1 - y0}, stride);
    }

    /// Returns a GridSelection containing all cells of left that do not overlap with right.
    /// Both views must share the same stride lattice when non-empty.
    template<class T_, class O_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>>, int> = 0>
    GridSelection<T_> Difference(GridView<T_> left, GridView<O_> right) {
        if(left.GetTotalSize() == 0 || right.GetTotalSize() == 0) {
            return GridSelection<T_>(left);
        }

        if(left.GetStride() != right.GetStride()) {
            return GridSelection<T_>(left);
        }

        const auto rel = internal::ResolveGridViewOverlap(
            left.GetData(), left.GetSize(), right.GetData(), right.GetSize(), left.GetStride());
        if(!rel.valid || !rel.overlaps) {
            return GridSelection<T_>(left);
        }

        const int x0 = std::max(0, rel.dx);
        const int y0 = std::max(0, rel.dy);
        const int x1 = std::min(left.GetWidth(), rel.dx + right.GetWidth());
        const int y1 = std::min(left.GetHeight(), rel.dy + right.GetHeight());

        std::vector<Geometry::Point> pts;
        const int overlapW = std::max(0, x1 - x0);
        const int overlapH = std::max(0, y1 - y0);
        pts.reserve(left.GetTotalSize() - size_t(overlapW) * overlapH);

        for(int y = 0; y < left.GetHeight(); ++y) {
            for(int x = 0; x < left.GetWidth(); ++x) {
                if(x < x0 || x >= x1 || y < y0 || y >= y1) {
                    pts.push_back({x, y});
                }
            }
        }
        return GridSelection<T_>(left.GetData(), left.GetSize(), left.GetStride(), std::move(pts));
    }

    /// Returns a GridSelection containing the deduplicated union of cells from two GridViews
    /// sharing the same buffer and stride lattice. Result element type is const if either view is const.
    template<class T_, class O_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>>, int> = 0>
    auto Union(GridView<T_> left, GridView<O_> right) {
        using RawT = std::remove_const_t<T_>;
        using ResultT = std::conditional_t<std::is_const_v<T_> || std::is_const_v<O_>, const RawT, RawT>;

        if(left.GetTotalSize() == 0) {
            return GridSelection<ResultT>(GridView<ResultT>(const_cast<ResultT *>(right.GetData()), right.GetSize(), right.GetStride()));
        }
        if(right.GetTotalSize() == 0) {
            return GridSelection<ResultT>(GridView<ResultT>(const_cast<ResultT *>(left.GetData()), left.GetSize(), left.GetStride()));
        }

        ASSERT(left.GetStride() == right.GetStride(), "Cannot take union of GridViews with different strides");

        const auto stride = left.GetStride();
        const auto rel = internal::ResolveGridViewOverlap(
            left.GetData(), left.GetSize(), right.GetData(), right.GetSize(), stride);
        ASSERT(rel.valid, "Cannot take union of GridViews from incompatible buffers or channels");

        if(rel.overlaps) {
            const int minX = std::min(0, rel.dx);
            const int minY = std::min(0, rel.dy);
            const int maxX = std::max(left.GetWidth(), rel.dx + right.GetWidth());
            const int maxY = std::max(left.GetHeight(), rel.dy + right.GetHeight());

            ResultT *resData = const_cast<ResultT *>(left.GetData()) + minX * stride.Width + minY * stride.Height;
            const Geometry::Size resSize{maxX - minX, maxY - minY};

            std::vector<Geometry::Point> pts;
            pts.reserve(left.GetTotalSize() + right.GetTotalSize());
            for(int y = 0; y < left.GetHeight(); ++y) {
                for(int x = 0; x < left.GetWidth(); ++x) {
                    pts.push_back({x - minX, y - minY});
                }
            }
            for(int y = 0; y < right.GetHeight(); ++y) {
                const int lx = rel.dx;
                const int ly = rel.dy + y;
                for(int x = 0; x < right.GetWidth(); ++x) {
                    const int px = lx + x;
                    if(px < 0 || px >= left.GetWidth() || ly < 0 || ly >= left.GetHeight()) {
                        pts.push_back({px - minX, ly - minY});
                    }
                }
            }
            return GridSelection<ResultT>(resData, resSize, stride, std::move(pts));
        }

        // Disjoint views on the same stride lattice: anchor at the lower address to avoid negative offsets
        const std::uintptr_t addrL = reinterpret_cast<std::uintptr_t>(left.GetData());
        const std::uintptr_t addrR = reinterpret_cast<std::uintptr_t>(right.GetData());
        const bool leftFirst = addrL <= addrR;
        const std::ptrdiff_t diff = static_cast<std::ptrdiff_t>((leftFirst ? (addrR - addrL) : (addrL - addrR)) / sizeof(RawT));
        int ox = 0;
        int oy = 0;
        const bool ok = internal::DecomposeNonNegativeOffset(diff, stride, ox, oy);
        ASSERT(ok, "Cannot decompose offset between disjoint GridViews");
        (void)ok;

        ResultT *resData = const_cast<ResultT *>(leftFirst ? left.GetData() : right.GetData());
        const int leftOffX = leftFirst ? 0 : ox;
        const int leftOffY = leftFirst ? 0 : oy;
        const int rightOffX = leftFirst ? ox : 0;
        const int rightOffY = leftFirst ? oy : 0;
        const Geometry::Size resSize{
            std::max(leftOffX + left.GetWidth(), rightOffX + right.GetWidth()),
            std::max(leftOffY + left.GetHeight(), rightOffY + right.GetHeight())
        };

        std::vector<Geometry::Point> pts;
        pts.reserve(left.GetTotalSize() + right.GetTotalSize());
        for(int y = 0; y < left.GetHeight(); ++y) {
            for(int x = 0; x < left.GetWidth(); ++x) {
                pts.push_back({leftOffX + x, leftOffY + y});
            }
        }
        for(int y = 0; y < right.GetHeight(); ++y) {
            for(int x = 0; x < right.GetWidth(); ++x) {
                pts.push_back({rightOffX + x, rightOffY + y});
            }
        }
        return GridSelection<ResultT>(resData, resSize, stride, std::move(pts));
    }

}

#include "Grid.h"
