#pragma once

#include "Traits.h"

#include "../../Utils/Assert.h"
#include "../../Geometry/Point.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <memory>
#include <random>
#include <type_traits>
#include <utility>
#include <vector>

namespace Gorgon::Containers {

    template<class T_, class Traits_ = GridTraits<T_>> class Grid;
    template<class T_, class Traits_ = GridTraits<std::remove_const_t<T_>>> class GridView;
    template<class T_, class Traits_ = GridTraits<std::remove_const_t<T_>>> class GridSelection;
    template<class T_, class Traits_ = GridTraits<std::remove_const_t<T_>>> class RowSelection;
    template<class T_, class Traits_ = GridTraits<std::remove_const_t<T_>>> class ColumnSelection;

    /// @cond INTERNAL
    namespace internal {

        // =====================================================================
        // 1-Byte Real bool Storage (avoids std::vector<bool> bit-packing proxy)
        // =====================================================================

        /**
         * Contiguous heap-allocated buffer of real 1-byte `bool` elements with the
         * `std::vector`-compatible interface required by Grid, GridView, and GridOperators.
         * Provides genuine `bool *` and `bool &` access (no proxy references).
         */
        class BoolBuffer {
        public:
            using value_type      = bool;
            using size_type       = size_t;
            using difference_type = std::ptrdiff_t;
            using reference       = bool &;
            using const_reference = const bool &;
            using pointer         = bool *;
            using const_pointer   = const bool *;
            using iterator        = bool *;
            using const_iterator  = const bool *;

            BoolBuffer() noexcept = default;

            explicit BoolBuffer(size_t n, bool value = false) {
                assign(n, value);
            }

            BoolBuffer(const BoolBuffer &other) {
                if(other.count > 0) {
                    ptr = std::make_unique<bool[]>(other.count);
                    std::copy_n(other.ptr.get(), other.count, ptr.get());
                    count = other.count;
                    cap = other.count;
                }
            }

            BoolBuffer(BoolBuffer &&other) noexcept :
                ptr(std::move(other.ptr)), count(other.count), cap(other.cap) {
                other.count = 0;
                other.cap = 0;
            }

            BoolBuffer &operator=(const BoolBuffer &other) {
                if(this != &other) {
                    assign(other.data(), other.data() + other.count);
                }
                return *this;
            }

            BoolBuffer &operator=(BoolBuffer &&other) noexcept {
                if(this != &other) {
                    ptr = std::move(other.ptr);
                    count = other.count;
                    cap = other.cap;
                    other.count = 0;
                    other.cap = 0;
                }
                return *this;
            }

            bool *data() noexcept { return ptr.get(); }
            const bool *data() const noexcept { return ptr.get(); }
            size_t size() const noexcept { return count; }
            size_t capacity() const noexcept { return cap; }
            bool empty() const noexcept { return count == 0; }
            void clear() noexcept { count = 0; }

            bool *begin() noexcept { return ptr.get(); }
            const bool *begin() const noexcept { return ptr.get(); }
            bool *end() noexcept { return ptr.get() + count; }
            const bool *end() const noexcept { return ptr.get() + count; }

            bool &operator[](size_t index) noexcept { return ptr[index]; }
            const bool &operator[](size_t index) const noexcept { return ptr[index]; }

            void reserve(size_t newCap) {
                if(newCap <= cap) {
                    return;
                }
                auto newPtr = std::make_unique<bool[]>(newCap);
                if(count > 0) {
                    const size_t copyCount = std::min(count, newCap);
                    std::copy_n(ptr.get(), copyCount, newPtr.get());
                }
                ptr = std::move(newPtr);
                cap = newCap;
            }

            void resize(size_t newSize, bool value = false) {
                if(newSize > cap) {
                    reserve(newSize);
                }
                if(newSize > count) {
                    std::fill(ptr.get() + count, ptr.get() + newSize, value);
                }
                count = newSize;
            }

            void assign(size_t n, bool value) {
                if(n > cap) {
                    ptr = std::make_unique<bool[]>(n);
                    cap = n;
                }
                if(n > 0) {
                    std::fill_n(ptr.get(), n, value);
                }
                count = n;
            }

            void assign(const bool *first, const bool *last) {
                const size_t n = size_t(last - first);
                if(n == 0) {
                    count = 0;
                    return;
                }
                if(n > cap) {
                    auto newPtr = std::make_unique<bool[]>(n);
                    std::copy_n(first, n, newPtr.get());
                    ptr = std::move(newPtr);
                    cap = n;
                }
                else {
                    std::copy_n(first, n, ptr.get());
                }
                count = n;
            }

            void push_back(bool value) {
                if(count == cap) {
                    reserve(cap == 0 ? size_t(16) : cap * 2);
                }
                ptr[count++] = value;
            }

            void emplace_back(bool value) {
                push_back(value);
            }

            bool *insert(bool *pos, const bool *first, const bool *last) {
                const size_t offset = ptr ? size_t(pos - ptr.get()) : 0;
                const size_t n = size_t(last - first);
                if(n == 0) {
                    return ptr.get() + offset;
                }
                if(count + n > cap) {
                    const size_t newCap = std::max(count + n, cap == 0 ? size_t(16) : cap * 2);
                    auto newPtr = std::make_unique<bool[]>(newCap);
                    if(offset > 0) {
                        std::copy_n(ptr.get(), offset, newPtr.get());
                    }
                    std::copy_n(first, n, newPtr.get() + offset);
                    if(offset < count) {
                        std::copy(ptr.get() + offset, ptr.get() + count, newPtr.get() + offset + n);
                    }
                    ptr = std::move(newPtr);
                    cap = newCap;
                }
                else {
                    if(offset < count) {
                        std::move_backward(ptr.get() + offset, ptr.get() + count, ptr.get() + count + n);
                    }
                    std::copy_n(first, n, ptr.get() + offset);
                }
                count += n;
                return ptr.get() + offset;
            }

