#pragma once

#include "Internal.h"

#include "../../Utils/Assert.h"
#include "../../Geometry/Size.h"
#include "../../Geometry/Point.h"
#include "../../Geometry/PointList.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <type_traits>
#include <utility>
#include <vector>

namespace Gorgon::Containers {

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
    template<class T_, class Traits_>
    class GridSelection {
        template<class, class> friend class GridSelection;
        template<class, class> friend class GridView;
    public:
        /// The element type (may be const-qualified).
        using ValueType = T_;
        /// The unqualified underlying value type.
        using RawType = std::remove_const_t<T_>;
        /// Traits controlling empty value, walkability, opacity, and default connectivity.
        using Traits = Traits_;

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
        GridSelection(const GridView<T_, Traits_> &view, Geometry::PointList<Geometry::Point> points);

        /// Converts a GridView into a GridSelection containing all cells in row-major order.
        /// Note: heavier in memory and slower than GridView.
        GridSelection(const GridView<T_, Traits_> &view);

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

        /// Rebinds this selection's coordinates onto another GridView (copies coordinate list).
        /// Supports different element types and traits. Debug ASSERTs verify matching grid bounds.
        template<class O_, class OTraits_>
        GridSelection<O_, OTraits_> On(GridView<O_, OTraits_> target) const &;

        /// Rebinds this selection's coordinates onto another GridView (moves coordinate list).
        template<class O_, class OTraits_>
        GridSelection<O_, OTraits_> On(GridView<O_, OTraits_> target) &&;

        /// Rebinds this selection's coordinates onto another Grid (copies coordinate list).
        template<class O_, class OTraits_>
        GridSelection<O_, OTraits_> On(Grid<O_, OTraits_> &target) const &;

        /// Rebinds this selection's coordinates onto another Grid (moves coordinate list).
        template<class O_, class OTraits_>
        GridSelection<O_, OTraits_> On(Grid<O_, OTraits_> &target) &&;

        /// Rebinds this selection's coordinates onto a const Grid (copies coordinate list).
        template<class O_, class OTraits_>
        GridSelection<const O_, OTraits_> On(const Grid<O_, OTraits_> &target) const &;

        /// Rebinds this selection's coordinates onto a const Grid (moves coordinate list).
        template<class O_, class OTraits_>
        GridSelection<const O_, OTraits_> On(const Grid<O_, OTraits_> &target) &&;

        /// Rebinds this selection in place onto another GridView without copying coordinates.
        /// Requires the same underlying element type and compatible constness (traits may differ).
        /// Debug ASSERTs verify matching grid bounds.
        template<class O_, class OTraits_,
                 std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>> &&
                                  (!std::is_const_v<O_> || std::is_const_v<T_>), int> = 0>
        void Rebind(GridView<O_, OTraits_> target);

        /// Rebinds this selection in place onto another Grid without copying coordinates.
        template<class O_, class OTraits_,
                 std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, O_>, int> = 0>
        void Rebind(Grid<O_, OTraits_> &target);

        /// Rebinds this const selection in place onto a const Grid without copying coordinates.
        template<class O_, class OTraits_,
                 std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, O_> && std::is_const_v<T_>, int> = 0>
        void Rebind(const Grid<O_, OTraits_> &target);

        /// Allows converting a mutable GridSelection to a const GridSelection.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        operator GridSelection<const U_, Traits_>() const {
            return GridSelection<const U_, Traits_>(data, size, stride, points.Duplicate());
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

        /// Writes the number of selected points into out and returns *this for chaining.
        template<class CountT_, std::enable_if_t<std::is_integral_v<CountT_> && !std::is_same_v<CountT_, bool>, int> = 0>
        GridSelection &StoreCount(CountT_ &out) & {
            out = static_cast<CountT_>(GetCount());
            return *this;
        }

        /// Writes the number of selected points into out and returns *this for chaining.
        template<class CountT_, std::enable_if_t<std::is_integral_v<CountT_> && !std::is_same_v<CountT_, bool>, int> = 0>
        const GridSelection &StoreCount(CountT_ &out) const & {
            out = static_cast<CountT_>(GetCount());
            return *this;
        }

