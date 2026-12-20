#pragma once

#include "GridIterator.h"
#include "GridView.h"

#include "../Geometry/Size.h"
#include "../Geometry/Rectangle.h"

#include <initializer_list>
#include <vector>


namespace Gorgon::Containers {


    /**
     * Grid is a 2D grid of values. It owns the data and provides access to it in a 2D manner.
     * It can be used to store a tile grid, a terrain map, or even a bitmap. However, for bitmaps
     * it is recommended to use Containers::Image instead.
     *
     * GridViews created from a Grid will be invalidated if the Grid is resized or destroyed. 
     */
    template<class T_>
    class Grid {
    public:
        /// The type of the values in the grid.
        using ValueType = T_;

        /// The type of the view of the grid.
        using ViewType = GridView<T_>;
        /// The type of the view of the grid.
        using ConstViewType = GridView<const T_>;

        /// Default constructor. Creates an empty grid.
        Grid() = default;

        /// Construct a Grid with the given size. The grid is initialized with default values.
        explicit Grid(Geometry::Size size, T_ defaultValue = T_()) :
            data(size.Width * size.Height, defaultValue),
            size(size)
        { }

        /// Construct a Grid with the given size. The grid is initialized with default values.
        explicit Grid(int width, int height, T_ defaultValue = T_()) :
            data(width * height, defaultValue),
            size(width, height)
        { }

        /// Construct a Grid from an initializer list. The grid is initialized with the values in the list.
        Grid(const std::initializer_list<std::initializer_list<T_>> &list) {
            size.Height = int(list.size());
            if(size.Height == 0) {
                size.Width = 0;
                return;
            }
            size.Width = static_cast<int>(list.begin()->size());

            data.reserve(size.Width * size.Height);

            for(auto &row : list) {
                if(static_cast<int>(row.size()) != size.Width) {
                    throw std::invalid_argument("All rows in the initializer list must have the same number of elements");
                }

                data.insert(data.end(), row.begin(), row.end());
            }
        }

        /// Move constructor. Moves the data from the other grid into this grid.
        Grid(Grid &&other) noexcept : 
            data(std::move(other.data)),
            size(other.size)
        {
            other.size = {0, 0};
        }

        /// Move assignment operator. Moves the data from the other grid into this grid.
        Grid &operator=(Grid &&other) noexcept {
            if(this != &other) {
                data = std::move(other.data);
                size = other.size;
                other.size = {0, 0};
            }

            return *this;
        }

        /// Allows grid to be implicitly converted to a view of the grid.
        operator ViewType() {
            return GetView();
        }

        /// Swaps the contents of two grids. 
        void Swap(Grid<T_> &other) noexcept {
            using std::swap;

            swap(this->data, other.data);
            swap(this->size, other.size);
        }

        /// Returns true if the given x and y coordinates are inside the grid.
        bool IsInside(int x, int y) const {
            return x>=0 && y>=0 && x<size.Width && y<size.Height;
        }

        /// Returns true if the given point is inside the grid.
        bool IsInside(Geometry::Point p) const {
            return IsInside(p.X, p.Y);
        }

        /// Returns the element at the give x and y coordinates. This function does not perform any bounds checking
        /// during release builds. Use Get() if you want bounds checking.
        T_ &operator()(int x, int y) {
            ASSERT(x>=0 && y>=0 && x<size.Width && y<size.Height, "Index out of bounds");

            return data[x + y * size.Width];
        }

        /// Returns the element at the give x and y coordinates. This function does not perform any bounds checking
        /// during release builds. Use Get() if you want bounds checking.
        T_ &operator()(Geometry::Point p) {
            return operator()(p.X, p.Y);
        }

        /// Returns the element at the give x and y coordinates. This function does not perform any bounds checking
        /// during release builds. Use Get() if you want bounds checking.
        const T_ &operator()(int x, int y) const {
            ASSERT(x>=0 && y>=0 && x<size.Width && y<size.Height, "Index out of bounds");

            return data[x + y * size.Width];
        }

        /// Returns the element at the give x and y coordinates. This function does not perform any bounds checking
        /// during release builds. Use Get() if you want bounds checking.
        const T_ &operator()(Geometry::Point p) const {
            return operator()(p.X, p.Y);
        }