            void swap(BoolBuffer &other) noexcept {
                using std::swap;
                swap(ptr, other.ptr);
                swap(count, other.count);
                swap(cap, other.cap);
            }

            friend void swap(BoolBuffer &a, BoolBuffer &b) noexcept {
                a.swap(b);
            }

            bool operator==(const BoolBuffer &other) const noexcept {
                return count == other.count && (count == 0 || std::equal(ptr.get(), ptr.get() + count, other.ptr.get()));
            }

            bool operator!=(const BoolBuffer &other) const noexcept {
                return !(*this == other);
            }

        private:
            std::unique_ptr<bool[]> ptr;
            size_t count = 0;
            size_t cap = 0;
        };

        /// Contiguous storage container used by Grid: real 1-byte BoolBuffer for bool, std::vector otherwise.
        template<class T_>
        using GridStorage = std::conditional_t<std::is_same_v<T_, bool>, BoolBuffer, std::vector<T_>>;

        // =====================================================================
        // Equality & Cell Converter Traits
        // =====================================================================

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

        // =====================================================================
        // Type Classification Traits
        // =====================================================================

        /// Trait identifying Grid specializations for SFINAE overload disambiguation.
        template<class>
        struct IsGrid : std::false_type {};

        template<class U_, class Tr_>
        struct IsGrid<Grid<U_, Tr_>> : std::true_type {};

        /// Trait identifying GridView specializations for SFINAE overload disambiguation.
        template<class>
        struct IsGridView : std::false_type {};

        template<class U_, class Tr_>
        struct IsGridView<GridView<U_, Tr_>> : std::true_type {};

        /// Trait identifying GridSelection specializations for SFINAE overload disambiguation.
        template<class>
        struct IsGridSelection : std::false_type {};

        template<class U_, class Tr_>
        struct IsGridSelection<GridSelection<U_, Tr_>> : std::true_type {};

        /// Trait identifying RowSelection specializations for SFINAE overload disambiguation.
        template<class>
        struct IsRowSelection : std::false_type {};

        template<class U_, class Tr_>
        struct IsRowSelection<RowSelection<U_, Tr_>> : std::true_type {};

        /// Trait identifying ColumnSelection specializations for SFINAE overload disambiguation.
        template<class>
        struct IsColumnSelection : std::false_type {};

        template<class U_, class Tr_>
        struct IsColumnSelection<ColumnSelection<U_, Tr_>> : std::true_type {};

        /// Trait identifying Grid, GridView, GridSelection, RowSelection, or ColumnSelection types.
        template<class>
        struct IsGridLike : std::false_type {};

        template<class U_, class Tr_> struct IsGridLike<Grid<U_, Tr_>> : std::true_type {};
        template<class U_, class Tr_> struct IsGridLike<GridView<U_, Tr_>> : std::true_type {};
        template<class U_, class Tr_> struct IsGridLike<GridSelection<U_, Tr_>> : std::true_type {};
        template<class U_, class Tr_> struct IsGridLike<RowSelection<U_, Tr_>> : std::true_type {};
        template<class U_, class Tr_> struct IsGridLike<ColumnSelection<U_, Tr_>> : std::true_type {};

        // =====================================================================
        // Element-Wise Arithmetic SFINAE Traits (C++17)
        // =====================================================================

        template<class A_, class B_, class = void> struct HasAdd : std::false_type {};
        template<class A_, class B_> struct HasAdd<A_, B_, std::void_t<decltype(std::declval<const A_ &>() + std::declval<const B_ &>())>> : std::true_type {};

        template<class A_, class B_, class = void> struct HasSub : std::false_type {};
        template<class A_, class B_> struct HasSub<A_, B_, std::void_t<decltype(std::declval<const A_ &>() - std::declval<const B_ &>())>> : std::true_type {};

        template<class A_, class B_, class = void> struct HasMul : std::false_type {};
        template<class A_, class B_> struct HasMul<A_, B_, std::void_t<decltype(std::declval<const A_ &>() * std::declval<const B_ &>())>> : std::true_type {};

        template<class A_, class B_, class = void> struct HasDiv : std::false_type {};
        template<class A_, class B_> struct HasDiv<A_, B_, std::void_t<decltype(std::declval<const A_ &>() / std::declval<const B_ &>())>> : std::true_type {};

        template<class A_, class B_, class = void> struct HasMod : std::false_type {};
        template<class A_, class B_> struct HasMod<A_, B_, std::void_t<decltype(std::declval<const A_ &>() % std::declval<const B_ &>())>> : std::true_type {};

        template<class A_, class B_, class = void> struct HasAddAssign : std::false_type {};
        template<class A_, class B_> struct HasAddAssign<A_, B_, std::void_t<decltype(std::declval<A_ &>() += std::declval<const B_ &>())>> : std::true_type {};

        template<class A_, class B_, class = void> struct HasSubAssign : std::false_type {};
        template<class A_, class B_> struct HasSubAssign<A_, B_, std::void_t<decltype(std::declval<A_ &>() -= std::declval<const B_ &>())>> : std::true_type {};

        template<class A_, class B_, class = void> struct HasMulAssign : std::false_type {};
        template<class A_, class B_> struct HasMulAssign<A_, B_, std::void_t<decltype(std::declval<A_ &>() *= std::declval<const B_ &>())>> : std::true_type {};

        template<class A_, class B_, class = void> struct HasDivAssign : std::false_type {};
        template<class A_, class B_> struct HasDivAssign<A_, B_, std::void_t<decltype(std::declval<A_ &>() /= std::declval<const B_ &>())>> : std::true_type {};