        /// Writes the number of selected points into out and returns *this for chaining.
        template<class CountT_, std::enable_if_t<std::is_integral_v<CountT_> && !std::is_same_v<CountT_, bool>, int> = 0>
        GridSelection &&StoreCount(CountT_ &out) && {
            out = static_cast<CountT_>(GetCount());
            return std::move(*this);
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

        /// Fills every selected cell with Traits::EmptyValue().
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void Clear() {
            Fill(Traits_::EmptyValue());
        }

        /// Fills every selected cell by invoking gen. Supports `gen(Point)`, `gen(int x, int y)`, or `gen()`.
        template<class Gen_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> && internal::IsGeneratorTo<Gen_, RawType>::value, int> = 0>
        void Generate(Gen_ &&gen);

        /// Retains only selected cells for which pred returns true (discards non-matching cells).
        /// Supports predicates taking `(Point, const T&)` or `(const T&)`.
        /// Returns a filtered copy retaining only selected cells for which pred returns true.
        template<class Pred_,
                 std::enable_if_t<std::is_invocable_r_v<bool, Pred_ &, Geometry::Point, const RawType &> ||
                                  std::is_invocable_r_v<bool, Pred_ &, const RawType &>, int> = 0>
        GridSelection Filter(Pred_ &&pred) const & {
            GridSelection copy = Duplicate();
            return std::move(copy).Filter(std::forward<Pred_>(pred));
        }

        /// Retains only selected cells for which pred returns true (moves in place).
        template<class Pred_,
                 std::enable_if_t<std::is_invocable_r_v<bool, Pred_ &, Geometry::Point, const RawType &> ||
                                  std::is_invocable_r_v<bool, Pred_ &, const RawType &>, int> = 0>
        GridSelection Filter(Pred_ &&pred) && {
            auto &vec = points.Points;
            vec.erase(std::remove_if(vec.begin(), vec.end(), [&](const Geometry::Point &pt) {
                ASSERT(IsInside(pt), "Selected point out of grid bounds");
                return !internal::InvokeCellPred(pred, pt, static_cast<const RawType &>(data[pt.X * stride.Width + pt.Y * stride.Height]));
            }), vec.end());
            return std::move(*this);
        }

        /// Returns a filtered copy retaining only selected cells equal to value.
        template<class Val_,
                 std::enable_if_t<!std::is_invocable_v<Val_ &, Geometry::Point, const RawType &> &&
                                  !std::is_invocable_v<Val_ &, const RawType &> &&
                                  internal::IsEqualityComparable<RawType, Val_>::value, int> = 0>
        GridSelection Filter(const Val_ &value) const & {
            return Filter([&](const RawType &cell) { return cell == value; });
        }

        /// Retains only selected cells equal to value (moves in place).
        template<class Val_,
                 std::enable_if_t<!std::is_invocable_v<Val_ &, Geometry::Point, const RawType &> &&
                                  !std::is_invocable_v<Val_ &, const RawType &> &&
                                  internal::IsEqualityComparable<RawType, Val_>::value, int> = 0>
        GridSelection Filter(const Val_ &value) && {
            return std::move(*this).Filter([&](const RawType &cell) { return cell == value; });
        }

        /// Returns a filtered copy retaining only selected cells considered empty by Traits::IsEmpty.
        GridSelection KeepEmpty() const & {
            return Filter([](const RawType &cell) { return Traits_::IsEmpty(cell); });
        }

        /// Retains only selected cells considered empty by Traits::IsEmpty (moves in place).
        GridSelection KeepEmpty() && {
            return std::move(*this).Filter([](const RawType &cell) { return Traits_::IsEmpty(cell); });
        }

        /// Returns a filtered copy retaining only selected cells not considered empty by Traits::IsEmpty.
        GridSelection KeepNotEmpty() const & {
            return Filter([](const RawType &cell) { return !Traits_::IsEmpty(cell); });
        }

        /// Retains only selected cells not considered empty by Traits::IsEmpty (moves in place).
        GridSelection KeepNotEmpty() && {
            return std::move(*this).Filter([](const RawType &cell) { return !Traits_::IsEmpty(cell); });
        }

        /// Returns a filtered copy removing selected cells for which pred returns true.
        /// Supports predicates taking `(Point, const T&)` or `(const T&)`.
        template<class Pred_,
                 std::enable_if_t<std::is_invocable_r_v<bool, Pred_ &, Geometry::Point, const RawType &> ||
                                  std::is_invocable_r_v<bool, Pred_ &, const RawType &>, int> = 0>
        GridSelection Remove(Pred_ &&pred) const & {
            GridSelection copy = Duplicate();
            return std::move(copy).Remove(std::forward<Pred_>(pred));
        }

        /// Removes selected cells for which pred returns true (moves in place).
        template<class Pred_,
                 std::enable_if_t<std::is_invocable_r_v<bool, Pred_ &, Geometry::Point, const RawType &> ||
                                  std::is_invocable_r_v<bool, Pred_ &, const RawType &>, int> = 0>
        GridSelection Remove(Pred_ &&pred) && {
            auto &vec = points.Points;
            vec.erase(std::remove_if(vec.begin(), vec.end(), [&](const Geometry::Point &pt) {
                ASSERT(IsInside(pt), "Selected point out of grid bounds");
                return internal::InvokeCellPred(pred, pt, static_cast<const RawType &>(data[pt.X * stride.Width + pt.Y * stride.Height]));
            }), vec.end());
            return std::move(*this);
        }

        /// Returns a filtered copy removing selected cells equal to value.
        template<class Val_,
                 std::enable_if_t<!std::is_invocable_v<Val_ &, Geometry::Point, const RawType &> &&
                                  !std::is_invocable_v<Val_ &, const RawType &> &&
                                  internal::IsEqualityComparable<RawType, Val_>::value, int> = 0>
        GridSelection Remove(const Val_ &value) const & {
            return Remove([&](const RawType &cell) { return cell == value; });
        }

        /// Removes selected cells equal to value (moves in place).
        template<class Val_,
                 std::enable_if_t<!std::is_invocable_v<Val_ &, Geometry::Point, const RawType &> &&
                                  !std::is_invocable_v<Val_ &, const RawType &> &&
                                  internal::IsEqualityComparable<RawType, Val_>::value, int> = 0>
        GridSelection Remove(const Val_ &value) && {
            return std::move(*this).Remove([&](const RawType &cell) { return cell == value; });
        }

        /// Returns a filtered copy removing selected cells considered empty by Traits::IsEmpty.
        GridSelection RemoveEmpty() const & {
            return Remove([](const RawType &cell) { return Traits_::IsEmpty(cell); });
        }

        /// Removes selected cells considered empty by Traits::IsEmpty (moves in place).
        GridSelection RemoveEmpty() && {
            return std::move(*this).Remove([](const RawType &cell) { return Traits_::IsEmpty(cell); });
        }

        /// Returns a filtered copy removing selected cells not considered empty by Traits::IsEmpty.
        GridSelection RemoveNotEmpty() const & {
            return Remove([](const RawType &cell) { return !Traits_::IsEmpty(cell); });
        }

        /// Removes selected cells not considered empty by Traits::IsEmpty (moves in place).
        GridSelection RemoveNotEmpty() && {
            return std::move(*this).Remove([](const RawType &cell) { return !Traits_::IsEmpty(cell); });
        }

        /// Returns an empty selection if fewer than minCount cells are selected; otherwise returns a copy.
        GridSelection RejectFewer(size_t minCount) const & {
            GridSelection copy = Duplicate();
            return std::move(copy).RejectFewer(minCount);
        }

        /// Clears and returns this selection if fewer than minCount cells are selected (moves in place).
        GridSelection RejectFewer(size_t minCount) && {
            if(GetCount() < minCount) {
                points.Clear();
            }
            return std::move(*this);
        }

        /// Returns an empty selection if more than maxCount cells are selected; otherwise returns a copy.
        GridSelection RejectOver(size_t maxCount) const & {
            GridSelection copy = Duplicate();
            return std::move(copy).RejectOver(maxCount);
        }

        /// Clears and returns this selection if more than maxCount cells are selected (moves in place).
        GridSelection RejectOver(size_t maxCount) && {
            if(GetCount() > maxCount) {
                points.Clear();
            }
            return std::move(*this);
        }

        /// Returns an empty selection if condition is true; otherwise returns a copy.
        template<class Bool_, std::enable_if_t<std::is_same_v<std::decay_t<Bool_>, bool>, int> = 0>
        GridSelection Reject(Bool_ condition) const & {
            GridSelection copy = Duplicate();
            return std::move(copy).Reject(condition);
        }

        /// Clears and returns this selection if condition is true (moves in place).
        template<class Bool_, std::enable_if_t<std::is_same_v<std::decay_t<Bool_>, bool>, int> = 0>
        GridSelection Reject(Bool_ condition) && {
            if(condition) {
                points.Clear();
            }
            return std::move(*this);
        }

        /// Returns an empty selection if selected cells satisfy pred under mode; otherwise returns a copy.
        /// Supports predicates taking `(Point, const T&)` or `(const T&)`.
        template<class Pred_,
                 std::enable_if_t<std::is_invocable_r_v<bool, Pred_ &, Geometry::Point, const RawType &> ||
                                  std::is_invocable_r_v<bool, Pred_ &, const RawType &>, int> = 0>
        GridSelection Reject(Pred_ &&pred, MatchMode mode = MatchMode::Any) const & {
            GridSelection copy = Duplicate();
            return std::move(copy).Reject(std::forward<Pred_>(pred), mode);
        }

        /// Clears and returns this selection if selected cells satisfy pred under mode (moves in place).
        template<class Pred_,
                 std::enable_if_t<std::is_invocable_r_v<bool, Pred_ &, Geometry::Point, const RawType &> ||
                                  std::is_invocable_r_v<bool, Pred_ &, const RawType &>, int> = 0>
        GridSelection Reject(Pred_ &&pred, MatchMode mode = MatchMode::Any) && {
            if(!points.IsEmpty()) {
                bool shouldReject = false;
                switch(mode) {
                    case MatchMode::Any:
                        for(const auto &pt : points.Points) {
                            ASSERT(IsInside(pt), "Selected point out of grid bounds");
                            if(internal::InvokeCellPred(pred, pt, static_cast<const RawType &>(data[pt.X * stride.Width + pt.Y * stride.Height]))) {
                                shouldReject = true;
                                break;
                            }
                        }
                        break;
                    case MatchMode::All:
                        shouldReject = true;
                        for(const auto &pt : points.Points) {
                            ASSERT(IsInside(pt), "Selected point out of grid bounds");
                            if(!internal::InvokeCellPred(pred, pt, static_cast<const RawType &>(data[pt.X * stride.Width + pt.Y * stride.Height]))) {
                                shouldReject = false;
                                break;
                            }
                        }
                        break;
                    case MatchMode::None:
                        shouldReject = true;
                        for(const auto &pt : points.Points) {
                            ASSERT(IsInside(pt), "Selected point out of grid bounds");
                            if(internal::InvokeCellPred(pred, pt, static_cast<const RawType &>(data[pt.X * stride.Width + pt.Y * stride.Height]))) {
                                shouldReject = false;
                                break;
                            }
                        }
                        break;
                }
                if(shouldReject) {
                    points.Clear();
                }
            }
            return std::move(*this);
        }

        /// Returns an empty selection if selected cells equal value under mode; otherwise returns a copy.
        template<class Val_,
                 std::enable_if_t<!std::is_invocable_v<Val_ &, Geometry::Point, const RawType &> &&
                                  !std::is_invocable_v<Val_ &, const RawType &> &&
                                  internal::IsEqualityComparable<RawType, Val_>::value, int> = 0>
        GridSelection Reject(const Val_ &value, MatchMode mode) const & {
            return Reject([&](const RawType &cell) { return cell == value; }, mode);
        }

        /// Clears and returns this selection if selected cells equal value under mode (moves in place).
        template<class Val_,
                 std::enable_if_t<!std::is_invocable_v<Val_ &, Geometry::Point, const RawType &> &&
                                  !std::is_invocable_v<Val_ &, const RawType &> &&
                                  internal::IsEqualityComparable<RawType, Val_>::value, int> = 0>
        GridSelection Reject(const Val_ &value, MatchMode mode) && {
            return std::move(*this).Reject([&](const RawType &cell) { return cell == value; }, mode);
        }

        /// Returns an empty selection if any selected cell equals value; otherwise returns a copy.
        template<class Val_,
                 std::enable_if_t<!std::is_same_v<std::decay_t<Val_>, bool> &&
                                  !std::is_invocable_v<Val_ &, Geometry::Point, const RawType &> &&
                                  !std::is_invocable_v<Val_ &, const RawType &> &&
                                  internal::IsEqualityComparable<RawType, Val_>::value, int> = 0>
        GridSelection Reject(const Val_ &value) const & {
            return Reject([&](const RawType &cell) { return cell == value; }, MatchMode::Any);
        }

        /// Clears and returns this selection if any selected cell equals value (moves in place).
        template<class Val_,
                 std::enable_if_t<!std::is_same_v<std::decay_t<Val_>, bool> &&
                                  !std::is_invocable_v<Val_ &, Geometry::Point, const RawType &> &&
                                  !std::is_invocable_v<Val_ &, const RawType &> &&
                                  internal::IsEqualityComparable<RawType, Val_>::value, int> = 0>
        GridSelection Reject(const Val_ &value) && {
            return std::move(*this).Reject([&](const RawType &cell) { return cell == value; }, MatchMode::Any);
        }

        /// Returns a copy randomly retaining each selected cell independently with probability ratio (clamped to [0, 1]).
        template<class Real_, class URBG_, std::enable_if_t<std::is_floating_point_v<Real_>, int> = 0>
        GridSelection FilterRandomly(Real_ ratio, URBG_ &&rng) const & {
            GridSelection copy = Duplicate();
            return std::move(copy).FilterRandomly(ratio, std::forward<URBG_>(rng));
        }

        /// Randomly retains each selected cell independently with probability ratio (moves in place).
        template<class Real_, class URBG_, std::enable_if_t<std::is_floating_point_v<Real_>, int> = 0>
        GridSelection FilterRandomly(Real_ ratio, URBG_ &&rng) && {
            internal::FilterVectorRandomlyRatio(points.Points, double(ratio), rng);
            return std::move(*this);
        }

        /// Returns a copy randomly retaining each selected cell independently with probability ratio using the default RNG.
        template<class Real_, std::enable_if_t<std::is_floating_point_v<Real_>, int> = 0>
        GridSelection FilterRandomly(Real_ ratio) const & {
            return FilterRandomly(ratio, internal::DefaultGridRng());
        }

        /// Randomly retains each selected cell independently with probability ratio using the default RNG (moves in place).
        template<class Real_, std::enable_if_t<std::is_floating_point_v<Real_>, int> = 0>
        GridSelection FilterRandomly(Real_ ratio) && {
            return std::move(*this).FilterRandomly(ratio, internal::DefaultGridRng());
        }

        /// Returns a copy randomly retaining up to count selected cells uniformly without replacement, preserving order.
        template<class Int_, class URBG_,
                 std::enable_if_t<std::is_integral_v<Int_> && !std::is_same_v<Int_, bool>, int> = 0>
        GridSelection FilterRandomly(Int_ count, URBG_ &&rng) const & {
            GridSelection copy = Duplicate();
            return std::move(copy).FilterRandomly(count, std::forward<URBG_>(rng));
        }

        /// Randomly retains up to count selected cells uniformly without replacement (moves in place).
        template<class Int_, class URBG_,
                 std::enable_if_t<std::is_integral_v<Int_> && !std::is_same_v<Int_, bool>, int> = 0>
        GridSelection FilterRandomly(Int_ count, URBG_ &&rng) && {
            internal::FilterVectorRandomlyCount(points.Points, count <= 0 ? size_t(0) : size_t(count), rng);
            return std::move(*this);
        }

        /// Returns a copy randomly retaining up to count selected cells using the default RNG, preserving order.
        template<class Int_,
                 std::enable_if_t<std::is_integral_v<Int_> && !std::is_same_v<Int_, bool>, int> = 0>
        GridSelection FilterRandomly(Int_ count) const & {
            return FilterRandomly(count, internal::DefaultGridRng());
        }

        /// Randomly retains up to count selected cells using the default RNG (moves in place).
        template<class Int_,
                 std::enable_if_t<std::is_integral_v<Int_> && !std::is_same_v<Int_, bool>, int> = 0>
        GridSelection FilterRandomly(Int_ count) && {
            return std::move(*this).FilterRandomly(count, internal::DefaultGridRng());
        }

        /// Calls fn for every selected element. Supports `(Point, T&)`, `(int x, int y, T&)`, or `(T&)`.
        template<class Fn_>
        void ForEach(Fn_ &&fn);

        /// Calls fn for every selected element in a const selection.
        template<class Fn_>
        void ForEach(Fn_ &&fn) const;

        /// Calls fn for every truthy (set) selected element. Supports `(int x, int y)`, `(Point)`, `(Point, T&)`, `(int x, int y, T&)`, or `(T&)`.
        template<class Fn_, class U_ = T_, std::enable_if_t<std::is_constructible_v<bool, const std::remove_const_t<U_> &>, int> = 0>
        void ForEachTrue(Fn_ &&fn);

        /// Calls fn for every truthy (set) selected element in a const selection.
        template<class Fn_, class U_ = T_, std::enable_if_t<std::is_constructible_v<bool, const std::remove_const_t<U_> &>, int> = 0>
        void ForEachTrue(Fn_ &&fn) const;

        /// Returns the minimum selected element using operator<. Asserts non-empty selection.
        RawType Min() const;

        /// Returns the minimum selected element using `comp(a, b)`. Asserts non-empty selection.
        template<class Comp_>
        RawType Min(Comp_ &&comp) const;

        /// Returns the maximum selected element using operator<. Asserts non-empty selection.
        RawType Max() const;

        /// Returns the maximum selected element using `comp(a, b)`. Asserts non-empty selection.
        template<class Comp_>
        RawType Max(Comp_ &&comp) const;

        /// Returns `{min, max}` across selected elements in a single pass using operator<. Asserts non-empty selection.
        std::pair<RawType, RawType> MinMax() const;

        /// Returns `{min, max}` across selected elements in a single pass using `comp(a, b)`. Asserts non-empty selection.
        template<class Comp_>
        std::pair<RawType, RawType> MinMax(Comp_ &&comp) const;

        /// Returns the grid coordinate of the minimum selected element using operator<. Asserts non-empty selection.
        Geometry::Point MinLocation() const;

        /// Returns the grid coordinate of the minimum selected element using `comp(a, b)`. Asserts non-empty selection.
        template<class Comp_>
        Geometry::Point MinLocation(Comp_ &&comp) const;

        /// Returns the grid coordinate of the maximum selected element using operator<. Asserts non-empty selection.
        Geometry::Point MaxLocation() const;

        /// Returns the grid coordinate of the maximum selected element using `comp(a, b)`. Asserts non-empty selection.
        template<class Comp_>
        Geometry::Point MaxLocation(Comp_ &&comp) const;

        /// Randomly shuffles the values at the selected coordinates using the given RNG.
        template<class URBG_, class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void Shuffle(URBG_ &&rng);

        /// Randomly shuffles the values at the selected coordinates using the default RNG.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void Shuffle();

        /**
         * Fills the selected cells randomly using a generator, range, or choice vector.
         *
         * Overloads:
         * - `(Gen &&gen)`
         * - `(const RawType &minVal, const RawType &maxVal, URBG &&rng)`
         * - `(const RawType &minVal, const RawType &maxVal)`
         * - `(const std::vector<RawType> &choices, URBG &&rng)`
         * - `(const std::vector<RawType> &choices)`
         * - `(std::initializer_list<RawType> choices, URBG &&rng)`
         * - `(std::initializer_list<RawType> choices)`
         */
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

        /**
         * Returns a GridSelection containing the morphological erosion of this selection.
         *
         * Overloads (default kernel is `Traits_::DefaultConnectivity`, default `outOfBounds` is `false`):
         * - `Erode(bool outOfBounds = false)`
         * - `Erode(Connectivity conn, bool outOfBounds = false)`
         * - `Erode(float/double radius, bool outOfBounds = false)`
         * - `Erode(int size, bool outOfBounds = false)` / `Erode(Geometry::Size size, bool outOfBounds = false)`
         * - `Erode(const GridSelection &kernel, [Point center,] bool outOfBounds = false)` (default center: bbox center)
         * - `Erode(const Grid/GridView &kernel, [Point center,] bool outOfBounds = false)` (default center: size / 2)
         */
        template<class... Args_>
        GridSelection Erode(Args_ &&...args) const;

        /// Returns a GridSelection containing the morphological dilation of this selection.
        /// Accepts the same kernel and boundary parameters as `Erode`.
        template<class... Args_>
        GridSelection Dilate(Args_ &&...args) const;

        /// Returns a GridSelection containing the morphological opening (Erode then Dilate) of this selection.
        /// Accepts the same kernel and boundary parameters as `Erode`.
        template<class... Args_>
        GridSelection Open(Args_ &&...args) const;

        /// Returns a GridSelection containing the morphological closing (Dilate then Erode) of this selection.
        /// Accepts the same kernel and boundary parameters as `Erode`.
        template<class... Args_>
        GridSelection Close(Args_ &&...args) const;

        /**
         * Returns a GridSelection of positions matching a morphological hit-or-miss structuring element.
         *
         * Overloads:
         * - `HitOrMiss(const GridSelection &kernel, [Point center,] bool outOfBounds = false)`
         *   (selected non-empty = hit, selected empty = miss, unselected = don't care; default center: bbox center)
         * - `HitOrMiss(const GridSelection &hitKernel, const GridSelection &missKernel, [Point center,] bool outOfBounds = false)`
         * - `HitOrMiss(const Grid/GridView &kernel, [Point center,] bool outOfBounds = false)` (default center: size / 2)
         */
        template<class... Args_>
        GridSelection HitOrMiss(Args_ &&...args) const;

    private:
        T_ *data = nullptr;
        Geometry::Size size = {0, 0};
        Geometry::Size stride = {0, 0};
        Geometry::PointList<Geometry::Point> points;
    };

