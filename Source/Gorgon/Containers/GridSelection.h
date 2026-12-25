#pragma once

#include "../Utils/Assert.h"
#include "../Geometry/Size.h"
#include "../Geometry/Point.h"
#include "../Geometry/PointList.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <type_traits>
#include <utility>
#include <vector>

namespace Gorgon::Containers {

    template<class T_>
    class GridView;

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
     * Random access iterator over the elements referenced by a GridSelection.
     * Dereferencing performs an indirect lookup through the stored coordinate list.
     */
    template<class ElemT_>
    class GridSelectionIterator {
        template<class> friend class GridSelectionIterator;
    public:
        /// Standard iterator traits for STL compatibility.
        using iterator_category = std::random_access_iterator_tag;
        /// Unqualified element type.
        using value_type        = std::remove_const_t<ElemT_>;
        /// Signed integer type representing iterator distance.
        using difference_type   = std::ptrdiff_t;
        /// Pointer to element type.
        using pointer           = ElemT_ *;
        /// Reference to element type.
        using reference         = ElemT_ &;

        /// Default constructor. Creates an uninitialized selection iterator.
        GridSelectionIterator() = default;

        /// Constructs a GridSelectionIterator targeting the given buffer, geometry, point array, and index.
        GridSelectionIterator(ElemT_ *data, Geometry::Size size, Geometry::Size stride,
                              const Geometry::Point *points, size_t index, size_t count) :
            data(data), size(size), stride(stride), points(points), index(index), count(count)
        { }

        /// Allows converting a mutable GridSelectionIterator to a const GridSelectionIterator.
        template<class U_ = ElemT_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        operator GridSelectionIterator<const U_>() const {
            return GridSelectionIterator<const U_>(data, size, stride, points, index, count);
        }

        /// Returns a reference to the currently selected cell value.
        reference operator*() const {
            ASSERT(index < count, "Selection iterator out of bounds");
            const Geometry::Point pt = points[index];
            ASSERT(pt.X >= 0 && pt.Y >= 0 && pt.X < size.Width && pt.Y < size.Height, "Selected point out of grid bounds");
            return data[pt.X * stride.Width + pt.Y * stride.Height];
        }

        /// Returns a pointer to the currently selected cell value.
        pointer operator->() const {
            return &operator*();
        }

        /// Returns a reference to the cell at offset n from this iterator.
        reference operator[](difference_type n) const {
            return *(*this + n);
        }

        /// Returns the 2D coordinate of the current selection entry.
        Geometry::Point GetPosition() const {
            ASSERT(index < count, "Selection iterator out of bounds");
            return points[index];
        }

        /// Returns the 2D coordinate of the current selection entry.
        Geometry::Point GetPoint() const {
            return GetPosition();
        }

        /// Returns the X coordinate of the current selection entry.
        int GetX() const {
            return GetPosition().X;
        }

        /// Returns the Y coordinate of the current selection entry.
        int GetY() const {
            return GetPosition().Y;
        }

        /// Advances the iterator to the next selected cell.
        GridSelectionIterator &operator++() {
            ++index;
            return *this;
        }

        /// Advances the iterator and returns the previous state.
        GridSelectionIterator operator++(int) {
            GridSelectionIterator tmp = *this;
            ++(*this);
            return tmp;
        }

        /// Moves the iterator to the previous selected cell.
        GridSelectionIterator &operator--() {
            --index;
            return *this;
        }

        /// Moves the iterator backward and returns the previous state.
        GridSelectionIterator operator--(int) {
            GridSelectionIterator tmp = *this;
            --(*this);
            return tmp;
        }

        /// Advances the iterator by n positions.
        GridSelectionIterator &operator+=(difference_type n) {
            index = size_t(difference_type(index) + n);
            return *this;
        }

        /// Moves the iterator backward by n positions.
        GridSelectionIterator &operator-=(difference_type n) {
            index = size_t(difference_type(index) - n);
            return *this;
        }