        template<class A_, class B_, class = void> struct HasModAssign : std::false_type {};
        template<class A_, class B_> struct HasModAssign<A_, B_, std::void_t<decltype(std::declval<A_ &>() %= std::declval<const B_ &>())>> : std::true_type {};

        template<class A_, class = void> struct HasUnaryPlus : std::false_type {};
        template<class A_> struct HasUnaryPlus<A_, std::void_t<decltype(+std::declval<const A_ &>())>> : std::true_type {};

        template<class A_, class = void> struct HasUnaryMinus : std::false_type {};
        template<class A_> struct HasUnaryMinus<A_, std::void_t<decltype(-std::declval<const A_ &>())>> : std::true_type {};

        // =====================================================================
        // Selection Index-List Helpers
        // =====================================================================

        inline std::vector<int> UnionIndexLists(const std::vector<int> &l, const std::vector<int> &r) {
            std::vector<int> result;
            result.reserve(l.size() + r.size());
            auto addUnique = [&](const std::vector<int> &src) {
                for(int idx : src) {
                    if(std::find(result.begin(), result.end(), idx) == result.end()) {
                        result.push_back(idx);
                    }
                }
            };
            addUnique(l);
            addUnique(r);
            return result;
        }

        inline std::vector<int> IntersectIndexLists(const std::vector<int> &l, const std::vector<int> &r) {
            std::vector<int> result;
            for(int idx : l) {
                if(std::find(r.begin(), r.end(), idx) != r.end() &&
                   std::find(result.begin(), result.end(), idx) == result.end()) {
                    result.push_back(idx);
                }
            }
            return result;
        }

        inline std::vector<int> DifferenceIndexLists(const std::vector<int> &l, const std::vector<int> &r) {
            std::vector<int> result;
            for(int idx : l) {
                if(std::find(r.begin(), r.end(), idx) == r.end() &&
                   std::find(result.begin(), result.end(), idx) == result.end()) {
                    result.push_back(idx);
                }
            }
            return result;
        }

        // =====================================================================
        // Algorithm Dispatch & Random Helpers
        // =====================================================================

        /// POD 2D integer offset table entry for constexpr neighbor lookup tables.
        struct GridOffset {
            int X;
            int Y;
        };

        /// Returns static row-major neighbor offsets for local cell `pos` in a view with `origin`,
        /// writing the neighbor count (4, 6, or 8) to `outCount`.
        inline const GridOffset *GetNeighborOffsets(Connectivity connectivity,
                                                    Geometry::Point pos,
                                                    Geometry::Point origin,
                                                    int &outCount) noexcept {
            static constexpr GridOffset offsets4[4] = {
                {0, -1}, {-1, 0}, {1, 0}, {0, 1}
            };
            static constexpr GridOffset offsets8[8] = {
                {-1, -1}, {0, -1}, {1, -1},
                {-1,  0},          {1,  0},
                {-1,  1}, {0,  1}, {1,  1}
            };
            // Pointy-top: unshifted row vs row shifted right by +0.5
            static constexpr GridOffset hexPointyUnshifted[6] = {
                {-1, -1}, {0, -1},
                {-1,  0}, {1,  0},
                {-1,  1}, {0,  1}
            };
            static constexpr GridOffset hexPointyShiftedRight[6] = {
                { 0, -1}, {1, -1},
                {-1,  0}, {1,  0},
                { 0,  1}, {1,  1}
            };
            // Flat-top: unshifted column vs column shifted down by +0.5
            static constexpr GridOffset hexFlatUnshifted[6] = {
                {-1, -1}, {0, -1}, {1, -1},
                {-1,  0},          {1,  0},
                          {0,  1}
            };
            static constexpr GridOffset hexFlatShiftedDown[6] = {
                          {0, -1},
                {-1,  0},          {1,  0},
                {-1,  1}, {0,  1}, {1,  1}
            };

            switch(connectivity) {
                case Connectivity::Four:
                    outCount = 4;
                    return offsets4;
                case Connectivity::Eight:
                    outCount = 8;
                    return offsets8;
                case Connectivity::HexPointyOdd:
                    outCount = 6;
                    return (((origin.Y + pos.Y) & 1) != 0) ? hexPointyShiftedRight : hexPointyUnshifted;
                case Connectivity::HexPointyEven:
                    outCount = 6;
                    return (((origin.Y + pos.Y) & 1) == 0) ? hexPointyShiftedRight : hexPointyUnshifted;
                case Connectivity::HexFlatOdd:
                    outCount = 6;
                    return (((origin.X + pos.X) & 1) != 0) ? hexFlatShiftedDown : hexFlatUnshifted;
                case Connectivity::HexFlatEven:
                    outCount = 6;
                    return (((origin.X + pos.X) & 1) == 0) ? hexFlatShiftedDown : hexFlatUnshifted;
            }
            outCount = 4;
            return offsets4;
        }