    /// Swaps the contents of two GridSelections.
    template<class T_, class Traits_>
    void swap(GridSelection<T_, Traits_> &a, GridSelection<T_, Traits_> &b) noexcept {
        a.Swap(b);
    }

    /**
     * Result returned by Grid::RayCast / GridView::RayCast containing hit information
     * and the traversed cell path (populated according to RayPathMode).
     */
    template<class T_, class Traits_ = GridTraits<std::remove_const_t<T_>>>
    struct RayHit {
        /// True if the ray struck a blocking cell before leaving bounds or exceeding maxDistance.
        bool Hit = false;

        /// Coordinate of the hit cell (or the last visited cell if no blocking cell was hit; {-1, -1} if start is out of bounds).
        Geometry::Point Point = {-1, -1};

        /// Euclidean distance from start to Point.
        float Distance = 0.0f;

        /// Traversed path populated according to RayPathMode.
        GridSelection<T_, Traits_> Path;
    };

    /// Returns the union of two GridSelections, preserving relative order and removing duplicates.
    /// Result element type is const if either input selection is const; preserves left's traits.
    template<class T_, class Traits_, class O_, class OTraits_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>>, int> = 0>
    auto Union(const GridSelection<T_, Traits_> &left, const GridSelection<O_, OTraits_> &right) {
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
        return GridSelection<ResultT, Traits_>(resData, resSize, resStride, std::move(result));
    }

    /// Returns the intersection of two GridSelections, preserving left's order without duplicates.
    /// Result element type is const if either input selection is const; preserves left's traits.
    template<class T_, class Traits_, class O_, class OTraits_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>>, int> = 0>
    auto Intersect(const GridSelection<T_, Traits_> &left, const GridSelection<O_, OTraits_> &right) {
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
            return GridSelection<ResultT, Traits_>(resData, left.GetGridSize(), left.GetStride(), std::move(result));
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

        return GridSelection<ResultT, Traits_>(resData, left.GetGridSize(), left.GetStride(), std::move(result));
    }

