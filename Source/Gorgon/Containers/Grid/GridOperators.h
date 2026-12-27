#pragma once

#include "Grid.h"

#include <cstddef>
#include <functional>
#include <type_traits>
#include <utility>
#include <vector>

namespace Gorgon::Containers {

    /// @cond INTERNAL
    namespace internal {

        /// Applies a binary element-wise operation across two equal-sized GridViews, returning a new Grid.
        /// Preserves lhs's traits when the result element type matches A_.
        template<class A_, class ATraits_, class B_, class BTraits_, class Op_>
        auto BinaryGridOp(GridView<const A_, ATraits_> lhs, GridView<const B_, BTraits_> rhs, Op_ op) {
            ASSERT(lhs.GetSize() == rhs.GetSize(), "Grid dimensions must match for element-wise operation");
            using ResultT = std::decay_t<decltype(op(std::declval<const A_ &>(), std::declval<const B_ &>()))>;
            using ResultTraits = std::conditional_t<std::is_same_v<ResultT, std::remove_const_t<A_>>, ATraits_, GridTraits<ResultT>>;
            const Geometry::Size size = lhs.GetSize();
            const size_t total = lhs.GetTotalSize();
            Grid<ResultT, ResultTraits> result;
            internal::GridStorage<ResultT> vec;
            vec.reserve(total);

            if(total > 0) {
                const auto lStride = lhs.GetStride();
                const auto rStride = rhs.GetStride();
                if(lStride.Width == 1 && lStride.Height == size.Width &&
                   rStride.Width == 1 && rStride.Height == size.Width) {
                    // Both views are continuous, single linear pass
                    const A_ *lPtr = lhs.GetData();
                    const B_ *rPtr = rhs.GetData();
                    for(size_t i = 0; i < total; ++i) {
                        vec.push_back(op(lPtr[i], rPtr[i]));
                    }
                }
                else {
                    for(int y = 0; y < size.Height; ++y) {
                        const A_ *lRow = lhs.GetData() + std::ptrdiff_t(y) * lStride.Height;
                        const B_ *rRow = rhs.GetData() + std::ptrdiff_t(y) * rStride.Height;
                        for(int x = 0; x < size.Width; ++x) {
                            vec.push_back(op(lRow[std::ptrdiff_t(x) * lStride.Width],
                                             rRow[std::ptrdiff_t(x) * rStride.Width]));
                        }
                    }
                }
            }

            result.Assign(std::move(vec), size);
            return result;
        }

        /// Applies a compound binary element-wise operation in place on lhs from equal-sized rhs.
        /// Buffers rhs when lhs and rhs share the same underlying type and overlap non-identically.
        template<class A_, class ATraits_, class B_, class BTraits_, class Op_>
        void BinaryGridAssignOp(GridView<A_, ATraits_> lhs, GridView<const B_, BTraits_> rhs, Op_ op) {
            ASSERT(lhs.GetSize() == rhs.GetSize(), "Grid dimensions must match for element-wise operation");
            const Geometry::Size size = lhs.GetSize();
            const size_t total = lhs.GetTotalSize();
            if(total == 0) {
                return;
            }

            const auto lStride = lhs.GetStride();
            const auto rStride = rhs.GetStride();

            if constexpr (std::is_same_v<std::remove_const_t<A_>, std::remove_const_t<B_>>) {
                using RawT = std::remove_const_t<A_>;
                const bool identical = (lhs.GetData() == rhs.GetData() && lStride == rStride);
                if(!identical) {
                    const RawT *lBase = lhs.GetData();
                    const RawT *lLast = lBase + std::ptrdiff_t(size.Width - 1) * lStride.Width + std::ptrdiff_t(size.Height - 1) * lStride.Height;
                    const RawT *rBase = rhs.GetData();
                    const RawT *rLast = rBase + std::ptrdiff_t(size.Width - 1) * rStride.Width + std::ptrdiff_t(size.Height - 1) * rStride.Height;
                    std::less<const RawT *> ptrLess;
                    const RawT *lMin = ptrLess(lBase, lLast) ? lBase : lLast;
                    const RawT *lMax = ptrLess(lBase, lLast) ? lLast : lBase;
                    const RawT *rMin = ptrLess(rBase, rLast) ? rBase : rLast;
                    const RawT *rMax = ptrLess(rBase, rLast) ? rLast : rBase;

                    if(!ptrLess(lMax, rMin) && !ptrLess(rMax, lMin)) {
                        // Same underlying type with overlapping non-identical regions: buffer rhs first
                        internal::GridStorage<RawT> temp;
                        temp.reserve(total);
                        for(int y = 0; y < size.Height; ++y) {
                            const RawT *rRow = rBase + std::ptrdiff_t(y) * rStride.Height;
                            for(int x = 0; x < size.Width; ++x) {
                                temp.push_back(rRow[std::ptrdiff_t(x) * rStride.Width]);
                            }
                        }
                        size_t idx = 0;
                        for(int y = 0; y < size.Height; ++y) {
                            A_ *lRow = lhs.GetData() + std::ptrdiff_t(y) * lStride.Height;
                            for(int x = 0; x < size.Width; ++x) {
                                op(lRow[std::ptrdiff_t(x) * lStride.Width], temp[idx++]);
                            }
                        }
                        return;
                    }
                }
            }

            if(lStride.Width == 1 && lStride.Height == size.Width &&
               rStride.Width == 1 && rStride.Height == size.Width) {
                // Both views are continuous, single linear pass
                A_ *lPtr = lhs.GetData();
                const B_ *rPtr = rhs.GetData();
                for(size_t i = 0; i < total; ++i) {
                    op(lPtr[i], rPtr[i]);
                }
            }
            else {
                for(int y = 0; y < size.Height; ++y) {
                    A_ *lRow = lhs.GetData() + std::ptrdiff_t(y) * lStride.Height;
                    const B_ *rRow = rhs.GetData() + std::ptrdiff_t(y) * rStride.Height;
                    for(int x = 0; x < size.Width; ++x) {
                        op(lRow[std::ptrdiff_t(x) * lStride.Width],
                           rRow[std::ptrdiff_t(x) * rStride.Width]);
                    }
                }
            }
        }