        /// Returns static clockwise neighbor offsets matching `NeighborBit` constants for local cell `pos`
        /// in a view with `origin`, writing the neighbor count (4, 6, or 8) to `outCount`.
        inline const GridOffset *GetClockwiseNeighborOffsets(Connectivity connectivity,
                                                             Geometry::Point pos,
                                                             Geometry::Point origin,
                                                             int &outCount) noexcept {
            // Order matches NeighborBit::Four: North, East, South, West
            static constexpr GridOffset cw4[4] = {
                { 0, -1}, { 1,  0}, { 0,  1}, {-1,  0}
            };
            // Order matches NeighborBit::Eight: N, NE, E, SE, S, SW, W, NW
            static constexpr GridOffset cw8[8] = {
                { 0, -1}, { 1, -1}, { 1,  0}, { 1,  1},
                { 0,  1}, {-1,  1}, {-1,  0}, {-1, -1}
            };
            // Order matches NeighborBit::HexPointy: NE, E, SE, SW, W, NW
            static constexpr GridOffset cwHexPointyUnshifted[6] = {
                { 0, -1}, { 1,  0}, { 0,  1}, {-1,  1}, {-1,  0}, {-1, -1}
            };
            static constexpr GridOffset cwHexPointyShiftedRight[6] = {
                { 1, -1}, { 1,  0}, { 1,  1}, { 0,  1}, {-1,  0}, { 0, -1}
            };
            // Order matches NeighborBit::HexFlat: N, NE, SE, S, SW, NW
            static constexpr GridOffset cwHexFlatUnshifted[6] = {
                { 0, -1}, { 1, -1}, { 1,  0}, { 0,  1}, {-1,  0}, {-1, -1}
            };
            static constexpr GridOffset cwHexFlatShiftedDown[6] = {
                { 0, -1}, { 1,  0}, { 1,  1}, { 0,  1}, {-1,  1}, {-1,  0}
            };

            switch(connectivity) {
                case Connectivity::Four:
                    outCount = 4;
                    return cw4;
                case Connectivity::Eight:
                    outCount = 8;
                    return cw8;
                case Connectivity::HexPointyOdd:
                    outCount = 6;
                    return (((origin.Y + pos.Y) & 1) != 0) ? cwHexPointyShiftedRight : cwHexPointyUnshifted;
                case Connectivity::HexPointyEven:
                    outCount = 6;
                    return (((origin.Y + pos.Y) & 1) == 0) ? cwHexPointyShiftedRight : cwHexPointyUnshifted;
                case Connectivity::HexFlatOdd:
                    outCount = 6;
                    return (((origin.X + pos.X) & 1) != 0) ? cwHexFlatShiftedDown : cwHexFlatUnshifted;
                case Connectivity::HexFlatEven:
                    outCount = 6;
                    return (((origin.X + pos.X) & 1) == 0) ? cwHexFlatShiftedDown : cwHexFlatUnshifted;
            }
            outCount = 4;
            return cw4;
        }

        /// True if `Pred_` is usable as a `NeighborMask` predicate:
        /// `(const T_ &center, const T_ &neighbor)`, `(Geometry::Point neighborPos, const T_ &neighbor)`, or `(const T_ &neighbor)`.
        template<class Pred_, class T_>
        struct IsNeighborMaskPredicate : std::bool_constant<
            std::is_invocable_r_v<bool, Pred_ &, const T_ &, const T_ &> ||
            std::is_invocable_r_v<bool, Pred_ &, Geometry::Point, const T_ &> ||
            std::is_invocable_r_v<bool, Pred_ &, const T_ &>
        > {};

        /// Invokes a `NeighborMask` predicate using whichever signature it accepts.
        template<class Pred_, class T_>
        bool InvokeNeighborMaskPred(Pred_ &pred, const T_ &centerCell, Geometry::Point neighborPos, const T_ &neighborCell) {
            if constexpr (std::is_invocable_r_v<bool, Pred_ &, const T_ &, const T_ &>) {
                return pred(centerCell, neighborCell);
            }
            else if constexpr (std::is_invocable_r_v<bool, Pred_ &, Geometry::Point, const T_ &>) {
                return pred(neighborPos, neighborCell);
            }
            else {
                return pred(neighborCell);
            }
        }

        /// Cube coordinates for hexagonal grid distance and rounding (Q + R + S == 0).
        struct HexCube {
            int Q;
            int R;
            int S;
        };

        /// Lightweight 2D floating-point coordinate for internal geometry helpers.
        struct Float2 {
            float X;
            float Y;
        };

        /// Converts an offset hex coordinate (in parent-grid space) to cube coordinates.
        /// Uses bitwise `& 1` so parity is exact for negative coordinates.
        inline HexCube OffsetToCube(Geometry::Point absPos, Connectivity connectivity) noexcept {
            int q = 0;
            int r = 0;
            switch(connectivity) {
                case Connectivity::HexPointyOdd:
                    q = absPos.X - ((absPos.Y - (absPos.Y & 1)) / 2);
                    r = absPos.Y;
                    break;
                case Connectivity::HexPointyEven:
                    q = absPos.X - ((absPos.Y + (absPos.Y & 1)) / 2);
                    r = absPos.Y;
                    break;
                case Connectivity::HexFlatOdd:
                    q = absPos.X;
                    r = absPos.Y - ((absPos.X - (absPos.X & 1)) / 2);
                    break;
                case Connectivity::HexFlatEven:
                    q = absPos.X;
                    r = absPos.Y - ((absPos.X + (absPos.X & 1)) / 2);
                    break;
                default:
                    q = absPos.X;
                    r = absPos.Y;
                    break;
            }
            return {q, r, -q - r};
        }

        /// Computes the 6-way hexagonal step distance between two local cells in a view with `origin`.
        inline int HexDistance(Geometry::Point a, Geometry::Point b, Geometry::Point origin, Connectivity connectivity) noexcept {
            const HexCube ca = OffsetToCube({a.X + origin.X, a.Y + origin.Y}, connectivity);
            const HexCube cb = OffsetToCube({b.X + origin.X, b.Y + origin.Y}, connectivity);
            return std::max({std::abs(ca.Q - cb.Q), std::abs(ca.R - cb.R), std::abs(ca.S - cb.S)});
        }

