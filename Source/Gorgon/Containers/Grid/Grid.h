#pragma once

#include "Internal.h"
#include "Iterator.h"
#include "View.h"

#include "../../Graphics.h"
#include "../../Geometry/Size.h"
#include "../../Geometry/Rectangle.h"

#include <algorithm>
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
    template<class T_, class Traits_>
    class Grid {
        template<class, class> friend class Grid;
        template<class, class> friend class GridView;
    public:
        /// The type of the values in the grid.
        using ValueType = T_;
        /// Contiguous backing storage type (1-byte BoolBuffer for bool, std::vector<T_> otherwise).
        using StorageType = internal::GridStorage<T_>;
        /// Traits controlling empty value, walkability, opacity, and default connectivity.
        using Traits = Traits_;

        /// The type of the view of the grid.
        using ViewType = GridView<T_, Traits_>;
        /// The type of the view of the grid.
        using ConstViewType = GridView<const T_, Traits_>;

        /// Default constructor. Creates an empty grid.
        Grid() = default;

        /// Construct a Grid with the given size. The grid is initialized with defaultValue (defaults to Traits::EmptyValue()).
        explicit Grid(Geometry::Size size, T_ defaultValue = Traits_::EmptyValue()) :
            size(size)
        {
            ASSERT(size.Width >= 0 && size.Height >= 0, "Grid size cannot be negative");
            data.assign(size_t(size.Width) * size.Height, defaultValue);
        }

        /// Construct a Grid with the given size. The grid is initialized with defaultValue (defaults to Traits::EmptyValue()).
        explicit Grid(int width, int height, T_ defaultValue = Traits_::EmptyValue()) :
            size(width, height)
        {
            ASSERT(width >= 0 && height >= 0, "Grid size cannot be negative");
            data.assign(size_t(width) * height, defaultValue);
        }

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

        /// Copy constructor is deleted to prevent accidental expensive copies. Pass GridView or use Duplicate() instead.
        Grid(const Grid &) = delete;

        /// Copy assignment is deleted to prevent accidental expensive copies. Use Duplicate() instead.
        Grid &operator=(const Grid &) = delete;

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

        /// Duplicates this grid, creating an independent deep copy of all elements.
        Grid Duplicate() const {
            Grid copy;
            copy.data = data;
            copy.size = size;
            return copy;
        }

        /// Allows grid to be implicitly converted to a view of the grid.
        operator ViewType() {
            return GetView();
        }

        /// Allows a const grid to be implicitly converted to a const view of the grid.
        operator ConstViewType() const {
            return GetView();
        }

        /// Swaps the contents of two grids. 
        void Swap(Grid<T_, Traits_> &other) noexcept {
            using std::swap;

            swap(this->data, other.data);
            swap(this->size, other.size);
        }

        /// Discards all existing contents and recreates the grid with the given size,
        /// filling every cell with newValue.
        void Recreate(Geometry::Size newSize, const T_ &newValue = Traits_::EmptyValue()) {
            ASSERT(newSize.Width >= 0 && newSize.Height >= 0, "Grid size cannot be negative");

            const size_t total = size_t(newSize.Width) * newSize.Height;
            if(total == 0) {
                data.clear();
            }
            else {
                T_ fill = newValue;
                data.assign(total, fill);
            }

            size = newSize;
        }

        /// Discards all existing contents and recreates the grid with the given dimensions,
        /// filling every cell with newValue.
        void Recreate(int width, int height, const T_ &newValue = Traits_::EmptyValue()) {
            Recreate({width, height}, newValue);
        }

        /// Resizes the grid while preserving existing contents anchored at the top-left (0, 0).
        /// Newly exposed cells are filled with newValue.
        void Resize(Geometry::Size newSize, const T_ &newValue = Traits_::EmptyValue()) {
            ResizeCanvas(newSize, Geometry::Point{0, 0}, newValue);
        }

        /// Resizes the grid while preserving existing contents anchored at the top-left (0, 0).
        /// Newly exposed cells are filled with newValue.
        void Resize(int width, int height, const T_ &newValue = Traits_::EmptyValue()) {
            Resize({width, height}, newValue);
        }

        /// Resizes the grid canvas, placing the existing grid so its top-left corner lands at
        /// location in the new grid. Cells outside the new bounds are cropped; newly exposed
        /// cells are filled with newValue.
        void ResizeCanvas(Geometry::Size newSize, Geometry::Point location, const T_ &newValue = Traits_::EmptyValue()) {
            ASSERT(newSize.Width >= 0 && newSize.Height >= 0, "Grid size cannot be negative");

            if(newSize == size && location.X == 0 && location.Y == 0) {
                // Same size and origin, nothing to do
                return;
            }

            const size_t total = size_t(newSize.Width) * newSize.Height;
            if(total == 0) {
                // Empty target grid, clear storage
                data.clear();
                size = newSize;
                return;
            }

            if(newSize.Width == size.Width && location.X == 0 && location.Y == 0) {
                // Width unchanged at origin, rows stay aligned so resize vector in place
                if(total < data.size()) {
                    data.resize(total);
                }
                else {
                    T_ fill = newValue;
                    data.resize(total, fill);
                }
                size = newSize;
                return;
            }

            StorageType newData(total, newValue);

            const int srcStartX = std::max(0, -location.X);
            const int srcStartY = std::max(0, -location.Y);
            const int srcEndX   = std::min(size.Width, newSize.Width - location.X);
            const int srcEndY   = std::min(size.Height, newSize.Height - location.Y);

            if(srcStartX < srcEndX && srcStartY < srcEndY) {
                const int copyW = srcEndX - srcStartX;
                for(int y = srcStartY; y < srcEndY; ++y) {
                    auto srcRow = data.begin() + size_t(y) * size.Width + srcStartX;
                    auto dstRow = newData.begin() + size_t(y + location.Y) * newSize.Width + (srcStartX + location.X);
                    std::move(srcRow, srcRow + copyW, dstRow);
                }
            }

            data = std::move(newData);
            size = newSize;
        }

        /// Resizes the grid canvas, aligning the existing grid according to placement.
        /// Cells outside the new bounds are cropped; newly exposed cells are filled with newValue.
        void ResizeCanvas(Geometry::Size newSize, Graphics::Placement placement, const T_ &newValue = Traits_::EmptyValue()) {
            ResizeCanvas(newSize, Graphics::CalculateOffset(placement, newSize - size), newValue);
        }

        /// Resizes the grid canvas, placing the existing grid so its top-left corner lands at
        /// (x, y) in the new grid. Cells outside the new bounds are cropped; newly exposed
        /// cells are filled with newValue.
        void ResizeCanvas(Geometry::Size newSize, int x, int y, const T_ &newValue = Traits_::EmptyValue()) {
            ResizeCanvas(newSize, Geometry::Point{x, y}, newValue);
        }

        /// Resizes the grid canvas, aligning the existing grid according to placement.
        /// Cells outside the new bounds are cropped; newly exposed cells are filled with newValue.
        void ResizeCanvas(int width, int height, Graphics::Placement placement, const T_ &newValue = Traits_::EmptyValue()) {
            ResizeCanvas({width, height}, placement, newValue);
        }

        /// Resizes the grid canvas, placing the existing grid so its top-left corner lands at
        /// location in the new grid. Cells outside the new bounds are cropped; newly exposed
        /// cells are filled with newValue.
        void ResizeCanvas(int width, int height, Geometry::Point location, const T_ &newValue = Traits_::EmptyValue()) {
            ResizeCanvas({width, height}, location, newValue);
        }

        /// Resizes the grid canvas, placing the existing grid so its top-left corner lands at
        /// (x, y) in the new grid. Cells outside the new bounds are cropped; newly exposed
        /// cells are filled with newValue.
        void ResizeCanvas(int width, int height, int x, int y, const T_ &newValue = Traits_::EmptyValue()) {
            ResizeCanvas({width, height}, Geometry::Point{x, y}, newValue);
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

        /// Returns the element at the given x and y coordinates. Returns defaultValue (defaults to Traits::EmptyValue())
        /// if the given coordinates are out of bounds. Use operator() if you want to avoid bounds checking.
        T_ Get(int x, int y, const T_ &defaultValue = Traits_::EmptyValue()) const {
            if(x<0 || y<0 || x>=size.Width || y>=size.Height) {
                return defaultValue;
            }

            return data[x + y * size.Width];
        }

        /// Returns the element at the given point. Returns defaultValue (defaults to Traits::EmptyValue())
        /// if the given coordinates are out of bounds. Use operator() if you want to avoid bounds checking.
        T_ Get(Geometry::Point p, const T_ &defaultValue = Traits_::EmptyValue()) const {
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

        /// Converts this grid into a GridSelection containing all cells in row-major order.
        /// Note: GridSelection is heavier in memory and slower than GridView.
        GridSelection<T_, Traits_> ToSelection() {
            return GetView().ToSelection();
        }

        /// Converts this const grid into a const GridSelection containing all cells in row-major order.
        /// Note: GridSelection is heavier in memory and slower than GridView.
        GridSelection<const T_, Traits_> ToSelection() const {
            return GetView().ToSelection();
        }

        /// Returns a view of a sub-region of the grid. The view does not own the data, but provides access to it.
        ViewType Slice(Geometry::Rectangle rect) {
            ASSERT(rect.X >= 0 && rect.Y >= 0 && rect.Width >= 0 && rect.Height >= 0 &&
                   rect.X + rect.Width <= size.Width && rect.Y + rect.Height <= size.Height,
                   "Slice rectangle out of bounds");
            return {data.data() + rect.X + rect.Y * size.Width, {rect.Width, rect.Height}, {1, size.Width}, {rect.X, rect.Y}};
        }

        /// Returns a view of a sub-region of the grid. The view does not own the data, but provides access to it.
        ViewType Slice(int x, int y, int width, int height) {
            return Slice({x, y, width, height});
        }

        /// Returns a view of a sub-region of the grid. The view does not own the data, but provides access to it.
        ConstViewType Slice(Geometry::Rectangle rect) const {
            ASSERT(rect.X >= 0 && rect.Y >= 0 && rect.Width >= 0 && rect.Height >= 0 &&
                   rect.X + rect.Width <= size.Width && rect.Y + rect.Height <= size.Height,
                   "Slice rectangle out of bounds");
            return {data.data() + rect.X + rect.Y * size.Width, {rect.Width, rect.Height}, {1, size.Width}, {rect.X, rect.Y}};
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

        /// Returns a GridSelection containing the valid in-bounds neighbors of p in row-major order.
        /// Note: GridSelection is heavier in memory and slower than GridView.
        GridSelection<T_, Traits_> Neighbors(Geometry::Point p, Connectivity connectivity = Traits_::DefaultConnectivity) {
            return GetView().Neighbors(p, connectivity);
        }

        /// Returns a GridSelection containing the valid in-bounds neighbors of (x, y) in row-major order.
        GridSelection<T_, Traits_> Neighbors(int x, int y, Connectivity connectivity = Traits_::DefaultConnectivity) {
            return GetView().Neighbors(x, y, connectivity);
        }

        /// Returns a const GridSelection containing the valid in-bounds neighbors of p in row-major order.
        /// Note: GridSelection is heavier in memory and slower than GridView.
        GridSelection<const T_, Traits_> Neighbors(Geometry::Point p, Connectivity connectivity = Traits_::DefaultConnectivity) const {
            return GetView().Neighbors(p, connectivity);
        }

        /// Returns a const GridSelection containing the valid in-bounds neighbors of (x, y) in row-major order.
        GridSelection<const T_, Traits_> Neighbors(int x, int y, Connectivity connectivity = Traits_::DefaultConnectivity) const {
            return GetView().Neighbors(x, y, connectivity);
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
         * Computes a `Grid<uint8_t>` of clockwise neighbor bitmasks for every cell in this grid.
         *
         * Overloads:
         * - `NeighborMasks(Connectivity conn = Traits_::DefaultConnectivity, bool outOfBoundsMatches = false)`
         * - `NeighborMasks(Pred &&pred, Connectivity conn = Traits_::DefaultConnectivity, bool outOfBoundsMatches = false)`
         */
        template<class... Args_>
        Grid<uint8_t> NeighborMasks(Args_ &&...args) const;

        /**
         * Returns a GridSelection containing the morphological erosion of truthy/matching cells in this grid.
         * Optionally accepts a leading cell predicate `(Point, const T&)` or `(const T&)` (defaults to `!Traits_::IsEmpty(cell)`).
         * Supports Connectivity, circular radius (float/double), box size (int / Geometry::Size), GridSelection kernel, or Grid/GridView kernel.
         */
        template<class... Args_>
        GridSelection<T_, Traits_> Erode(Args_ &&...args);

        /// Const overload returning a const GridSelection of eroded cells.
        template<class... Args_>
        GridSelection<const T_, Traits_> Erode(Args_ &&...args) const;

        /// Returns a GridSelection containing the morphological dilation of truthy/matching cells in this grid.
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

        /// Calls fn for every element in this grid. Supports `(Point, T&)`, `(int x, int y, T&)`, or `(T&)`.
        template<class Fn_>
        void ForEach(Fn_ &&fn);

        /// Calls fn for every element in this const grid.
        template<class Fn_>
        void ForEach(Fn_ &&fn) const;

        /// Calls fn for every truthy (set) element in this grid. Supports `(int x, int y)`, `(Point)`, `(Point, T&)`, `(int x, int y, T&)`, or `(T&)`.
        template<class Fn_, class U_ = T_, std::enable_if_t<std::is_constructible_v<bool, const std::remove_const_t<U_> &>, int> = 0>
        void ForEachTrue(Fn_ &&fn);

        /// Calls fn for every truthy (set) element in this const grid.
        template<class Fn_, class U_ = T_, std::enable_if_t<std::is_constructible_v<bool, const std::remove_const_t<U_> &>, int> = 0>
        void ForEachTrue(Fn_ &&fn) const;

        /// Returns the minimum element in this grid using operator<. Asserts non-empty grid.
        T_ Min() const;

        /// Returns the minimum element in this grid using the given comparator `comp(a, b)`. Asserts non-empty grid.
        template<class Comp_>
        T_ Min(Comp_ &&comp) const;

        /// Returns the maximum element in this grid using operator<. Asserts non-empty grid.
        T_ Max() const;

        /// Returns the maximum element in this grid using the given comparator `comp(a, b)`. Asserts non-empty grid.
        template<class Comp_>
        T_ Max(Comp_ &&comp) const;

        /// Returns `{min, max}` in a single pass using operator<. Asserts non-empty grid.
        std::pair<T_, T_> MinMax() const;

        /// Returns `{min, max}` in a single pass using the given comparator `comp(a, b)`. Asserts non-empty grid.
        template<class Comp_>
        std::pair<T_, T_> MinMax(Comp_ &&comp) const;

        /// Returns the coordinate of the minimum element in this grid using operator<. Asserts non-empty grid.
        Geometry::Point MinLocation() const;

        /// Returns the coordinate of the minimum element in this grid using `comp(a, b)`. Asserts non-empty grid.
        template<class Comp_>
        Geometry::Point MinLocation(Comp_ &&comp) const;

        /// Returns the coordinate of the maximum element in this grid using operator<. Asserts non-empty grid.
        Geometry::Point MaxLocation() const;

        /// Returns the coordinate of the maximum element in this grid using `comp(a, b)`. Asserts non-empty grid.
        template<class Comp_>
        Geometry::Point MaxLocation(Comp_ &&comp) const;

        /// Randomly shuffles all elements in this grid using the given RNG.
        template<class URBG_>
        void Shuffle(URBG_ &&rng);

        /// Randomly shuffles all elements in this grid using the default RNG.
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

        /// Fills every cell in this grid by invoking gen. Supports `gen(Point)`, `gen(int x, int y)`, or `gen()`.
        template<class Gen_,
                 std::enable_if_t<internal::IsGeneratorTo<Gen_, T_>::value, int> = 0>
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
         * Fills this grid randomly using a generator, range, or choice vector.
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
        template<class... Args_>
        void RandomFill(Args_ &&...args);

        /// Fills this grid by sampling uniformly from an initializer list using the given RNG.
        template<class URBG_>
        void RandomFill(std::initializer_list<T_> choices, URBG_ &&rng);

        /// Fills this grid by sampling uniformly from an initializer list using the default RNG.
        void RandomFill(std::initializer_list<T_> choices);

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
        template<class... Args_>
        size_t FloodFill(Args_ &&...args);

        /// Shifts all elements upward by amount rows, filling vacated bottom rows with fillValue.
        void ShiftUp(int amount = 1, const T_ &fillValue = Traits_::EmptyValue());

        /// Shifts all elements upward with a per-cell slide callback (default fillValue).
        template<class Fn_, std::enable_if_t<internal::IsSlideCallback<Fn_, T_>::value, int> = 0>
        void ShiftUp(int amount, Fn_ &&cb);

        /// Shifts all elements upward with explicit fillValue and a per-cell slide callback.
        template<class Fn_, std::enable_if_t<internal::IsSlideCallback<Fn_, T_>::value, int> = 0>
        void ShiftUp(int amount, const T_ &fillValue, Fn_ &&cb);

        /// Shifts all elements downward by amount rows, filling vacated top rows with fillValue.
        void ShiftDown(int amount = 1, const T_ &fillValue = Traits_::EmptyValue());

        /// Shifts all elements downward with a per-cell slide callback (default fillValue).
        template<class Fn_, std::enable_if_t<internal::IsSlideCallback<Fn_, T_>::value, int> = 0>
        void ShiftDown(int amount, Fn_ &&cb);

        /// Shifts all elements downward with explicit fillValue and a per-cell slide callback.
        template<class Fn_, std::enable_if_t<internal::IsSlideCallback<Fn_, T_>::value, int> = 0>
        void ShiftDown(int amount, const T_ &fillValue, Fn_ &&cb);

        /// Shifts all elements leftward by amount columns, filling vacated right columns with fillValue.
        void ShiftLeft(int amount = 1, const T_ &fillValue = Traits_::EmptyValue());

        /// Shifts all elements leftward with a per-cell slide callback (default fillValue).
        template<class Fn_, std::enable_if_t<internal::IsSlideCallback<Fn_, T_>::value, int> = 0>
        void ShiftLeft(int amount, Fn_ &&cb);

        /// Shifts all elements leftward with explicit fillValue and a per-cell slide callback.
        template<class Fn_, std::enable_if_t<internal::IsSlideCallback<Fn_, T_>::value, int> = 0>
        void ShiftLeft(int amount, const T_ &fillValue, Fn_ &&cb);

        /// Shifts all elements rightward by amount columns, filling vacated left columns with fillValue.
        void ShiftRight(int amount = 1, const T_ &fillValue = Traits_::EmptyValue());

        /// Shifts all elements rightward with a per-cell slide callback (default fillValue).
        template<class Fn_, std::enable_if_t<internal::IsSlideCallback<Fn_, T_>::value, int> = 0>
        void ShiftRight(int amount, Fn_ &&cb);

        /// Shifts all elements rightward with explicit fillValue and a per-cell slide callback.
        template<class Fn_, std::enable_if_t<internal::IsSlideCallback<Fn_, T_>::value, int> = 0>
        void ShiftRight(int amount, const T_ &fillValue, Fn_ &&cb);

        /// Rotates all rows upward by amount with wrap-around.
        void RotateUp(int amount = 1);

        /// Rotates all rows downward by amount with wrap-around.
        void RotateDown(int amount = 1);

        /// Rotates all columns leftward by amount with wrap-around.
        void RotateLeft(int amount = 1);

        /// Rotates all columns rightward by amount with wrap-around.
        void RotateRight(int amount = 1);

        /// Removes a single row and shifts remaining rows in the given direction (Up or Down).
        void RemoveRowWithShift(int row, ShiftDirection shift = ShiftDirection::Down, const T_ &fillValue = Traits_::EmptyValue());

        /// Removes a single row with a per-cell slide callback (default fillValue).
        template<class Fn_, std::enable_if_t<internal::IsSlideCallback<Fn_, T_>::value, int> = 0>
        void RemoveRowWithShift(int row, ShiftDirection shift, Fn_ &&cb);

        /// Removes a single row with explicit fillValue and a per-cell slide callback.
        template<class Fn_, std::enable_if_t<internal::IsSlideCallback<Fn_, T_>::value, int> = 0>
        void RemoveRowWithShift(int row, ShiftDirection shift, const T_ &fillValue, Fn_ &&cb);

        /// Removes multiple rows in a single pass and shifts remaining rows (Up or Down).
        void RemoveRowsWithShift(std::vector<int> rows, ShiftDirection shift = ShiftDirection::Down, const T_ &fillValue = Traits_::EmptyValue());

        /// Removes multiple rows with a per-cell slide callback (default fillValue).
        template<class Fn_, std::enable_if_t<internal::IsSlideCallback<Fn_, T_>::value, int> = 0>
        void RemoveRowsWithShift(std::vector<int> rows, ShiftDirection shift, Fn_ &&cb);

        /// Removes multiple rows with explicit fillValue and a per-cell slide callback.
        template<class Fn_, std::enable_if_t<internal::IsSlideCallback<Fn_, T_>::value, int> = 0>
        void RemoveRowsWithShift(std::vector<int> rows, ShiftDirection shift, const T_ &fillValue, Fn_ &&cb);

        /// Removes all rows referenced by selection and shifts remaining rows (Up or Down).
        template<class O_, class OTraits_, std::enable_if_t<std::is_same_v<T_, std::remove_const_t<O_>>, int> = 0>
        void RemoveRowsWithShift(const RowSelection<O_, OTraits_> &selection, ShiftDirection shift = ShiftDirection::Down, const T_ &fillValue = Traits_::EmptyValue());

        /// Removes all rows referenced by selection with a per-cell slide callback (default fillValue).
        template<class O_, class OTraits_, class Fn_,
                 std::enable_if_t<std::is_same_v<T_, std::remove_const_t<O_>> &&
                                  internal::IsSlideCallback<Fn_, T_>::value, int> = 0>
        void RemoveRowsWithShift(const RowSelection<O_, OTraits_> &selection, ShiftDirection shift, Fn_ &&cb);

        /// Removes all rows referenced by selection with explicit fillValue and a per-cell slide callback.
        template<class O_, class OTraits_, class Fn_,
                 std::enable_if_t<std::is_same_v<T_, std::remove_const_t<O_>> &&
                                  internal::IsSlideCallback<Fn_, T_>::value, int> = 0>
        void RemoveRowsWithShift(const RowSelection<O_, OTraits_> &selection, ShiftDirection shift, const T_ &fillValue, Fn_ &&cb);

        /// Removes a single column and shifts remaining columns in the given direction (Left or Right).
        void RemoveColumnWithShift(int column, ShiftDirection shift = ShiftDirection::Left, const T_ &fillValue = Traits_::EmptyValue());

        /// Removes a single column with a per-cell slide callback (default fillValue).
        template<class Fn_, std::enable_if_t<internal::IsSlideCallback<Fn_, T_>::value, int> = 0>
        void RemoveColumnWithShift(int column, ShiftDirection shift, Fn_ &&cb);

        /// Removes a single column with explicit fillValue and a per-cell slide callback.
        template<class Fn_, std::enable_if_t<internal::IsSlideCallback<Fn_, T_>::value, int> = 0>
        void RemoveColumnWithShift(int column, ShiftDirection shift, const T_ &fillValue, Fn_ &&cb);

        /// Removes multiple columns in a single pass and shifts remaining columns (Left or Right).
        void RemoveColumnsWithShift(std::vector<int> columns, ShiftDirection shift = ShiftDirection::Left, const T_ &fillValue = Traits_::EmptyValue());

        /// Removes multiple columns with a per-cell slide callback (default fillValue).
        template<class Fn_, std::enable_if_t<internal::IsSlideCallback<Fn_, T_>::value, int> = 0>
        void RemoveColumnsWithShift(std::vector<int> columns, ShiftDirection shift, Fn_ &&cb);

        /// Removes multiple columns with explicit fillValue and a per-cell slide callback.
        template<class Fn_, std::enable_if_t<internal::IsSlideCallback<Fn_, T_>::value, int> = 0>
        void RemoveColumnsWithShift(std::vector<int> columns, ShiftDirection shift, const T_ &fillValue, Fn_ &&cb);

        /// Removes all columns referenced by selection and shifts remaining columns (Left or Right).
        template<class O_, class OTraits_, std::enable_if_t<std::is_same_v<T_, std::remove_const_t<O_>>, int> = 0>
        void RemoveColumnsWithShift(const ColumnSelection<O_, OTraits_> &selection, ShiftDirection shift = ShiftDirection::Left, const T_ &fillValue = Traits_::EmptyValue());

        /// Removes all columns referenced by selection with a per-cell slide callback (default fillValue).
        template<class O_, class OTraits_, class Fn_,
                 std::enable_if_t<std::is_same_v<T_, std::remove_const_t<O_>> &&
                                  internal::IsSlideCallback<Fn_, T_>::value, int> = 0>
        void RemoveColumnsWithShift(const ColumnSelection<O_, OTraits_> &selection, ShiftDirection shift, Fn_ &&cb);

        /// Removes all columns referenced by selection with explicit fillValue and a per-cell slide callback.
        template<class O_, class OTraits_, class Fn_,
                 std::enable_if_t<std::is_same_v<T_, std::remove_const_t<O_>> &&
                                  internal::IsSlideCallback<Fn_, T_>::value, int> = 0>
        void RemoveColumnsWithShift(const ColumnSelection<O_, OTraits_> &selection, ShiftDirection shift, const T_ &fillValue, Fn_ &&cb);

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
        template<class... Args_>
        size_t RemoveWithShift(Args_ &&...args);

        /// Replaces the grid's internal data and size with the given storage buffer.
        /// Throws std::invalid_argument if newData.size() does not match newSize.Width * newSize.Height.
        void Assign(StorageType newData, Geometry::Size newSize) {
            ASSERT(newSize.Width >= 0 && newSize.Height >= 0, "Grid size cannot be negative");

            const size_t expected = size_t(newSize.Width) * newSize.Height;
            if(newData.size() != expected) {
                throw std::invalid_argument("Data size does not match grid dimensions");
            }

            data = std::move(newData);
            size = newSize;
        }

        /// Replaces the grid's internal data and size with the given storage buffer.
        /// Throws std::invalid_argument if newData.size() does not match width * height.
        void Assign(StorageType newData, int width, int height) {
            Assign(std::move(newData), Geometry::Size{width, height});
        }

        /// Replaces a Grid<bool>'s internal data and size by unpacking a std::vector<bool>.
        /// Throws std::invalid_argument if newData.size() does not match newSize.Width * newSize.Height.
        template<class U_ = T_, std::enable_if_t<std::is_same_v<U_, bool>, int> = 0>
        void Assign(const std::vector<bool> &newData, Geometry::Size newSize) {
            ASSERT(newSize.Width >= 0 && newSize.Height >= 0, "Grid size cannot be negative");

            const size_t expected = size_t(newSize.Width) * newSize.Height;
            if(newData.size() != expected) {
                throw std::invalid_argument("Data size does not match grid dimensions");
            }

            StorageType unpacked;
            unpacked.reserve(expected);
            for(bool v : newData) {
                unpacked.push_back(v);
            }
            data = std::move(unpacked);
            size = newSize;
        }

        /// Replaces a Grid<bool>'s internal data and size by unpacking a std::vector<bool>.
        /// Throws std::invalid_argument if newData.size() does not match width * height.
        template<class U_ = T_, std::enable_if_t<std::is_same_v<U_, bool>, int> = 0>
        void Assign(const std::vector<bool> &newData, int width, int height) {
            Assign(newData, Geometry::Size{width, height});
        }

        /// Replaces this grid's contents and dimensions by copying/converting all elements from the given view.
        template<class O_, class OTraits_, std::enable_if_t<std::is_constructible_v<T_, const O_ &>, int> = 0>
        void Assign(GridView<O_, OTraits_> view) {
            const Geometry::Size newSize = view.GetSize();
            const size_t total = view.GetTotalSize();

            if(total == 0) {
                data.clear();
                size = newSize;
                return;
            }

            const auto vStride = view.GetStride();
            bool aliasesSelf = false;
            if constexpr (std::is_same_v<T_, std::remove_const_t<O_>>) {
                if(!data.empty()) {
                    const T_ *srcBase = view.GetData();
                    const T_ *srcLast = srcBase + (newSize.Width - 1) * vStride.Width + (newSize.Height - 1) * vStride.Height;
                    const T_ *dstBase = data.data();
                    const T_ *dstLast = dstBase + data.size() - 1;
                    std::less<const T_ *> ptrLess;
                    const T_ *srcMin = ptrLess(srcBase, srcLast) ? srcBase : srcLast;
                    const T_ *srcMax = ptrLess(srcBase, srcLast) ? srcLast : srcBase;
                    aliasesSelf = !ptrLess(srcMax, dstBase) && !ptrLess(dstLast, srcMin);
                }
            }

            if(vStride.Width == 1 && vStride.Height == newSize.Width &&
               !aliasesSelf && std::is_assignable_v<T_ &, const O_ &>) {
                // A continuous view without self-aliasing, direct copy
                data.assign(view.GetData(), view.GetData() + total);
            }
            else {
                StorageType newData;
                newData.reserve(total);
                for(int y = 0; y < newSize.Height; ++y) {
                    const O_ *rowPtr = view.GetData() + y * vStride.Height;
                    for(int x = 0; x < newSize.Width; ++x) {
                        newData.emplace_back(rowPtr[x * vStride.Width]);
                    }
                }
                data = std::move(newData);
            }
            size = newSize;
        }

        /// Replaces this grid's contents and dimensions by copying/converting all elements from another Grid.
        template<class O_ = T_, class OTraits_ = Traits_, std::enable_if_t<std::is_constructible_v<T_, const O_ &>, int> = 0>
        void Assign(const Grid<O_, OTraits_> &other) {
            Assign(other.GetView());
        }

        /// Replaces this grid's contents and dimensions by converting elements from view using conv.
        /// Supports converters taking `(Geometry::Point srcPos, const O_&)`, `(int x, int y, const O_&)`, or `(const O_&)`.
        template<class O_, class OTraits_, class Conv_,
                 std::enable_if_t<internal::IsCellConstructibleConverterTo<Conv_, O_, T_>::value, int> = 0>
        void Assign(GridView<O_, OTraits_> view, Conv_ &&conv) {
            const Geometry::Size newSize = view.GetSize();
            const size_t total = view.GetTotalSize();

            if(total == 0) {
                data.clear();
                size = newSize;
                return;
            }

            const auto vStride = view.GetStride();
            StorageType newData;
            newData.reserve(total);
            for(int y = 0; y < newSize.Height; ++y) {
                const O_ *rowPtr = view.GetData() + y * vStride.Height;
                for(int x = 0; x < newSize.Width; ++x) {
                    newData.emplace_back(internal::InvokeCellConverter(
                        conv, Geometry::Point{x, y}, rowPtr[x * vStride.Width]));
                }
            }
            data = std::move(newData);
            size = newSize;
        }

        /// Replaces this grid's contents and dimensions by converting elements from another Grid using conv.
        template<class O_, class OTraits_, class Conv_,
                 std::enable_if_t<internal::IsCellConstructibleConverterTo<Conv_, O_, T_>::value, int> = 0>
        void Assign(const Grid<O_, OTraits_> &other, Conv_ &&conv) {
            Assign(other.GetView(), std::forward<Conv_>(conv));
        }

        /// Returns a deep copy of this grid preserving its traits.
        Grid<T_, Traits_> ToGrid() const {
            return Duplicate();
        }

        /// Returns a new Grid of type DestT_ by converting each element directly.
        template<class DestT_, std::enable_if_t<std::is_constructible_v<DestT_, const T_ &>, int> = 0>
        Grid<DestT_> ToGrid() const {
            return GetView().template ToGrid<DestT_>();
        }

        /// Returns a new Grid by converting each element with conv.
        /// Supports converters taking `(Geometry::Point srcPos, const T_&)`, `(int x, int y, const T_&)`, or `(const T_&)`.
        template<class Conv_, std::enable_if_t<internal::CellConverterTraits<Conv_, T_>::IsValid, int> = 0>
        Grid<std::decay_t<typename internal::CellConverterTraits<Conv_, T_>::ReturnType>> ToGrid(Conv_ &&conv) const {
            return GetView().ToGrid(std::forward<Conv_>(conv));
        }

        /// Returns a new Grid of type DestT_ by converting each element with conv.
        template<class DestT_, class Conv_,
                 std::enable_if_t<internal::IsCellConstructibleConverterTo<Conv_, T_, DestT_>::value, int> = 0>
        Grid<DestT_> ToGrid(Conv_ &&conv) const {
            return GetView().template ToGrid<DestT_>(std::forward<Conv_>(conv));
        }

        /// Fills every cell in the grid with the given value.
        void Fill(const T_ &value) {
            std::fill(data.begin(), data.end(), value);
        }

        /// Fills every cell in the grid with Traits::EmptyValue().
        void Clear() {
            Fill(Traits_::EmptyValue());
        }

        /// Copies elements from source into this grid placed so source's top-left lands at destination.
        /// Portions falling outside either grid are clipped. Safe for overlapping self-copies.
        template<class O_, class OTraits_, std::enable_if_t<std::is_assignable_v<T_ &, const O_ &>, int> = 0>
        void CopyFrom(GridView<O_, OTraits_> source, Geometry::Point destination = {0, 0}) {
            GetView().CopyFrom(source, destination);
        }

        /// Copies elements from source into this grid placed so source's top-left lands at (x, y).
        /// Portions falling outside either grid are clipped. Safe for overlapping self-copies.
        template<class O_, class OTraits_, std::enable_if_t<std::is_assignable_v<T_ &, const O_ &>, int> = 0>
        void CopyFrom(GridView<O_, OTraits_> source, int x, int y) {
            GetView().CopyFrom(source, Geometry::Point{x, y});
        }

        /// Copies elements from another Grid into this grid placed so source's top-left lands at destination.
        template<class O_ = T_, class OTraits_ = Traits_, std::enable_if_t<std::is_assignable_v<T_ &, const O_ &>, int> = 0>
        void CopyFrom(const Grid<O_, OTraits_> &source, Geometry::Point destination = {0, 0}) {
            GetView().CopyFrom(source.GetView(), destination);
        }

        /// Copies elements from another Grid into this grid placed so source's top-left lands at (x, y).
        template<class O_ = T_, class OTraits_ = Traits_, std::enable_if_t<std::is_assignable_v<T_ &, const O_ &>, int> = 0>
        void CopyFrom(const Grid<O_, OTraits_> &source, int x, int y) {
            GetView().CopyFrom(source.GetView(), Geometry::Point{x, y});
        }

        /// Copies and converts elements from source into this grid placed at (0, 0).
        template<class O_, class OTraits_, class Conv_,
                 std::enable_if_t<internal::IsCellConverterTo<Conv_, O_, T_>::value, int> = 0>
        void CopyFrom(GridView<O_, OTraits_> source, Conv_ &&conv) {
            GetView().CopyFrom(source, std::forward<Conv_>(conv));
        }

        /// Copies and converts elements from source into this grid placed so source's top-left lands at destination.
        template<class O_, class OTraits_, class Conv_,
                 std::enable_if_t<internal::IsCellConverterTo<Conv_, O_, T_>::value, int> = 0>
        void CopyFrom(GridView<O_, OTraits_> source, Geometry::Point destination, Conv_ &&conv) {
            GetView().CopyFrom(source, destination, std::forward<Conv_>(conv));
        }

        /// Copies and converts elements from source into this grid placed so source's top-left lands at (x, y).
        template<class O_, class OTraits_, class Conv_,
                 std::enable_if_t<internal::IsCellConverterTo<Conv_, O_, T_>::value, int> = 0>
        void CopyFrom(GridView<O_, OTraits_> source, int x, int y, Conv_ &&conv) {
            GetView().CopyFrom(source, x, y, std::forward<Conv_>(conv));
        }

        /// Copies and converts elements from another Grid into this grid placed at (0, 0).
        template<class O_, class OTraits_, class Conv_,
                 std::enable_if_t<internal::IsCellConverterTo<Conv_, O_, T_>::value, int> = 0>
        void CopyFrom(const Grid<O_, OTraits_> &source, Conv_ &&conv) {
            GetView().CopyFrom(source.GetView(), std::forward<Conv_>(conv));
        }

        /// Copies and converts elements from another Grid into this grid placed so source's top-left lands at destination.
        template<class O_, class OTraits_, class Conv_,
                 std::enable_if_t<internal::IsCellConverterTo<Conv_, O_, T_>::value, int> = 0>
        void CopyFrom(const Grid<O_, OTraits_> &source, Geometry::Point destination, Conv_ &&conv) {
            GetView().CopyFrom(source.GetView(), destination, std::forward<Conv_>(conv));
        }

        /// Copies and converts elements from another Grid into this grid placed so source's top-left lands at (x, y).
        template<class O_, class OTraits_, class Conv_,
                 std::enable_if_t<internal::IsCellConverterTo<Conv_, O_, T_>::value, int> = 0>
        void CopyFrom(const Grid<O_, OTraits_> &source, int x, int y, Conv_ &&conv) {
            GetView().CopyFrom(source.GetView(), x, y, std::forward<Conv_>(conv));
        }

        /// Compares two grids for size and element-wise equality.
        template<class O_ = T_, class OTraits_ = Traits_, std::enable_if_t<internal::IsEqualityComparable<T_, O_>::value, int> = 0>
        bool operator==(const Grid<O_, OTraits_> &other) const {
            if(size != other.size) {
                return false;
            }
            if constexpr (std::is_same_v<T_, O_>) {
                // Same value type, direct vector comparison
                return data == other.data;
            }
            else {
                // Both grids are continuous, single linear comparison
                return std::equal(data.begin(), data.end(), other.data.begin());
            }
        }

        /// Compares two grids for inequality.
        template<class O_ = T_, class OTraits_ = Traits_, std::enable_if_t<internal::IsEqualityComparable<T_, O_>::value, int> = 0>
        bool operator!=(const Grid<O_, OTraits_> &other) const {
            return !(*this == other);
        }

        /// Compares this grid with a GridView for size and element-wise equality.
        template<class O_, class OTraits_, std::enable_if_t<internal::IsEqualityComparable<T_, O_>::value, int> = 0>
        bool operator==(const GridView<O_, OTraits_> &other) const {
            return GetView() == other;
        }

        /// Compares this grid with a GridView for inequality.
        template<class O_, class OTraits_, std::enable_if_t<internal::IsEqualityComparable<T_, O_>::value, int> = 0>
        bool operator!=(const GridView<O_, OTraits_> &other) const {
            return !(*this == other);
        }

        /// Flips the grid horizontally (mirrors left and right) in place.
        void FlipHorizontal() {
            GetView().FlipHorizontal();
        }

        /// Flips the grid vertically (mirrors top and bottom) in place.
        void FlipVertical() {
            GetView().FlipVertical();
        }

        /// Rotates the grid 180 degrees in place.
        void Rotate180() {
            // A continuous grid, single linear reverse
            std::reverse(data.begin(), data.end());
        }

        /// Transposes the grid, swapping rows and columns. Done in place for square grids.
        void Transpose() {
            if(size.Width == 0 || size.Height == 0) {
                size = {size.Height, size.Width};
                return;
            }

            if(size.Width == size.Height) {
                // Square grid, transpose in place by swapping across the diagonal
                const int n = size.Width;
                using std::swap;
                for(int y = 0; y < n; ++y) {
                    for(int x = 0; x < y; ++x) {
                        swap(data[size_t(y) * n + x], data[size_t(x) * n + y]);
                    }
                }
                return;
            }

            StorageType newData(data.size());
            const int oldW = size.Width;
            const int oldH = size.Height;
            for(int y = 0; y < oldH; ++y) {
                for(int x = 0; x < oldW; ++x) {
                    newData[size_t(x) * oldH + y] = std::move(data[size_t(y) * oldW + x]);
                }
            }
            data = std::move(newData);
            size = {oldH, oldW};
        }

        /// Returns an O(1) zero-copy transposed view swapping X and Y axes and strides.
        ViewType TransposedView() {
            return {data.data(), {size.Height, size.Width}, {size.Width, 1}};
        }

        /// Returns an O(1) zero-copy const transposed view swapping X and Y axes and strides.
        ConstViewType TransposedView() const {
            return {data.data(), {size.Height, size.Width}, {size.Width, 1}};
        }

        /// Rotates the grid 90 degrees clockwise (old (x, y) moves to (height - 1 - y, x)).
        /// Done in place for square grids.
        void Rotate90() {
            if(size.Width == 0 || size.Height == 0) {
                size = {size.Height, size.Width};
                return;
            }

            if(size.Width == size.Height) {
                // Square grid, rotate in place using 4-way cell cycles
                const int n = size.Width;
                for(int y = 0; y < n / 2; ++y) {
                    for(int x = 0; x < (n + 1) / 2; ++x) {
                        const size_t a = size_t(y) * n + x;
                        const size_t b = size_t(x) * n + (n - 1 - y);
                        const size_t c = size_t(n - 1 - y) * n + (n - 1 - x);
                        const size_t d = size_t(n - 1 - x) * n + y;
                        T_ tmp = std::move(data[a]);
                        data[a] = std::move(data[d]);
                        data[d] = std::move(data[c]);
                        data[c] = std::move(data[b]);
                        data[b] = std::move(tmp);
                    }
                }
                return;
            }

            const int oldW = size.Width;
            const int oldH = size.Height;
            StorageType newData(data.size());
            for(int y = 0; y < oldH; ++y) {
                for(int x = 0; x < oldW; ++x) {
                    newData[size_t(x) * oldH + (oldH - 1 - y)] = std::move(data[size_t(y) * oldW + x]);
                }
            }
            data = std::move(newData);
            size = {oldH, oldW};
        }

        /// Rotates the grid 270 degrees clockwise / 90 degrees counter-clockwise
        /// (old (x, y) moves to (y, width - 1 - x)). Done in place for square grids.
        void Rotate270() {
            if(size.Width == 0 || size.Height == 0) {
                size = {size.Height, size.Width};
                return;
            }

            if(size.Width == size.Height) {
                // Square grid, rotate in place using 4-way cell cycles
                const int n = size.Width;
                for(int y = 0; y < n / 2; ++y) {
                    for(int x = 0; x < (n + 1) / 2; ++x) {
                        const size_t a = size_t(y) * n + x;
                        const size_t b = size_t(x) * n + (n - 1 - y);
                        const size_t c = size_t(n - 1 - y) * n + (n - 1 - x);
                        const size_t d = size_t(n - 1 - x) * n + y;
                        T_ tmp = std::move(data[a]);
                        data[a] = std::move(data[b]);
                        data[b] = std::move(data[c]);
                        data[c] = std::move(data[d]);
                        data[d] = std::move(tmp);
                    }
                }
                return;
            }

            const int oldW = size.Width;
            const int oldH = size.Height;
            StorageType newData(data.size());
            for(int y = 0; y < oldH; ++y) {
                for(int x = 0; x < oldW; ++x) {
                    newData[size_t(oldW - 1 - x) * oldH + y] = std::move(data[size_t(y) * oldW + x]);
                }
            }
            data = std::move(newData);
            size = {oldH, oldW};
        }

        /// Allows access to the underlying storage buffer of the grid.
        StorageType &GetData() {
            return data;
        }

        /// Allows access to the underlying storage buffer of the grid.
        StorageType const &GetData() const {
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
        StorageType data;
        Geometry::Size size = {0, 0};
    };

    /// Swaps the contents of two grids.
    template<class T_, class Traits_>
    void swap(Grid<T_, Traits_> &a, Grid<T_, Traits_> &b) noexcept {
        a.Swap(b);
    }

    /// Returns a GridView translated by (x, y) cells and clipped to the bounds of parent.
    /// Useful for sliding-window scans stopping on `GetTotalSize() > 0` or `GetTotalSize() == initialSize`.
    template<class T_, class Traits_, class O_, class OTraits_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, O_>, int> = 0>
    GridView<T_, Traits_> Translate(GridView<T_, Traits_> view, int x, int y, const Grid<O_, OTraits_> &parent) {
        ASSERT(view.GetTotalSize() == 0 || view.IsCompatible(parent.GetView()),
               "View must belong to the given parent grid");
        return Translate(view, x, y, parent.GetSize());
    }

    /// Returns a GridView translated by offset cells and clipped to the bounds of parent.
    template<class T_, class Traits_, class O_, class OTraits_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, O_>, int> = 0>
    GridView<T_, Traits_> Translate(GridView<T_, Traits_> view, Geometry::Point offset, const Grid<O_, OTraits_> &parent) {
        return Translate(view, offset.X, offset.Y, parent);
    }

    /// Compares a GridView with a Grid for size and element-wise equality.
    template<class O_, class OTraits_, class T_, class Traits_,
             std::enable_if_t<internal::IsEqualityComparable<O_, T_>::value, int> = 0>
    bool operator==(const GridView<O_, OTraits_> &view, const Grid<T_, Traits_> &grid) {
        return view == grid.GetView();
    }

    /// Compares a GridView with a Grid for inequality.
    template<class O_, class OTraits_, class T_, class Traits_,
             std::enable_if_t<internal::IsEqualityComparable<O_, T_>::value, int> = 0>
    bool operator!=(const GridView<O_, OTraits_> &view, const Grid<T_, Traits_> &grid) {
        return !(view == grid.GetView());
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_, class U_,
             std::enable_if_t<!std::is_const_v<U_> &&
                              std::is_assignable_v<std::remove_const_t<U_> &, const O_ &>, int>>
    void GridView<T_, Traits_>::CopyFrom(const Grid<O_, OTraits_> &source, Geometry::Point destination) {
        CopyFrom(source.GetView(), destination);
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_>
    GridView<O_, OTraits_> GridView<T_, Traits_>::On(Grid<O_, OTraits_> &target) const {
        return On(target.GetView());
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_>
    GridView<const O_, OTraits_> GridView<T_, Traits_>::On(const Grid<O_, OTraits_> &target) const {
        return On(target.GetView());
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_>
    GridSelection<O_, OTraits_> GridSelection<T_, Traits_>::On(Grid<O_, OTraits_> &target) const & {
        return On(target.GetView());
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_>
    GridSelection<O_, OTraits_> GridSelection<T_, Traits_>::On(Grid<O_, OTraits_> &target) && {
        return std::move(*this).On(target.GetView());
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_>
    GridSelection<const O_, OTraits_> GridSelection<T_, Traits_>::On(const Grid<O_, OTraits_> &target) const & {
        return On(target.GetView());
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_>
    GridSelection<const O_, OTraits_> GridSelection<T_, Traits_>::On(const Grid<O_, OTraits_> &target) && {
        return std::move(*this).On(target.GetView());
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_>
    RowSelection<O_, OTraits_> RowSelection<T_, Traits_>::On(Grid<O_, OTraits_> &target) const & {
        return On(target.GetView());
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_>
    RowSelection<O_, OTraits_> RowSelection<T_, Traits_>::On(Grid<O_, OTraits_> &target) && {
        return std::move(*this).On(target.GetView());
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_>
    RowSelection<const O_, OTraits_> RowSelection<T_, Traits_>::On(const Grid<O_, OTraits_> &target) const & {
        return On(target.GetView());
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_>
    RowSelection<const O_, OTraits_> RowSelection<T_, Traits_>::On(const Grid<O_, OTraits_> &target) && {
        return std::move(*this).On(target.GetView());
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_>
    ColumnSelection<O_, OTraits_> ColumnSelection<T_, Traits_>::On(Grid<O_, OTraits_> &target) const & {
        return On(target.GetView());
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_>
    ColumnSelection<O_, OTraits_> ColumnSelection<T_, Traits_>::On(Grid<O_, OTraits_> &target) && {
        return std::move(*this).On(target.GetView());
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_>
    ColumnSelection<const O_, OTraits_> ColumnSelection<T_, Traits_>::On(const Grid<O_, OTraits_> &target) const & {
        return On(target.GetView());
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_>
    ColumnSelection<const O_, OTraits_> ColumnSelection<T_, Traits_>::On(const Grid<O_, OTraits_> &target) && {
        return std::move(*this).On(target.GetView());
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, O_>, int>>
    void GridView<T_, Traits_>::Rebind(Grid<O_, OTraits_> &target) {
        Rebind(target.GetView());
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, O_> && std::is_const_v<T_>, int>>
    void GridView<T_, Traits_>::Rebind(const Grid<O_, OTraits_> &target) {
        Rebind(target.GetView());
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, O_>, int>>
    void GridSelection<T_, Traits_>::Rebind(Grid<O_, OTraits_> &target) {
        Rebind(target.GetView());
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, O_> && std::is_const_v<T_>, int>>
    void GridSelection<T_, Traits_>::Rebind(const Grid<O_, OTraits_> &target) {
        Rebind(target.GetView());
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, O_>, int>>
    void RowSelection<T_, Traits_>::Rebind(Grid<O_, OTraits_> &target) {
        Rebind(target.GetView());
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, O_> && std::is_const_v<T_>, int>>
    void RowSelection<T_, Traits_>::Rebind(const Grid<O_, OTraits_> &target) {
        Rebind(target.GetView());
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, O_>, int>>
    void ColumnSelection<T_, Traits_>::Rebind(Grid<O_, OTraits_> &target) {
        Rebind(target.GetView());
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, O_> && std::is_const_v<T_>, int>>
    void ColumnSelection<T_, Traits_>::Rebind(const Grid<O_, OTraits_> &target) {
        Rebind(target.GetView());
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_, class U_,
             std::enable_if_t<!std::is_const_v<U_> &&
                              std::is_assignable_v<std::remove_const_t<U_> &, const O_ &>, int>>
    void GridView<T_, Traits_>::CopyFrom(const Grid<O_, OTraits_> &source, int x, int y) {
        CopyFrom(source.GetView(), Geometry::Point{x, y});
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_, class Conv_, class U_,
             std::enable_if_t<!std::is_const_v<U_> &&
                              internal::IsCellConverterTo<Conv_, O_, std::remove_const_t<U_>>::value, int>>
    void GridView<T_, Traits_>::CopyFrom(const Grid<O_, OTraits_> &source, Conv_ &&conv) {
        CopyFrom(source.GetView(), Geometry::Point{0, 0}, std::forward<Conv_>(conv));
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_, class Conv_, class U_,
             std::enable_if_t<!std::is_const_v<U_> &&
                              internal::IsCellConverterTo<Conv_, O_, std::remove_const_t<U_>>::value, int>>
    void GridView<T_, Traits_>::CopyFrom(const Grid<O_, OTraits_> &source, Geometry::Point destination, Conv_ &&conv) {
        CopyFrom(source.GetView(), destination, std::forward<Conv_>(conv));
    }

    template<class T_, class Traits_>
    template<class O_, class OTraits_, class Conv_, class U_,
             std::enable_if_t<!std::is_const_v<U_> &&
                              internal::IsCellConverterTo<Conv_, O_, std::remove_const_t<U_>>::value, int>>
    void GridView<T_, Traits_>::CopyFrom(const Grid<O_, OTraits_> &source, int x, int y, Conv_ &&conv) {
        CopyFrom(source.GetView(), Geometry::Point{x, y}, std::forward<Conv_>(conv));
    }

    template<class T_, class Traits_>
    Grid<std::remove_const_t<T_>, Traits_> GridView<T_, Traits_>::ToGrid() const {
        Grid<std::remove_const_t<T_>, Traits_> result;
        const size_t total = GetTotalSize();
        result.size = size;
        if(total == 0) {
            return result;
        }

        auto &vec = result.GetData();
        if(stride.Width == 1 && stride.Height == size.Width) {
            // A continuous view, direct copy
            vec.assign(data, data + total);
        }
        else {
            vec.reserve(total);
            for(int y = 0; y < size.Height; ++y) {
                const T_ *rowPtr = data + y * stride.Height;
                for(int x = 0; x < size.Width; ++x) {
                    vec.emplace_back(rowPtr[x * stride.Width]);
                }
            }
        }
        return result;
    }

    template<class T_, class Traits_>
    template<class DestT_, std::enable_if_t<std::is_constructible_v<DestT_, const T_ &>, int>>
    Grid<DestT_> GridView<T_, Traits_>::ToGrid() const {
        Grid<DestT_> result;
        const size_t total = GetTotalSize();
        result.size = size;
        if(total == 0) {
            return result;
        }

        auto &vec = result.GetData();
        if(stride.Width == 1 && stride.Height == size.Width && std::is_assignable_v<DestT_ &, const T_ &>) {
            // A continuous view, direct copy
            vec.assign(data, data + total);
        }
        else {
            vec.reserve(total);
            for(int y = 0; y < size.Height; ++y) {
                const T_ *rowPtr = data + y * stride.Height;
                for(int x = 0; x < size.Width; ++x) {
                    vec.emplace_back(rowPtr[x * stride.Width]);
                }
            }
        }
        return result;
    }

    template<class T_, class Traits_>
    template<class Conv_, std::enable_if_t<internal::CellConverterTraits<Conv_, T_>::IsValid, int>>
    Grid<std::decay_t<typename internal::CellConverterTraits<Conv_, T_>::ReturnType>>
    GridView<T_, Traits_>::ToGrid(Conv_ &&conv) const {
        using DestT = std::decay_t<typename internal::CellConverterTraits<Conv_, T_>::ReturnType>;
        return ToGrid<DestT>(std::forward<Conv_>(conv));
    }

    template<class T_, class Traits_>
    template<class DestT_, class Conv_,
             std::enable_if_t<internal::IsCellConstructibleConverterTo<Conv_, T_, DestT_>::value, int>>
    Grid<DestT_> GridView<T_, Traits_>::ToGrid(Conv_ &&conv) const {
        Grid<DestT_> result;
        const size_t total = GetTotalSize();
        result.size = size;
        if(total == 0) {
            return result;
        }

        auto &vec = result.GetData();
        vec.reserve(total);
        for(int y = 0; y < size.Height; ++y) {
            const T_ *rowPtr = data + y * stride.Height;
            for(int x = 0; x < size.Width; ++x) {
                vec.emplace_back(internal::InvokeCellConverter(
                    conv, Geometry::Point{x, y}, rowPtr[x * stride.Width]));
            }
        }
        return result;
    }

}

#include "Algorithms.h"
#include "Operators.h"