        /// Returns the element at the give x and y coordinates. This function will return T_() if the given coordinates 
        /// are out of bounds. Use operator() if you want to avoid bounds checking.
        T_ Get(int x, int y, const T_ &defaultValue = T_()) const {
            if(x<0 || y<0 || x>=size.Width || y>=size.Height) {
                return defaultValue;
            }

            return data[x + y * size.Width];
        }

        /// Returns the element at the give x and y coordinates. This function will return T_() if the given coordinates 
        /// are out of bounds. Use operator() if you want to avoid bounds checking.
        T_ Get(Geometry::Point p, const T_ &defaultValue = T_()) const {
            return Get(p.X, p.Y, defaultValue);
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

        /// Returns a view of the grid. The view does not own the data, but provides access to it.
        ViewType GetView() {
            return {data.data(), size, {1, size.Width}};
        }

        /// Returns a view of the grid. The view does not own the data, but provides access to it.
        ConstViewType GetView() const {
            return {data.data(), size, {1, size.Width}};
        }

        /// Returns a view of a sub-region of the grid. The view does not own the data, but provides access to it.
        ViewType Slice(Geometry::Rectangle rect) {
            return {data.data() + rect.X + rect.Y * size.Width, {rect.Width, rect.Height}, {1, size.Width}};
        }

        /// Returns a view of a sub-region of the grid. The view does not own the data, but provides access to it.
        ViewType Slice(int x, int y, int width, int height) {
            return Slice({x, y, width, height});
        }

        /// Returns a view of a sub-region of the grid. The view does not own the data, but provides access to it.
        ConstViewType Slice(Geometry::Rectangle rect) const {
            return {data.data() + rect.X + rect.Y * size.Width, {rect.Width, rect.Height}, {1, size.Width}};
        }

        /// Returns a view of a sub-region of the grid. The view does not own the data, but provides access to it.
        ConstViewType Slice(int x, int y, int width, int height) const {
            return Slice({x, y, width, height});
        }

        /// Returns a view of the given row of the grid. 
        ViewType GetRow(int row) {
            return Slice(0, row, size.Width, 1);
        }

        /// Returns a view of the given row of the grid.
        ConstViewType GetRow(int row) const {
            return Slice(0, row, size.Width, 1);
        }

        /// Returns a view of the given column of the grid.
        ViewType GetColumn(int column) {
            return Slice(column, 0, 1, size.Height);
        }

        /// Returns a view of the given column of the grid.
        ConstViewType GetColumn(int column) const {
            return Slice(column, 0, 1, size.Height);
        }

        /// Returns a range for iterating over all rows as GridView values: `for(auto row : grid.Rows())`.
        typename ViewType::RowRange Rows() {
            return GetView().Rows();
        }

        /// Returns a range for iterating over all rows as const GridView values: `for(auto row : grid.Rows())`.
        typename ConstViewType::RowRange Rows() const {
            return GetView().Rows();
        }

        /// Returns a range for iterating over all columns as GridView values: `for(auto col : grid.Columns())`.
        typename ViewType::ColumnRange Columns() {
            return GetView().Columns();
        }

        /// Returns a range for iterating over all columns as const GridView values: `for(auto col : grid.Columns())`.
        typename ConstViewType::ColumnRange Columns() const {
            return GetView().Columns();
        }

        /// Allows access to the underlying data of the grid. 
        std::vector<T_> &GetData() {
            return data;
        }

        /// Allows access to the underlying data of the grid.
        std::vector<T_> const &GetData() const {
            return data;
        }

        /// Returns an iterator to the beginning of the grid data.
        GridIterator<T_> begin() { return {data.data(), size, {1, size.Width}, {0, 0}}; }

        /// Returns an iterator to the beginning of the grid data.
        GridIterator<const T_> begin() const { return {data.data(), size, {1, size.Width}, {0, 0}}; }

        /// Returns an iterator to the end of the grid data.
        GridIterator<T_> end() { return {data.data(), size, {1, size.Width}, {0, size.Width == 0 ? 0: size.Height}}; }

        /// Returns an iterator to the end of the grid data.
        GridIterator<const T_> end() const { return {data.data(), size, {1, size.Width}, {0, size.Width == 0 ? 0: size.Height}}; }

    private:
        std::vector<T_> data;
        Geometry::Size size;
    };

    /// Swaps the contents of two grids.
    template<class T_>
    void swap(Grid<T_> &a, Grid<T_> &b) noexcept {
        a.Swap(b);
    }

}