        /// Returns the Euclidean center of a hex cell (unit flat-to-flat spacing = 1.0) in parent-grid space.
        inline Float2 HexCenterWorld(Geometry::Point absPos, Connectivity connectivity) noexcept {
            static constexpr float Sqrt3 = 1.7320508075688772935f;
            static constexpr float HalfSqrt3 = 0.86602540378443864676f;
            switch(connectivity) {
                case Connectivity::HexPointyOdd:
                    return {float(absPos.X) + ((absPos.Y & 1) ? 0.5f : 0.0f), float(absPos.Y) * HalfSqrt3};
                case Connectivity::HexPointyEven:
                    return {float(absPos.X) + ((absPos.Y & 1) ? 0.0f : 0.5f), float(absPos.Y) * HalfSqrt3};
                case Connectivity::HexFlatOdd:
                    return {float(absPos.X) * HalfSqrt3, float(absPos.Y) + ((absPos.X & 1) ? 0.5f : 0.0f)};
                case Connectivity::HexFlatEven:
                    return {float(absPos.X) * HalfSqrt3, float(absPos.Y) + ((absPos.X & 1) ? 0.0f : 0.5f)};
                default:
                    (void)Sqrt3;
                    return {float(absPos.X), float(absPos.Y)};
            }
        }

        /// Floating-point cube coordinates for hexagonal distance with fractional centers (Q + R + S == 0).
        struct HexCubeF {
            float Q;
            float R;
            float S;
        };

        /// Bilinearly interpolates hex cube coordinates across the 4 surrounding integer cells.
        /// Exact at integer coordinates and preserves Q + R + S == 0 everywhere.
        inline HexCubeF OffsetToCubeF(Geometry::Pointf absPos, Connectivity connectivity) noexcept {
            const float fx0 = std::floor(absPos.X);
            const float fy0 = std::floor(absPos.Y);
            const int ix = int(fx0);
            const int iy = int(fy0);
            const float tx = absPos.X - fx0;
            const float ty = absPos.Y - fy0;
            if(tx == 0.0f && ty == 0.0f) {
                const HexCube c = OffsetToCube({ix, iy}, connectivity);
                return {float(c.Q), float(c.R), float(c.S)};
            }
            const HexCube c00 = OffsetToCube({ix, iy}, connectivity);
            const HexCube c10 = OffsetToCube({ix + 1, iy}, connectivity);
            const HexCube c01 = OffsetToCube({ix, iy + 1}, connectivity);
            const HexCube c11 = OffsetToCube({ix + 1, iy + 1}, connectivity);
            const float w00 = (1.0f - tx) * (1.0f - ty);
            const float w10 = tx * (1.0f - ty);
            const float w01 = (1.0f - tx) * ty;
            const float w11 = tx * ty;
            return {
                w00 * float(c00.Q) + w10 * float(c10.Q) + w01 * float(c01.Q) + w11 * float(c11.Q),
                w00 * float(c00.R) + w10 * float(c10.R) + w01 * float(c01.R) + w11 * float(c11.R),
                w00 * float(c00.S) + w10 * float(c10.S) + w01 * float(c01.S) + w11 * float(c11.S)
            };
        }

        /// Bilinearly interpolates hex world-space centers across the 4 surrounding integer cells.
        /// Exact at integer coordinates.
        inline Float2 HexCenterWorldF(Geometry::Pointf absPos, Connectivity connectivity) noexcept {
            const float fx0 = std::floor(absPos.X);
            const float fy0 = std::floor(absPos.Y);
            const int ix = int(fx0);
            const int iy = int(fy0);
            const float tx = absPos.X - fx0;
            const float ty = absPos.Y - fy0;
            if(tx == 0.0f && ty == 0.0f) {
                return HexCenterWorld({ix, iy}, connectivity);
            }
            const Float2 p00 = HexCenterWorld({ix, iy}, connectivity);
            const Float2 p10 = HexCenterWorld({ix + 1, iy}, connectivity);
            const Float2 p01 = HexCenterWorld({ix, iy + 1}, connectivity);
            const Float2 p11 = HexCenterWorld({ix + 1, iy + 1}, connectivity);
            const float w00 = (1.0f - tx) * (1.0f - ty);
            const float w10 = tx * (1.0f - ty);
            const float w01 = (1.0f - tx) * ty;
            const float w11 = tx * ty;
            return {
                w00 * p00.X + w10 * p10.X + w01 * p01.X + w11 * p11.X,
                w00 * p00.Y + w10 * p10.Y + w01 * p01.Y + w11 * p11.Y
            };
        }

        /// Resolves DistanceMetric::Walking into the concrete metric for the given connectivity.
        inline DistanceMetric ResolveDistanceMetric(DistanceMetric metric, Connectivity connectivity) noexcept {
            if(metric == DistanceMetric::Walking) {
                if(IsHexConnectivity(connectivity)) {
                    return DistanceMetric::Hex;
                }
                if(connectivity == Connectivity::Eight) {
                    return DistanceMetric::Octile;
                }
                return DistanceMetric::Manhattan;
            }
            return metric;
        }