        /// Applies a right-hand scalar binary operation to every cell in lhs, returning a new Grid.
        /// Preserves lhs's traits when the result element type matches A_.
        template<class A_, class ATraits_, class S_, class Op_>
        auto ScalarRightGridOp(GridView<const A_, ATraits_> lhs, const S_ &scalar, Op_ op) {
            using ResultT = std::decay_t<decltype(op(std::declval<const A_ &>(), scalar))>;
            using ResultTraits = std::conditional_t<std::is_same_v<ResultT, std::remove_const_t<A_>>, ATraits_, GridTraits<ResultT>>;
            const Geometry::Size size = lhs.GetSize();
            const size_t total = lhs.GetTotalSize();
            Grid<ResultT, ResultTraits> result;
            internal::GridStorage<ResultT> vec;
            vec.reserve(total);

            if(total > 0) {
                const auto lStride = lhs.GetStride();
                if(lStride.Width == 1 && lStride.Height == size.Width) {
                    // A continuous view, single linear pass
                    const A_ *lPtr = lhs.GetData();
                    for(size_t i = 0; i < total; ++i) {
                        vec.push_back(op(lPtr[i], scalar));
                    }
                }
                else {
                    for(int y = 0; y < size.Height; ++y) {
                        const A_ *lRow = lhs.GetData() + std::ptrdiff_t(y) * lStride.Height;
                        for(int x = 0; x < size.Width; ++x) {
                            vec.push_back(op(lRow[std::ptrdiff_t(x) * lStride.Width], scalar));
                        }
                    }
                }
            }

            result.Assign(std::move(vec), size);
            return result;
        }

        /// Applies a left-hand scalar binary operation to every cell in rhs, returning a new Grid.
        /// Preserves rhs's traits when the result element type matches A_.
        template<class S_, class A_, class ATraits_, class Op_>
        auto ScalarLeftGridOp(const S_ &scalar, GridView<const A_, ATraits_> rhs, Op_ op) {
            using ResultT = std::decay_t<decltype(op(scalar, std::declval<const A_ &>()))>;
            using ResultTraits = std::conditional_t<std::is_same_v<ResultT, std::remove_const_t<A_>>, ATraits_, GridTraits<ResultT>>;
            const Geometry::Size size = rhs.GetSize();
            const size_t total = rhs.GetTotalSize();
            Grid<ResultT, ResultTraits> result;
            internal::GridStorage<ResultT> vec;
            vec.reserve(total);

            if(total > 0) {
                const auto rStride = rhs.GetStride();
                if(rStride.Width == 1 && rStride.Height == size.Width) {
                    // A continuous view, single linear pass
                    const A_ *rPtr = rhs.GetData();
                    for(size_t i = 0; i < total; ++i) {
                        vec.push_back(op(scalar, rPtr[i]));
                    }
                }
                else {
                    for(int y = 0; y < size.Height; ++y) {
                        const A_ *rRow = rhs.GetData() + std::ptrdiff_t(y) * rStride.Height;
                        for(int x = 0; x < size.Width; ++x) {
                            vec.push_back(op(scalar, rRow[std::ptrdiff_t(x) * rStride.Width]));
                        }
                    }
                }
            }

            result.Assign(std::move(vec), size);
            return result;
        }

        /// Applies a compound scalar operation in place to every cell in lhs.
        template<class A_, class ATraits_, class S_, class Op_>
        void ScalarGridAssignOp(GridView<A_, ATraits_> lhs, const S_ &scalar, Op_ op) {
            const Geometry::Size size = lhs.GetSize();
            const size_t total = lhs.GetTotalSize();
            if(total == 0) {
                return;
            }

            const auto lStride = lhs.GetStride();
            if(lStride.Width == 1 && lStride.Height == size.Width) {
                // A continuous view, single linear pass
                A_ *lPtr = lhs.GetData();
                for(size_t i = 0; i < total; ++i) {
                    op(lPtr[i], scalar);
                }
            }
            else {
                for(int y = 0; y < size.Height; ++y) {
                    A_ *lRow = lhs.GetData() + std::ptrdiff_t(y) * lStride.Height;
                    for(int x = 0; x < size.Width; ++x) {
                        op(lRow[std::ptrdiff_t(x) * lStride.Width], scalar);
                    }
                }
            }
        }