        /// Returns an iterator advanced by n positions.
        GridSelectionIterator operator+(difference_type n) const {
            GridSelectionIterator tmp = *this;
            tmp += n;
            return tmp;
        }

        /// Returns an iterator advanced by n positions.
        friend GridSelectionIterator operator+(difference_type n, const GridSelectionIterator &it) {
            return it + n;
        }

        /// Returns an iterator moved backward by n positions.
        GridSelectionIterator operator-(difference_type n) const {
            GridSelectionIterator tmp = *this;
            tmp -= n;
            return tmp;
        }

        /// Returns the distance between two iterators.
        difference_type operator-(const GridSelectionIterator &other) const {
            return difference_type(index) - difference_type(other.index);
        }

        /// Compares two iterators for equality.
        bool operator==(const GridSelectionIterator &other) const {
            return points == other.points && index == other.index;
        }

        /// Compares two iterators for inequality.
        bool operator!=(const GridSelectionIterator &other) const {
            return !(*this == other);
        }

        /// Checks whether this iterator precedes another.
        bool operator<(const GridSelectionIterator &other) const {
            return index < other.index;
        }

        /// Checks whether this iterator precedes or equals another.
        bool operator<=(const GridSelectionIterator &other) const {
            return index <= other.index;
        }

        /// Checks whether this iterator follows another.
        bool operator>(const GridSelectionIterator &other) const {
            return index > other.index;
        }

        /// Checks whether this iterator follows or equals another.
        bool operator>=(const GridSelectionIterator &other) const {
            return index >= other.index;
        }

    private:
        ElemT_ *data = nullptr;
        Geometry::Size size = {0, 0};
        Geometry::Size stride = {0, 0};
        const Geometry::Point *points = nullptr;
        size_t index = 0;
        size_t count = 0;
    };

    /**
     * GridSelection is a non-owning view over an arbitrary ordered list of cell coordinates
     * inside a Grid or GridView. It is useful for irregular regions such as FloodFind results,
     * neighbor queries, and set operations (Union, Intersection, Difference).
     *
     * @note Performance warning: GridSelection is significantly heavier in memory and slower
     * to construct, query, and iterate than GridView because it stores an explicit list of
     * coordinates (`Geometry::PointList<Geometry::Point>`) and performs indirect memory lookups.
     * Prefer GridView / Slice whenever working with rectangular or strided sub-regions.
     */
    template<class T_>
    class GridSelection {
        template<class> friend class GridSelection;
        template<class> friend class GridView;
    public:
        /// The element type (may be const-qualified).
        using ValueType = T_;
        /// The unqualified underlying value type.
        using RawType = std::remove_const_t<T_>;

        /// Mutable random-access iterator type.
        using Iterator = GridSelectionIterator<T_>;
        /// Const random-access iterator type.
        using ConstIterator = GridSelectionIterator<const T_>;

        /// Default constructor. Creates an empty selection with no backing grid.
        GridSelection() = default;

        /// Constructs a GridSelection from raw data, grid size, stride, and a list of points.
        GridSelection(T_ *data, Geometry::Size size, Geometry::Size stride, Geometry::PointList<Geometry::Point> points = {}) :
            data(data), size(size), stride(stride), points(std::move(points))
        { }

        /// Constructs a GridSelection assuming row-major contiguous stride `{1, size.Width}`.
        GridSelection(T_ *data, Geometry::Size size, Geometry::PointList<Geometry::Point> points = {}) :
            data(data), size(size), stride{1, size.Width}, points(std::move(points))
        { }

        /// Constructs a GridSelection referencing the specified points within the given GridView.
        GridSelection(const GridView<T_> &view, Geometry::PointList<Geometry::Point> points);

        /// Converts a GridView into a GridSelection containing all cells in row-major order.
        /// Note: heavier in memory and slower than GridView.
        GridSelection(const GridView<T_> &view);