        /// Dispatches a concrete, branchless inline distance callable from integer cell `a`
        /// so callers perform the DistanceMetric/Connectivity switch once outside their loop.
        template<class Fn_>
        inline decltype(auto) DispatchDistanceFunc(Geometry::Point a, Geometry::Point origin,
                                                    DistanceMetric metric, Connectivity connectivity,
                                                    Fn_ &&fn) {
            static constexpr float Sqrt2Minus1 = 0.4142135623730950488f;
            const DistanceMetric effective = ResolveDistanceMetric(metric, connectivity);

            if(effective == DistanceMetric::Hex) {
                const Connectivity hexConn = IsHexConnectivity(connectivity) ? connectivity : Connectivity::HexPointyOdd;
                const HexCube ca = OffsetToCube({a.X + origin.X, a.Y + origin.Y}, hexConn);
                return fn([ca, origin, hexConn](Geometry::Point b) noexcept -> float {
                    const HexCube cb = OffsetToCube({b.X + origin.X, b.Y + origin.Y}, hexConn);
                    return float(std::max({std::abs(ca.Q - cb.Q), std::abs(ca.R - cb.R), std::abs(ca.S - cb.S)}));
                });
            }
            if(effective == DistanceMetric::Euclidean && IsHexConnectivity(connectivity)) {
                const Float2 wa = HexCenterWorld({a.X + origin.X, a.Y + origin.Y}, connectivity);
                return fn([wa, origin, connectivity](Geometry::Point b) noexcept -> float {
                    const Float2 wb = HexCenterWorld({b.X + origin.X, b.Y + origin.Y}, connectivity);
                    const float dx = wa.X - wb.X;
                    const float dy = wa.Y - wb.Y;
                    return std::sqrt(dx * dx + dy * dy);
                });
            }

            switch(effective) {
                case DistanceMetric::Manhattan:
                    return fn([a](Geometry::Point b) noexcept -> float {
                        return float(std::abs(a.X - b.X) + std::abs(a.Y - b.Y));
                    });
                case DistanceMetric::Chebyshev:
                    return fn([a](Geometry::Point b) noexcept -> float {
                        return float(std::max(std::abs(a.X - b.X), std::abs(a.Y - b.Y)));
                    });
                case DistanceMetric::Octile:
                    return fn([a](Geometry::Point b) noexcept -> float {
                        const int dx = std::abs(a.X - b.X);
                        const int dy = std::abs(a.Y - b.Y);
                        const int mn = std::min(dx, dy);
                        const int mx = std::max(dx, dy);
                        return float(mx) + Sqrt2Minus1 * float(mn);
                    });
                case DistanceMetric::Euclidean:
                default:
                    return fn([a](Geometry::Point b) noexcept -> float {
                        const int dx = a.X - b.X;
                        const int dy = a.Y - b.Y;
                        return std::sqrt(float(dx * dx + dy * dy));
                    });
            }
        }

        /// Dispatches a concrete, branchless inline distance callable from fractional center `a`
        /// so callers perform the DistanceMetric/Connectivity switch once outside their loop.
        template<class Fn_>
        inline decltype(auto) DispatchDistanceFunc(Geometry::Pointf a, Geometry::Point origin,
                                                    DistanceMetric metric, Connectivity connectivity,
                                                    Fn_ &&fn) {
            static constexpr float Sqrt2Minus1 = 0.4142135623730950488f;
            const DistanceMetric effective = ResolveDistanceMetric(metric, connectivity);

            if(effective == DistanceMetric::Hex) {
                const Connectivity hexConn = IsHexConnectivity(connectivity) ? connectivity : Connectivity::HexPointyOdd;
                const HexCubeF ca = OffsetToCubeF({a.X + float(origin.X), a.Y + float(origin.Y)}, hexConn);
                return fn([ca, origin, hexConn](Geometry::Point b) noexcept -> float {
                    const HexCube cb = OffsetToCube({b.X + origin.X, b.Y + origin.Y}, hexConn);
                    return std::max({std::abs(ca.Q - float(cb.Q)), std::abs(ca.R - float(cb.R)), std::abs(ca.S - float(cb.S))});
                });
            }
            if(effective == DistanceMetric::Euclidean && IsHexConnectivity(connectivity)) {
                const Float2 wa = HexCenterWorldF({a.X + float(origin.X), a.Y + float(origin.Y)}, connectivity);
                return fn([wa, origin, connectivity](Geometry::Point b) noexcept -> float {
                    const Float2 wb = HexCenterWorld({b.X + origin.X, b.Y + origin.Y}, connectivity);
                    const float dx = wa.X - wb.X;
                    const float dy = wa.Y - wb.Y;
                    return std::sqrt(dx * dx + dy * dy);
                });
            }

            switch(effective) {
                case DistanceMetric::Manhattan:
                    return fn([a](Geometry::Point b) noexcept -> float {
                        return std::abs(a.X - float(b.X)) + std::abs(a.Y - float(b.Y));
                    });
                case DistanceMetric::Chebyshev:
                    return fn([a](Geometry::Point b) noexcept -> float {
                        return std::max(std::abs(a.X - float(b.X)), std::abs(a.Y - float(b.Y)));
                    });
                case DistanceMetric::Octile:
                    return fn([a](Geometry::Point b) noexcept -> float {
                        const float dx = std::abs(a.X - float(b.X));
                        const float dy = std::abs(a.Y - float(b.Y));
                        const float mn = std::min(dx, dy);
                        const float mx = std::max(dx, dy);
                        return mx + Sqrt2Minus1 * mn;
                    });
                case DistanceMetric::Euclidean:
                default:
                    return fn([a](Geometry::Point b) noexcept -> float {
                        const float dx = a.X - float(b.X);
                        const float dy = a.Y - float(b.Y);
                        return std::sqrt(dx * dx + dy * dy);
                    });
            }
        }

        /// Computes the distance between two local cells according to `metric` and `connectivity`.
        inline float CellDistance(Geometry::Point a, Geometry::Point b, Geometry::Point origin,
                                  DistanceMetric metric, Connectivity connectivity) noexcept {
            return DispatchDistanceFunc(a, origin, metric, connectivity, [b](auto distFn) noexcept {
                return distFn(b);
            });
        }

        /// Returns a thread-local default Mersenne Twister RNG for randomized grid algorithms.
        inline std::mt19937 &DefaultGridRng() {
            thread_local std::mt19937 rng{std::random_device{}()};
            return rng;
        }