    /// Returns the difference of two GridSelections (left minus right), preserving left's order, mutability, and traits without duplicates.
    template<class T_, class Traits_, class O_, class OTraits_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>>, int> = 0>
    GridSelection<T_, Traits_> Difference(const GridSelection<T_, Traits_> &left, const GridSelection<O_, OTraits_> &right) {
        const auto &lPts = left.GetPoints();
        const auto &rPts = right.GetPoints();

        ASSERT(!left.GetData() || !right.GetData() || lPts.IsEmpty() || rPts.IsEmpty() ||
               (left.GetData() == right.GetData() && left.GetStride() == right.GetStride()),
               "Cannot combine selections from different grids");

        std::vector<Geometry::Point> result;
        if(lPts.IsEmpty()) {
            return GridSelection<T_, Traits_>(const_cast<T_ *>(left.GetData()), left.GetGridSize(), left.GetStride(), std::move(result));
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

        return GridSelection<T_, Traits_>(const_cast<T_ *>(left.GetData()), left.GetGridSize(), left.GetStride(), std::move(result));
    }

    /// Shorthand operator for Union of two GridSelections.
    template<class T_, class Traits_, class O_, class OTraits_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>>, int> = 0>
    auto operator|(const GridSelection<T_, Traits_> &left, const GridSelection<O_, OTraits_> &right) {
        return Union(left, right);
    }

    /// Shorthand operator for Intersect of two GridSelections.
    template<class T_, class Traits_, class O_, class OTraits_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>>, int> = 0>
    auto operator&(const GridSelection<T_, Traits_> &left, const GridSelection<O_, OTraits_> &right) {
        return Intersect(left, right);
    }

    /// Shorthand operator for Difference of two GridSelections.
    template<class T_, class Traits_, class O_, class OTraits_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>>, int> = 0>
    GridSelection<T_, Traits_> operator-(const GridSelection<T_, Traits_> &left, const GridSelection<O_, OTraits_> &right) {
        return Difference(left, right);
    }

    /// Translates all selected coordinates in place by (x, y) and removes any points falling outside grid bounds.
    template<class T_, class Traits_>
    void Translate(GridSelection<T_, Traits_> &selection, int x, int y) {
        auto &pts = selection.GetPoints();
        Geometry::Translate(pts, x, y);
        const Geometry::Size gridSize = selection.GetGridSize();
        auto &vec = pts.Points;
        vec.erase(std::remove_if(vec.begin(), vec.end(), [gridSize](Geometry::Point p) {
            return p.X < 0 || p.Y < 0 || p.X >= gridSize.Width || p.Y >= gridSize.Height;
        }), vec.end());
    }

    /// Translates all selected coordinates in place by offset and removes any points falling outside grid bounds.
    template<class T_, class Traits_>
    void Translate(GridSelection<T_, Traits_> &selection, Geometry::Point offset) {
        Translate(selection, offset.X, offset.Y);
    }

    // =========================================================================
    // RowSelection / ColumnSelection
    // =========================================================================

    /**
     * Random access iterator over the rows selected by a RowSelection.
     * Dereferencing returns a lightweight GridView representing one row by value.
     */
    template<class ElemT_, class Traits_ = GridTraits<std::remove_const_t<ElemT_>>>
    class RowSelectionIterator {
        template<class, class> friend class RowSelectionIterator;
    public:
        struct ArrowProxy;

        using iterator_category = std::random_access_iterator_tag;
        using value_type        = GridView<ElemT_, Traits_>;
        using difference_type   = std::ptrdiff_t;
        using pointer           = ArrowProxy;
        using reference         = GridView<ElemT_, Traits_>;

        /// Default constructor.
        RowSelectionIterator() = default;

        /// Constructs a RowSelectionIterator targeting the given buffer, geometry, index array, and cursor.
        RowSelectionIterator(ElemT_ *data, Geometry::Size size, Geometry::Size stride, Geometry::Point origin,
                             const int *indices, size_t cursor, size_t count) :
            data(data), size(size), stride(stride), origin(origin), indices(indices), cursor(cursor), count(count)
        { }

        /// Allows converting a mutable RowSelectionIterator to a const RowSelectionIterator.
        template<class U_ = ElemT_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        operator RowSelectionIterator<const U_, Traits_>() const {
            return RowSelectionIterator<const U_, Traits_>(data, size, stride, origin, indices, cursor, count);
        }

        /// Returns a GridView representing the currently selected row by value.
        GridView<ElemT_, Traits_> operator*() const;

        /// Returns a proxy allowing member access on the current row GridView.
        ArrowProxy operator->() const;

        /// Returns a GridView for the selected row at offset n.
        GridView<ElemT_, Traits_> operator[](difference_type n) const;

        /// Returns the row index in the underlying grid.
        int GetRow() const {
            ASSERT(cursor < count, "Row selection iterator out of bounds");
            return indices[cursor];
        }

        /// Returns the row index in the underlying grid.
        int GetIndex() const {
            return GetRow();
        }

        RowSelectionIterator &operator++() { ++cursor; return *this; }
        RowSelectionIterator operator++(int) { RowSelectionIterator tmp = *this; ++(*this); return tmp; }
        RowSelectionIterator &operator--() { --cursor; return *this; }
        RowSelectionIterator operator--(int) { RowSelectionIterator tmp = *this; --(*this); return tmp; }
        RowSelectionIterator &operator+=(difference_type n) { cursor = size_t(difference_type(cursor) + n); return *this; }
        RowSelectionIterator &operator-=(difference_type n) { cursor = size_t(difference_type(cursor) - n); return *this; }
        RowSelectionIterator operator+(difference_type n) const { RowSelectionIterator tmp = *this; tmp += n; return tmp; }
        friend RowSelectionIterator operator+(difference_type n, const RowSelectionIterator &it) { return it + n; }
        RowSelectionIterator operator-(difference_type n) const { RowSelectionIterator tmp = *this; tmp -= n; return tmp; }
        difference_type operator-(const RowSelectionIterator &other) const { return difference_type(cursor) - difference_type(other.cursor); }
        bool operator==(const RowSelectionIterator &other) const { return indices == other.indices && cursor == other.cursor; }
        bool operator!=(const RowSelectionIterator &other) const { return !(*this == other); }
        bool operator<(const RowSelectionIterator &other) const { return cursor < other.cursor; }
        bool operator<=(const RowSelectionIterator &other) const { return cursor <= other.cursor; }
        bool operator>(const RowSelectionIterator &other) const { return cursor > other.cursor; }
        bool operator>=(const RowSelectionIterator &other) const { return cursor >= other.cursor; }

    private:
        ElemT_ *data = nullptr;
        Geometry::Size size = {0, 0};
        Geometry::Size stride = {0, 0};
        Geometry::Point origin = {0, 0};
        const int *indices = nullptr;
        size_t cursor = 0;
        size_t count = 0;
    };

    /**
     * Random access iterator over the columns selected by a ColumnSelection.
     * Dereferencing returns a lightweight GridView representing one column by value.
     */
    template<class ElemT_, class Traits_ = GridTraits<std::remove_const_t<ElemT_>>>
    class ColumnSelectionIterator {
        template<class, class> friend class ColumnSelectionIterator;
    public:
        struct ArrowProxy;

        using iterator_category = std::random_access_iterator_tag;
        using value_type        = GridView<ElemT_, Traits_>;
        using difference_type   = std::ptrdiff_t;
        using pointer           = ArrowProxy;
        using reference         = GridView<ElemT_, Traits_>;

        /// Default constructor.
        ColumnSelectionIterator() = default;

        /// Constructs a ColumnSelectionIterator targeting the given buffer, geometry, index array, and cursor.
        ColumnSelectionIterator(ElemT_ *data, Geometry::Size size, Geometry::Size stride, Geometry::Point origin,
                                const int *indices, size_t cursor, size_t count) :
            data(data), size(size), stride(stride), origin(origin), indices(indices), cursor(cursor), count(count)
        { }

        /// Allows converting a mutable ColumnSelectionIterator to a const ColumnSelectionIterator.
        template<class U_ = ElemT_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        operator ColumnSelectionIterator<const U_, Traits_>() const {
            return ColumnSelectionIterator<const U_, Traits_>(data, size, stride, origin, indices, cursor, count);
        }

        /// Returns a GridView representing the currently selected column by value.
        GridView<ElemT_, Traits_> operator*() const;

        /// Returns a proxy allowing member access on the current column GridView.
        ArrowProxy operator->() const;

        /// Returns a GridView for the selected column at offset n.
        GridView<ElemT_, Traits_> operator[](difference_type n) const;

        /// Returns the column index in the underlying grid.
        int GetColumn() const {
            ASSERT(cursor < count, "Column selection iterator out of bounds");
            return indices[cursor];
        }

        /// Returns the column index in the underlying grid.
        int GetIndex() const {
            return GetColumn();
        }

        ColumnSelectionIterator &operator++() { ++cursor; return *this; }
        ColumnSelectionIterator operator++(int) { ColumnSelectionIterator tmp = *this; ++(*this); return tmp; }
        ColumnSelectionIterator &operator--() { --cursor; return *this; }
        ColumnSelectionIterator operator--(int) { ColumnSelectionIterator tmp = *this; --(*this); return tmp; }
        ColumnSelectionIterator &operator+=(difference_type n) { cursor = size_t(difference_type(cursor) + n); return *this; }
        ColumnSelectionIterator &operator-=(difference_type n) { cursor = size_t(difference_type(cursor) - n); return *this; }
        ColumnSelectionIterator operator+(difference_type n) const { ColumnSelectionIterator tmp = *this; tmp += n; return tmp; }
        friend ColumnSelectionIterator operator+(difference_type n, const ColumnSelectionIterator &it) { return it + n; }
        ColumnSelectionIterator operator-(difference_type n) const { ColumnSelectionIterator tmp = *this; tmp -= n; return tmp; }
        difference_type operator-(const ColumnSelectionIterator &other) const { return difference_type(cursor) - difference_type(other.cursor); }
        bool operator==(const ColumnSelectionIterator &other) const { return indices == other.indices && cursor == other.cursor; }
        bool operator!=(const ColumnSelectionIterator &other) const { return !(*this == other); }
        bool operator<(const ColumnSelectionIterator &other) const { return cursor < other.cursor; }
        bool operator<=(const ColumnSelectionIterator &other) const { return cursor <= other.cursor; }
        bool operator>(const ColumnSelectionIterator &other) const { return cursor > other.cursor; }
        bool operator>=(const ColumnSelectionIterator &other) const { return cursor >= other.cursor; }

    private:
        ElemT_ *data = nullptr;
        Geometry::Size size = {0, 0};
        Geometry::Size stride = {0, 0};
        Geometry::Point origin = {0, 0};
        const int *indices = nullptr;
        size_t cursor = 0;
        size_t count = 0;
    };

    /**
     * RowSelection is a non-owning view over an ordered list of row indices inside a Grid or GridView.
     * Supports iteration over row views, Fill, ForEach, RandomFill, Shuffle, set operations,
     * removal via RemoveRowsWithShift/RemoveWithShift, and conversion to GridSelection.
     */
    template<class T_, class Traits_>
    class RowSelection {
        template<class, class> friend class RowSelection;
        template<class, class> friend class GridView;
    public:
        using ValueType = T_;
        using RawType = std::remove_const_t<T_>;
        using Traits = Traits_;
        using Iterator = RowSelectionIterator<T_, Traits_>;
        using ConstIterator = RowSelectionIterator<const T_, Traits_>;

        /// Default constructor.
        RowSelection() = default;

        /// Constructs a RowSelection from raw grid metadata and selected row indices.
        RowSelection(T_ *data, Geometry::Size size, Geometry::Size stride, Geometry::Point origin,
                     std::vector<int> indices = {}) :
            data(data), size(size), stride(stride), origin(origin), indices(std::move(indices))
        { }

        /// Constructs a RowSelection from raw grid metadata assuming origin {0, 0}.
        RowSelection(T_ *data, Geometry::Size size, Geometry::Size stride, std::vector<int> indices = {}) :
            data(data), size(size), stride(stride), origin{0, 0}, indices(std::move(indices))
        { }

        /// Constructs a RowSelection targeting the specified row indices within view.
        RowSelection(const GridView<T_, Traits_> &view, std::vector<int> indices);

        RowSelection(const RowSelection &) = default;
        RowSelection(RowSelection &&) noexcept = default;
        RowSelection &operator=(const RowSelection &) = default;
        RowSelection &operator=(RowSelection &&) noexcept = default;

        /// Returns a duplicate of this RowSelection referencing the same backing grid.
        RowSelection Duplicate() const {
            return *this;
        }

        /// Rebinds this row selection onto another GridView (copies row indices).
        template<class O_, class OTraits_>
        RowSelection<O_, OTraits_> On(GridView<O_, OTraits_> target) const &;

        /// Rebinds this row selection onto another GridView (moves row indices).
        template<class O_, class OTraits_>
        RowSelection<O_, OTraits_> On(GridView<O_, OTraits_> target) &&;

        /// Rebinds this row selection onto another Grid (copies row indices).
        template<class O_, class OTraits_>
        RowSelection<O_, OTraits_> On(Grid<O_, OTraits_> &target) const &;

        /// Rebinds this row selection onto another Grid (moves row indices).
        template<class O_, class OTraits_>
        RowSelection<O_, OTraits_> On(Grid<O_, OTraits_> &target) &&;

        /// Rebinds this row selection onto a const Grid (copies row indices).
        template<class O_, class OTraits_>
        RowSelection<const O_, OTraits_> On(const Grid<O_, OTraits_> &target) const &;

        /// Rebinds this row selection onto a const Grid (moves row indices).
        template<class O_, class OTraits_>
        RowSelection<const O_, OTraits_> On(const Grid<O_, OTraits_> &target) &&;

        /// Rebinds this row selection in place onto another GridView without copying row indices.
        /// Requires the same underlying element type and compatible constness (traits may differ).
        template<class O_, class OTraits_,
                 std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>> &&
                                  (!std::is_const_v<O_> || std::is_const_v<T_>), int> = 0>
        void Rebind(GridView<O_, OTraits_> target);

        /// Rebinds this row selection in place onto another Grid without copying row indices.
        template<class O_, class OTraits_,
                 std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, O_>, int> = 0>
        void Rebind(Grid<O_, OTraits_> &target);

        /// Rebinds this const row selection in place onto a const Grid without copying row indices.
        template<class O_, class OTraits_,
                 std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, O_> && std::is_const_v<T_>, int> = 0>
        void Rebind(const Grid<O_, OTraits_> &target);

        /// Allows converting a mutable RowSelection to a const RowSelection.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        operator RowSelection<const U_, Traits_>() const {
            return RowSelection<const U_, Traits_>(data, size, stride, origin, indices);
        }

        /// Swaps the selected row lists of two RowSelections.
        void Swap(RowSelection &other) noexcept {
            using std::swap;
            swap(data, other.data);
            swap(size, other.size);
            swap(stride, other.stride);
            swap(origin, other.origin);
            swap(indices, other.indices);
        }

        /// Returns the number of selected rows.
        size_t GetCount() const { return indices.size(); }

        /// Writes the number of selected rows into out and returns *this for chaining.
        template<class CountT_, std::enable_if_t<std::is_integral_v<CountT_> && !std::is_same_v<CountT_, bool>, int> = 0>
        RowSelection &StoreCount(CountT_ &out) & {
            out = static_cast<CountT_>(GetCount());
            return *this;
        }

        /// Writes the number of selected rows into out and returns *this for chaining.
        template<class CountT_, std::enable_if_t<std::is_integral_v<CountT_> && !std::is_same_v<CountT_, bool>, int> = 0>
        const RowSelection &StoreCount(CountT_ &out) const & {
            out = static_cast<CountT_>(GetCount());
            return *this;
        }

        /// Writes the number of selected rows into out and returns *this for chaining.
        template<class CountT_, std::enable_if_t<std::is_integral_v<CountT_> && !std::is_same_v<CountT_, bool>, int> = 0>
        RowSelection &&StoreCount(CountT_ &out) && {
            out = static_cast<CountT_>(GetCount());
            return std::move(*this);
        }

        /// Returns the number of selected rows.
        size_t GetSize() const { return indices.size(); }

        /// Returns the total number of cells covered by the selected rows.
        size_t GetTotalSize() const { return indices.size() * size_t(size.Width); }

        /// Returns true if no rows are selected.
        bool IsEmpty() const { return indices.empty(); }

        /// Returns the dimensions of the referenced view/grid.
        Geometry::Size GetGridSize() const { return size; }

        /// Returns the stride of the referenced view/grid.
        Geometry::Size GetStride() const { return stride; }

        /// Returns the origin of the referenced view/grid within its parent grid.
        Geometry::Point GetOrigin() const { return origin; }

        /// Returns the underlying raw data pointer.
        T_ *GetData() { return data; }

        /// Returns a const pointer to the underlying raw data.
        const T_ *GetData() const { return data; }

        /// Returns a mutable reference to the selected row index list.
        std::vector<int> &GetIndices() { return indices; }

        /// Returns a const reference to the selected row index list.
        const std::vector<int> &GetIndices() const { return indices; }

        /// Returns the row index at the specified selection position.
        int GetIndex(size_t pos) const {
            ASSERT(pos < indices.size(), "Row selection index out of bounds");
            return indices[pos];
        }

        /// Returns true if row index is in this selection.
        bool Contains(int row) const {
            return std::find(indices.begin(), indices.end(), row) != indices.end();
        }

        /// Returns a GridView representing the row at the specified selection position.
        GridView<T_, Traits_> operator[](size_t pos);

        /// Returns a const GridView representing the row at the specified selection position.
        GridView<const T_, Traits_> operator[](size_t pos) const;

        /// Fills every cell in all selected rows with value.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void Fill(const std::remove_const_t<U_> &value) {
            for(int r : indices) {
                ASSERT(r >= 0 && r < size.Height, "Selected row out of grid bounds");
                T_ *rowPtr = data + std::ptrdiff_t(r) * stride.Height;
                for(int x = 0; x < size.Width; ++x) {
                    rowPtr[std::ptrdiff_t(x) * stride.Width] = value;
                }
            }
        }

        /// Fills every cell in all selected rows with Traits::EmptyValue().
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void Clear() {
            Fill(Traits_::EmptyValue());
        }