        /// Applies a unary operation to every cell in view, returning a new Grid.
        /// Preserves view's traits when the result element type matches A_.
        template<class A_, class ATraits_, class Op_>
        auto UnaryGridOp(GridView<const A_, ATraits_> view, Op_ op) {
            using ResultT = std::decay_t<decltype(op(std::declval<const A_ &>()))>;
            using ResultTraits = std::conditional_t<std::is_same_v<ResultT, std::remove_const_t<A_>>, ATraits_, GridTraits<ResultT>>;
            const Geometry::Size size = view.GetSize();
            const size_t total = view.GetTotalSize();
            Grid<ResultT, ResultTraits> result;
            internal::GridStorage<ResultT> vec;
            vec.reserve(total);

            if(total > 0) {
                const auto vStride = view.GetStride();
                if(vStride.Width == 1 && vStride.Height == size.Width) {
                    // A continuous view, single linear pass
                    const A_ *vPtr = view.GetData();
                    for(size_t i = 0; i < total; ++i) {
                        vec.push_back(op(vPtr[i]));
                    }
                }
                else {
                    for(int y = 0; y < size.Height; ++y) {
                        const A_ *vRow = view.GetData() + std::ptrdiff_t(y) * vStride.Height;
                        for(int x = 0; x < size.Width; ++x) {
                            vec.push_back(op(vRow[std::ptrdiff_t(x) * vStride.Width]));
                        }
                    }
                }
            }

            result.Assign(std::move(vec), size);
            return result;
        }

    }
    /// @endcond