        /// Widens 1-byte integral types for MSVC-safe std::uniform_int_distribution.
        template<class IntT_>
        using GridUniformIntType = std::conditional_t<
            (sizeof(IntT_) < sizeof(short)),
            std::conditional_t<std::is_signed_v<IntT_>, int, unsigned int>,
            IntT_
        >;

        /// Dispatches a ForEach callback accepting (Point, T&), (int, int, T&), or (T&).
        template<class Fn_, class ElemT_>
        void InvokeForEach(Fn_ &&fn, Geometry::Point p, ElemT_ &value) {
            if constexpr (std::is_invocable_v<Fn_ &, Geometry::Point, ElemT_ &>) {
                fn(p, value);
            }
            else if constexpr (std::is_invocable_v<Fn_ &, int, int, ElemT_ &>) {
                fn(p.X, p.Y, value);
            }
            else {
                fn(value);
            }
        }

        /// Dispatches a ForEachTrue callback accepting `(int, int)`, `(Point)`, `(Point, T&)`, `(int, int, T&)`, or `(T&)`.
        template<class Fn_, class ElemT_>
        void InvokeForEachTrue(Fn_ &&fn, Geometry::Point p, ElemT_ &value) {
            if constexpr (std::is_invocable_v<Fn_ &, int, int>) {
                fn(p.X, p.Y);
            }
            else if constexpr (std::is_invocable_v<Fn_ &, Geometry::Point>) {
                fn(p);
            }
            else if constexpr (std::is_invocable_v<Fn_ &, Geometry::Point, ElemT_ &>) {
                fn(p, value);
            }
            else if constexpr (std::is_invocable_v<Fn_ &, int, int, ElemT_ &>) {
                fn(p.X, p.Y, value);
            }
            else {
                fn(value);
            }
        }

        /// Dispatches a FloodFind / FloodFill predicate accepting (Point, const T&) or (const T&).
        template<class Pred_, class RawT_>
        bool InvokeCellPred(Pred_ &&pred, Geometry::Point p, const RawT_ &value) {
            if constexpr (std::is_invocable_r_v<bool, Pred_ &, Geometry::Point, const RawT_ &>) {
                return pred(p, value);
            }
            else {
                return pred(value);
            }
        }

        /// True if Fn_ is a valid slide/shift callback accepting one of:
        /// `(Point, T&, int)`, `(int, int, T&, int)`, `(T&, int)`, `(Point, int)`, or `(int, int, int)`
        /// and returning `void`, `bool`, or an integral shift amount.
        template<class Fn_, class RawT_>
        struct IsSlideCallback {
        private:
            template<class... Args_>
            static constexpr bool Check() {
                if constexpr (std::is_invocable_v<Fn_ &, Args_...>) {
                    using R = std::invoke_result_t<Fn_ &, Args_...>;
                    return std::is_void_v<R> || std::is_integral_v<R>;
                }
                else {
                    return false;
                }
            }
        public:
            static constexpr bool value =
                !std::is_integral_v<std::decay_t<Fn_>> &&
                (Check<Geometry::Point, RawT_ &, int>() ||
                 Check<int, int, RawT_ &, int>() ||
                 Check<RawT_ &, int>() ||
                 Check<Geometry::Point, int>() ||
                 Check<int, int, int>());
        };

        /// Invokes a slide callback with the highest-priority supported signature.
        /// Returns the updated shift amount (`void` keeps amount, `bool false` returns 0,
        /// integral replaces amount; negative stops the rest of the row/column).
        template<class Fn_, class RawT_>
        int InvokeSlideCallback(Fn_ &fn, Geometry::Point pos, RawT_ &tile, int amount) {
            auto call = [&](auto &&...args) -> int {
                using R = std::invoke_result_t<Fn_ &, decltype(args)...>;
                if constexpr (std::is_void_v<R>) {
                    fn(std::forward<decltype(args)>(args)...);
                    return amount;
                }
                else if constexpr (std::is_same_v<std::decay_t<R>, bool>) {
                    return fn(std::forward<decltype(args)>(args)...) ? amount : 0;
                }
                else {
                    return static_cast<int>(fn(std::forward<decltype(args)>(args)...));
                }
            };

            if constexpr (std::is_invocable_v<Fn_ &, Geometry::Point, RawT_ &, int>) {
                return call(pos, tile, amount);
            }
            else if constexpr (std::is_invocable_v<Fn_ &, int, int, RawT_ &, int>) {
                return call(pos.X, pos.Y, tile, amount);
            }
            else if constexpr (std::is_invocable_v<Fn_ &, RawT_ &, int>) {
                return call(tile, amount);
            }
            else if constexpr (std::is_invocable_v<Fn_ &, Geometry::Point, int>) {
                return call(pos, amount);
            }
            else {
                return call(pos.X, pos.Y, amount);
            }
        }

        /// Detects whether Traits_ exposes a binary `MoveCost(from, to)` static member function.
        template<class Traits_, class RawT_, class = void>
        struct HasBinaryTraitsMoveCost : std::false_type {};

        template<class Traits_, class RawT_>
        struct HasBinaryTraitsMoveCost<
            Traits_, RawT_,
            std::void_t<decltype(Traits_::MoveCost(std::declval<const RawT_ &>(), std::declval<const RawT_ &>()))>
        > : std::true_type {};

        /// Calls Traits_::MoveCost(from, to) when available, otherwise falls back to Traits_::MoveCost(to).
        /// Handles derived traits that override only the 1-arg MoveCost (which hides the base 2-arg overload).
        template<class Traits_, class RawT_>
        float DefaultTraitsMoveCost(const RawT_ &from, const RawT_ &to) {
            if constexpr (HasBinaryTraitsMoveCost<Traits_, RawT_>::value) {
                return float(Traits_::MoveCost(from, to));
            }
            else {
                return float(Traits_::MoveCost(to));
            }
        }