        /// Copy constructor. Duplicates the coordinate list while referencing the same backing grid.
        GridSelection(const GridSelection &other) :
            data(other.data),
            size(other.size),
            stride(other.stride),
            points(other.points.Duplicate())
        { }

        /// Move constructor.
        GridSelection(GridSelection &&other) noexcept {
            Swap(other);
        }

        /// Copy assignment operator. Duplicates the coordinate list while referencing the same backing grid.
        GridSelection &operator=(const GridSelection &other) {
            if(this != &other) {
                data = other.data;
                size = other.size;
                stride = other.stride;
                points = other.points.Duplicate();
            }
            return *this;
        }

        /// Move assignment operator.
        GridSelection &operator=(GridSelection &&other) noexcept {
            if(this != &other) {
                data = nullptr;
                size = {0, 0};
                stride = {0, 0};
                points.Clear();
                Swap(other);
            }
            return *this;
        }

        /// Duplicates this selection's coordinate list (still referencing the same backing grid).
        GridSelection Duplicate() const {
            return GridSelection(data, size, stride, points.Duplicate());
        }

        /// Allows converting a mutable GridSelection to a const GridSelection.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        operator GridSelection<const U_>() const {
            return GridSelection<const U_>(data, size, stride, points.Duplicate());
        }

        /// Swaps the selected cells of two GridSelections. Does not swap
        /// underlying grid data.
        void Swap(GridSelection &other) noexcept {
            using std::swap;
            swap(data, other.data);
            swap(size, other.size);
            swap(stride, other.stride);
            points.Swap(other.points);
        }

        /// Returns the number of selected points.
        size_t GetSize() const {
            return points.GetSize();
        }

        /// Returns the number of selected points.
        size_t GetCount() const {
            return points.GetSize();
        }

        /// Returns the number of selected points.
        size_t GetTotalSize() const {
            return points.GetSize();
        }

        /// Returns true if no points are selected.
        bool IsEmpty() const {
            return points.IsEmpty();
        }

        /// Returns the dimensions of the underlying grid.
        Geometry::Size GetGridSize() const {
            return size;
        }

        /// Returns the stride of the underlying grid.
        Geometry::Size GetStride() const {
            return stride;
        }

        /// Returns the underlying raw data pointer.
        T_ *GetData() {
            return data;
        }

        /// Returns a const pointer to the underlying raw data.
        const T_ *GetData() const {
            return data;
        }

        /// Returns a mutable reference to the selected coordinate list.
        Geometry::PointList<Geometry::Point> &GetPoints() {
            return points;
        }

        /// Returns a const reference to the selected coordinate list.
        const Geometry::PointList<Geometry::Point> &GetPoints() const {
            return points;
        }

        /// Returns the coordinate at the specified selection index.
        Geometry::Point GetPoint(size_t index) const {
            ASSERT(index < points.GetSize(), "Selection index out of bounds");
            return points[index];
        }

        /// Returns a reference to the value of the cell at the specified selection index.
        T_ &operator[](size_t index) {
            ASSERT(index < points.GetSize(), "Selection index out of bounds");
            const Geometry::Point pt = points[index];
            ASSERT(IsInside(pt), "Selected point out of grid bounds");
            return data[pt.X * stride.Width + pt.Y * stride.Height];
        }

        /// Returns a const reference to the value of the cell at the specified selection index.
        const T_ &operator[](size_t index) const {
            ASSERT(index < points.GetSize(), "Selection index out of bounds");
            const Geometry::Point pt = points[index];
            ASSERT(IsInside(pt), "Selected point out of grid bounds");
            return data[pt.X * stride.Width + pt.Y * stride.Height];
        }

        /// Returns true if the given coordinates lie inside the underlying grid bounds.
        bool IsInside(int x, int y) const {
            return x >= 0 && y >= 0 && x < size.Width && y < size.Height;
        }

