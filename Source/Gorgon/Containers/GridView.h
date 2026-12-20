#pragma once

#include "GridIterator.h"

#include "../Utils/Assert.h"
#include "../Geometry/Size.h"
#include "../Geometry/Point.h"

#include <type_traits>

namespace Gorgon::Containers {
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

        /// Construct a GridView from raw data, size, and stride. If you have a Grid,
        /// use it directly or use Grid::Slice() to get a GridView of a sub-region.
        GridView(T_ *data, Geometry::Size size, Geometry::Size stride) :
            data(data),
            size(size),
            stride(stride)
        { }

        /// Allows grid to be implicitly converted to a const view to be used in algorithms that do not modify the grid.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        operator GridView<const U_>() const {
            return GridView<const U_>(data, size, stride);
        }

        /// Swaps the contents of two grids. 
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
        
        /// Returns the element at the give x and y coordinates. This function does not perform any bounds checking
        /// during release builds. Use Get() if you want bounds checking.
        T_ &operator()(int x, int y) {
            ASSERT(x>=0 && y>=0 && x<size.Width && y<size.Height, "Index out of bounds");
            return data[x * stride.Width + y * stride.Height];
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
            return data[x * stride.Width + y * stride.Height];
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

            return data[x * stride.Width + y * stride.Height];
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
    
        /// Returns an iterator to the beginning of the grid data.
        GridIterator<T_> begin() { return {data, size, stride, {0, 0}}; }

        /// Returns an iterator to the beginning of the grid data.
        GridIterator<const T_> begin() const { return {data, size, stride, {0, 0}}; }

        /// Returns an iterator to the end of the grid data.
        GridIterator<T_> end() { return {data, size, stride, {0, size.Width == 0 ? 0: size.Height}}; }

        /// Returns an iterator to the end of the grid data.
        GridIterator<const T_> end() const { return {data, size, stride, {0, size.Width == 0 ? 0: size.Height}}; }

    private:
        T_ *data;
        Geometry::Size size;
        Geometry::Size stride;
    };

    /// Swaps the contents of two grids.
    template<class T_>
    void swap(GridView<T_> &a, GridView<T_> &b) noexcept {
        a.Swap(b);
    }

}