        /// Fills a range of elements with uniform random values in [min, max].
        template<class Iter_, class RawT_, class URBG_>
        void RandomFillRangeImpl(Iter_ begin, Iter_ end, const RawT_ &minVal, const RawT_ &maxVal, URBG_ &&rng) {
            if(begin == end) {
                return;
            }

            if constexpr (std::is_floating_point_v<RawT_>) {
                std::uniform_real_distribution<RawT_> dist(minVal, maxVal);
                for(auto it = begin; it != end; ++it) {
                    *it = dist(rng);
                }
            }
            else {
                using DistT = GridUniformIntType<RawT_>;
                std::uniform_int_distribution<DistT> dist{DistT(minVal), DistT(maxVal)};
                for(auto it = begin; it != end; ++it) {
                    if constexpr (std::is_same_v<RawT_, bool>) {
                        *it = (dist(rng) != 0);
                    }
                    else {
                        *it = RawT_(dist(rng));
                    }
                }
            }
        }

        /// Fills a range of elements by sampling uniformly from choices.
        template<class Iter_, class RawT_, class URBG_>
        void RandomFillChoicesImpl(Iter_ begin, Iter_ end, const std::vector<RawT_> &choices, URBG_ &&rng) {
            if(begin == end) {
                return;
            }
            ASSERT(!choices.empty(), "Choice list for RandomFill cannot be empty");
            std::uniform_int_distribution<size_t> dist(0, choices.size() - 1);
            for(auto it = begin; it != end; ++it) {
                *it = choices[dist(rng)];
            }
        }

        /// Fills a range of elements by invoking gen() for each cell.
        template<class Iter_, class Gen_>
        void RandomFillGenImpl(Iter_ begin, Iter_ end, Gen_ &&gen) {
            for(auto it = begin; it != end; ++it) {
                *it = gen();
            }
        }

        /// Extracts the return type and validity of a cell generator callable.
        /// Priority order: (Geometry::Point), (int, int), ().
        template<class Gen_,
                 bool TakesPoint_ = std::is_invocable_v<Gen_ &, Geometry::Point>,
                 bool TakesXY_    = std::is_invocable_v<Gen_ &, int, int>,
                 bool TakesNone_  = std::is_invocable_v<Gen_ &>>
        struct CellGeneratorTraitsImpl {
            using ReturnType = void;
            static constexpr bool IsValid = false;
        };

        template<class Gen_, bool TakesXY_, bool TakesNone_>
        struct CellGeneratorTraitsImpl<Gen_, true, TakesXY_, TakesNone_> {
            using ReturnType = std::invoke_result_t<Gen_ &, Geometry::Point>;
            static constexpr bool IsValid = !std::is_void_v<ReturnType>;
        };

        template<class Gen_, bool TakesNone_>
        struct CellGeneratorTraitsImpl<Gen_, false, true, TakesNone_> {
            using ReturnType = std::invoke_result_t<Gen_ &, int, int>;
            static constexpr bool IsValid = !std::is_void_v<ReturnType>;
        };

        template<class Gen_>
        struct CellGeneratorTraitsImpl<Gen_, false, false, true> {
            using ReturnType = std::invoke_result_t<Gen_ &>;
            static constexpr bool IsValid = !std::is_void_v<ReturnType>;
        };

        template<class Gen_>
        using CellGeneratorTraits = CellGeneratorTraitsImpl<std::remove_reference_t<Gen_>>;

        /// True when gen is invocable with (Point), (int, int), or () returning a type assignable to DstT_&.
        template<class Gen_, class DstT_, bool Valid_ = CellGeneratorTraits<Gen_>::IsValid>
        struct IsGeneratorTo : std::false_type {};

        template<class Gen_, class DstT_>
        struct IsGeneratorTo<Gen_, DstT_, true>
            : std::is_assignable<DstT_ &, typename CellGeneratorTraits<Gen_>::ReturnType> {};

        /// Invokes a cell generator callable with the highest-priority supported signature.
        template<class Gen_>
        decltype(auto) InvokeGenerate(Gen_ &gen, Geometry::Point p) {
            if constexpr (std::is_invocable_v<Gen_ &, Geometry::Point>) {
                return gen(p);
            }
            else if constexpr (std::is_invocable_v<Gen_ &, int, int>) {
                return gen(p.X, p.Y);
            }
            else {
                return gen();
            }
        }

        /// Randomly retains each element independently with probability ratio (clamped to [0, 1]),
        /// preserving relative order.
        template<class ElemT_, class URBG_>
        void FilterVectorRandomlyRatio(std::vector<ElemT_> &vec, double ratio, URBG_ &rng) {
            if(vec.empty()) {
                return;
            }
            if(ratio <= 0.0) {
                vec.clear();
                return;
            }
            if(ratio >= 1.0) {
                return;
            }
            std::bernoulli_distribution dist(ratio);
            vec.erase(std::remove_if(vec.begin(), vec.end(), [&](const ElemT_ &) {
                return !dist(rng);
            }), vec.end());
        }

        /// Uniformly samples count elements without replacement, preserving relative order.
        template<class ElemT_, class URBG_>
        void FilterVectorRandomlyCount(std::vector<ElemT_> &vec, size_t count, URBG_ &rng) {
            if(count == 0) {
                vec.clear();
                return;
            }
            if(count >= vec.size()) {
                return;
            }
            std::vector<ElemT_> sampled;
            sampled.reserve(count);
            std::sample(vec.begin(), vec.end(), std::back_inserter(sampled), count, rng);
            vec = std::move(sampled);
        }

    }
    /// @endcond

}