        /// Returns true if the given point lies inside the underlying grid bounds.
        bool IsInside(Geometry::Point p) const {
            return IsInside(p.X, p.Y);
        }

        /// Returns true if the given coordinates are present in this selection.
        bool Contains(int x, int y) const {
            return Contains(Geometry::Point{x, y});
        }

        /// Returns true if the given point is present in this selection.
        bool Contains(Geometry::Point p) const {
            return std::find(points.begin(), points.end(), p) != points.end();
        }

        /// Fills every selected cell with the given value.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void Fill(const std::remove_const_t<U_> &value) {
            for(const auto &pt : points) {
                ASSERT(IsInside(pt), "Selected point out of grid bounds");
                data[pt.X * stride.Width + pt.Y * stride.Height] = value;
            }
        }

        /// Calls fn for every selected element. Supports `(Point, T&)`, `(int x, int y, T&)`, or `(T&)`.
        template<class Fn_>
        void ForEach(Fn_ &&fn);

        /// Calls fn for every selected element in a const selection.
        template<class Fn_>
        void ForEach(Fn_ &&fn) const;

        /// Randomly shuffles the values at the selected coordinates using the given RNG.
        template<class URBG_, class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void Shuffle(URBG_ &&rng);

        /// Randomly shuffles the values at the selected coordinates using the default RNG.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void Shuffle();

        /// Fills the selected cells randomly using a generator, range, or choice vector.
        template<class... Args_, class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void RandomFill(Args_ &&...args);

        /// Fills the selected cells by sampling uniformly from an initializer list using the given RNG.
        template<class URBG_, class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void RandomFill(std::initializer_list<RawType> choices, URBG_ &&rng);

        /// Fills the selected cells by sampling uniformly from an initializer list using the default RNG.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void RandomFill(std::initializer_list<RawType> choices);

        /// Returns a mutable iterator to the first selected element.
        Iterator begin() {
            return Iterator(data, size, stride, points.Points.data(), 0, points.GetSize());
        }

        /// Returns a const iterator to the first selected element.
        ConstIterator begin() const {
            return ConstIterator(data, size, stride, points.Points.data(), 0, points.GetSize());
        }

        /// Returns a mutable iterator past the last selected element.
        Iterator end() {
            return Iterator(data, size, stride, points.Points.data(), points.GetSize(), points.GetSize());
        }

        /// Returns a const iterator past the last selected element.
        ConstIterator end() const {
            return ConstIterator(data, size, stride, points.Points.data(), points.GetSize(), points.GetSize());
        }

    private:
        T_ *data = nullptr;
        Geometry::Size size = {0, 0};
        Geometry::Size stride = {0, 0};
        Geometry::PointList<Geometry::Point> points;
    };

    /// Swaps the contents of two GridSelections.
    template<class T_>
    void swap(GridSelection<T_> &a, GridSelection<T_> &b) noexcept {
        a.Swap(b);
    }

    /// Returns the union of two GridSelections, preserving relative order and removing duplicates.
    /// Result element type is const if either input selection is const.
    template<class T_, class O_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>>, int> = 0>
    auto Union(const GridSelection<T_> &left, const GridSelection<O_> &right) {
        using RawT = std::remove_const_t<T_>;
        using ResultT = std::conditional_t<std::is_const_v<T_> || std::is_const_v<O_>, const RawT, RawT>;

        const auto &lPts = left.GetPoints();
        const auto &rPts = right.GetPoints();

        ASSERT(!left.GetData() || !right.GetData() || lPts.IsEmpty() || rPts.IsEmpty() ||
               (left.GetData() == right.GetData() && left.GetStride() == right.GetStride()),
               "Cannot combine selections from different grids");

        std::vector<Geometry::Point> result;
        result.reserve(lPts.GetSize() + rPts.GetSize());

        if(lPts.GetSize() + rPts.GetSize() <= 32) {
            // Small combined selection, linear scan avoids sort and allocation overhead
            for(const auto &p : lPts) {
                if(std::find(result.begin(), result.end(), p) == result.end()) {
                    result.push_back(p);
                }
            }
            for(const auto &p : rPts) {
                if(std::find(result.begin(), result.end(), p) == result.end()) {
                    result.push_back(p);
                }
            }
        }
        else {
            // Larger selection, maintain sorted lookup table for O((N + M) log(N + M)) deduplication
            auto pointLess = [](Geometry::Point a, Geometry::Point b) {
                return a.Y < b.Y || (a.Y == b.Y && a.X < b.X);
            };
            std::vector<Geometry::Point> seen;
            seen.reserve(lPts.GetSize() + rPts.GetSize());
            auto addUnique = [&](const Geometry::PointList<Geometry::Point> &src) {
                for(const auto &p : src) {
                    auto it = std::lower_bound(seen.begin(), seen.end(), p, pointLess);
                    if(it == seen.end() || *it != p) {
                        seen.insert(it, p);
                        result.push_back(p);
                    }
                }
            };
            addUnique(lPts);
            addUnique(rPts);
        }

        const bool useLeft = left.GetData() != nullptr;
        ResultT *resData = useLeft ? const_cast<ResultT *>(left.GetData()) : const_cast<ResultT *>(right.GetData());
        const Geometry::Size resSize = useLeft ? left.GetGridSize() : right.GetGridSize();
        const Geometry::Size resStride = useLeft ? left.GetStride() : right.GetStride();
        return GridSelection<ResultT>(resData, resSize, resStride, std::move(result));
    }

    /// Returns the intersection of two GridSelections, preserving left's order without duplicates.
    /// Result element type is const if either input selection is const.
    template<class T_, class O_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>>, int> = 0>
    auto Intersect(const GridSelection<T_> &left, const GridSelection<O_> &right) {
        using RawT = std::remove_const_t<T_>;
        using ResultT = std::conditional_t<std::is_const_v<T_> || std::is_const_v<O_>, const RawT, RawT>;

        const auto &lPts = left.GetPoints();
        const auto &rPts = right.GetPoints();

        ASSERT(!left.GetData() || !right.GetData() || lPts.IsEmpty() || rPts.IsEmpty() ||
               (left.GetData() == right.GetData() && left.GetStride() == right.GetStride()),
               "Cannot combine selections from different grids");

        ResultT *resData = const_cast<ResultT *>(left.GetData());
        std::vector<Geometry::Point> result;
        if(lPts.IsEmpty() || rPts.IsEmpty()) {
            return GridSelection<ResultT>(resData, left.GetGridSize(), left.GetStride(), std::move(result));
        }

        if(rPts.GetSize() <= 32) {
            // Small right-hand selection, linear scan avoids sorting overhead
            for(const auto &p : lPts) {
                if(std::find(rPts.begin(), rPts.end(), p) != rPts.end() &&
                   std::find(result.begin(), result.end(), p) == result.end()) {
                    result.push_back(p);
                }
            }
        }
        else {
            // Larger right-hand selection, sort once and binary search
            auto pointLess = [](Geometry::Point a, Geometry::Point b) {
                return a.Y < b.Y || (a.Y == b.Y && a.X < b.X);
            };
            std::vector<Geometry::Point> sortedOther = rPts.Points;
            std::sort(sortedOther.begin(), sortedOther.end(), pointLess);
            sortedOther.erase(std::unique(sortedOther.begin(), sortedOther.end()), sortedOther.end());

            std::vector<Geometry::Point> seen;
            for(const auto &p : lPts) {
                if(std::binary_search(sortedOther.begin(), sortedOther.end(), p, pointLess)) {
                    auto it = std::lower_bound(seen.begin(), seen.end(), p, pointLess);
                    if(it == seen.end() || *it != p) {
                        seen.insert(it, p);
                        result.push_back(p);
                    }
                }
            }
        }

        return GridSelection<ResultT>(resData, left.GetGridSize(), left.GetStride(), std::move(result));
    }

    /// Returns the difference of two GridSelections (left minus right), preserving left's order and mutability without duplicates.
    template<class T_, class O_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>>, int> = 0>
    GridSelection<T_> Difference(const GridSelection<T_> &left, const GridSelection<O_> &right) {
        const auto &lPts = left.GetPoints();
        const auto &rPts = right.GetPoints();

        ASSERT(!left.GetData() || !right.GetData() || lPts.IsEmpty() || rPts.IsEmpty() ||
               (left.GetData() == right.GetData() && left.GetStride() == right.GetStride()),
               "Cannot combine selections from different grids");

        std::vector<Geometry::Point> result;
        if(lPts.IsEmpty()) {
            return GridSelection<T_>(const_cast<T_ *>(left.GetData()), left.GetGridSize(), left.GetStride(), std::move(result));
        }

        if(rPts.GetSize() <= 32 && lPts.GetSize() <= 32) {
            // Small selections, linear scan avoids sorting overhead
            for(const auto &p : lPts) {
                if(std::find(rPts.begin(), rPts.end(), p) == rPts.end() &&
                   std::find(result.begin(), result.end(), p) == result.end()) {
                    result.push_back(p);
                }
            }
        }
        else {
            // Larger selections, sort right-hand points once and binary search
            auto pointLess = [](Geometry::Point a, Geometry::Point b) {
                return a.Y < b.Y || (a.Y == b.Y && a.X < b.X);
            };
            std::vector<Geometry::Point> sortedOther = rPts.Points;
            std::sort(sortedOther.begin(), sortedOther.end(), pointLess);
            sortedOther.erase(std::unique(sortedOther.begin(), sortedOther.end()), sortedOther.end());

            std::vector<Geometry::Point> seen;
            for(const auto &p : lPts) {
                if(!std::binary_search(sortedOther.begin(), sortedOther.end(), p, pointLess)) {
                    auto it = std::lower_bound(seen.begin(), seen.end(), p, pointLess);
                    if(it == seen.end() || *it != p) {
                        seen.insert(it, p);
                        result.push_back(p);
                    }
                }
            }
        }

        return GridSelection<T_>(const_cast<T_ *>(left.GetData()), left.GetGridSize(), left.GetStride(), std::move(result));
    }

    /// Shorthand operator for Union of two GridSelections.
    template<class T_, class O_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>>, int> = 0>
    auto operator|(const GridSelection<T_> &left, const GridSelection<O_> &right) {
        return Union(left, right);
    }

    /// Shorthand operator for Intersect of two GridSelections.
    template<class T_, class O_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>>, int> = 0>
    auto operator&(const GridSelection<T_> &left, const GridSelection<O_> &right) {
        return Intersect(left, right);
    }

    /// Shorthand operator for Difference of two GridSelections.
    template<class T_, class O_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>>, int> = 0>
    GridSelection<T_> operator-(const GridSelection<T_> &left, const GridSelection<O_> &right) {
        return Difference(left, right);
    }

    /// Translates all selected coordinates in place by (x, y) and removes any points falling outside grid bounds.
    template<class T_>
    void Translate(GridSelection<T_> &selection, int x, int y) {
        auto &pts = selection.GetPoints();
        Geometry::Translate(pts, x, y);
        const Geometry::Size gridSize = selection.GetGridSize();
        auto &vec = pts.Points;
        vec.erase(std::remove_if(vec.begin(), vec.end(), [gridSize](Geometry::Point p) {
            return p.X < 0 || p.Y < 0 || p.X >= gridSize.Width || p.Y >= gridSize.Height;
        }), vec.end());
    }

    /// Translates all selected coordinates in place by offset and removes any points falling outside grid bounds.
    template<class T_>
    void Translate(GridSelection<T_> &selection, Geometry::Point offset) {
        Translate(selection, offset.X, offset.Y);
    }

}

#include "GridView.h"