        /// Fills every cell in all selected rows by invoking gen. Supports `gen(Point)`, `gen(int x, int y)`, or `gen()`.
        template<class Gen_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> && internal::IsGeneratorTo<Gen_, RawType>::value, int> = 0>
        void Generate(Gen_ &&gen);

        /**
         * Returns a filtered copy retaining only selected rows matching the given view predicate, cell predicate, or value.
         *
         * Overloads:
         * - `(ViewPred &&pred)` — pred takes `GridView<const T_, Traits_>`
         * - `(CellPred &&pred, MatchMode mode = MatchMode::All)` — pred takes `(const T_ &)` or `(Point, const T_ &)`
         * - `(const Val &value, MatchMode mode = MatchMode::All)`
         */
        template<class... Args_>
        RowSelection Filter(Args_ &&...args) const &;

        /// Retains only selected rows matching the given criteria (moves in place). See const & overload for overload list.
        template<class... Args_>
        RowSelection Filter(Args_ &&...args) &&;

        /**
         * Returns a filtered copy removing selected rows matching the given view predicate, cell predicate, or value.
         *
         * Overloads:
         * - `(ViewPred &&pred)` — pred takes `GridView<const T_, Traits_>`
         * - `(CellPred &&pred, MatchMode mode = MatchMode::All)` — pred takes `(const T_ &)` or `(Point, const T_ &)`
         * - `(const Val &value, MatchMode mode = MatchMode::All)`
         */
        template<class... Args_>
        RowSelection Remove(Args_ &&...args) const &;

        /// Removes selected rows matching the given criteria (moves in place). See const & overload for overload list.
        template<class... Args_>
        RowSelection Remove(Args_ &&...args) &&;

        /// Returns a filtered copy retaining only selected rows considered empty by Traits::IsEmpty under mode.
        RowSelection KeepEmpty(MatchMode mode = MatchMode::All) const &;
        /// Retains only selected rows considered empty by Traits::IsEmpty (moves in place).
        RowSelection KeepEmpty(MatchMode mode = MatchMode::All) &&;

        /// Returns a filtered copy retaining only selected rows containing non-empty cells under mode.
        RowSelection KeepNotEmpty(MatchMode mode = MatchMode::Any) const &;
        /// Retains only selected rows containing non-empty cells (moves in place).
        RowSelection KeepNotEmpty(MatchMode mode = MatchMode::Any) &&;

        /// Returns a filtered copy removing selected rows considered empty by Traits::IsEmpty under mode.
        RowSelection RemoveEmpty(MatchMode mode = MatchMode::All) const &;
        /// Removes selected rows considered empty by Traits::IsEmpty (moves in place).
        RowSelection RemoveEmpty(MatchMode mode = MatchMode::All) &&;

        /// Returns a filtered copy removing selected rows containing non-empty cells under mode.
        RowSelection RemoveNotEmpty(MatchMode mode = MatchMode::Any) const &;
        /// Removes selected rows containing non-empty cells (moves in place).
        RowSelection RemoveNotEmpty(MatchMode mode = MatchMode::Any) &&;

        /// Returns an empty selection if fewer than minCount rows are selected; otherwise returns a copy.
        RowSelection RejectFewer(size_t minCount) const & {
            RowSelection copy = Duplicate();
            return std::move(copy).RejectFewer(minCount);
        }

        /// Clears and returns this selection if fewer than minCount rows are selected (moves in place).
        RowSelection RejectFewer(size_t minCount) && {
            if(GetCount() < minCount) {
                indices.clear();
            }
            return std::move(*this);
        }

        /// Returns an empty selection if more than maxCount rows are selected; otherwise returns a copy.
        RowSelection RejectOver(size_t maxCount) const & {
            RowSelection copy = Duplicate();
            return std::move(copy).RejectOver(maxCount);
        }

        /// Clears and returns this selection if more than maxCount rows are selected (moves in place).
        RowSelection RejectOver(size_t maxCount) && {
            if(GetCount() > maxCount) {
                indices.clear();
            }
            return std::move(*this);
        }

        /// Returns an empty selection if condition is true; otherwise returns a copy.
        template<class Bool_, std::enable_if_t<std::is_same_v<std::decay_t<Bool_>, bool>, int> = 0>
        RowSelection Reject(Bool_ condition) const & {
            RowSelection copy = Duplicate();
            return std::move(copy).Reject(condition);
        }

        /// Clears and returns this selection if condition is true (moves in place).
        template<class Bool_, std::enable_if_t<std::is_same_v<std::decay_t<Bool_>, bool>, int> = 0>
        RowSelection Reject(Bool_ condition) && {
            if(condition) {
                indices.clear();
            }
            return std::move(*this);
        }

        /// Returns an empty selection if selected rows satisfy the view predicate, cell predicate, or value under mode.
        template<class PredOrVal_,
                 std::enable_if_t<!std::is_same_v<std::decay_t<PredOrVal_>, bool>, int> = 0>
        RowSelection Reject(PredOrVal_ &&arg, MatchMode mode = MatchMode::Any) const &;

        /// Clears and returns this selection if selected rows satisfy the view predicate, cell predicate, or value under mode.
        template<class PredOrVal_,
                 std::enable_if_t<!std::is_same_v<std::decay_t<PredOrVal_>, bool>, int> = 0>
        RowSelection Reject(PredOrVal_ &&arg, MatchMode mode = MatchMode::Any) &&;

        /// Returns an empty selection if selected rows equal value under mode (allows bool value when MatchMode is explicit).
        template<class Bool_, std::enable_if_t<std::is_same_v<std::decay_t<Bool_>, bool> &&
                                               internal::IsEqualityComparable<RawType, Bool_>::value, int> = 0>
        RowSelection Reject(Bool_ value, MatchMode mode) const &;

        /// Clears and returns this selection if selected rows equal value under mode.
        template<class Bool_, std::enable_if_t<std::is_same_v<std::decay_t<Bool_>, bool> &&
                                               internal::IsEqualityComparable<RawType, Bool_>::value, int> = 0>
        RowSelection Reject(Bool_ value, MatchMode mode) &&;

        /// Returns a copy randomly retaining each selected row independently with probability ratio (clamped to [0, 1]).
        template<class Real_, class URBG_, std::enable_if_t<std::is_floating_point_v<Real_>, int> = 0>
        RowSelection FilterRandomly(Real_ ratio, URBG_ &&rng) const & {
            RowSelection copy = Duplicate();
            return std::move(copy).FilterRandomly(ratio, std::forward<URBG_>(rng));
        }
        template<class Real_, class URBG_, std::enable_if_t<std::is_floating_point_v<Real_>, int> = 0>
        RowSelection FilterRandomly(Real_ ratio, URBG_ &&rng) && {
            internal::FilterVectorRandomlyRatio(indices, double(ratio), rng);
            return std::move(*this);
        }
        template<class Real_, std::enable_if_t<std::is_floating_point_v<Real_>, int> = 0>
        RowSelection FilterRandomly(Real_ ratio) const & {
            return FilterRandomly(ratio, internal::DefaultGridRng());
        }
        template<class Real_, std::enable_if_t<std::is_floating_point_v<Real_>, int> = 0>
        RowSelection FilterRandomly(Real_ ratio) && {
            return std::move(*this).FilterRandomly(ratio, internal::DefaultGridRng());
        }

        /// Returns a copy randomly retaining up to count selected rows uniformly without replacement, preserving order.
        template<class Int_, class URBG_,
                 std::enable_if_t<std::is_integral_v<Int_> && !std::is_same_v<Int_, bool>, int> = 0>
        RowSelection FilterRandomly(Int_ count, URBG_ &&rng) const & {
            RowSelection copy = Duplicate();
            return std::move(copy).FilterRandomly(count, std::forward<URBG_>(rng));
        }
        template<class Int_, class URBG_,
                 std::enable_if_t<std::is_integral_v<Int_> && !std::is_same_v<Int_, bool>, int> = 0>
        RowSelection FilterRandomly(Int_ count, URBG_ &&rng) && {
            internal::FilterVectorRandomlyCount(indices, count <= 0 ? size_t(0) : size_t(count), rng);
            return std::move(*this);
        }
        template<class Int_,
                 std::enable_if_t<std::is_integral_v<Int_> && !std::is_same_v<Int_, bool>, int> = 0>
        RowSelection FilterRandomly(Int_ count) const & {
            return FilterRandomly(count, internal::DefaultGridRng());
        }
        template<class Int_,
                 std::enable_if_t<std::is_integral_v<Int_> && !std::is_same_v<Int_, bool>, int> = 0>
        RowSelection FilterRandomly(Int_ count) && {
            return std::move(*this).FilterRandomly(count, internal::DefaultGridRng());
        }

        /// Calls fn for every cell in all selected rows. Supports `(Point, T&)`, `(int x, int y, T&)`, or `(T&)`.
        template<class Fn_>
        void ForEach(Fn_ &&fn);

        /// Calls fn for every cell in all selected rows of a const selection.
        template<class Fn_>
        void ForEach(Fn_ &&fn) const;

        /// Calls fn for every truthy (set) cell in all selected rows. Supports `(int x, int y)`, `(Point)`, `(Point, T&)`, `(int x, int y, T&)`, or `(T&)`.
        template<class Fn_, class U_ = T_, std::enable_if_t<std::is_constructible_v<bool, const std::remove_const_t<U_> &>, int> = 0>
        void ForEachTrue(Fn_ &&fn);

        /// Calls fn for every truthy (set) cell in all selected rows of a const selection.
        template<class Fn_, class U_ = T_, std::enable_if_t<std::is_constructible_v<bool, const std::remove_const_t<U_> &>, int> = 0>
        void ForEachTrue(Fn_ &&fn) const;

        /// Returns the minimum element across selected rows using operator<. Asserts non-empty selection.
        RawType Min() const;

        /// Returns the minimum element across selected rows using `comp(a, b)`. Asserts non-empty selection.
        template<class Comp_>
        RawType Min(Comp_ &&comp) const;

        /// Returns the maximum element across selected rows using operator<. Asserts non-empty selection.
        RawType Max() const;

        /// Returns the maximum element across selected rows using `comp(a, b)`. Asserts non-empty selection.
        template<class Comp_>
        RawType Max(Comp_ &&comp) const;

        /// Returns `{min, max}` across selected rows in a single pass using operator<. Asserts non-empty selection.
        std::pair<RawType, RawType> MinMax() const;

        /// Returns `{min, max}` across selected rows in a single pass using `comp(a, b)`. Asserts non-empty selection.
        template<class Comp_>
        std::pair<RawType, RawType> MinMax(Comp_ &&comp) const;

        /// Returns the grid coordinate of the minimum element across selected rows using operator<. Asserts non-empty selection.
        Geometry::Point MinLocation() const;

        /// Returns the grid coordinate of the minimum element across selected rows using `comp(a, b)`. Asserts non-empty selection.
        template<class Comp_>
        Geometry::Point MinLocation(Comp_ &&comp) const;

        /// Returns the grid coordinate of the maximum element across selected rows using operator<. Asserts non-empty selection.
        Geometry::Point MaxLocation() const;

        /// Returns the grid coordinate of the maximum element across selected rows using `comp(a, b)`. Asserts non-empty selection.
        template<class Comp_>
        Geometry::Point MaxLocation(Comp_ &&comp) const;

        /// Randomly shuffles the selected rows (swapping entire rows) using the given RNG.
        template<class URBG_, class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void Shuffle(URBG_ &&rng);

        /// Randomly shuffles the selected rows using the default RNG.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void Shuffle();