    // =========================================================================
    // Element-Wise Arithmetic Operators
    // =========================================================================

#define GORGON_GRID_DEFINE_BINARY_OP(OP, TRAIT)                                                              \
    template<class A_, class ATraits_, class B_, class BTraits_,                                             \
             std::enable_if_t<internal::TRAIT<A_, B_>::value, int> = 0>                                      \
    auto operator OP(GridView<A_, ATraits_> lhs, GridView<B_, BTraits_> rhs) {                               \
        return internal::BinaryGridOp(GridView<const std::remove_const_t<A_>, ATraits_>(lhs),                \
                                      GridView<const std::remove_const_t<B_>, BTraits_>(rhs),                \
                                      [](const auto &a, const auto &b) { return a OP b; });                  \
    }                                                                                                        \
    template<class A_, class ATraits_, class B_, class BTraits_,                                             \
             std::enable_if_t<internal::TRAIT<A_, B_>::value, int> = 0>                                      \
    auto operator OP(const Grid<A_, ATraits_> &lhs, const Grid<B_, BTraits_> &rhs) {                         \
        return internal::BinaryGridOp(lhs.GetView(), rhs.GetView(),                                          \
                                      [](const auto &a, const auto &b) { return a OP b; });                  \
    }                                                                                                        \
    template<class A_, class ATraits_, class B_, class BTraits_,                                             \
             std::enable_if_t<internal::TRAIT<A_, B_>::value, int> = 0>                                      \
    auto operator OP(const Grid<A_, ATraits_> &lhs, GridView<B_, BTraits_> rhs) {                            \
        return internal::BinaryGridOp(lhs.GetView(), GridView<const std::remove_const_t<B_>, BTraits_>(rhs), \
                                      [](const auto &a, const auto &b) { return a OP b; });                  \
    }                                                                                                        \
    template<class A_, class ATraits_, class B_, class BTraits_,                                             \
             std::enable_if_t<internal::TRAIT<A_, B_>::value, int> = 0>                                      \
    auto operator OP(GridView<A_, ATraits_> lhs, const Grid<B_, BTraits_> &rhs) {                            \
        return internal::BinaryGridOp(GridView<const std::remove_const_t<A_>, ATraits_>(lhs), rhs.GetView(), \
                                      [](const auto &a, const auto &b) { return a OP b; });                  \
    }                                                                                                        \
    template<class A_, class ATraits_, class S_,                                                             \
             std::enable_if_t<!internal::IsGridLike<std::decay_t<S_>>::value &&                              \
                              internal::TRAIT<A_, S_>::value, int> = 0>                                      \
    auto operator OP(GridView<A_, ATraits_> lhs, const S_ &scalar) {                                         \
        return internal::ScalarRightGridOp(GridView<const std::remove_const_t<A_>, ATraits_>(lhs), scalar,   \
                                           [](const auto &a, const auto &s) { return a OP s; });             \
    }                                                                                                        \
    template<class S_, class A_, class ATraits_,                                                             \
             std::enable_if_t<!internal::IsGridLike<std::decay_t<S_>>::value &&                              \
                              internal::TRAIT<S_, A_>::value, int> = 0>                                      \
    auto operator OP(const S_ &scalar, GridView<A_, ATraits_> rhs) {                                         \
        return internal::ScalarLeftGridOp(scalar, GridView<const std::remove_const_t<A_>, ATraits_>(rhs),    \
                                          [](const auto &s, const auto &a) { return s OP a; });              \
    }                                                                                                        \
    template<class A_, class ATraits_, class S_,                                                             \
             std::enable_if_t<!internal::IsGridLike<std::decay_t<S_>>::value &&                              \
                              internal::TRAIT<A_, S_>::value, int> = 0>                                      \
    auto operator OP(const Grid<A_, ATraits_> &lhs, const S_ &scalar) {                                      \
        return internal::ScalarRightGridOp(lhs.GetView(), scalar,                                            \
                                           [](const auto &a, const auto &s) { return a OP s; });             \
    }                                                                                                        \
    template<class S_, class A_, class ATraits_,                                                             \
             std::enable_if_t<!internal::IsGridLike<std::decay_t<S_>>::value &&                              \
                              internal::TRAIT<S_, A_>::value, int> = 0>                                      \
    auto operator OP(const S_ &scalar, const Grid<A_, ATraits_> &rhs) {                                      \
        return internal::ScalarLeftGridOp(scalar, rhs.GetView(),                                             \
                                          [](const auto &s, const auto &a) { return s OP a; });              \
    }

#define GORGON_GRID_DEFINE_ASSIGN_OP(OP, TRAIT)                                                              \
    template<class A_, class ATraits_, class B_, class BTraits_,                                             \
             std::enable_if_t<!std::is_const_v<A_> && internal::TRAIT<A_, B_>::value, int> = 0>              \
    Grid<A_, ATraits_> &operator OP(Grid<A_, ATraits_> &lhs, const Grid<B_, BTraits_> &rhs) {                \
        internal::BinaryGridAssignOp(lhs.GetView(), rhs.GetView(),                                           \
                                     [](auto &a, const auto &b) { a OP b; });                                \
        return lhs;                                                                                          \
    }                                                                                                        \
    template<class A_, class ATraits_, class B_, class BTraits_,                                             \
             std::enable_if_t<!std::is_const_v<A_> && internal::TRAIT<A_, B_>::value, int> = 0>              \
    Grid<A_, ATraits_> &operator OP(Grid<A_, ATraits_> &lhs, GridView<B_, BTraits_> rhs) {                   \
        internal::BinaryGridAssignOp(lhs.GetView(), GridView<const std::remove_const_t<B_>, BTraits_>(rhs),  \
                                     [](auto &a, const auto &b) { a OP b; });                                \
        return lhs;                                                                                          \
    }                                                                                                        \
    template<class A_, class ATraits_, class B_, class BTraits_,                                             \
             std::enable_if_t<!std::is_const_v<A_> && internal::TRAIT<A_, B_>::value, int> = 0>              \
    GridView<A_, ATraits_> operator OP(GridView<A_, ATraits_> lhs, const Grid<B_, BTraits_> &rhs) {          \
        internal::BinaryGridAssignOp(lhs, rhs.GetView(),                                                     \
                                     [](auto &a, const auto &b) { a OP b; });                                \
        return lhs;                                                                                          \
    }                                                                                                        \
    template<class A_, class ATraits_, class B_, class BTraits_,                                             \
             std::enable_if_t<!std::is_const_v<A_> && internal::TRAIT<A_, B_>::value, int> = 0>              \
    GridView<A_, ATraits_> operator OP(GridView<A_, ATraits_> lhs, GridView<B_, BTraits_> rhs) {             \
        internal::BinaryGridAssignOp(lhs, GridView<const std::remove_const_t<B_>, BTraits_>(rhs),            \
                                     [](auto &a, const auto &b) { a OP b; });                                \
        return lhs;                                                                                          \
    }                                                                                                        \
    template<class A_, class ATraits_, class S_,                                                             \
             std::enable_if_t<!std::is_const_v<A_> &&                                                        \
                              !internal::IsGridLike<std::decay_t<S_>>::value &&                              \
                              internal::TRAIT<A_, S_>::value, int> = 0>                                      \
    Grid<A_, ATraits_> &operator OP(Grid<A_, ATraits_> &lhs, const S_ &scalar) {                             \
        internal::ScalarGridAssignOp(lhs.GetView(), scalar,                                                  \
                                     [](auto &a, const auto &s) { a OP s; });                                \
        return lhs;                                                                                          \
    }                                                                                                        \
    template<class A_, class ATraits_, class S_,                                                             \
             std::enable_if_t<!std::is_const_v<A_> &&                                                        \
                              !internal::IsGridLike<std::decay_t<S_>>::value &&                              \
                              internal::TRAIT<A_, S_>::value, int> = 0>                                      \
    GridView<A_, ATraits_> operator OP(GridView<A_, ATraits_> lhs, const S_ &scalar) {                       \
        internal::ScalarGridAssignOp(lhs, scalar,                                                            \
                                     [](auto &a, const auto &s) { a OP s; });                                \
        return lhs;                                                                                          \
    }                                                                                                        \
    template<class A_, class ATraits_, class S_,                                                             \
             std::enable_if_t<!std::is_const_v<A_> &&                                                        \
                              !internal::IsGridLike<std::decay_t<S_>>::value &&                              \
                              internal::TRAIT<A_, S_>::value, int> = 0>                                      \
    GridSelection<A_, ATraits_> &operator OP(GridSelection<A_, ATraits_> &lhs, const S_ &scalar) {           \
        for(auto &cell : lhs) { cell OP scalar; }                                                            \
        return lhs;                                                                                          \
    }                                                                                                        \
    template<class A_, class ATraits_, class S_,                                                             \
             std::enable_if_t<!std::is_const_v<A_> &&                                                        \
                              !internal::IsGridLike<std::decay_t<S_>>::value &&                              \
                              internal::TRAIT<A_, S_>::value, int> = 0>                                      \
    void operator OP(GridSelection<A_, ATraits_> &&lhs, const S_ &scalar) {                                  \
        for(auto &cell : lhs) { cell OP scalar; }                                                            \
    }                                                                                                        \
    template<class A_, class ATraits_, class S_,                                                             \
             std::enable_if_t<!std::is_const_v<A_> &&                                                        \
                              !internal::IsGridLike<std::decay_t<S_>>::value &&                              \
                              internal::TRAIT<A_, S_>::value, int> = 0>                                      \
    RowSelection<A_, ATraits_> &operator OP(RowSelection<A_, ATraits_> &lhs, const S_ &scalar) {             \
        for(auto row : lhs) {                                                                                \
            internal::ScalarGridAssignOp(row, scalar, [](auto &a, const auto &s) { a OP s; });               \
        }                                                                                                    \
        return lhs;                                                                                          \
    }                                                                                                        \
    template<class A_, class ATraits_, class S_,                                                             \
             std::enable_if_t<!std::is_const_v<A_> &&                                                        \
                              !internal::IsGridLike<std::decay_t<S_>>::value &&                              \
                              internal::TRAIT<A_, S_>::value, int> = 0>                                      \
    void operator OP(RowSelection<A_, ATraits_> &&lhs, const S_ &scalar) {                                   \
        for(auto row : lhs) {                                                                                \
            internal::ScalarGridAssignOp(row, scalar, [](auto &a, const auto &s) { a OP s; });               \
        }                                                                                                    \
    }                                                                                                        \
    template<class A_, class ATraits_, class S_,                                                             \
             std::enable_if_t<!std::is_const_v<A_> &&                                                        \
                              !internal::IsGridLike<std::decay_t<S_>>::value &&                              \
                              internal::TRAIT<A_, S_>::value, int> = 0>                                      \
    ColumnSelection<A_, ATraits_> &operator OP(ColumnSelection<A_, ATraits_> &lhs, const S_ &scalar) {       \
        for(auto col : lhs) {                                                                                \
            internal::ScalarGridAssignOp(col, scalar, [](auto &a, const auto &s) { a OP s; });               \
        }                                                                                                    \
        return lhs;                                                                                          \
    }                                                                                                        \
    template<class A_, class ATraits_, class S_,                                                             \
             std::enable_if_t<!std::is_const_v<A_> &&                                                        \
                              !internal::IsGridLike<std::decay_t<S_>>::value &&                              \
                              internal::TRAIT<A_, S_>::value, int> = 0>                                      \
    void operator OP(ColumnSelection<A_, ATraits_> &&lhs, const S_ &scalar) {                                \
        for(auto col : lhs) {                                                                                \
            internal::ScalarGridAssignOp(col, scalar, [](auto &a, const auto &s) { a OP s; });               \
        }                                                                                                    \
    }

