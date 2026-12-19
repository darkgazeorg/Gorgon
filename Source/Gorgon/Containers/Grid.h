#pragma once

#include "../Geometry/Size.h"
#include "../Geometry/Rectangle.h"
#include <vector>

#include "GridView.h"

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

        /// Allows grid to be implicitly converted to a view of the grid.
        operator ViewType() {
            return GetView();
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
        T_ Get(int x, int y) const {
            if(x<0 || y<0 || x>=size.Width || y>=size.Height) {
                return T_();
            }

            return data[x + y * size.Width];
        }

        /// Returns the element at the give x and y coordinates. This function will return T_() if the given coordinates 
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

        /// Allows access to the underlying data of the grid. 
        std::vector<T_> &GetData() {
            return data;
        }

        /// Allows access to the underlying data of the grid.
        std::vector<T_> const &GetData() const {
            return data;
        }

    private:
        std::vector<T_> data;
        Geometry::Size size;
    };


}