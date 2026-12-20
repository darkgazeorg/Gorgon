#pragma once

#include "GridIterator.h"
#include "GridView.h"

#include "../Graphics.h"
#include "../Geometry/Size.h"
#include "../Geometry/Rectangle.h"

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
    template<class T_>
    class Grid {
        template<class> friend class GridView;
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
            size(size)
        {
            ASSERT(size.Width >= 0 && size.Height >= 0, "Grid size cannot be negative");
            data.assign(size_t(size.Width) * size.Height, defaultValue);
        }

        /// Construct a Grid with the given size. The grid is initialized with default values.
        explicit Grid(int width, int height, T_ defaultValue = T_()) :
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
        void Swap(Grid<T_> &other) noexcept {
            using std::swap;

            swap(this->data, other.data);
            swap(this->size, other.size);
        }

        /// Discards all existing contents and recreates the grid with the given size,
        /// filling every cell with newValue.
        void Recreate(Geometry::Size newSize, const T_ &newValue = T_{}) {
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
        void Recreate(int width, int height, const T_ &newValue = T_{}) {
            Recreate({width, height}, newValue);
        }

        /// Resizes the grid while preserving existing contents anchored at the top-left (0, 0).
        /// Newly exposed cells are filled with newValue.
        void Resize(Geometry::Size newSize, const T_ &newValue = T_{}) {
            ResizeCanvas(newSize, Geometry::Point{0, 0}, newValue);
        }

        /// Resizes the grid while preserving existing contents anchored at the top-left (0, 0).
        /// Newly exposed cells are filled with newValue.
        void Resize(int width, int height, const T_ &newValue = T_{}) {
            Resize({width, height}, newValue);
        }

        /// Resizes the grid canvas, placing the existing grid so its top-left corner lands at
        /// location in the new grid. Cells outside the new bounds are cropped; newly exposed
        /// cells are filled with newValue.
        void ResizeCanvas(Geometry::Size newSize, Geometry::Point location, const T_ &newValue = T_{}) {
            ASSERT(newSize.Width >= 0 && newSize.Height >= 0, "Grid size cannot be negative");

            if(newSize == size && location.X == 0 && location.Y == 0) {
                return;
            }

            const size_t total = size_t(newSize.Width) * newSize.Height;
            if(total == 0) {
                data.clear();
                size = newSize;
                return;
            }

            if(newSize.Width == size.Width && location.X == 0 && location.Y == 0) {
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

            std::vector<T_> newData(total, newValue);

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
        void ResizeCanvas(Geometry::Size newSize, Graphics::Placement placement, const T_ &newValue = T_{}) {
            ResizeCanvas(newSize, Graphics::CalculateOffset(placement, newSize - size), newValue);
        }

        /// Resizes the grid canvas, placing the existing grid so its top-left corner lands at
        /// (x, y) in the new grid. Cells outside the new bounds are cropped; newly exposed
        /// cells are filled with newValue.
        void ResizeCanvas(Geometry::Size newSize, int x, int y, const T_ &newValue = T_{}) {
            ResizeCanvas(newSize, Geometry::Point{x, y}, newValue);
        }

        /// Resizes the grid canvas, aligning the existing grid according to placement.
        /// Cells outside the new bounds are cropped; newly exposed cells are filled with newValue.
        void ResizeCanvas(int width, int height, Graphics::Placement placement, const T_ &newValue = T_{}) {
            ResizeCanvas({width, height}, placement, newValue);
        }

        /// Resizes the grid canvas, placing the existing grid so its top-left corner lands at
        /// location in the new grid. Cells outside the new bounds are cropped; newly exposed
        /// cells are filled with newValue.
        void ResizeCanvas(int width, int height, Geometry::Point location, const T_ &newValue = T_{}) {
            ResizeCanvas({width, height}, location, newValue);
        }

        /// Resizes the grid canvas, placing the existing grid so its top-left corner lands at
        /// (x, y) in the new grid. Cells outside the new bounds are cropped; newly exposed
        /// cells are filled with newValue.
        void ResizeCanvas(int width, int height, int x, int y, const T_ &newValue = T_{}) {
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
            ASSERT(rect.X >= 0 && rect.Y >= 0 && rect.Width >= 0 && rect.Height >= 0 &&
                   rect.X + rect.Width <= size.Width && rect.Y + rect.Height <= size.Height,
                   "Slice rectangle out of bounds");
            return {data.data() + rect.X + rect.Y * size.Width, {rect.Width, rect.Height}, {1, size.Width}};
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

        /// Returns a GridSelection containing the valid in-bounds neighbors of p in row-major order.
        /// Note: GridSelection is heavier in memory and slower than GridView.
        GridSelection<T_> Neighbors(Geometry::Point p, Connectivity connectivity = Connectivity::Four) {
            return GetView().Neighbors(p, connectivity);
        }

        /// Returns a GridSelection containing the valid in-bounds neighbors of (x, y) in row-major order.
        GridSelection<T_> Neighbors(int x, int y, Connectivity connectivity = Connectivity::Four) {
            return GetView().Neighbors(x, y, connectivity);
        }

        /// Returns a const GridSelection containing the valid in-bounds neighbors of p in row-major order.
        /// Note: GridSelection is heavier in memory and slower than GridView.
        GridSelection<const T_> Neighbors(Geometry::Point p, Connectivity connectivity = Connectivity::Four) const {
            return GetView().Neighbors(p, connectivity);
        }

        /// Returns a const GridSelection containing the valid in-bounds neighbors of (x, y) in row-major order.
        GridSelection<const T_> Neighbors(int x, int y, Connectivity connectivity = Connectivity::Four) const {
            return GetView().Neighbors(x, y, connectivity);
        }

        /// Calls fn for every element in this grid. Supports `(Point, T&)`, `(int x, int y, T&)`, or `(T&)`.
        template<class Fn_>
        void ForEach(Fn_ &&fn);

        /// Calls fn for every element in this const grid.
        template<class Fn_>
        void ForEach(Fn_ &&fn) const;

        /// Randomly shuffles all elements in this grid using the given RNG.
        template<class URBG_>
        void Shuffle(URBG_ &&rng);

        /// Randomly shuffles all elements in this grid using the default RNG.
        void Shuffle();

        /// Returns indices of all rows matching the given view predicate, cell predicate, or value.
        template<class... Args_>
        std::vector<int> FindRows(Args_ &&...args) const;

        /// Returns indices of all columns matching the given view predicate, cell predicate, or value.
        template<class... Args_>
        std::vector<int> FindColumns(Args_ &&...args) const;

        /// Fills this grid randomly using a generator, range, or choice vector.
        template<class... Args_>
        void RandomFill(Args_ &&...args);

        /// Fills this grid by sampling uniformly from an initializer list using the given RNG.
        template<class URBG_>
        void RandomFill(std::initializer_list<T_> choices, URBG_ &&rng);

        /// Fills this grid by sampling uniformly from an initializer list using the default RNG.
        void RandomFill(std::initializer_list<T_> choices);

        /// Finds the connected region containing the start cell using iterative BFS.
        template<class... Args_>
        GridSelection<T_> FloodFind(Args_ &&...args);

        /// Finds the connected region containing the start cell as a const GridSelection.
        template<class... Args_>
        GridSelection<const T_> FloodFind(Args_ &&...args) const;

        /// Flood-fills the connected region containing the start cell and returns the filled count.
        template<class... Args_>
        size_t FloodFill(Args_ &&...args);

        /// Shifts all elements upward by amount rows, filling vacated bottom rows with fillValue.
        void ShiftUp(int amount = 1, const T_ &fillValue = T_{});

        /// Shifts all elements downward by amount rows, filling vacated top rows with fillValue.
        void ShiftDown(int amount = 1, const T_ &fillValue = T_{});

        /// Shifts all elements leftward by amount columns, filling vacated right columns with fillValue.
        void ShiftLeft(int amount = 1, const T_ &fillValue = T_{});

        /// Shifts all elements rightward by amount columns, filling vacated left columns with fillValue.
        void ShiftRight(int amount = 1, const T_ &fillValue = T_{});

        /// Rotates all rows upward by amount with wrap-around.
        void RotateUp(int amount = 1);

        /// Rotates all rows downward by amount with wrap-around.
        void RotateDown(int amount = 1);

        /// Rotates all columns leftward by amount with wrap-around.
        void RotateLeft(int amount = 1);

        /// Rotates all columns rightward by amount with wrap-around.
        void RotateRight(int amount = 1);

        /// Removes a single row and shifts remaining rows in the given direction (Up or Down).
        void RemoveRowWithShift(int row, ShiftDirection shift = ShiftDirection::Down, const T_ &fillValue = T_{});

        /// Removes multiple rows in a single pass and shifts remaining rows (Up or Down).
        void RemoveRowsWithShift(std::vector<int> rows, ShiftDirection shift = ShiftDirection::Down, const T_ &fillValue = T_{});

        /// Removes a single column and shifts remaining columns in the given direction (Left or Right).
        void RemoveColumnWithShift(int column, ShiftDirection shift = ShiftDirection::Left, const T_ &fillValue = T_{});

        /// Removes multiple columns in a single pass and shifts remaining columns (Left or Right).
        void RemoveColumnsWithShift(std::vector<int> columns, ShiftDirection shift = ShiftDirection::Left, const T_ &fillValue = T_{});

        /// Removes cells matching a selection, predicate, or value and shifts remaining cells.
        template<class... Args_>
        size_t RemoveWithShift(Args_ &&...args);

        /// Replaces the grid's internal data and size with the given vector.
        /// Throws std::invalid_argument if newData.size() does not match newSize.Width * newSize.Height.
        void Assign(std::vector<T_> newData, Geometry::Size newSize) {
            ASSERT(newSize.Width >= 0 && newSize.Height >= 0, "Grid size cannot be negative");

            const size_t expected = size_t(newSize.Width) * newSize.Height;
            if(newData.size() != expected) {
                throw std::invalid_argument("Data size does not match grid dimensions");
            }

            data = std::move(newData);
            size = newSize;
        }

        /// Replaces the grid's internal data and size with the given vector.
        /// Throws std::invalid_argument if newData.size() does not match width * height.
        void Assign(std::vector<T_> newData, int width, int height) {
            Assign(std::move(newData), Geometry::Size{width, height});
        }

        /// Replaces this grid's contents and dimensions by copying all elements from the given view.
        void Assign(GridView<const T_> view) {
            const Geometry::Size newSize = view.GetSize();
            const size_t total = view.GetTotalSize();

            if(total == 0) {
                data.clear();
                size = newSize;
                return;
            }

            const auto vStride = view.GetStride();
            if(vStride.Width == 1 && vStride.Height == newSize.Width) {
                data.assign(view.GetData(), view.GetData() + total);
            }
            else {
                std::vector<T_> newData;
                newData.reserve(total);
                for(int y = 0; y < newSize.Height; ++y) {
                    const T_ *rowPtr = view.GetData() + y * vStride.Height;
                    for(int x = 0; x < newSize.Width; ++x) {
                        newData.push_back(rowPtr[x * vStride.Width]);
                    }
                }
                data = std::move(newData);
            }
            size = newSize;
        }

        /// Fills every cell in the grid with the given value.
        void Fill(const T_ &value) {
            std::fill(data.begin(), data.end(), value);
        }

        /// Copies elements from source into this grid placed so source's top-left lands at destination.
        /// Portions falling outside either grid are clipped. Safe for overlapping self-copies.
        void CopyFrom(GridView<const T_> source, Geometry::Point destination = {0, 0}) {
            GetView().CopyFrom(source, destination);
        }

        /// Copies elements from source into this grid placed so source's top-left lands at (x, y).
        /// Portions falling outside either grid are clipped. Safe for overlapping self-copies.
        void CopyFrom(GridView<const T_> source, int x, int y) {
            GetView().CopyFrom(source, Geometry::Point{x, y});
        }

        /// Compares two grids for size and element-wise equality.
        bool operator==(const Grid &other) const {
            return size == other.size && data == other.data;
        }

        /// Compares two grids for inequality.
        bool operator!=(const Grid &other) const {
            return !(*this == other);
        }

        /// Compares this grid with a GridView for size and element-wise equality.
        template<class O_, std::enable_if_t<std::is_same_v<T_, std::remove_const_t<O_>>, int> = 0>
        bool operator==(const GridView<O_> &other) const {
            return GetView() == other;
        }

        /// Compares this grid with a GridView for inequality.
        template<class O_, std::enable_if_t<std::is_same_v<T_, std::remove_const_t<O_>>, int> = 0>
        bool operator!=(const GridView<O_> &other) const {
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
            std::reverse(data.begin(), data.end());
        }

        /// Transposes the grid, swapping rows and columns. Done in place for square grids.
        void Transpose() {
            if(size.Width == 0 || size.Height == 0) {
                size = {size.Height, size.Width};
                return;
            }

            if(size.Width == size.Height) {
                const int n = size.Width;
                using std::swap;
                for(int y = 0; y < n; ++y) {
                    for(int x = 0; x < y; ++x) {
                        swap(data[size_t(y) * n + x], data[size_t(x) * n + y]);
                    }
                }
                return;
            }

            std::vector<T_> newData(data.size());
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

        /// Rotates the grid 90 degrees clockwise (old (x, y) moves to (height - 1 - y, x)).
        /// Done in place for square grids.
        void Rotate90() {
            if(size.Width == 0 || size.Height == 0) {
                size = {size.Height, size.Width};
                return;
            }

            if(size.Width == size.Height) {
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
            std::vector<T_> newData(data.size());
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
            std::vector<T_> newData(data.size());
            for(int y = 0; y < oldH; ++y) {
                for(int x = 0; x < oldW; ++x) {
                    newData[size_t(oldW - 1 - x) * oldH + y] = std::move(data[size_t(y) * oldW + x]);
                }
            }
            data = std::move(newData);
            size = {oldH, oldW};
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
        Geometry::Size size = {0, 0};
    };

    /// Swaps the contents of two grids.
    template<class T_>
    void swap(Grid<T_> &a, Grid<T_> &b) noexcept {
        a.Swap(b);
    }

    /// Compares a GridView with a Grid for size and element-wise equality.
    template<class O_, class T_, std::enable_if_t<std::is_same_v<std::remove_const_t<O_>, T_>, int> = 0>
    bool operator==(const GridView<O_> &view, const Grid<T_> &grid) {
        return view == grid.GetView();
    }

    /// Compares a GridView with a Grid for inequality.
    template<class O_, class T_, std::enable_if_t<std::is_same_v<std::remove_const_t<O_>, T_>, int> = 0>
    bool operator!=(const GridView<O_> &view, const Grid<T_> &grid) {
        return !(view == grid.GetView());
    }

    template<class T_>
    Grid<std::remove_const_t<T_>> GridView<T_>::ToGrid() const {
        using RawT = std::remove_const_t<T_>;
        Grid<RawT> result;
        const size_t total = GetTotalSize();
        result.size = size;
        if(total == 0) {
            return result;
        }

        auto &vec = result.GetData();
        if(stride.Width == 1 && stride.Height == size.Width) {
            vec.assign(data, data + total);
        }
        else {
            vec.reserve(total);
            for(int y = 0; y < size.Height; ++y) {
                const T_ *rowPtr = data + y * stride.Height;
                for(int x = 0; x < size.Width; ++x) {
                    vec.push_back(rowPtr[x * stride.Width]);
                }
            }
        }
        return result;
    }

}

#include "GridAlgorithms.h"