        /**
         * Fills cells in all selected rows randomly using a generator, range, or choice vector.
         *
         * Overloads:
         * - `(Gen &&gen)`
         * - `(const RawType &minVal, const RawType &maxVal, URBG &&rng)`
         * - `(const RawType &minVal, const RawType &maxVal)`
         * - `(const std::vector<RawType> &choices, URBG &&rng)`
         * - `(const std::vector<RawType> &choices)`
         * - `(std::initializer_list<RawType> choices, URBG &&rng)`
         * - `(std::initializer_list<RawType> choices)`
         */
        template<class... Args_, class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void RandomFill(Args_ &&...args);

        /// Fills cells in all selected rows from an initializer list using the given RNG.
        template<class URBG_, class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void RandomFill(std::initializer_list<RawType> choices, URBG_ &&rng);

        /// Fills cells in all selected rows from an initializer list using the default RNG.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void RandomFill(std::initializer_list<RawType> choices);

        /// Expands this RowSelection into a GridSelection containing all cells of the selected rows.
        GridSelection<T_, Traits_> ToGridSelection() {
            std::vector<Geometry::Point> pts;
            pts.reserve(GetTotalSize());
            for(int r : indices) {
                ASSERT(r >= 0 && r < size.Height, "Selected row out of grid bounds");
                for(int x = 0; x < size.Width; ++x) {
                    pts.push_back({x, r});
                }
            }
            return GridSelection<T_, Traits_>(data, size, stride, std::move(pts));
        }

        /// Expands this const RowSelection into a const GridSelection containing all cells of the selected rows.
        GridSelection<const T_, Traits_> ToGridSelection() const {
            std::vector<Geometry::Point> pts;
            pts.reserve(GetTotalSize());
            for(int r : indices) {
                ASSERT(r >= 0 && r < size.Height, "Selected row out of grid bounds");
                for(int x = 0; x < size.Width; ++x) {
                    pts.push_back({x, r});
                }
            }
            return GridSelection<const T_, Traits_>(data, size, stride, std::move(pts));
        }

        /// Alias for ToGridSelection().
        GridSelection<T_, Traits_> ToSelection() { return ToGridSelection(); }

        /// Alias for ToGridSelection() const.
        GridSelection<const T_, Traits_> ToSelection() const { return ToGridSelection(); }

        /// Implicitly converts this RowSelection to a GridSelection.
        operator GridSelection<T_, Traits_>() { return ToGridSelection(); }

        /// Implicitly converts this RowSelection to a const GridSelection.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        operator GridSelection<const U_, Traits_>() const { return ToGridSelection(); }

        /// Implicitly converts a const RowSelection<const T_> to GridSelection<const T_>.
        template<class U_ = T_, std::enable_if_t<std::is_const_v<U_>, int> = 0>
        operator GridSelection<U_, Traits_>() const { return ToGridSelection(); }

        Iterator begin() { return Iterator(data, size, stride, origin, indices.data(), 0, indices.size()); }
        ConstIterator begin() const { return ConstIterator(data, size, stride, origin, indices.data(), 0, indices.size()); }
        Iterator end() { return Iterator(data, size, stride, origin, indices.data(), indices.size(), indices.size()); }
        ConstIterator end() const { return ConstIterator(data, size, stride, origin, indices.data(), indices.size(), indices.size()); }

    private:
        T_ *data = nullptr;
        Geometry::Size size = {0, 0};
        Geometry::Size stride = {0, 0};
        Geometry::Point origin = {0, 0};
        std::vector<int> indices;
    };

    /**
     * ColumnSelection is a non-owning view over an ordered list of column indices inside a Grid or GridView.
     * Supports iteration over column views, Fill, ForEach, RandomFill, Shuffle, set operations,
     * removal via RemoveColumnsWithShift/RemoveWithShift, and conversion to GridSelection.
     */
    template<class T_, class Traits_>
    class ColumnSelection {
        template<class, class> friend class ColumnSelection;
        template<class, class> friend class GridView;
    public:
        using ValueType = T_;
        using RawType = std::remove_const_t<T_>;
        using Traits = Traits_;
        using Iterator = ColumnSelectionIterator<T_, Traits_>;
        using ConstIterator = ColumnSelectionIterator<const T_, Traits_>;

        /// Default constructor.
        ColumnSelection() = default;

        /// Constructs a ColumnSelection from raw grid metadata and selected column indices.
        ColumnSelection(T_ *data, Geometry::Size size, Geometry::Size stride, Geometry::Point origin,
                        std::vector<int> indices = {}) :
            data(data), size(size), stride(stride), origin(origin), indices(std::move(indices))
        { }

        /// Constructs a ColumnSelection from raw grid metadata assuming origin {0, 0}.
        ColumnSelection(T_ *data, Geometry::Size size, Geometry::Size stride, std::vector<int> indices = {}) :
            data(data), size(size), stride(stride), origin{0, 0}, indices(std::move(indices))
        { }

        /// Constructs a ColumnSelection targeting the specified column indices within view.
        ColumnSelection(const GridView<T_, Traits_> &view, std::vector<int> indices);

        ColumnSelection(const ColumnSelection &) = default;
        ColumnSelection(ColumnSelection &&) noexcept = default;
        ColumnSelection &operator=(const ColumnSelection &) = default;
        ColumnSelection &operator=(ColumnSelection &&) noexcept = default;

        /// Returns a duplicate of this ColumnSelection referencing the same backing grid.
        ColumnSelection Duplicate() const {
            return *this;
        }

        /// Rebinds this column selection onto another GridView (copies column indices).
        template<class O_, class OTraits_>
        ColumnSelection<O_, OTraits_> On(GridView<O_, OTraits_> target) const &;

        /// Rebinds this column selection onto another GridView (moves column indices).
        template<class O_, class OTraits_>
        ColumnSelection<O_, OTraits_> On(GridView<O_, OTraits_> target) &&;

        /// Rebinds this column selection onto another Grid (copies column indices).
        template<class O_, class OTraits_>
        ColumnSelection<O_, OTraits_> On(Grid<O_, OTraits_> &target) const &;

        /// Rebinds this column selection onto another Grid (moves column indices).
        template<class O_, class OTraits_>
        ColumnSelection<O_, OTraits_> On(Grid<O_, OTraits_> &target) &&;

        /// Rebinds this column selection onto a const Grid (copies column indices).
        template<class O_, class OTraits_>
        ColumnSelection<const O_, OTraits_> On(const Grid<O_, OTraits_> &target) const &;

        /// Rebinds this column selection onto a const Grid (moves column indices).
        template<class O_, class OTraits_>
        ColumnSelection<const O_, OTraits_> On(const Grid<O_, OTraits_> &target) &&;

        /// Rebinds this column selection in place onto another GridView without copying column indices.
        /// Requires the same underlying element type and compatible constness (traits may differ).
        template<class O_, class OTraits_,
                 std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>> &&
                                  (!std::is_const_v<O_> || std::is_const_v<T_>), int> = 0>
        void Rebind(GridView<O_, OTraits_> target);

        /// Rebinds this column selection in place onto another Grid without copying column indices.
        template<class O_, class OTraits_,
                 std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, O_>, int> = 0>
        void Rebind(Grid<O_, OTraits_> &target);

        /// Rebinds this const column selection in place onto a const Grid without copying column indices.
        template<class O_, class OTraits_,
                 std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, O_> && std::is_const_v<T_>, int> = 0>
        void Rebind(const Grid<O_, OTraits_> &target);

        /// Allows converting a mutable ColumnSelection to a const ColumnSelection.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        operator ColumnSelection<const U_, Traits_>() const {
            return ColumnSelection<const U_, Traits_>(data, size, stride, origin, indices);
        }

        /// Swaps the selected column lists of two ColumnSelections.
        void Swap(ColumnSelection &other) noexcept {
            using std::swap;
            swap(data, other.data);
            swap(size, other.size);
            swap(stride, other.stride);
            swap(origin, other.origin);
            swap(indices, other.indices);
        }

        /// Returns the number of selected columns.
        size_t GetCount() const { return indices.size(); }

        /// Writes the number of selected columns into out and returns *this for chaining.
        template<class CountT_, std::enable_if_t<std::is_integral_v<CountT_> && !std::is_same_v<CountT_, bool>, int> = 0>
        ColumnSelection &StoreCount(CountT_ &out) & {
            out = static_cast<CountT_>(GetCount());
            return *this;
        }

        /// Writes the number of selected columns into out and returns *this for chaining.
        template<class CountT_, std::enable_if_t<std::is_integral_v<CountT_> && !std::is_same_v<CountT_, bool>, int> = 0>
        const ColumnSelection &StoreCount(CountT_ &out) const & {
            out = static_cast<CountT_>(GetCount());
            return *this;
        }

        /// Writes the number of selected columns into out and returns *this for chaining.
        template<class CountT_, std::enable_if_t<std::is_integral_v<CountT_> && !std::is_same_v<CountT_, bool>, int> = 0>
        ColumnSelection &&StoreCount(CountT_ &out) && {
            out = static_cast<CountT_>(GetCount());
            return std::move(*this);
        }

        /// Returns the number of selected columns.
        size_t GetSize() const { return indices.size(); }

        /// Returns the total number of cells covered by the selected columns.
        size_t GetTotalSize() const { return indices.size() * size_t(size.Height); }

        /// Returns true if no columns are selected.
        bool IsEmpty() const { return indices.empty(); }

        /// Returns the dimensions of the referenced view/grid.
        Geometry::Size GetGridSize() const { return size; }

        /// Returns the stride of the referenced view/grid.
        Geometry::Size GetStride() const { return stride; }

        /// Returns the origin of the referenced view/grid within its parent grid.
        Geometry::Point GetOrigin() const { return origin; }

        /// Returns the underlying raw data pointer.
        T_ *GetData() { return data; }

        /// Returns a const pointer to the underlying raw data.
        const T_ *GetData() const { return data; }

        /// Returns a mutable reference to the selected column index list.
        std::vector<int> &GetIndices() { return indices; }

        /// Returns a const reference to the selected column index list.
        const std::vector<int> &GetIndices() const { return indices; }

        /// Returns the column index at the specified selection position.
        int GetIndex(size_t pos) const {
            ASSERT(pos < indices.size(), "Column selection index out of bounds");
            return indices[pos];
        }

        /// Returns true if column index is in this selection.
        bool Contains(int column) const {
            return std::find(indices.begin(), indices.end(), column) != indices.end();
        }

        /// Returns a GridView representing the column at the specified selection position.
        GridView<T_, Traits_> operator[](size_t pos);

        /// Returns a const GridView representing the column at the specified selection position.
        GridView<const T_, Traits_> operator[](size_t pos) const;