    GORGON_GRID_DEFINE_BINARY_OP(+, HasAdd)
    GORGON_GRID_DEFINE_BINARY_OP(-, HasSub)
    GORGON_GRID_DEFINE_BINARY_OP(*, HasMul)
    GORGON_GRID_DEFINE_BINARY_OP(/, HasDiv)
    GORGON_GRID_DEFINE_BINARY_OP(%, HasMod)

    GORGON_GRID_DEFINE_ASSIGN_OP(+=, HasAddAssign)
    GORGON_GRID_DEFINE_ASSIGN_OP(-=, HasSubAssign)
    GORGON_GRID_DEFINE_ASSIGN_OP(*=, HasMulAssign)
    GORGON_GRID_DEFINE_ASSIGN_OP(/=, HasDivAssign)
    GORGON_GRID_DEFINE_ASSIGN_OP(%=, HasModAssign)

#undef GORGON_GRID_DEFINE_BINARY_OP
#undef GORGON_GRID_DEFINE_ASSIGN_OP

    /// Unary plus applied element-wise to a GridView, returning a new Grid.
    template<class A_, class ATraits_, std::enable_if_t<internal::HasUnaryPlus<A_>::value, int> = 0>
    auto operator+(GridView<A_, ATraits_> view) {
        return internal::UnaryGridOp(GridView<const std::remove_const_t<A_>, ATraits_>(view),
                                     [](const auto &a) { return +a; });
    }

