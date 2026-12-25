#pragma once

#include "../../Utils/Assert.h"
#include "../../Geometry/Size.h"
#include "../../Geometry/Point.h"

#include <cstddef>
#include <iterator>
#include <type_traits>

namespace Gorgon::Containers {


    /**
     * GridIterator is a random access iterator that allows iterating over the elements of a Grid
     * or GridView in a 2D manner. It provides access to the elements in row-major order and can
     * be used with standard algorithms and range-based for loops.
     */
    template<class T_>
    class GridIterator {
    public:
        /// Standard iterator traits for STL compatibility.
        using iterator_category = std::random_access_iterator_tag;
        using value_type        = std::remove_const_t<T_>;
        using difference_type   = std::ptrdiff_t;
        using pointer           = T_ *;
        using reference         = T_ &;

        /// Constructs a GridIterator with the given data pointer, size, stride, and starting position.
        GridIterator(T_ *d, const Geometry::Size &s, const Geometry::Size &str, const Geometry::Point &p) :
            data(d), size(s), stride(str), position(p)
        { }

        /// Default constructor. Creates an uninitialized iterator.
        GridIterator() = default;

        /// Allows converting a mutable GridIterator to a const GridIterator.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        operator GridIterator<const U_>() const {
            return GridIterator<const U_>(data, size, stride, position);
        }

        /// Returns the current element in the grid.
        reference operator*() const {
            ASSERT(position.X >= 0 && position.Y >= 0 && position.X < size.Width && position.Y < size.Height, "Iterator out of bounds");
            return data[position.X * stride.Width + position.Y * stride.Height];
        }

        /// Returns a pointer to the current element in the grid.
        pointer operator->() const {
            ASSERT(position.X >= 0 && position.Y >= 0 && position.X < size.Width && position.Y < size.Height, "Iterator out of bounds");
            return &data[position.X * stride.Width + position.Y * stride.Height];
        }

        /// Returns the element at offset n from the current iterator position.
        reference operator[](difference_type n) const {
            return *(*this + n);
        }

        /// Returns the current 2D position of the iterator.
        Geometry::Point GetPosition() const {
            return position;
        }

        /// Returns the current X coordinate of the iterator.
        int GetX() const {
            return position.X;
        }

        /// Returns the current Y coordinate of the iterator.
        int GetY() const {
            return position.Y;
        }

        /// Returns the size of the grid.
        Geometry::Size GetSize() const {
            return size;
        }

        /// Moves the iterator to the next element in the grid. If the end of a row is reached, it moves to the next row.
        GridIterator &operator++() {
            ++position.X;

            if(position.X >= size.Width) {
                position.X = 0;
                ++position.Y;
            }

            return *this;
        }

        /// Moves the iterator to the next element in the grid. If the end of a row is reached, it moves to the next row.
        GridIterator operator++(int) {
            GridIterator tmp = *this;
            ++(*this);
            return tmp;
        }

        /// Moves the iterator to the previous element in the grid. If the start of a row is passed, it moves to the previous row.
        GridIterator &operator--() {
            --position.X;

            if(position.X < 0) {
                position.X = size.Width - 1;
                --position.Y;
            }

            return *this;
        }

        /// Moves the iterator to the previous element in the grid. If the start of a row is passed, it moves to the previous row.
        GridIterator operator--(int) {
            GridIterator tmp = *this;
            --(*this);
            return tmp;
        }

        /// Advances the iterator by n elements.
        GridIterator &operator+=(difference_type n) {
            if(size.Width == 0 || n == 0) {
                return *this;
            }

            difference_type idx = difference_type(position.Y) * size.Width + position.X + n;
            difference_type y = idx / size.Width;
            difference_type x = idx % size.Width;
            if(x < 0) {
                x += size.Width;
                --y;
            }

            position.X = int(x);
            position.Y = int(y);
            return *this;
        }

        /// Moves the iterator backward by n elements.
        GridIterator &operator-=(difference_type n) {
            return *this += -n;
        }

        /// Returns an iterator advanced by n elements.
        GridIterator operator+(difference_type n) const {
            GridIterator tmp = *this;
            tmp += n;
            return tmp;
        }

        /// Returns an iterator advanced by n elements.
        friend GridIterator operator+(difference_type n, const GridIterator &it) {
            return it + n;
        }

        /// Returns an iterator moved backward by n elements.
        GridIterator operator-(difference_type n) const {
            GridIterator tmp = *this;
            tmp -= n;
            return tmp;
        }

        /// Returns the distance between two iterators.
        difference_type operator-(const GridIterator &other) const {
            return (difference_type(position.Y) - other.position.Y) * size.Width + (position.X - other.position.X);
        }

        /// Compares two iterators for equality.
        bool operator==(const GridIterator &other) const {
            return data == other.data && stride == other.stride && position == other.position;
        }

        /// Compares two iterators for inequality.
        bool operator!=(const GridIterator &other) const {
            return !(*this == other);
        }

        /// Compares two iterators for ordering. This is useful for sorting or other ordered operations.
        bool operator<(const GridIterator &other) const {
            return position.Y < other.position.Y || (position.Y == other.position.Y && position.X < other.position.X);
        }

        /// Compares two iterators for ordering. This is useful for sorting or other ordered operations.
        bool operator<=(const GridIterator &other) const {
            return position.Y < other.position.Y || (position.Y == other.position.Y && position.X <= other.position.X);
        }

        /// Compares two iterators for ordering. This is useful for sorting or other ordered operations.
        bool operator>(const GridIterator &other) const {
            return position.Y > other.position.Y || (position.Y == other.position.Y && position.X > other.position.X);
        }

        /// Compares two iterators for ordering. This is useful for sorting or other ordered operations.
        bool operator>=(const GridIterator &other) const {
            return position.Y > other.position.Y || (position.Y == other.position.Y && position.X >= other.position.X);
        }


    private:
        T_ *data = nullptr;

        Geometry::Size size = {0, 0};
        Geometry::Size stride = {1, 1};
        Geometry::Point position = {0, 0};
    };


}