        /// Fills every cell in all selected columns with value.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void Fill(const std::remove_const_t<U_> &value) {
            for(int c : indices) {
                ASSERT(c >= 0 && c < size.Width, "Selected column out of grid bounds");
                T_ *colPtr = data + std::ptrdiff_t(c) * stride.Width;
                for(int y = 0; y < size.Height; ++y) {
                    colPtr[std::ptrdiff_t(y) * stride.Height] = value;
                }
            }
        }

        /// Fills every cell in all selected columns with Traits::EmptyValue().
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void Clear() {
            Fill(Traits_::EmptyValue());
        }

        /// Fills every cell in all selected columns by invoking gen. Supports `gen(Point)`, `gen(int x, int y)`, or `gen()`.
        template<class Gen_, class U_ = T_,
                 std::enable_if_t<!std::is_const_v<U_> && internal::IsGeneratorTo<Gen_, RawType>::value, int> = 0>
        void Generate(Gen_ &&gen);

        /**
         * Returns a filtered copy retaining only selected columns matching the given view predicate, cell predicate, or value.
         *
         * Overloads:
         * - `(ViewPred &&pred)` — pred takes `GridView<const T_, Traits_>`
         * - `(CellPred &&pred, MatchMode mode = MatchMode::All)` — pred takes `(const T_ &)` or `(Point, const T_ &)`
         * - `(const Val &value, MatchMode mode = MatchMode::All)`
         */
        template<class... Args_>
        ColumnSelection Filter(Args_ &&...args) const &;

        /// Retains only selected columns matching the given criteria (moves in place). See const & overload for overload list.
        template<class... Args_>
        ColumnSelection Filter(Args_ &&...args) &&;

        /**
         * Returns a filtered copy removing selected columns matching the given view predicate, cell predicate, or value.
         *
         * Overloads:
         * - `(ViewPred &&pred)` — pred takes `GridView<const T_, Traits_>`
         * - `(CellPred &&pred, MatchMode mode = MatchMode::All)` — pred takes `(const T_ &)` or `(Point, const T_ &)`
         * - `(const Val &value, MatchMode mode = MatchMode::All)`
         */
        template<class... Args_>
        ColumnSelection Remove(Args_ &&...args) const &;

        /// Removes selected columns matching the given criteria (moves in place). See const & overload for overload list.
        template<class... Args_>
        ColumnSelection Remove(Args_ &&...args) &&;

        /// Returns a filtered copy retaining only selected columns considered empty by Traits::IsEmpty under mode.
        ColumnSelection KeepEmpty(MatchMode mode = MatchMode::All) const &;
        /// Retains only selected columns considered empty by Traits::IsEmpty (moves in place).
        ColumnSelection KeepEmpty(MatchMode mode = MatchMode::All) &&;

        /// Returns a filtered copy retaining only selected columns containing non-empty cells under mode.
        ColumnSelection KeepNotEmpty(MatchMode mode = MatchMode::Any) const &;
        /// Retains only selected columns containing non-empty cells (moves in place).
        ColumnSelection KeepNotEmpty(MatchMode mode = MatchMode::Any) &&;

        /// Returns a filtered copy removing selected columns considered empty by Traits::IsEmpty under mode.
        ColumnSelection RemoveEmpty(MatchMode mode = MatchMode::All) const &;
        /// Removes selected columns considered empty by Traits::IsEmpty (moves in place).
        ColumnSelection RemoveEmpty(MatchMode mode = MatchMode::All) &&;

        /// Returns a filtered copy removing selected columns containing non-empty cells under mode.
        ColumnSelection RemoveNotEmpty(MatchMode mode = MatchMode::Any) const &;
        /// Removes selected columns containing non-empty cells (moves in place).
        ColumnSelection RemoveNotEmpty(MatchMode mode = MatchMode::Any) &&;

        /// Returns an empty selection if fewer than minCount columns are selected; otherwise returns a copy.
        ColumnSelection RejectFewer(size_t minCount) const & {
            ColumnSelection copy = Duplicate();
            return std::move(copy).RejectFewer(minCount);
        }

        /// Clears and returns this selection if fewer than minCount columns are selected (moves in place).
        ColumnSelection RejectFewer(size_t minCount) && {
            if(GetCount() < minCount) {
                indices.clear();
            }
            return std::move(*this);
        }

        /// Returns an empty selection if more than maxCount columns are selected; otherwise returns a copy.
        ColumnSelection RejectOver(size_t maxCount) const & {
            ColumnSelection copy = Duplicate();
            return std::move(copy).RejectOver(maxCount);
        }

        /// Clears and returns this selection if more than maxCount columns are selected (moves in place).
        ColumnSelection RejectOver(size_t maxCount) && {
            if(GetCount() > maxCount) {
                indices.clear();
            }
            return std::move(*this);
        }

        /// Returns an empty selection if condition is true; otherwise returns a copy.
        template<class Bool_, std::enable_if_t<std::is_same_v<std::decay_t<Bool_>, bool>, int> = 0>
        ColumnSelection Reject(Bool_ condition) const & {
            ColumnSelection copy = Duplicate();
            return std::move(copy).Reject(condition);
        }

        /// Clears and returns this selection if condition is true (moves in place).
        template<class Bool_, std::enable_if_t<std::is_same_v<std::decay_t<Bool_>, bool>, int> = 0>
        ColumnSelection Reject(Bool_ condition) && {
            if(condition) {
                indices.clear();
            }
            return std::move(*this);
        }

        /// Returns an empty selection if selected columns satisfy the view predicate, cell predicate, or value under mode.
        template<class PredOrVal_,
                 std::enable_if_t<!std::is_same_v<std::decay_t<PredOrVal_>, bool>, int> = 0>
        ColumnSelection Reject(PredOrVal_ &&arg, MatchMode mode = MatchMode::Any) const &;

        /// Clears and returns this selection if selected columns satisfy the view predicate, cell predicate, or value under mode.
        template<class PredOrVal_,
                 std::enable_if_t<!std::is_same_v<std::decay_t<PredOrVal_>, bool>, int> = 0>
        ColumnSelection Reject(PredOrVal_ &&arg, MatchMode mode = MatchMode::Any) &&;

        /// Returns an empty selection if selected columns equal value under mode (allows bool value when MatchMode is explicit).
        template<class Bool_, std::enable_if_t<std::is_same_v<std::decay_t<Bool_>, bool> &&
                                               internal::IsEqualityComparable<RawType, Bool_>::value, int> = 0>
        ColumnSelection Reject(Bool_ value, MatchMode mode) const &;

        /// Clears and returns this selection if selected columns equal value under mode.
        template<class Bool_, std::enable_if_t<std::is_same_v<std::decay_t<Bool_>, bool> &&
                                               internal::IsEqualityComparable<RawType, Bool_>::value, int> = 0>
        ColumnSelection Reject(Bool_ value, MatchMode mode) &&;

        /// Returns a copy randomly retaining each selected column independently with probability ratio (clamped to [0, 1]).
        template<class Real_, class URBG_, std::enable_if_t<std::is_floating_point_v<Real_>, int> = 0>
        ColumnSelection FilterRandomly(Real_ ratio, URBG_ &&rng) const & {
            ColumnSelection copy = Duplicate();
            return std::move(copy).FilterRandomly(ratio, std::forward<URBG_>(rng));
        }
        template<class Real_, class URBG_, std::enable_if_t<std::is_floating_point_v<Real_>, int> = 0>
        ColumnSelection FilterRandomly(Real_ ratio, URBG_ &&rng) && {
            internal::FilterVectorRandomlyRatio(indices, double(ratio), rng);
            return std::move(*this);
        }
        template<class Real_, std::enable_if_t<std::is_floating_point_v<Real_>, int> = 0>
        ColumnSelection FilterRandomly(Real_ ratio) const & {
            return FilterRandomly(ratio, internal::DefaultGridRng());
        }
        template<class Real_, std::enable_if_t<std::is_floating_point_v<Real_>, int> = 0>
        ColumnSelection FilterRandomly(Real_ ratio) && {
            return std::move(*this).FilterRandomly(ratio, internal::DefaultGridRng());
        }

        /// Returns a copy randomly retaining up to count selected columns uniformly without replacement, preserving order.
        template<class Int_, class URBG_,
                 std::enable_if_t<std::is_integral_v<Int_> && !std::is_same_v<Int_, bool>, int> = 0>
        ColumnSelection FilterRandomly(Int_ count, URBG_ &&rng) const & {
            ColumnSelection copy = Duplicate();
            return std::move(copy).FilterRandomly(count, std::forward<URBG_>(rng));
        }
        template<class Int_, class URBG_,
                 std::enable_if_t<std::is_integral_v<Int_> && !std::is_same_v<Int_, bool>, int> = 0>
        ColumnSelection FilterRandomly(Int_ count, URBG_ &&rng) && {
            internal::FilterVectorRandomlyCount(indices, count <= 0 ? size_t(0) : size_t(count), rng);
            return std::move(*this);
        }
        template<class Int_,
                 std::enable_if_t<std::is_integral_v<Int_> && !std::is_same_v<Int_, bool>, int> = 0>
        ColumnSelection FilterRandomly(Int_ count) const & {
            return FilterRandomly(count, internal::DefaultGridRng());
        }
        template<class Int_,
                 std::enable_if_t<std::is_integral_v<Int_> && !std::is_same_v<Int_, bool>, int> = 0>
        ColumnSelection FilterRandomly(Int_ count) && {
            return std::move(*this).FilterRandomly(count, internal::DefaultGridRng());
        }

        /// Calls fn for every cell in all selected columns. Supports `(Point, T&)`, `(int x, int y, T&)`, or `(T&)`.
        template<class Fn_>
        void ForEach(Fn_ &&fn);

        /// Calls fn for every cell in all selected columns of a const selection.
        template<class Fn_>
        void ForEach(Fn_ &&fn) const;

        /// Calls fn for every truthy (set) cell in all selected columns. Supports `(int x, int y)`, `(Point)`, `(Point, T&)`, `(int x, int y, T&)`, or `(T&)`.
        template<class Fn_, class U_ = T_, std::enable_if_t<std::is_constructible_v<bool, const std::remove_const_t<U_> &>, int> = 0>
        void ForEachTrue(Fn_ &&fn);

        /// Calls fn for every truthy (set) cell in all selected columns of a const selection.
        template<class Fn_, class U_ = T_, std::enable_if_t<std::is_constructible_v<bool, const std::remove_const_t<U_> &>, int> = 0>
        void ForEachTrue(Fn_ &&fn) const;

        /// Returns the minimum element across selected columns using operator<. Asserts non-empty selection.
        RawType Min() const;

        /// Returns the minimum element across selected columns using `comp(a, b)`. Asserts non-empty selection.
        template<class Comp_>
        RawType Min(Comp_ &&comp) const;

        /// Returns the maximum element across selected columns using operator<. Asserts non-empty selection.
        RawType Max() const;

        /// Returns the maximum element across selected columns using `comp(a, b)`. Asserts non-empty selection.
        template<class Comp_>
        RawType Max(Comp_ &&comp) const;

        /// Returns `{min, max}` across selected columns in a single pass using operator<. Asserts non-empty selection.
        std::pair<RawType, RawType> MinMax() const;

        /// Returns `{min, max}` across selected columns in a single pass using `comp(a, b)`. Asserts non-empty selection.
        template<class Comp_>
        std::pair<RawType, RawType> MinMax(Comp_ &&comp) const;

        /// Returns the grid coordinate of the minimum element across selected columns using operator<. Asserts non-empty selection.
        Geometry::Point MinLocation() const;

        /// Returns the grid coordinate of the minimum element across selected columns using `comp(a, b)`. Asserts non-empty selection.
        template<class Comp_>
        Geometry::Point MinLocation(Comp_ &&comp) const;

        /// Returns the grid coordinate of the maximum element across selected columns using operator<. Asserts non-empty selection.
        Geometry::Point MaxLocation() const;

        /// Returns the grid coordinate of the maximum element across selected columns using `comp(a, b)`. Asserts non-empty selection.
        template<class Comp_>
        Geometry::Point MaxLocation(Comp_ &&comp) const;

        /// Randomly shuffles the selected columns (swapping entire columns) using the given RNG.
        template<class URBG_, class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void Shuffle(URBG_ &&rng);

        /// Randomly shuffles the selected columns using the default RNG.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void Shuffle();

        /**
         * Fills cells in all selected columns randomly using a generator, range, or choice vector.
         *
         * Overloads:
         * - `(Gen &&gen)`
         * - `(const RawType &minVal, const RawType &maxVal, URBG &&rng)`
         * - `(const RawType &minVal, const RawType &maxVal)`
         * - `(const std::vector<RawType> &choices, URBG &&rng)`
         * - `(const std::vector<RawType> &choices)`
         * - `(std::initializer_list<RawType> choices, URBG &&rng)`
         * - `(std::initializer_list<RawType> choices)`
         */
        template<class... Args_, class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void RandomFill(Args_ &&...args);

        /// Fills cells in all selected columns from an initializer list using the given RNG.
        template<class URBG_, class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void RandomFill(std::initializer_list<RawType> choices, URBG_ &&rng);

        /// Fills cells in all selected columns from an initializer list using the default RNG.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        void RandomFill(std::initializer_list<RawType> choices);

        /// Expands this ColumnSelection into a GridSelection containing all cells of the selected columns.
        GridSelection<T_, Traits_> ToGridSelection() {
            std::vector<Geometry::Point> pts;
            pts.reserve(GetTotalSize());
            for(int c : indices) {
                ASSERT(c >= 0 && c < size.Width, "Selected column out of grid bounds");
                for(int y = 0; y < size.Height; ++y) {
                    pts.push_back({c, y});
                }
            }
            return GridSelection<T_, Traits_>(data, size, stride, std::move(pts));
        }

        /// Expands this const ColumnSelection into a const GridSelection containing all cells of the selected columns.
        GridSelection<const T_, Traits_> ToGridSelection() const {
            std::vector<Geometry::Point> pts;
            pts.reserve(GetTotalSize());
            for(int c : indices) {
                ASSERT(c >= 0 && c < size.Width, "Selected column out of grid bounds");
                for(int y = 0; y < size.Height; ++y) {
                    pts.push_back({c, y});
                }
            }
            return GridSelection<const T_, Traits_>(data, size, stride, std::move(pts));
        }

        /// Alias for ToGridSelection().
        GridSelection<T_, Traits_> ToSelection() { return ToGridSelection(); }

        /// Alias for ToGridSelection() const.
        GridSelection<const T_, Traits_> ToSelection() const { return ToGridSelection(); }

        /// Implicitly converts this ColumnSelection to a GridSelection.
        operator GridSelection<T_, Traits_>() { return ToGridSelection(); }

        /// Implicitly converts this ColumnSelection to a const GridSelection.
        template<class U_ = T_, std::enable_if_t<!std::is_const_v<U_>, int> = 0>
        operator GridSelection<const U_, Traits_>() const { return ToGridSelection(); }

        /// Implicitly converts a const ColumnSelection<const T_> to GridSelection<const T_>.
        template<class U_ = T_, std::enable_if_t<std::is_const_v<U_>, int> = 0>
        operator GridSelection<U_, Traits_>() const { return ToGridSelection(); }

        Iterator begin() { return Iterator(data, size, stride, origin, indices.data(), 0, indices.size()); }
        ConstIterator begin() const { return ConstIterator(data, size, stride, origin, indices.data(), 0, indices.size()); }
        Iterator end() { return Iterator(data, size, stride, origin, indices.data(), indices.size(), indices.size()); }
        ConstIterator end() const { return ConstIterator(data, size, stride, origin, indices.data(), indices.size(), indices.size()); }

    private:
        T_ *data = nullptr;
        Geometry::Size size = {0, 0};
        Geometry::Size stride = {0, 0};
        Geometry::Point origin = {0, 0};
        std::vector<int> indices;
    };

    /// Swaps the contents of two RowSelections.
    template<class T_, class Traits_>
    void swap(RowSelection<T_, Traits_> &a, RowSelection<T_, Traits_> &b) noexcept { a.Swap(b); }

    /// Swaps the contents of two ColumnSelections.
    template<class T_, class Traits_>
    void swap(ColumnSelection<T_, Traits_> &a, ColumnSelection<T_, Traits_> &b) noexcept { a.Swap(b); }

    /// Returns the union of two RowSelections, preserving relative order and removing duplicates.
    template<class T_, class Traits_, class O_, class OTraits_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>>, int> = 0>
    auto Union(const RowSelection<T_, Traits_> &left, const RowSelection<O_, OTraits_> &right) {
        using RawT = std::remove_const_t<T_>;
        using ResultT = std::conditional_t<std::is_const_v<T_> || std::is_const_v<O_>, const RawT, RawT>;
        ASSERT(!left.GetData() || !right.GetData() || left.IsEmpty() || right.IsEmpty() ||
               (left.GetData() == right.GetData() && left.GetStride() == right.GetStride()),
               "Cannot combine row selections from different grids");
        const bool useLeft = left.GetData() != nullptr;
        return RowSelection<ResultT, Traits_>(
            useLeft ? const_cast<ResultT *>(left.GetData()) : const_cast<ResultT *>(right.GetData()),
            useLeft ? left.GetGridSize() : right.GetGridSize(),
            useLeft ? left.GetStride() : right.GetStride(),
            useLeft ? left.GetOrigin() : right.GetOrigin(),
            internal::UnionIndexLists(left.GetIndices(), right.GetIndices()));
    }

    /// Returns the intersection of two RowSelections, preserving left's order without duplicates.
    template<class T_, class Traits_, class O_, class OTraits_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>>, int> = 0>
    auto Intersect(const RowSelection<T_, Traits_> &left, const RowSelection<O_, OTraits_> &right) {
        using RawT = std::remove_const_t<T_>;
        using ResultT = std::conditional_t<std::is_const_v<T_> || std::is_const_v<O_>, const RawT, RawT>;
        ASSERT(!left.GetData() || !right.GetData() || left.IsEmpty() || right.IsEmpty() ||
               (left.GetData() == right.GetData() && left.GetStride() == right.GetStride()),
               "Cannot combine row selections from different grids");
        return RowSelection<ResultT, Traits_>(
            const_cast<ResultT *>(left.GetData()), left.GetGridSize(), left.GetStride(), left.GetOrigin(),
            internal::IntersectIndexLists(left.GetIndices(), right.GetIndices()));
    }

    /// Returns the difference of two RowSelections (left minus right), preserving left's order, mutability, and traits.
    template<class T_, class Traits_, class O_, class OTraits_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>>, int> = 0>
    RowSelection<T_, Traits_> Difference(const RowSelection<T_, Traits_> &left, const RowSelection<O_, OTraits_> &right) {
        ASSERT(!left.GetData() || !right.GetData() || left.IsEmpty() || right.IsEmpty() ||
               (left.GetData() == right.GetData() && left.GetStride() == right.GetStride()),
               "Cannot combine row selections from different grids");
        return RowSelection<T_, Traits_>(
            const_cast<T_ *>(left.GetData()), left.GetGridSize(), left.GetStride(), left.GetOrigin(),
            internal::DifferenceIndexLists(left.GetIndices(), right.GetIndices()));
    }

    template<class T_, class Traits_, class O_, class OTraits_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>>, int> = 0>
    auto operator|(const RowSelection<T_, Traits_> &left, const RowSelection<O_, OTraits_> &right) { return Union(left, right); }

    template<class T_, class Traits_, class O_, class OTraits_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>>, int> = 0>
    auto operator&(const RowSelection<T_, Traits_> &left, const RowSelection<O_, OTraits_> &right) { return Intersect(left, right); }

    template<class T_, class Traits_, class O_, class OTraits_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>>, int> = 0>
    RowSelection<T_, Traits_> operator-(const RowSelection<T_, Traits_> &left, const RowSelection<O_, OTraits_> &right) { return Difference(left, right); }

    /// Translates all selected row indices in place by delta and removes any falling outside [0, Height).
    template<class T_, class Traits_>
    void Translate(RowSelection<T_, Traits_> &selection, int delta) {
        const int h = selection.GetGridSize().Height;
        auto &vec = selection.GetIndices();
        for(int &r : vec) { r += delta; }
        vec.erase(std::remove_if(vec.begin(), vec.end(), [h](int r) { return r < 0 || r >= h; }), vec.end());
    }

    /// Returns the union of two ColumnSelections, preserving relative order and removing duplicates.
    template<class T_, class Traits_, class O_, class OTraits_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>>, int> = 0>
    auto Union(const ColumnSelection<T_, Traits_> &left, const ColumnSelection<O_, OTraits_> &right) {
        using RawT = std::remove_const_t<T_>;
        using ResultT = std::conditional_t<std::is_const_v<T_> || std::is_const_v<O_>, const RawT, RawT>;
        ASSERT(!left.GetData() || !right.GetData() || left.IsEmpty() || right.IsEmpty() ||
               (left.GetData() == right.GetData() && left.GetStride() == right.GetStride()),
               "Cannot combine column selections from different grids");
        const bool useLeft = left.GetData() != nullptr;
        return ColumnSelection<ResultT, Traits_>(
            useLeft ? const_cast<ResultT *>(left.GetData()) : const_cast<ResultT *>(right.GetData()),
            useLeft ? left.GetGridSize() : right.GetGridSize(),
            useLeft ? left.GetStride() : right.GetStride(),
            useLeft ? left.GetOrigin() : right.GetOrigin(),
            internal::UnionIndexLists(left.GetIndices(), right.GetIndices()));
    }

    /// Returns the intersection of two ColumnSelections, preserving left's order without duplicates.
    template<class T_, class Traits_, class O_, class OTraits_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>>, int> = 0>
    auto Intersect(const ColumnSelection<T_, Traits_> &left, const ColumnSelection<O_, OTraits_> &right) {
        using RawT = std::remove_const_t<T_>;
        using ResultT = std::conditional_t<std::is_const_v<T_> || std::is_const_v<O_>, const RawT, RawT>;
        ASSERT(!left.GetData() || !right.GetData() || left.IsEmpty() || right.IsEmpty() ||
               (left.GetData() == right.GetData() && left.GetStride() == right.GetStride()),
               "Cannot combine column selections from different grids");
        return ColumnSelection<ResultT, Traits_>(
            const_cast<ResultT *>(left.GetData()), left.GetGridSize(), left.GetStride(), left.GetOrigin(),
            internal::IntersectIndexLists(left.GetIndices(), right.GetIndices()));
    }

    /// Returns the difference of two ColumnSelections (left minus right), preserving left's order, mutability, and traits.
    template<class T_, class Traits_, class O_, class OTraits_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>>, int> = 0>
    ColumnSelection<T_, Traits_> Difference(const ColumnSelection<T_, Traits_> &left, const ColumnSelection<O_, OTraits_> &right) {
        ASSERT(!left.GetData() || !right.GetData() || left.IsEmpty() || right.IsEmpty() ||
               (left.GetData() == right.GetData() && left.GetStride() == right.GetStride()),
               "Cannot combine column selections from different grids");
        return ColumnSelection<T_, Traits_>(
            const_cast<T_ *>(left.GetData()), left.GetGridSize(), left.GetStride(), left.GetOrigin(),
            internal::DifferenceIndexLists(left.GetIndices(), right.GetIndices()));
    }

    template<class T_, class Traits_, class O_, class OTraits_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>>, int> = 0>
    auto operator|(const ColumnSelection<T_, Traits_> &left, const ColumnSelection<O_, OTraits_> &right) { return Union(left, right); }

    template<class T_, class Traits_, class O_, class OTraits_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>>, int> = 0>
    auto operator&(const ColumnSelection<T_, Traits_> &left, const ColumnSelection<O_, OTraits_> &right) { return Intersect(left, right); }

    template<class T_, class Traits_, class O_, class OTraits_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<T_>, std::remove_const_t<O_>>, int> = 0>
    ColumnSelection<T_, Traits_> operator-(const ColumnSelection<T_, Traits_> &left, const ColumnSelection<O_, OTraits_> &right) { return Difference(left, right); }

    /// Translates all selected column indices in place by delta and removes any falling outside [0, Width).
    template<class T_, class Traits_>
    void Translate(ColumnSelection<T_, Traits_> &selection, int delta) {
        const int w = selection.GetGridSize().Width;
        auto &vec = selection.GetIndices();
        for(int &c : vec) { c += delta; }
        vec.erase(std::remove_if(vec.begin(), vec.end(), [w](int c) { return c < 0 || c >= w; }), vec.end());
    }

}

#include "View.h"