    /// Unary plus applied element-wise to a Grid, returning a new Grid.
    template<class A_, class ATraits_, std::enable_if_t<internal::HasUnaryPlus<A_>::value, int> = 0>
    auto operator+(const Grid<A_, ATraits_> &grid) {
        return internal::UnaryGridOp(grid.GetView(), [](const auto &a) { return +a; });
    }

    /// Unary minus applied element-wise to a GridView, returning a new Grid.
    template<class A_, class ATraits_, std::enable_if_t<internal::HasUnaryMinus<A_>::value, int> = 0>
    auto operator-(GridView<A_, ATraits_> view) {
        return internal::UnaryGridOp(GridView<const std::remove_const_t<A_>, ATraits_>(view),
                                     [](const auto &a) { return -a; });
    }

    /// Unary minus applied element-wise to a Grid, returning a new Grid.
    template<class A_, class ATraits_, std::enable_if_t<internal::HasUnaryMinus<A_>::value, int> = 0>
    auto operator-(const Grid<A_, ATraits_> &grid) {
        return internal::UnaryGridOp(grid.GetView(), [](const auto &a) { return -a; });
    }

    // =========================================================================
    // Element-Wise Logical / Bitwise Operators for bool Grids & Views
    // =========================================================================

    /// Element-wise logical NOT applied to a bool GridView, returning a new Grid<bool>.
    template<class A_, class ATraits_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<A_>, bool>, int> = 0>
    auto operator!(GridView<A_, ATraits_> view) {
        return internal::UnaryGridOp(GridView<const bool, ATraits_>(view),
                                     [](bool a) -> bool { return !a; });
    }

    /// Element-wise logical NOT applied to a bool Grid, returning a new Grid<bool>.
    template<class A_, class ATraits_,
             std::enable_if_t<std::is_same_v<std::remove_const_t<A_>, bool>, int> = 0>
    auto operator!(const Grid<A_, ATraits_> &grid) {
        return internal::UnaryGridOp(grid.GetView(), [](bool a) -> bool { return !a; });
    }

#define GORGON_GRID_DEFINE_BOOL_BINARY_OP(OP, EXPR)                                                          \
    template<class A_, class ATraits_, class B_, class BTraits_,                                             \
             std::enable_if_t<std::is_same_v<std::remove_const_t<A_>, bool> &&                               \
                              std::is_same_v<std::remove_const_t<B_>, bool>, int> = 0>                       \
    auto operator OP(GridView<A_, ATraits_> lhs, GridView<B_, BTraits_> rhs) {                               \
        return internal::BinaryGridOp(GridView<const bool, ATraits_>(lhs),                                   \
                                      GridView<const bool, BTraits_>(rhs),                                   \
                                      [](bool a, bool b) -> bool { return (EXPR); });                        \
    }                                                                                                        \
    template<class A_, class ATraits_, class B_, class BTraits_,                                             \
             std::enable_if_t<std::is_same_v<std::remove_const_t<A_>, bool> &&                               \
                              std::is_same_v<std::remove_const_t<B_>, bool>, int> = 0>                       \
    auto operator OP(const Grid<A_, ATraits_> &lhs, const Grid<B_, BTraits_> &rhs) {                         \
        return internal::BinaryGridOp(lhs.GetView(), rhs.GetView(),                                          \
                                      [](bool a, bool b) -> bool { return (EXPR); });                        \
    }                                                                                                        \
    template<class A_, class ATraits_, class B_, class BTraits_,                                             \
             std::enable_if_t<std::is_same_v<std::remove_const_t<A_>, bool> &&                               \
                              std::is_same_v<std::remove_const_t<B_>, bool>, int> = 0>                       \
    auto operator OP(const Grid<A_, ATraits_> &lhs, GridView<B_, BTraits_> rhs) {                            \
        return internal::BinaryGridOp(lhs.GetView(), GridView<const bool, BTraits_>(rhs),                    \
                                      [](bool a, bool b) -> bool { return (EXPR); });                        \
    }                                                                                                        \
    template<class A_, class ATraits_, class B_, class BTraits_,                                             \
             std::enable_if_t<std::is_same_v<std::remove_const_t<A_>, bool> &&                               \
                              std::is_same_v<std::remove_const_t<B_>, bool>, int> = 0>                       \
    auto operator OP(GridView<A_, ATraits_> lhs, const Grid<B_, BTraits_> &rhs) {                            \
        return internal::BinaryGridOp(GridView<const bool, ATraits_>(lhs), rhs.GetView(),                    \
                                      [](bool a, bool b) -> bool { return (EXPR); });                        \
    }                                                                                                        \
    template<class A_, class ATraits_, class S_,                                                             \
             std::enable_if_t<std::is_same_v<std::remove_const_t<A_>, bool> &&                               \
                              std::is_same_v<std::decay_t<S_>, bool>, int> = 0>                              \
    auto operator OP(GridView<A_, ATraits_> lhs, S_ scalar) {                                                \
        return internal::ScalarRightGridOp(GridView<const bool, ATraits_>(lhs), scalar,                      \
                                           [](bool a, bool b) -> bool { return (EXPR); });                   \
    }                                                                                                        \
    template<class S_, class A_, class ATraits_,                                                             \
             std::enable_if_t<std::is_same_v<std::decay_t<S_>, bool> &&                                      \
                              std::is_same_v<std::remove_const_t<A_>, bool>, int> = 0>                       \
    auto operator OP(S_ scalar, GridView<A_, ATraits_> rhs) {                                                \
        return internal::ScalarLeftGridOp(scalar, GridView<const bool, ATraits_>(rhs),                       \
                                          [](bool a, bool b) -> bool { return (EXPR); });                    \
    }                                                                                                        \
    template<class A_, class ATraits_, class S_,                                                             \
             std::enable_if_t<std::is_same_v<std::remove_const_t<A_>, bool> &&                               \
                              std::is_same_v<std::decay_t<S_>, bool>, int> = 0>                              \
    auto operator OP(const Grid<A_, ATraits_> &lhs, S_ scalar) {                                             \
        return internal::ScalarRightGridOp(lhs.GetView(), scalar,                                            \
                                           [](bool a, bool b) -> bool { return (EXPR); });                   \
    }                                                                                                        \
    template<class S_, class A_, class ATraits_,                                                             \
             std::enable_if_t<std::is_same_v<std::decay_t<S_>, bool> &&                                      \
                              std::is_same_v<std::remove_const_t<A_>, bool>, int> = 0>                       \
    auto operator OP(S_ scalar, const Grid<A_, ATraits_> &rhs) {                                             \
        return internal::ScalarLeftGridOp(scalar, rhs.GetView(),                                             \
                                          [](bool a, bool b) -> bool { return (EXPR); });                    \
    }

#define GORGON_GRID_DEFINE_BOOL_ASSIGN_OP(OP, EXPR)                                                          \
    template<class A_, class ATraits_, class B_, class BTraits_,                                             \
             std::enable_if_t<std::is_same_v<A_, bool> &&                                                    \
                              std::is_same_v<std::remove_const_t<B_>, bool>, int> = 0>                       \
    Grid<A_, ATraits_> &operator OP(Grid<A_, ATraits_> &lhs, const Grid<B_, BTraits_> &rhs) {                \
        internal::BinaryGridAssignOp(lhs.GetView(), rhs.GetView(),                                           \
                                     [](bool &a, bool b) { a = (EXPR); });                                   \
        return lhs;                                                                                          \
    }                                                                                                        \
    template<class A_, class ATraits_, class B_, class BTraits_,                                             \
             std::enable_if_t<std::is_same_v<A_, bool> &&                                                    \
                              std::is_same_v<std::remove_const_t<B_>, bool>, int> = 0>                       \
    Grid<A_, ATraits_> &operator OP(Grid<A_, ATraits_> &lhs, GridView<B_, BTraits_> rhs) {                   \
        internal::BinaryGridAssignOp(lhs.GetView(), GridView<const bool, BTraits_>(rhs),                     \
                                     [](bool &a, bool b) { a = (EXPR); });                                   \
        return lhs;                                                                                          \
    }                                                                                                        \
    template<class A_, class ATraits_, class B_, class BTraits_,                                             \
             std::enable_if_t<std::is_same_v<A_, bool> &&                                                    \
                              std::is_same_v<std::remove_const_t<B_>, bool>, int> = 0>                       \
    GridView<A_, ATraits_> operator OP(GridView<A_, ATraits_> lhs, const Grid<B_, BTraits_> &rhs) {          \
        internal::BinaryGridAssignOp(lhs, rhs.GetView(),                                                     \
                                     [](bool &a, bool b) { a = (EXPR); });                                   \
        return lhs;                                                                                          \
    }                                                                                                        \
    template<class A_, class ATraits_, class B_, class BTraits_,                                             \
             std::enable_if_t<std::is_same_v<A_, bool> &&                                                    \
                              std::is_same_v<std::remove_const_t<B_>, bool>, int> = 0>                       \
    GridView<A_, ATraits_> operator OP(GridView<A_, ATraits_> lhs, GridView<B_, BTraits_> rhs) {             \
        internal::BinaryGridAssignOp(lhs, GridView<const bool, BTraits_>(rhs),                               \
                                     [](bool &a, bool b) { a = (EXPR); });                                   \
        return lhs;                                                                                          \
    }                                                                                                        \
    template<class A_, class ATraits_, class S_,                                                             \
             std::enable_if_t<std::is_same_v<A_, bool> &&                                                    \
                              std::is_same_v<std::decay_t<S_>, bool>, int> = 0>                              \
    Grid<A_, ATraits_> &operator OP(Grid<A_, ATraits_> &lhs, S_ scalar) {                                    \
        internal::ScalarGridAssignOp(lhs.GetView(), scalar,                                                  \
                                     [](bool &a, bool b) { a = (EXPR); });                                   \
        return lhs;                                                                                          \
    }                                                                                                        \
    template<class A_, class ATraits_, class S_,                                                             \
             std::enable_if_t<std::is_same_v<A_, bool> &&                                                    \
                              std::is_same_v<std::decay_t<S_>, bool>, int> = 0>                              \
    GridView<A_, ATraits_> operator OP(GridView<A_, ATraits_> lhs, S_ scalar) {                              \
        internal::ScalarGridAssignOp(lhs, scalar,                                                            \
                                     [](bool &a, bool b) { a = (EXPR); });                                   \
        return lhs;                                                                                          \
    }                                                                                                        \
    template<class A_, class ATraits_, class S_,                                                             \
             std::enable_if_t<std::is_same_v<A_, bool> &&                                                    \
                              std::is_same_v<std::decay_t<S_>, bool>, int> = 0>                              \
    GridSelection<A_, ATraits_> &operator OP(GridSelection<A_, ATraits_> &lhs, S_ b) {                       \
        for(bool &a : lhs) { a = (EXPR); }                                                                   \
        return lhs;                                                                                          \
    }                                                                                                        \
    template<class A_, class ATraits_, class S_,                                                             \
             std::enable_if_t<std::is_same_v<A_, bool> &&                                                    \
                              std::is_same_v<std::decay_t<S_>, bool>, int> = 0>                              \
    void operator OP(GridSelection<A_, ATraits_> &&lhs, S_ b) {                                              \
        for(bool &a : lhs) { a = (EXPR); }                                                                   \
    }                                                                                                        \
    template<class A_, class ATraits_, class S_,                                                             \
             std::enable_if_t<std::is_same_v<A_, bool> &&                                                    \
                              std::is_same_v<std::decay_t<S_>, bool>, int> = 0>                              \
    RowSelection<A_, ATraits_> &operator OP(RowSelection<A_, ATraits_> &lhs, S_ scalar) {                    \
        for(auto row : lhs) {                                                                                \
            internal::ScalarGridAssignOp(row, scalar, [](bool &a, bool b) { a = (EXPR); });                  \
        }                                                                                                    \
        return lhs;                                                                                          \
    }                                                                                                        \
    template<class A_, class ATraits_, class S_,                                                             \
             std::enable_if_t<std::is_same_v<A_, bool> &&                                                    \
                              std::is_same_v<std::decay_t<S_>, bool>, int> = 0>                              \
    void operator OP(RowSelection<A_, ATraits_> &&lhs, S_ scalar) {                                          \
        for(auto row : lhs) {                                                                                \
            internal::ScalarGridAssignOp(row, scalar, [](bool &a, bool b) { a = (EXPR); });                  \
        }                                                                                                    \
    }                                                                                                        \
    template<class A_, class ATraits_, class S_,                                                             \
             std::enable_if_t<std::is_same_v<A_, bool> &&                                                    \
                              std::is_same_v<std::decay_t<S_>, bool>, int> = 0>                              \
    ColumnSelection<A_, ATraits_> &operator OP(ColumnSelection<A_, ATraits_> &lhs, S_ scalar) {              \
        for(auto col : lhs) {                                                                                \
            internal::ScalarGridAssignOp(col, scalar, [](bool &a, bool b) { a = (EXPR); });                  \
        }                                                                                                    \
        return lhs;                                                                                          \
    }                                                                                                        \
    template<class A_, class ATraits_, class S_,                                                             \
             std::enable_if_t<std::is_same_v<A_, bool> &&                                                    \
                              std::is_same_v<std::decay_t<S_>, bool>, int> = 0>                              \
    void operator OP(ColumnSelection<A_, ATraits_> &&lhs, S_ scalar) {                                       \
        for(auto col : lhs) {                                                                                \
            internal::ScalarGridAssignOp(col, scalar, [](bool &a, bool b) { a = (EXPR); });                  \
        }                                                                                                    \
    }

    GORGON_GRID_DEFINE_BOOL_BINARY_OP(&, a && b)
    GORGON_GRID_DEFINE_BOOL_BINARY_OP(|, a || b)
    GORGON_GRID_DEFINE_BOOL_BINARY_OP(^, a != b)

    GORGON_GRID_DEFINE_BOOL_ASSIGN_OP(&=, a && b)
    GORGON_GRID_DEFINE_BOOL_ASSIGN_OP(|=, a || b)
    GORGON_GRID_DEFINE_BOOL_ASSIGN_OP(^=, a != b)

#undef GORGON_GRID_DEFINE_BOOL_BINARY_OP
#undef GORGON_GRID_DEFINE_BOOL_ASSIGN_OP

}
