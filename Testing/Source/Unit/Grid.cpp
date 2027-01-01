#include "Gorgon/Types.h"
#define CATCH_CONFIG_MAIN

#include <catch2/catch_test_macros.hpp>

#include <Gorgon/Containers/Grid.h>
#include <Gorgon/Containers/Grid/JSON.h>
#include <Gorgon/Containers/Image.h>
#include <Gorgon/CGI/Line.h>
#include <Gorgon/Graphics/Bitmap.h>
#include <Gorgon/Resource/File.h>
#include <Gorgon/Resource/Grid.h>
#include <Gorgon/Resource/GridJSON.h>
#include <Gorgon/Struct.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iterator>
#include <string>
#include <type_traits>
#include <vector>

using namespace Gorgon::Containers;
using namespace Gorgon::Geometry;
using Gorgon::Byte;
using Gorgon::Graphics::Bitmap;
using Gorgon::Graphics::ColorMode;
using Gorgon::Graphics::Placement;
using Gorgon::Graphics::RGBA;
using Gorgon::Graphics::RGBAf;

using Points = Gorgon::Geometry::PointList<Point>;

namespace {
    // Disable expensive stack trace resolution while still throwing AssertationException in tests.
    [[maybe_unused]] const bool disableAssertBacktrace = []() {
        Gorgon::Utils::AssertBacktrace = false;
        Gorgon::Utils::AssertOutput = false;
        return true;
    }();

    int SumConstView(GridView<const int> view) {
        int sum = 0;
        for(int y = 0; y < view.GetHeight(); ++y) {
            for(int x = 0; x < view.GetWidth(); ++x) {
                sum += view(x, y);
            }
        }
        return sum;
    }

    void FillView(GridView<int> view, int value) {
        for(int y = 0; y < view.GetHeight(); ++y) {
            for(int x = 0; x < view.GetWidth(); ++x) {
                view(x, y) = value;
            }
        }
    }
}

TEST_CASE("Grid construction and dimensions", "[Grid]") {
    SECTION("Construct with width and height") {
        Grid<int> g(4, 3);
        REQUIRE(g.GetWidth() == 4);
        REQUIRE(g.GetHeight() == 3);
        REQUIRE(g.GetSize() == Size(4, 3));
        REQUIRE(g.GetTotalSize() == 12);
        REQUIRE(g.GetData().size() == 12);

        for(int y = 0; y < 3; ++y) {
            for(int x = 0; x < 4; ++x) {
                REQUIRE(g(x, y) == 0);
            }
        }
    }

    SECTION("Construct with Size and default value") {
        Grid<int> g(Size(5, 2), 42);
        REQUIRE(g.GetWidth() == 5);
        REQUIRE(g.GetHeight() == 2);
        REQUIRE(g.GetTotalSize() == 10);

        for(int y = 0; y < 2; ++y) {
            for(int x = 0; x < 5; ++x) {
                REQUIRE(g(x, y) == 42);
            }
        }
    }

    SECTION("Construct with non-trivial type") {
        Grid<std::string> g(2, 2, "init");
        REQUIRE(g.GetTotalSize() == 4);
        REQUIRE(g(1, 1) == "init");
        g(0, 1) = "updated";
        REQUIRE(g(0, 1) == "updated");
        REQUIRE(g.Get(-1, 0) == "");
    }

    SECTION("Construct with initializer list") {
        Grid<int> g = {
            {1, 2, 3}, 
            {4, 5, 6}
        };
        REQUIRE(g.GetWidth() == 3);
        REQUIRE(g.GetHeight() == 2);
        REQUIRE(g.GetTotalSize() == 6);
        REQUIRE(g(0, 0) == 1);
        REQUIRE(g(2, 1) == 6);
    }

    SECTION("Edge sizes: 1x1 and 0x0") {
        Grid<int> single(1, 1, 7);
        REQUIRE(single.GetTotalSize() == 1);
        REQUIRE(single(0, 0) == 7);
        REQUIRE(single.Get(1, 0) == 0);

        Grid<int> empty(0, 0);
        REQUIRE(empty.GetWidth() == 0);
        REQUIRE(empty.GetHeight() == 0);
        REQUIRE(empty.GetTotalSize() == 0);
        REQUIRE(empty.Get(0, 0) == 0);
    }
}

TEST_CASE("Grid element access and bounds", "[Grid]") {
    Grid<int> g(4, 3);
    for(int y = 0; y < 3; ++y) {
        for(int x = 0; x < 4; ++x) {
            g(x, y) = y * 10 + x;
        }
    }

    SECTION("Row-major storage order via GetData") {
        const auto &data = g.GetData();
        REQUIRE(data[0] == 0);
        REQUIRE(data[3] == 3);
        REQUIRE(data[4] == 10);
        REQUIRE(data[11] == 23);
    }

    SECTION("Point indexing and const access") {
        const Grid<int> &cg = g;
        REQUIRE(cg(2, 1) == 12);
        REQUIRE(cg(Point(3, 2)) == 23);

        g(Point(1, 2)) = 99;
        REQUIRE(cg(1, 2) == 99);
    }

    SECTION("Safe Get returns default value when out of bounds") {
        REQUIRE(g.Get(2, 1) == 12);
        REQUIRE(g.Get(Point(3, 2)) == 23);

        REQUIRE(g.Get(-1, 0) == 0);
        REQUIRE(g.Get(0, -1) == 0);
        REQUIRE(g.Get(4, 0) == 0);
        REQUIRE(g.Get(0, 3) == 0);
        REQUIRE(g.Get(Point(-2, 5)) == 0);
    }

#if !defined(NDEBUG) && defined(TEST)
    SECTION("Debug ASSERT triggers on out-of-bounds operator()") {
        REQUIRE_THROWS_AS(g(-1, 0), Gorgon::Utils::AssertationException);
        REQUIRE_THROWS_AS(g(0, -1), Gorgon::Utils::AssertationException);
        REQUIRE_THROWS_AS(g(4, 0), Gorgon::Utils::AssertationException);
        REQUIRE_THROWS_AS(g(0, 3), Gorgon::Utils::AssertationException);

        const Grid<int> &cg = g;
        REQUIRE_THROWS_AS(cg(4, 2), Gorgon::Utils::AssertationException);
    }
#endif
}

TEST_CASE("GridView access, conversions, and custom strides", "[Grid][GridView]") {
    Grid<int> g(4, 3);
    for(int y = 0; y < 3; ++y) {
        for(int x = 0; x < 4; ++x) {
            g(x, y) = y * 4 + x + 1; // 1..12, sum = 78
        }
    }

    SECTION("Mutable view reflects and writes through to Grid") {
        GridView<int> view = g; // implicit conversion
        REQUIRE(view.GetSize() == Size(4, 3));
        REQUIRE(view.GetWidth() == 4);
        REQUIRE(view.GetHeight() == 3);
        REQUIRE(view.GetTotalSize() == 12);
        REQUIRE(view(2, 1) == g(2, 1));
        REQUIRE(view(Point(3, 2)) == g(3, 2));

        view(2, 1) = 100;
        REQUIRE(g(2, 1) == 100);

        FillView(g, 5); // implicit Grid -> GridView<int>
        for(int v : g.GetData()) {
            REQUIRE(v == 5);
        }
    }

    SECTION("Const view and GridView<T> to GridView<const T> conversion") {
        GridView<int> view = g.GetView();
        REQUIRE(SumConstView(view) == 78);

        const Grid<int> &cg = g;
        GridView<const int> cview = cg.GetView();
        REQUIRE(SumConstView(cview) == 78);
        REQUIRE(cview.Get(0, 0) == 1);
        REQUIRE(cview.Get(-1, 0) == 0);
        REQUIRE(cview.Get(4, 0) == 0);
    }

    SECTION("Custom strided GridView (transposed and interleaved)") {
        // Transposed view of 4x3 grid -> 3x4 view with stride {4, 1}
        GridView<int> transposed(g.GetData().data(), Size(3, 4), Size(4, 1));
        REQUIRE(transposed.GetWidth() == 3);
        REQUIRE(transposed.GetHeight() == 4);
        for(int y = 0; y < 4; ++y) {
            for(int x = 0; x < 3; ++x) {
                REQUIRE(transposed(x, y) == g(y, x));
            }
        }

        // Interleaved raw buffer (2 channels per cell, 3x2 grid)
        std::vector<int> buf = {
            10, 100,  20, 200,  30, 300,
            40, 400,  50, 500,  60, 600
        };
        GridView<int> ch0(buf.data(), Size(3, 2), Size(2, 6));
        GridView<int> ch1(buf.data() + 1, Size(3, 2), Size(2, 6));

        REQUIRE(ch0(0, 0) == 10);
        REQUIRE(ch0(2, 1) == 60);
        REQUIRE(ch1(1, 0) == 200);
        REQUIRE(ch1(2, 1) == 600);

        ch1(1, 1) = 999;
        REQUIRE(buf[9] == 999);
    }

#if !defined(NDEBUG) && defined(TEST)
    SECTION("Debug ASSERT triggers on out-of-bounds GridView::operator()") {
        auto view = g.GetView();
        REQUIRE_THROWS_AS(view(-1, 0), Gorgon::Utils::AssertationException);
        REQUIRE_THROWS_AS(view(4, 0), Gorgon::Utils::AssertationException);
        REQUIRE_THROWS_AS(view(0, 3), Gorgon::Utils::AssertationException);
    }
#endif
}

TEST_CASE("Grid slicing", "[Grid][GridView]") {
    Grid<int> g(5, 4);
    for(int y = 0; y < 4; ++y) {
        for(int x = 0; x < 5; ++x) {
            g(x, y) = y * 10 + x;
        }
    }

    SECTION("Mutable slice maps coordinates and mutates parent") {
        auto slice = g.Slice(1, 1, 3, 2);
        REQUIRE(slice.GetSize() == Size(3, 2));
        REQUIRE(slice.GetTotalSize() == 6);

        REQUIRE(slice(0, 0) == 11);
        REQUIRE(slice(2, 0) == 13);
        REQUIRE(slice(0, 1) == 21);
        REQUIRE(slice(2, 1) == 23);

        // Out-of-bounds relative to slice dimensions
        REQUIRE(slice.Get(-1, 0) == 0);
        REQUIRE(slice.Get(3, 0) == 0);
        REQUIRE(slice.Get(0, 2) == 0);

        FillView(slice, -1);

        // Inside slice updated
        for(int y = 1; y <= 2; ++y) {
            for(int x = 1; x <= 3; ++x) {
                REQUIRE(g(x, y) == -1);
            }
        }
        // Outside slice untouched
        REQUIRE(g(0, 0) == 0);
        REQUIRE(g(4, 1) == 14);
        REQUIRE(g(1, 3) == 31);
    }

    SECTION("Const slice via Rectangle") {
        const Grid<int> &cg = g;
        auto cslice = cg.Slice(Rectangle(2, 1, 2, 3));
        REQUIRE(cslice.GetSize() == Size(2, 3));
        REQUIRE(cslice(0, 0) == 12);
        REQUIRE(cslice(1, 2) == 33);
        // 12 + 13 + 22 + 23 + 32 + 33 = 135
        REQUIRE(SumConstView(cslice) == 135);
    }
}

TEST_CASE("Containers::Image GridView interop", "[Grid][GridView][Image]") {
    SECTION("Single-channel and all-channel views on RGBA Image") {
        Image img(Size(3, 2), ColorMode::RGBA);
        for(int y = 0; y < 2; ++y) {
            for(int x = 0; x < 3; ++x) {
                img(x, y, 0) = static_cast<Gorgon::Byte>(10 + y * 3 + x);
                img(x, y, 1) = static_cast<Gorgon::Byte>(50 + y * 3 + x);
                img(x, y, 2) = static_cast<Gorgon::Byte>(100 + y * 3 + x);
                img(x, y, 3) = 255;
            }
        }

        auto rView = img.GetGridView(0);
        auto bView = img.GetGridView(2);
        REQUIRE(rView.GetSize() == Size(3, 2));
        REQUIRE(rView(2, 1) == 15);
        REQUIRE(bView(1, 0) == 101);

        rView(1, 1) = 77;
        REQUIRE(img(1, 1, 0) == 77);
        REQUIRE(img(1, 1, 1) == 54); // other channels untouched

        const Image &cimg = img;
        auto crView = cimg.GetGridView(0);
        REQUIRE(crView(1, 1) == 77);

        auto allView = img.GetGridView();
        REQUIRE(allView.GetWidth() == 3 * 4);
        REQUIRE(allView.GetHeight() == 2);
        REQUIRE(allView(0, 0) == 10);
        REQUIRE(allView(1, 0) == 50);
        REQUIRE(allView(2, 0) == 100);
        REQUIRE(allView(3, 0) == 255);
        REQUIRE(allView(4, 1) == 77); // x=1, y=1, ch=0

        auto callView = cimg.GetGridView();
        REQUIRE(callView.GetWidth() == 3 * 4);
        REQUIRE(callView.GetHeight() == 2);
        REQUIRE(callView(4, 1) == 77);
        REQUIRE(callView(7, 1) == 255); // x=1, y=1, ch=3
    }

    SECTION("GetRGBAView on RGBA Image") {
        Image img(Size(2, 2), ColorMode::RGBA);
        auto rgba = img.GetRGBAView();
        REQUIRE(rgba.GetSize() == Size(2, 2));

        rgba(1, 0) = RGBA(12, 34, 56, 78);
        REQUIRE(img(1, 0, 0) == 12);
        REQUIRE(img(1, 0, 1) == 34);
        REQUIRE(img(1, 0, 2) == 56);
        REQUIRE(img(1, 0, 3) == 78);

        const Image &cimg = img;
        auto crgba = cimg.GetRGBAView();
        REQUIRE(crgba(1, 0) == RGBA(12, 34, 56, 78));

        Image rgbImg(Size(2, 2), ColorMode::RGB);
        REQUIRE_THROWS_AS(rgbImg.GetRGBAView(), std::runtime_error);
        REQUIRE_THROWS_AS(img.GetRGBAfView(), std::runtime_error);
    }

    SECTION("GetRGBAfView on float RGBA basic_Image") {
        basic_Image<float> fimg(Size(2, 2), ColorMode::RGBA);
        auto rgbaf = fimg.GetRGBAfView();
        REQUIRE(rgbaf.GetSize() == Size(2, 2));

        rgbaf(0, 1) = RGBAf(0.25f, 0.5f, 0.75f, 1.0f);
        REQUIRE(fimg(0, 1, 0) == 0.25f);
        REQUIRE(fimg(0, 1, 1) == 0.5f);
        REQUIRE(fimg(0, 1, 2) == 0.75f);
        REQUIRE(fimg(0, 1, 3) == 1.0f);

        const basic_Image<float> &cfimg = fimg;
        auto crgbaf = cfimg.GetRGBAfView();
        REQUIRE(crgbaf(0, 1) == RGBAf(0.25f, 0.5f, 0.75f, 1.0f));

        REQUIRE_THROWS_AS(fimg.GetRGBAView(), std::runtime_error);

        basic_Image<float> frgb(Size(2, 2), ColorMode::RGB);
        REQUIRE_THROWS_AS(frgb.GetRGBAfView(), std::runtime_error);
    }
}

TEST_CASE("GridIterator random access", "[Grid][GridIterator]") {
    static_assert(std::is_same_v<std::iterator_traits<GridIterator<int>>::iterator_category, std::random_access_iterator_tag>);
    static_assert(std::is_same_v<std::iterator_traits<GridIterator<int>>::value_type, int>);
    static_assert(std::is_same_v<std::iterator_traits<GridIterator<const int>>::iterator_category, std::random_access_iterator_tag>);
    static_assert(std::is_same_v<std::iterator_traits<GridIterator<const int>>::value_type, int>);

    Grid<int> g(4, 3);
    for(int y = 0; y < 3; ++y) {
        for(int x = 0; x < 4; ++x) {
            g(x, y) = y * 4 + x; // 0..11
        }
    }

    auto makeBegin = [](Grid<int> &grid) {
        return GridIterator<int>(grid.GetData().data(), grid.GetSize(), {1, grid.GetWidth()}, {0, 0});
    };
    auto makeEnd = [](Grid<int> &grid) {
        int endY = grid.GetWidth() == 0 ? 0 : grid.GetHeight();
        return GridIterator<int>(grid.GetData().data(), grid.GetSize(), {1, grid.GetWidth()}, {0, endY});
    };

    SECTION("Forward and backward traversal") {
        auto it = makeBegin(g);
        auto end = makeEnd(g);

        for(int expected = 0; expected < 12; ++expected) {
            REQUIRE(it != end);
            REQUIRE(*it == expected);
            REQUIRE(it.GetX() == expected % 4);
            REQUIRE(it.GetY() == expected / 4);
            REQUIRE(it.GetPosition() == Point(expected % 4, expected / 4));
            if(expected % 2 == 0) {
                ++it;
            }
            else {
                auto prev = it++;
                REQUIRE(*prev == expected);
            }
        }
        REQUIRE(it == end);

        for(int expected = 11; expected >= 0; --expected) {
            if(expected % 2 == 0) {
                --it;
            }
            else {
                auto prev = it--;
                REQUIRE((prev == end || *prev == expected + 1));
            }
            REQUIRE(*it == expected);
            REQUIRE(it.GetPosition() == Point(expected % 4, expected / 4));
        }
        REQUIRE(it == makeBegin(g));
    }

    SECTION("Random access arithmetic and indexing") {
        auto begin = makeBegin(g);
        auto end = makeEnd(g);

        REQUIRE(end - begin == 12);
        REQUIRE(begin - end == -12);

        auto it = begin;
        it += 6; // (2, 1)
        REQUIRE(*it == 6);
        REQUIRE(it.GetPosition() == Point(2, 1));

        it -= 3; // (3, 0)
        REQUIRE(*it == 3);
        REQUIRE(it.GetPosition() == Point(3, 0));

        REQUIRE(*(it + 5) == 8);
        REQUIRE(*(5 + it) == 8);
        REQUIRE(*(it - 2) == 1);
        REQUIRE(it[0] == 3);
        REQUIRE(it[4] == 7);
        REQUIRE(it[-3] == 0);

        it[4] = 77;
        REQUIRE(g(3, 1) == 77);
    }

    SECTION("Comparisons and mutable-to-const conversion") {
        auto begin = makeBegin(g);
        auto mid = begin + 5;
        auto end = makeEnd(g);

        REQUIRE(begin < mid);
        REQUIRE(mid < end);
        REQUIRE(begin <= begin);
        REQUIRE(begin <= mid);
        REQUIRE(end > mid);
        REQUIRE(mid > begin);
        REQUIRE(end >= end);
        REQUIRE(mid >= begin);
        REQUIRE(begin == begin);
        REQUIRE(begin != mid);

        GridIterator<const int> cbegin = begin;
        GridIterator<const int> cend = end;
        REQUIRE(cend - cbegin == 12);
        REQUIRE(cbegin[7] == 7);
    }

    SECTION("Arrow operator on non-trivial type") {
        Grid<std::string> sg(2, 2, "hello");
        GridIterator<std::string> it(sg.GetData().data(), sg.GetSize(), {1, sg.GetWidth()}, {0, 0});
        REQUIRE(it->size() == 5);
        it[3] = "world!";
        REQUIRE((it + 3)->size() == 6);
    }

    SECTION("STL algorithms on strided slice") {
        Grid<int> s(5, 4);
        int val = 100;
        for(int y = 0; y < 4; ++y) {
            for(int x = 0; x < 5; ++x) {
                s(x, y) = val--;
            }
        }

        // 3x2 sub-region starting at (1, 1), stride {1, 5}
        int *slicePtr = s.GetData().data() + 1 + 1 * 5;
        Size sliceSize(3, 2);
        Size sliceStride(1, 5);
        GridIterator<int> sbegin(slicePtr, sliceSize, sliceStride, {0, 0});
        GridIterator<int> send(slicePtr, sliceSize, sliceStride, {0, 2});

        REQUIRE(std::distance(sbegin, send) == 6);

        // Save outside cells
        const int orig00 = s(0, 0);
        const int orig41 = s(4, 1);
        const int orig13 = s(1, 3);

        std::sort(sbegin, send);
        REQUIRE(std::is_sorted(sbegin, send));
        REQUIRE(s(1, 1) < s(2, 1));
        REQUIRE(s(3, 1) < s(1, 2));

        std::reverse(sbegin, send);
        REQUIRE(std::is_sorted(sbegin, send, std::greater<int>{}));

        // Outside cells untouched
        REQUIRE(s(0, 0) == orig00);
        REQUIRE(s(4, 1) == orig41);
        REQUIRE(s(1, 3) == orig13);
    }

#if !defined(NDEBUG) && defined(TEST)
    SECTION("Debug ASSERT triggers on out-of-bounds dereference") {
        auto end = makeEnd(g);
        REQUIRE_THROWS_AS(*end, Gorgon::Utils::AssertationException);
        REQUIRE_THROWS_AS(end.operator->(), Gorgon::Utils::AssertationException);

        auto beforeBegin = makeBegin(g) - 1;
        REQUIRE_THROWS_AS(*beforeBegin, Gorgon::Utils::AssertationException);
    }
#endif
}

TEST_CASE("GridView slicing, GetRow, and GetColumn", "[Grid][GridView]") {
    Grid<int> g(5, 4);
    for(int y = 0; y < 4; ++y) {
        for(int x = 0; x < 5; ++x) {
            g(x, y) = y * 10 + x;
        }
    }

    SECTION("Sub-slicing a slice and a strided view") {
        auto outer = g.Slice(1, 1, 4, 3);
        auto inner = outer.Slice(1, 1, 2, 2);
        REQUIRE(inner.GetSize() == Size(2, 2));
        REQUIRE(inner(0, 0) == 22);
        REQUIRE(inner(1, 0) == 23);
        REQUIRE(inner(0, 1) == 32);
        REQUIRE(inner(1, 1) == 33);

        inner(1, 0) = 999;
        REQUIRE(g(3, 2) == 999);

        const GridView<int> &couter = outer;
        auto cinner = couter.Slice(Rectangle(0, 0, 2, 2));
        REQUIRE(cinner.GetSize() == Size(2, 2));
        REQUIRE(cinner(0, 0) == 11);
        REQUIRE(cinner(1, 1) == 22);

        // Transposed strided view: 4x5 view where (x, y) maps to g(y, x)
        GridView<int> transposed(g.GetData().data(), Size(4, 5), Size(5, 1));
        auto tslice = transposed.Slice(1, 2, 2, 2);
        REQUIRE(tslice.GetSize() == Size(2, 2));
        REQUIRE(tslice(0, 0) == g(2, 1));
        REQUIRE(tslice(1, 0) == g(2, 2));
        REQUIRE(tslice(0, 1) == g(3, 1));
        REQUIRE(tslice(1, 1) == g(3, 2));
    }

    SECTION("GetRow and GetColumn on mutable and const GridView") {
        auto view = g.GetView();
        auto row = view.GetRow(2);
        REQUIRE(row.GetSize() == Size(5, 1));
        int expectedX = 0;
        for(int &val : row) {
            REQUIRE(val == 20 + expectedX);
            val += 100;
            ++expectedX;
        }
        REQUIRE(expectedX == 5);
        REQUIRE(g(3, 2) == 123);

        auto col = view.GetColumn(3);
        REQUIRE(col.GetSize() == Size(1, 4));
        int expectedY = 0;
        for(int &val : col) {
            int expected = (expectedY == 2 ? 123 : expectedY * 10 + 3);
            REQUIRE(val == expected);
            val = -expectedY - 1;
            ++expectedY;
        }
        REQUIRE(expectedY == 4);
        REQUIRE(g(3, 0) == -1);
        REQUIRE(g(3, 3) == -4);

        const GridView<int> &cview = view;
        auto crow = cview.GetRow(1);
        REQUIRE(crow.GetSize() == Size(5, 1));
        REQUIRE(crow(0, 0) == 10);
        REQUIRE(crow(3, 0) == -2);

        auto ccol = cview.GetColumn(1);
        REQUIRE(ccol.GetSize() == Size(1, 4));
        REQUIRE(ccol(0, 0) == 1);
        REQUIRE(ccol(0, 2) == 121);
    }

#if !defined(NDEBUG) && defined(TEST)
    SECTION("Debug ASSERT triggers on out-of-bounds Slice, GetRow, and GetColumn") {
        auto view = g.GetView();
        REQUIRE_THROWS_AS(view.Slice(-1, 0, 2, 2), Gorgon::Utils::AssertationException);
        REQUIRE_THROWS_AS(view.Slice(0, 0, 6, 2), Gorgon::Utils::AssertationException);
        REQUIRE_THROWS_AS(view.Slice(3, 0, 3, 2), Gorgon::Utils::AssertationException);
        REQUIRE_THROWS_AS(view.GetRow(-1), Gorgon::Utils::AssertationException);
        REQUIRE_THROWS_AS(view.GetRow(4), Gorgon::Utils::AssertationException);
        REQUIRE_THROWS_AS(view.GetColumn(-1), Gorgon::Utils::AssertationException);
        REQUIRE_THROWS_AS(view.GetColumn(5), Gorgon::Utils::AssertationException);
    }
#endif
}

TEST_CASE("Grid row and column random access iteration", "[Grid][GridView][RowIterator][ColumnIterator]") {
    using RowIt      = GridView<int>::RowIterator;
    using ConstRowIt = GridView<const int>::RowIterator;
    using ColIt      = GridView<int>::ColumnIterator;
    using ConstColIt = GridView<const int>::ColumnIterator;

    static_assert(std::is_same_v<std::iterator_traits<RowIt>::iterator_category, std::random_access_iterator_tag>);
    static_assert(std::is_same_v<std::iterator_traits<RowIt>::value_type, GridView<int>>);
    static_assert(std::is_same_v<std::iterator_traits<ConstRowIt>::iterator_category, std::random_access_iterator_tag>);
    static_assert(std::is_same_v<std::iterator_traits<ConstRowIt>::value_type, GridView<const int>>);

    static_assert(std::is_same_v<std::iterator_traits<ColIt>::iterator_category, std::random_access_iterator_tag>);
    static_assert(std::is_same_v<std::iterator_traits<ColIt>::value_type, GridView<int>>);
    static_assert(std::is_same_v<std::iterator_traits<ConstColIt>::iterator_category, std::random_access_iterator_tag>);
    static_assert(std::is_same_v<std::iterator_traits<ConstColIt>::value_type, GridView<const int>>);

    Grid<int> g(4, 3);
    for(int y = 0; y < 3; ++y) {
        for(int x = 0; x < 4; ++x) {
            g(x, y) = y * 10 + x;
        }
    }

    SECTION("RowIterator random access operations and const conversion") {
        auto rows = g.Rows();
        REQUIRE(rows.GetCount() == 3);
        REQUIRE(rows[1](2, 0) == 12);

        auto it = rows.begin();
        auto end = rows.end();
        REQUIRE(end - it == 3);
        REQUIRE(it - end == -3);
        REQUIRE(it.GetRow() == 0);
        REQUIRE(it->GetWidth() == 4);
        REQUIRE(it->GetHeight() == 1);

        REQUIRE(it[2](3, 0) == 23);
        REQUIRE((*(it + 1))(1, 0) == 11);
        REQUIRE((*(2 + it))(0, 0) == 20);

        auto prev = it++;
        REQUIRE(prev.GetRow() == 0);
        REQUIRE(it.GetRow() == 1);
        it += 1;
        REQUIRE(it.GetRow() == 2);
        auto prev2 = it--;
        REQUIRE(prev2.GetRow() == 2);
        REQUIRE(it.GetRow() == 1);
        it -= 1;
        REQUIRE(it == rows.begin());

        auto mid = it + 1;
        REQUIRE(it < mid);
        REQUIRE(it <= it);
        REQUIRE(end > mid);
        REQUIRE(end >= end);
        REQUIRE(it != mid);
        REQUIRE((end - 1).GetRow() == 2);

        ConstRowIt cit = it;
        ConstRowIt cend = end;
        REQUIRE(cend - cit == 3);
        REQUIRE(cit[1](2, 0) == 12);

        std::reverse_iterator<RowIt> rbegin(end);
        std::reverse_iterator<RowIt> rend(rows.begin());
        std::vector<int> firstCol;
        for(auto rit = rbegin; rit != rend; ++rit) {
            firstCol.push_back((*rit)(0, 0));
        }
        REQUIRE(firstCol == std::vector<int>{20, 10, 0});
    }

    SECTION("ColumnIterator random access operations and const conversion") {
        auto cols = g.Columns();
        REQUIRE(cols.GetCount() == 4);
        REQUIRE(cols[2](0, 1) == 12);

        auto it = cols.begin();
        auto end = cols.end();
        REQUIRE(end - it == 4);
        REQUIRE(it - end == -4);
        REQUIRE(it.GetColumn() == 0);
        REQUIRE(it->GetWidth() == 1);
        REQUIRE(it->GetHeight() == 3);

        REQUIRE(it[3](0, 2) == 23);
        REQUIRE((*(it + 2))(0, 1) == 12);
        REQUIRE((*(3 + it))(0, 0) == 3);

        auto prev = it++;
        REQUIRE(prev.GetColumn() == 0);
        REQUIRE(it.GetColumn() == 1);
        it += 2;
        REQUIRE(it.GetColumn() == 3);
        auto prev2 = it--;
        REQUIRE(prev2.GetColumn() == 3);
        REQUIRE(it.GetColumn() == 2);
        it -= 2;
        REQUIRE(it == cols.begin());

        auto mid = it + 2;
        REQUIRE(it < mid);
        REQUIRE(it <= it);
        REQUIRE(end > mid);
        REQUIRE(end >= end);
        REQUIRE(it != mid);
        REQUIRE((end - 1).GetColumn() == 3);

        ConstColIt cit = it;
        ConstColIt cend = end;
        REQUIRE(cend - cit == 4);
        REQUIRE(cit[2](0, 2) == 22);

        std::reverse_iterator<ColIt> rbegin(end);
        std::reverse_iterator<ColIt> rend(cols.begin());
        std::vector<int> firstRow;
        for(auto rit = rbegin; rit != rend; ++rit) {
            firstRow.push_back((*rit)(0, 0));
        }
        REQUIRE(firstRow == std::vector<int>{3, 2, 1, 0});
    }

    SECTION("Range-for over Grid, const Grid, Grid::Slice, and Image channel") {
        // Mutable Grid::Rows()
        int r = 0;
        for(auto row : g.Rows()) {
            REQUIRE(row.GetSize() == Size(4, 1));
            for(int x = 0; x < row.GetWidth(); ++x) {
                row(x, 0) += 100;
            }
            ++r;
        }
        REQUIRE(r == 3);
        REQUIRE(g(2, 1) == 112);

        // Const Grid::Rows()
        const Grid<int> &cg = g;
        int sum = 0;
        for(auto row : cg.Rows()) {
            for(int val : row) {
                sum += val;
            }
        }
        // Original sum: (0+1+2+3)+(10+11+12+13)+(20+21+22+23) = 138; + 12*100 = 1338
        REQUIRE(sum == 1338);

        // Mutable Grid::Columns()
        int c = 0;
        for(auto col : g.Columns()) {
            REQUIRE(col.GetSize() == Size(1, 3));
            col(0, 0) -= 100;
            ++c;
        }
        REQUIRE(c == 4);
        REQUIRE(g(3, 0) == 3);
        REQUIRE(g(3, 1) == 113);

        // Const Grid::Columns()
        int csum = 0;
        for(auto col : cg.Columns()) {
            for(int val : col) {
                csum += val;
            }
        }
        REQUIRE(csum == 938);

        // Chained temporary slice: Grid::Slice(...).Rows()
        std::vector<int> sliceVals;
        for(auto row : g.Slice(1, 1, 2, 2).Rows()) {
            for(int val : row) {
                sliceVals.push_back(val);
            }
        }
        REQUIRE(sliceVals == std::vector<int>{111, 112, 121, 122});

        // Image channel GridView::Columns()
        Image img(Size(3, 2), ColorMode::RGBA);
        for(int y = 0; y < 2; ++y) {
            for(int x = 0; x < 3; ++x) {
                img(x, y, 1) = static_cast<Gorgon::Byte>(y * 10 + x);
            }
        }
        std::vector<int> greenCols;
        for(auto col : img.GetGridView(1).Columns()) {
            for(auto val : col) {
                greenCols.push_back(val);
            }
        }
        REQUIRE(greenCols == std::vector<int>{0, 10, 1, 11, 2, 12});
    }

    SECTION("Edge cases: 0x0, 0x3, and 3x0") {
        Grid<int> empty00(0, 0);
        int count = 0;
        for(auto row : empty00.Rows()) { (void)row; ++count; }
        for(auto col : empty00.Columns()) { (void)col; ++count; }
        REQUIRE(count == 0);

        Grid<int> zeroW(0, 3);
        int rowCount = 0;
        int colCount = 0;
        for(auto row : zeroW.Rows()) {
            REQUIRE(row.GetSize() == Size(0, 1));
            ++rowCount;
        }
        for(auto col : zeroW.Columns()) { (void)col; ++colCount; }
        REQUIRE(rowCount == 3);
        REQUIRE(colCount == 0);

        Grid<int> zeroH(3, 0);
        rowCount = 0;
        colCount = 0;
        for(auto row : zeroH.Rows()) { (void)row; ++rowCount; }
        for(auto col : zeroH.Columns()) {
            REQUIRE(col.GetSize() == Size(1, 0));
            ++colCount;
        }
        REQUIRE(rowCount == 0);
        REQUIRE(colCount == 3);
    }

#if !defined(NDEBUG) && defined(TEST)
    SECTION("Debug ASSERT triggers on out-of-bounds RowIterator/ColumnIterator dereference") {
        REQUIRE_THROWS_AS(*g.Rows().end(), Gorgon::Utils::AssertationException);
        REQUIRE_THROWS_AS(*g.Columns().end(), Gorgon::Utils::AssertationException);
    }
#endif
}

TEST_CASE("Grid move semantics, Duplicate, const conversion, and Slice asserts", "[Grid]") {
    static_assert(!std::is_copy_constructible_v<Grid<int>>);
    static_assert(!std::is_copy_assignable_v<Grid<int>>);
    static_assert(std::is_move_constructible_v<Grid<int>>);
    static_assert(std::is_move_assignable_v<Grid<int>>);

    SECTION("Move constructor and move assignment") {
        Grid<int> src = {
            {1, 2, 3},
            {4, 5, 6}
        };
        const int *origPtr = src.GetData().data();

        Grid<int> moved(std::move(src));
        REQUIRE(moved.GetSize() == Size(3, 2));
        REQUIRE(moved.GetData().data() == origPtr);
        REQUIRE(moved(2, 1) == 6);
        REQUIRE(src.GetSize() == Size(0, 0));
        REQUIRE(src.GetTotalSize() == 0);

        Grid<int> target(1, 1, 99);
        target = std::move(moved);
        REQUIRE(target.GetSize() == Size(3, 2));
        REQUIRE(target.GetData().data() == origPtr);
        REQUIRE(target(0, 0) == 1);
        REQUIRE(target(2, 1) == 6);
        REQUIRE(moved.GetSize() == Size(0, 0));
        REQUIRE(moved.GetTotalSize() == 0);
    }

    SECTION("Duplicate creates independent deep copy") {
        Grid<std::string> orig(2, 2, "a");
        orig(1, 0) = "b";
        orig(0, 1) = "c";
        orig(1, 1) = "d";

        Grid<std::string> copy = orig.Duplicate();
        REQUIRE(copy.GetSize() == orig.GetSize());
        REQUIRE(copy.GetData().data() != orig.GetData().data());
        for(int y = 0; y < 2; ++y) {
            for(int x = 0; x < 2; ++x) {
                REQUIRE(copy(x, y) == orig(x, y));
            }
        }

        copy(1, 1) = "modified";
        REQUIRE(orig(1, 1) == "d");
        REQUIRE(copy(1, 1) == "modified");

        Grid<int> empty(0, 0);
        Grid<int> emptyCopy = empty.Duplicate();
        REQUIRE(emptyCopy.GetSize() == Size(0, 0));
        REQUIRE(emptyCopy.GetTotalSize() == 0);
    }

    SECTION("Implicit const Grid to GridView<const T> conversion") {
        const Grid<int> cg = {
            {1, 2, 3},
            {4, 5, 6}
        };
        REQUIRE(SumConstView(cg) == 21);
    }

#if !defined(NDEBUG) && defined(TEST)
    SECTION("Debug ASSERT triggers on out-of-bounds Grid::Slice") {
        Grid<int> g(4, 3);
        const Grid<int> &cg = g;
        REQUIRE_THROWS_AS(g.Slice(-1, 0, 2, 2), Gorgon::Utils::AssertationException);
        REQUIRE_THROWS_AS(g.Slice(0, -1, 2, 2), Gorgon::Utils::AssertationException);
        REQUIRE_THROWS_AS(g.Slice(3, 0, 2, 2), Gorgon::Utils::AssertationException);
        REQUIRE_THROWS_AS(g.Slice(0, 2, 2, 2), Gorgon::Utils::AssertationException);
        REQUIRE_THROWS_AS(cg.Slice(0, 0, 5, 1), Gorgon::Utils::AssertationException);
        REQUIRE_THROWS_AS(cg.Slice(Rectangle(0, 0, -1, 1)), Gorgon::Utils::AssertationException);
    }
#endif
}

TEST_CASE("GridView::ToGrid and Image::ToGrid conversions", "[Grid][GridView][Image]") {
    SECTION("GridView::ToGrid on contiguous, const, slice, transposed, and empty views") {
        Grid<int> g(4, 3);
        for(int y = 0; y < 3; ++y) {
            for(int x = 0; x < 4; ++x) {
                g(x, y) = y * 10 + x;
            }
        }

        // Contiguous mutable view
        Grid<int> fromView = g.GetView().ToGrid();
        REQUIRE(fromView.GetSize() == Size(4, 3));
        REQUIRE(fromView.GetData().data() != g.GetData().data());
        for(int y = 0; y < 3; ++y) {
            for(int x = 0; x < 4; ++x) {
                REQUIRE(fromView(x, y) == g(x, y));
            }
        }
        fromView(1, 1) = -99;
        REQUIRE(g(1, 1) == 11);

        // Const view
        const Grid<int> &cg = g;
        Grid<int> fromConst = cg.GetView().ToGrid();
        REQUIRE(fromConst.GetSize() == Size(4, 3));
        REQUIRE(fromConst(3, 2) == 23);

        // Sub-slice
        Grid<int> fromSlice = g.Slice(1, 1, 2, 2).ToGrid();
        REQUIRE(fromSlice.GetSize() == Size(2, 2));
        REQUIRE(fromSlice(0, 0) == 11);
        REQUIRE(fromSlice(1, 0) == 12);
        REQUIRE(fromSlice(0, 1) == 21);
        REQUIRE(fromSlice(1, 1) == 22);

        // Transposed strided view
        GridView<int> transposed(g.GetData().data(), Size(3, 4), Size(4, 1));
        Grid<int> fromTransposed = transposed.ToGrid();
        REQUIRE(fromTransposed.GetSize() == Size(3, 4));
        for(int y = 0; y < 4; ++y) {
            for(int x = 0; x < 3; ++x) {
                REQUIRE(fromTransposed(x, y) == g(y, x));
            }
        }

        // Empty 0x0 view
        GridView<int> emptyView;
        Grid<int> fromEmpty = emptyView.ToGrid();
        REQUIRE(fromEmpty.GetSize() == Size(0, 0));
        REQUIRE(fromEmpty.GetTotalSize() == 0);
    }

    SECTION("Image::ToGrid(channel) and Image::ToGrid()") {
        Image img(Size(3, 2), ColorMode::RGB);
        for(int y = 0; y < 2; ++y) {
            for(int x = 0; x < 3; ++x) {
                img(x, y, 0) = static_cast<Gorgon::Byte>(1 + y * 3 + x);
                img(x, y, 1) = static_cast<Gorgon::Byte>(11 + y * 3 + x);
                img(x, y, 2) = static_cast<Gorgon::Byte>(21 + y * 3 + x);
            }
        }

        Grid<Gorgon::Byte> gCh = img.ToGrid(1);
        REQUIRE(gCh.GetSize() == Size(3, 2));
        REQUIRE(gCh(2, 1) == 16);

        Grid<Gorgon::Byte> gAll = img.ToGrid();
        REQUIRE(gAll.GetSize() == Size(9, 2));
        REQUIRE(gAll(0, 0) == 1);
        REQUIRE(gAll(1, 0) == 11);
        REQUIRE(gAll(2, 0) == 21);
        REQUIRE(gAll(3, 1) == 5);
        REQUIRE(gAll(4, 1) == 15);
        REQUIRE(gAll(8, 1) == 26);

        // Independent copy
        gCh(0, 0) = 250;
        REQUIRE(img(0, 0, 1) == 11);
    }

    SECTION("Image::ToRGBAGrid and ToRGBAfGrid across all ColorModes (Byte)") {
        const ColorMode modes[] = {
            ColorMode::RGBA,
            ColorMode::BGRA,
            ColorMode::RGB,
            ColorMode::BGR,
            ColorMode::Grayscale,
            ColorMode::Grayscale_Alpha,
            ColorMode::Alpha
        };

        for(ColorMode mode : modes) {
            Image img(Size(3, 2), mode);
            const unsigned cpp = img.GetChannelsPerPixel();
            for(int y = 0; y < 2; ++y) {
                for(int x = 0; x < 3; ++x) {
                    for(unsigned c = 0; c < cpp; ++c) {
                        img(x, y, c) = static_cast<Gorgon::Byte>((y * 3 + x) * 29 + c * 47 + 7);
                    }
                }
            }

            Grid<RGBA> rgba = img.ToRGBAGrid();
            REQUIRE(rgba.GetSize() == Size(3, 2));

            Grid<RGBAf> rgbaf = img.ToRGBAfGrid();
            REQUIRE(rgbaf.GetSize() == Size(3, 2));

            for(int y = 0; y < 2; ++y) {
                for(int x = 0; x < 3; ++x) {
                    const RGBA expected = img.GetRGBAAt(x, y);
                    REQUIRE(rgba(x, y) == expected);

                    const RGBAf actualF = rgbaf(x, y);
                    REQUIRE(std::fabs(actualF.R - expected.R / 255.f) < 1e-6f);
                    REQUIRE(std::fabs(actualF.G - expected.G / 255.f) < 1e-6f);
                    REQUIRE(std::fabs(actualF.B - expected.B / 255.f) < 1e-6f);
                    REQUIRE(std::fabs(actualF.A - expected.A / 255.f) < 1e-6f);
                }
            }
        }
    }

    SECTION("basic_Image<float>::ToRGBAGrid and ToRGBAfGrid across all ColorModes") {
        const ColorMode modes[] = {
            ColorMode::RGBA,
            ColorMode::BGRA,
            ColorMode::RGB,
            ColorMode::BGR,
            ColorMode::Grayscale,
            ColorMode::Grayscale_Alpha,
            ColorMode::Alpha
        };

        for(ColorMode mode : modes) {
            basic_Image<float> fimg(Size(3, 2), mode);
            const unsigned cpp = fimg.GetChannelsPerPixel();
            for(int y = 0; y < 2; ++y) {
                for(int x = 0; x < 3; ++x) {
                    for(unsigned c = 0; c < cpp; ++c) {
                        fimg(x, y, c) = float((y * 3 + x) * 3 + c + 1) / 24.f;
                    }
                }
            }

            Grid<RGBA> rgba = fimg.ToRGBAGrid();
            REQUIRE(rgba.GetSize() == Size(3, 2));

            Grid<RGBAf> rgbaf = fimg.ToRGBAfGrid();
            REQUIRE(rgbaf.GetSize() == Size(3, 2));

            for(int y = 0; y < 2; ++y) {
                for(int x = 0; x < 3; ++x) {
                    const RGBA expected = fimg.GetRGBAAt(x, y);
                    REQUIRE(rgba(x, y) == expected);

                    const RGBAf actualF = rgbaf(x, y);
                    REQUIRE(std::fabs(actualF.R - expected.R / 255.f) < 0.01f);
                    REQUIRE(std::fabs(actualF.G - expected.G / 255.f) < 0.01f);
                    REQUIRE(std::fabs(actualF.B - expected.B / 255.f) < 0.01f);
                    REQUIRE(std::fabs(actualF.A - expected.A / 255.f) < 0.01f);
                }
            }
        }
    }
}

TEST_CASE("Grid Recreate, Resize, and ResizeCanvas", "[Grid]") {
    SECTION("Recreate discards old contents, handles aliasing, and 0x0") {
        Grid<int> g = {
            {1, 2, 3},
            {4, 5, 6}
        };

        g.Recreate(Size(2, 4), 9);
        REQUIRE(g.GetSize() == Size(2, 4));
        REQUIRE(g.GetTotalSize() == 8);
        for(int v : g.GetData()) {
            REQUIRE(v == 9);
        }

        // Self-aliasing reference into existing storage
        g(1, 1) = 77;
        g.Recreate(3, 3, g(1, 1));
        REQUIRE(g.GetSize() == Size(3, 3));
        for(int v : g.GetData()) {
            REQUIRE(v == 77);
        }

        // Default fill value
        g.Recreate(2, 2);
        for(int v : g.GetData()) {
            REQUIRE(v == 0);
        }

        // 0x0 edge case
        g.Recreate(0, 0, 5);
        REQUIRE(g.GetSize() == Size(0, 0));
        REQUIRE(g.GetTotalSize() == 0);
    }

    SECTION("Resize preserves top-left contents across grow, shrink, fast path, and no-op") {
        Grid<std::string> g = {
            {"a", "b", "c"},
            {"d", "e", "f"}
        };

        // No-op same size
        const auto *origPtr = g.GetData().data();
        g.Resize(3, 2, "x");
        REQUIRE(g.GetData().data() == origPtr);
        REQUIRE(g(2, 1) == "f");

        // Same-width height grow fast path
        g.Resize(Size(3, 4), "fill");
        REQUIRE(g.GetSize() == Size(3, 4));
        REQUIRE(g(0, 0) == "a");
        REQUIRE(g(2, 1) == "f");
        REQUIRE(g(0, 2) == "fill");
        REQUIRE(g(2, 3) == "fill");

        // Same-width height shrink fast path
        g.Resize(3, 2, "unused");
        REQUIRE(g.GetSize() == Size(3, 2));
        REQUIRE(g(0, 0) == "a");
        REQUIRE(g(2, 1) == "f");

        // General grow (both width and height)
        g.Resize(5, 3, "new");
        REQUIRE(g.GetSize() == Size(5, 3));
        REQUIRE(g(2, 1) == "f");
        REQUIRE(g(3, 0) == "new");
        REQUIRE(g(4, 2) == "new");
        REQUIRE(g(0, 2) == "new");

        // General shrink
        g.Resize(Size(2, 1));
        REQUIRE(g.GetSize() == Size(2, 1));
        REQUIRE(g(0, 0) == "a");
        REQUIRE(g(1, 0) == "b");

        // To 0x0 and back
        g.Resize(0, 0, "gone");
        REQUIRE(g.GetSize() == Size(0, 0));
        REQUIRE(g.GetTotalSize() == 0);

        g.Resize(2, 2, "reborn");
        REQUIRE(g.GetSize() == Size(2, 2));
        for(const auto &s : g.GetData()) {
            REQUIRE(s == "reborn");
        }
    }

    SECTION("ResizeCanvas with Placement overloads (expand and crop)") {
        // Expand centered: 2x2 -> 4x4 places old grid at (1, 1)
        Grid<int> g = {
            {1, 2},
            {3, 4}
        };
        g.ResizeCanvas(Size(4, 4), Placement::MiddleCenter, -1);
        REQUIRE(g.GetSize() == Size(4, 4));
        REQUIRE(g(0, 0) == -1);
        REQUIRE(g(1, 1) == 1);
        REQUIRE(g(2, 1) == 2);
        REQUIRE(g(1, 2) == 3);
        REQUIRE(g(2, 2) == 4);
        REQUIRE(g(3, 3) == -1);

        // Crop BottomRight: 4x4 -> 2x2 keeps bottom-right corner
        Grid<int> c = {
            {0, 1, 2, 3},
            {4, 5, 6, 7},
            {8, 9, 10, 11},
            {12, 13, 14, 15}
        };
        c.ResizeCanvas(2, 2, Placement::BottomRight);
        REQUIRE(c.GetSize() == Size(2, 2));
        REQUIRE(c(0, 0) == 10);
        REQUIRE(c(1, 0) == 11);
        REQUIRE(c(0, 1) == 14);
        REQUIRE(c(1, 1) == 15);

        // Expand TopRight: 2x2 -> 3x3 places old grid at (1, 0)
        Grid<int> tr = {
            {1, 2},
            {3, 4}
        };
        tr.ResizeCanvas(3, 3, Placement::TopRight, 9);
        REQUIRE(tr(0, 0) == 9);
        REQUIRE(tr(1, 0) == 1);
        REQUIRE(tr(2, 0) == 2);
        REQUIRE(tr(1, 1) == 3);
        REQUIRE(tr(2, 1) == 4);
        REQUIRE(tr(2, 2) == 9);

        // Expand BottomLeft: 2x2 -> 3x3 places old grid at (0, 1)
        Grid<int> bl = {
            {1, 2},
            {3, 4}
        };
        bl.ResizeCanvas(Size(3, 3), Placement::BottomLeft, 8);
        REQUIRE(bl(0, 0) == 8);
        REQUIRE(bl(0, 1) == 1);
        REQUIRE(bl(1, 1) == 2);
        REQUIRE(bl(0, 2) == 3);
        REQUIRE(bl(1, 2) == 4);
        REQUIRE(bl(2, 2) == 8);

        // Expand TopLeft: 2x2 -> 3x3 keeps old grid at (0, 0)
        Grid<int> tl = {
            {1, 2},
            {3, 4}
        };
        tl.ResizeCanvas(3, 3, Placement::TopLeft, 7);
        REQUIRE(tl(0, 0) == 1);
        REQUIRE(tl(1, 1) == 4);
        REQUIRE(tl(2, 2) == 7);
    }

    SECTION("ResizeCanvas with Point and (x, y) offsets (positive, negative, mixed, non-overlapping)") {
        Grid<int> g = {
            {1, 2, 3},
            {4, 5, 6}
        };

        // Mixed offset via Size + Point: (-1, 1) into 4x4
        g.ResizeCanvas(Size(4, 4), Point(-1, 1), 0);
        REQUIRE(g.GetSize() == Size(4, 4));
        REQUIRE(g(0, 0) == 0);
        REQUIRE(g(0, 1) == 2);
        REQUIRE(g(1, 1) == 3);
        REQUIRE(g(2, 1) == 0);
        REQUIRE(g(0, 2) == 5);
        REQUIRE(g(1, 2) == 6);
        REQUIRE(g(0, 3) == 0);

        // Positive offset via (w, h, x, y, fill)
        Grid<int> p = {
            {10, 20},
            {30, 40}
        };
        p.ResizeCanvas(4, 4, 2, 1, -5);
        REQUIRE(p(0, 0) == -5);
        REQUIRE(p(2, 1) == 10);
        REQUIRE(p(3, 1) == 20);
        REQUIRE(p(2, 2) == 30);
        REQUIRE(p(3, 2) == 40);
        REQUIRE(p(3, 3) == -5);

        // Negative offset via (w, h, Point, fill)
        p.ResizeCanvas(2, 2, Point(-2, -1), 99);
        REQUIRE(p(0, 0) == 10);
        REQUIRE(p(1, 0) == 20);
        REQUIRE(p(0, 1) == 30);
        REQUIRE(p(1, 1) == 40);

        // Non-overlapping offset via Size + (x, y, fill)
        p.ResizeCanvas(Size(2, 2), 5, 5, 42);
        for(int v : p.GetData()) {
            REQUIRE(v == 42);
        }
    }

    SECTION("Disambiguation for Grid<Point>, Grid<Placement>, and 2-field aggregate Tile") {
        // Grid<Point>
        Grid<Point> pg(2, 2, Point(1, 1));
        pg.Resize(3, 3, Point(9, 9));
        REQUIRE(pg(0, 0) == Point(1, 1));
        REQUIRE(pg(2, 2) == Point(9, 9));
        pg.ResizeCanvas(4, 4, Point(1, 0), Point(7, 7));
        REQUIRE(pg(0, 0) == Point(7, 7));
        REQUIRE(pg(1, 0) == Point(1, 1));

        // Grid<Placement>
        Grid<Placement> plg(1, 1, Placement::TopLeft);
        plg.Resize(2, 2, Placement::BottomRight);
        REQUIRE(plg(0, 0) == Placement::TopLeft);
        REQUIRE(plg(1, 1) == Placement::BottomRight);
        plg.ResizeCanvas(Size(4, 4), Placement::MiddleCenter, Placement::TopCenter);
        REQUIRE(plg(0, 0) == Placement::TopCenter);
        REQUIRE(plg(1, 1) == Placement::TopLeft);

        // 2-int aggregate struct with brace-init
        struct Tile {
            int id = 0;
            int variant = 0;
            bool operator==(const Tile &o) const { return id == o.id && variant == o.variant; }
        };
        Grid<Tile> tg(2, 2, {1, 2});
        tg.Resize(3, 3, {3, 4});
        REQUIRE(tg(0, 0) == Tile{1, 2});
        REQUIRE(tg(2, 2) == Tile{3, 4});
        tg.Resize({4, 4}, {5, 6});
        REQUIRE(tg(0, 0) == Tile{1, 2});
        REQUIRE(tg(3, 3) == Tile{5, 6});
    }

#if !defined(NDEBUG) && defined(TEST)
    SECTION("Debug ASSERT triggers on negative dimensions") {
        Grid<int> g(2, 2);
        REQUIRE_THROWS_AS(g.Recreate(-1, 2), Gorgon::Utils::AssertationException);
        REQUIRE_THROWS_AS(g.Recreate(2, -1), Gorgon::Utils::AssertationException);
        REQUIRE_THROWS_AS(g.Resize(-1, 2), Gorgon::Utils::AssertationException);
        REQUIRE_THROWS_AS(g.ResizeCanvas(2, -1, 0, 0), Gorgon::Utils::AssertationException);
    }
#endif
}

TEST_CASE("Grid core fixes, Assign, Fill, CopyFrom, and equality", "[Grid][GridView]") {
    SECTION("Default constructor initializes size to 0x0") {
        Grid<int> g;
        REQUIRE(g.GetWidth() == 0);
        REQUIRE(g.GetHeight() == 0);
        REQUIRE(g.GetSize() == Size(0, 0));
        REQUIRE(g.GetTotalSize() == 0);
        REQUIRE(g.begin() == g.end());
    }

    SECTION("Mismatched initializer_list rows throw invalid_argument") {
        REQUIRE_THROWS_AS((Grid<int>{{1, 2}, {3}}), std::invalid_argument);
    }

    SECTION("Swap and free swap on Grid and GridView") {
        Grid<int> a = {{1, 2}, {3, 4}};
        Grid<int> b = {{9, 8, 7}};

        using std::swap;
        swap(a, b);
        REQUIRE(a.GetSize() == Size(3, 1));
        REQUIRE(a(2, 0) == 7);
        REQUIRE(b.GetSize() == Size(2, 2));
        REQUIRE(b(1, 1) == 4);

        auto va = a.GetView();
        auto vb = b.GetView();
        swap(va, vb);
        REQUIRE(va.GetSize() == Size(2, 2));
        REQUIRE(vb.GetSize() == Size(3, 1));
    }

    SECTION("IsInside, custom Get defaultValue, and element range-for") {
        Grid<int> g = {{10, 20}, {30, 40}};
        REQUIRE(g.IsInside(0, 0));
        REQUIRE(g.IsInside(Point(1, 1)));
        REQUIRE_FALSE(g.IsInside(-1, 0));
        REQUIRE_FALSE(g.IsInside(2, 1));
        REQUIRE(g.Get(5, 5, -7) == -7);
        REQUIRE(g.Get(Point(0, -1), -9) == -9);

        auto v = g.GetView();
        REQUIRE(v.Get(1, 0, -1) == 20);
        REQUIRE(v.Get(2, 0, -3) == -3);
        REQUIRE(v.Get(Point(-1, 0), -4) == -4);

        int sum = 0;
        for(int &val : g) {
            sum += val;
        }
        REQUIRE(sum == 100);
    }

    SECTION("Assign from vector and GridView") {
        Grid<int> g;
        std::vector<int> vec = {1, 2, 3, 4, 5, 6};
        const int *ptr = vec.data();
        g.Assign(std::move(vec), 3, 2);
        REQUIRE(g.GetSize() == Size(3, 2));
        REQUIRE(g.GetData().data() == ptr);
        REQUIRE(g(2, 1) == 6);

        REQUIRE_THROWS_AS(g.Assign({1, 2, 3}, Size(2, 2)), std::invalid_argument);

        Grid<int> fromSlice;
        fromSlice.Assign(g.Slice(1, 0, 2, 2));
        REQUIRE(fromSlice.GetSize() == Size(2, 2));
        REQUIRE(fromSlice(0, 0) == 2);
        REQUIRE(fromSlice(1, 1) == 6);

        GridView<int> emptyView;
        fromSlice.Assign(emptyView);
        REQUIRE(fromSlice.GetSize() == Size(0, 0));
    }

    SECTION("Fill on Grid, slice, and Image channel") {
        Grid<int> g(4, 3, 0);
        g.Fill(5);
        for(int v : g.GetData()) {
            REQUIRE(v == 5);
        }

        g.Slice(1, 1, 2, 1).Fill(9);
        REQUIRE(g(0, 1) == 5);
        REQUIRE(g(1, 1) == 9);
        REQUIRE(g(2, 1) == 9);
        REQUIRE(g(3, 1) == 5);

        Image img(Size(2, 2), ColorMode::RGBA);
        img.GetGridView(3).Fill(200);
        REQUIRE(img(0, 0, 3) == 200);
        REQUIRE(img(1, 1, 3) == 200);
    }

    SECTION("CopyFrom with clipping and overlapping self-copy") {
        Grid<int> dst(4, 3, 0);
        Grid<int> src = {
            {1, 2, 3},
            {4, 5, 6}
        };

        // Clipped top-left offset (-1, -1)
        dst.CopyFrom(src, -1, -1);
        REQUIRE(dst(0, 0) == 5);
        REQUIRE(dst(1, 0) == 6);
        REQUIRE(dst(2, 0) == 0);
        REQUIRE(dst(0, 1) == 0);

        // Clipped bottom-right offset (2, 2)
        dst.CopyFrom(src, Point(2, 2));
        REQUIRE(dst(2, 2) == 1);
        REQUIRE(dst(3, 2) == 2);

        // Overlapping self-copy forward (shift right-down by 1, 1)
        Grid<int> self = {
            {1, 2, 3},
            {4, 5, 6},
            {7, 8, 9}
        };
        self.CopyFrom(self.Slice(0, 0, 2, 2), 1, 1);
        REQUIRE(self(1, 1) == 1);
        REQUIRE(self(2, 1) == 2);
        REQUIRE(self(1, 2) == 4);
        REQUIRE(self(2, 2) == 5);
        REQUIRE(self(0, 0) == 1);
    }

    SECTION("Equality and inequality operators") {
        Grid<int> a = {{1, 2}, {3, 4}};
        Grid<int> b = {{1, 2}, {3, 4}};
        Grid<int> c = {{1, 2}, {3, 5}};
        Grid<int> d = {{1, 3}, {2, 4}};

        REQUIRE(a == b);
        REQUIRE_FALSE(a != b);
        REQUIRE(a != c);
        REQUIRE(a == a.GetView());
        REQUIRE(a.GetView() == b.GetView());
        REQUIRE(a.GetView() != c.GetView());

        // Compare contiguous view with transposed strided view
        GridView<int> transposed(d.GetData().data(), Size(2, 2), Size(2, 1));
        REQUIRE(a == transposed);
        REQUIRE(a == transposed.operator GridView<const int>());
    }
}

TEST_CASE("Grid geometric transformations", "[Grid][GridView]") {
    SECTION("FlipHorizontal, FlipVertical, Rotate180 on Grid and slice") {
        Grid<int> g = {
            {1, 2, 3},
            {4, 5, 6}
        };

        g.FlipHorizontal();
        REQUIRE(g == Grid<int>{{3, 2, 1}, {6, 5, 4}});

        g.FlipVertical();
        REQUIRE(g == Grid<int>{{6, 5, 4}, {3, 2, 1}});

        g.Rotate180();
        REQUIRE(g == Grid<int>{{1, 2, 3}, {4, 5, 6}});

        // Odd-sized 3x3 slice inside 4x4
        Grid<int> big = {
            {0,  1,  2,  3},
            {4,  5,  6,  7},
            {8,  9, 10, 11},
            {12, 13, 14, 15}
        };
        auto slice = big.Slice(1, 1, 3, 3);
        slice.Rotate180();
        REQUIRE(big(1, 1) == 15);
        REQUIRE(big(2, 2) == 10);
        REQUIRE(big(3, 3) == 5);
        REQUIRE(big(0, 0) == 0);
        REQUIRE(big(0, 3) == 12);

        slice.FlipHorizontal();
        REQUIRE(big(1, 1) == 13);
        REQUIRE(big(3, 1) == 15);

        slice.FlipVertical();
        REQUIRE(big(1, 1) == 5);
        REQUIRE(big(3, 1) == 7);
    }

    SECTION("Transpose and TransposedView on square, non-square, and std::string") {
        Grid<int> sq = {
            {1, 2, 3},
            {4, 5, 6},
            {7, 8, 9}
        };
        auto tv = sq.GetView().TransposedView();
        REQUIRE(tv == Grid<int>{{1, 4, 7}, {2, 5, 8}, {3, 6, 9}});

        sq.Transpose();
        REQUIRE(sq == Grid<int>{{1, 4, 7}, {2, 5, 8}, {3, 6, 9}});
        sq.Transpose();
        REQUIRE(sq == Grid<int>{{1, 2, 3}, {4, 5, 6}, {7, 8, 9}});

        Grid<std::string> rect = {
            {"a", "b", "c"},
            {"d", "e", "f"}
        };
        rect.Transpose();
        REQUIRE(rect.GetSize() == Size(2, 3));
        REQUIRE(rect(0, 0) == "a");
        REQUIRE(rect(1, 0) == "d");
        REQUIRE(rect(0, 2) == "c");
        REQUIRE(rect(1, 2) == "f");
    }

    SECTION("Rotate90 and Rotate270 identities on square and non-square grids") {
        Grid<int> rect = {
            {1, 2, 3},
            {4, 5, 6}
        };
        Grid<int> orig = rect.Duplicate();

        rect.Rotate90();
        REQUIRE(rect.GetSize() == Size(2, 3));
        REQUIRE(rect == Grid<int>{{4, 1}, {5, 2}, {6, 3}});

        rect.Rotate270();
        REQUIRE(rect == orig);

        rect.Rotate270();
        REQUIRE(rect == Grid<int>{{3, 6}, {2, 5}, {1, 4}});
        rect.Rotate90();
        REQUIRE(rect == orig);

        // 4x Rotate90 == identity on odd square (3x3)
        Grid<int> sq = {
            {1, 2, 3},
            {4, 5, 6},
            {7, 8, 9}
        };
        Grid<int> sqOrig = sq.Duplicate();
        sq.Rotate90();
        REQUIRE(sq == Grid<int>{{7, 4, 1}, {8, 5, 2}, {9, 6, 3}});
        sq.Rotate90();
        sq.Rotate90();
        sq.Rotate90();
        REQUIRE(sq == sqOrig);

        sq.Rotate270();
        REQUIRE(sq == Grid<int>{{3, 6, 9}, {2, 5, 8}, {1, 4, 7}});

        // 1x1 and 0x0 edge cases
        Grid<int> one(1, 1, 42);
        one.Rotate90();
        one.Rotate270();
        one.Transpose();
        one.Rotate180();
        REQUIRE(one(0, 0) == 42);

        Grid<int> empty(0, 3);
        empty.Transpose();
        REQUIRE(empty.GetSize() == Size(3, 0));
        empty.Rotate90();
        REQUIRE(empty.GetSize() == Size(0, 3));
    }
}

TEST_CASE("GridSelection view, set operations, conversion, and Neighbors", "[Grid][GridView][GridSelection]") {
    using SelIt = GridSelection<int>::Iterator;
    using ConstSelIt = GridSelection<const int>::ConstIterator;
    static_assert(std::is_same_v<std::iterator_traits<SelIt>::iterator_category, std::random_access_iterator_tag>);
    static_assert(std::is_same_v<std::iterator_traits<ConstSelIt>::iterator_category, std::random_access_iterator_tag>);

    Grid<int> g(4, 3);
    for(int y = 0; y < 3; ++y) {
        for(int x = 0; x < 4; ++x) {
            g(x, y) = y * 10 + x;
        }
    }

    SECTION("Construction, random-access iteration, std::sort, Fill, Contains") {
        GridSelection<int> sel(g.GetView(), {{3, 2}, {0, 0}, {2, 1}});
        REQUIRE(sel.GetSize() == 3);
        REQUIRE(sel.GetCount() == 3);
        REQUIRE(sel.GetTotalSize() == 3);
        REQUIRE_FALSE(sel.IsEmpty());
        REQUIRE(sel.GetGridSize() == Size(4, 3));
        REQUIRE(sel.Contains(2, 1));
        REQUIRE_FALSE(sel.Contains(1, 1));
        REQUIRE(sel.GetPoint(0) == Point(3, 2));
        REQUIRE(sel[0] == 23);
        REQUIRE(sel[1] == 0);
        REQUIRE(sel[2] == 12);

        // Random-access sort only reorders values at the selected coordinates
        std::sort(sel.begin(), sel.end());
        REQUIRE(g(3, 2) == 0);
        REQUIRE(g(0, 0) == 12);
        REQUIRE(g(2, 1) == 23);
        REQUIRE(g(1, 1) == 11); // unselected untouched

        // Iterator position helpers and mutable->const conversion
        auto it = sel.begin() + 1;
        REQUIRE(it.GetPosition() == Point(0, 0));
        REQUIRE(it.GetX() == 0);
        REQUIRE(it.GetY() == 0);
        ConstSelIt cit = it;
        REQUIRE(*cit == 12);

        // Fill selected cells only
        sel.Fill(99);
        REQUIRE(g(3, 2) == 99);
        REQUIRE(g(0, 0) == 99);
        REQUIRE(g(2, 1) == 99);
        REQUIRE(g(1, 0) == 1);
    }

    SECTION("GridView to GridSelection conversion and ToSelection on slice and Image channel") {
        GridSelection<int> all = g.GetView(); // implicit conversion
        REQUIRE(all.GetSize() == 12);
        REQUIRE(all[0] == 0);
        REQUIRE(all[11] == 23);

        auto sliceSel = g.Slice(1, 1, 2, 2).ToSelection();
        REQUIRE(sliceSel.GetSize() == 4);
        sliceSel.Fill(-1);
        REQUIRE(g(1, 1) == -1);
        REQUIRE(g(2, 2) == -1);
        REQUIRE(g(0, 0) == 0);

        Image img(Size(3, 2), ColorMode::RGBA);
        img.Clear();
        img.GetGridView(2).ToSelection().Fill(123);
        REQUIRE(img(0, 0, 2) == 123);
        REQUIRE(img(2, 1, 2) == 123);
        REQUIRE(img(0, 0, 0) == 0);
    }

    SECTION("Union, Intersect, and Difference (small and large > 32 points)") {
        GridSelection<int> a(g.GetView(), {{0, 0}, {1, 0}, {2, 0}, {1, 0}}); // includes dup
        GridSelection<const int> b(g.GetView(), {{1, 0}, {3, 0}, {2, 0}});

        auto u = a | b;
        static_assert(std::is_same_v<decltype(u), GridSelection<const int>>);
        REQUIRE(u.GetPoints() == Points{{0, 0}, {1, 0}, {2, 0}, {3, 0}});

        auto inter = a & b;
        static_assert(std::is_same_v<decltype(inter), GridSelection<const int>>);
        REQUIRE(inter.GetPoints() == Points{{1, 0}, {2, 0}});

        auto diff = a - b;
        static_assert(std::is_same_v<decltype(diff), GridSelection<int>>);
        REQUIRE(diff.GetPoints() == Points{{0, 0}});

        // PointList copy construction, copy assignment, Duplicate, and non-member Translate with clipping
        GridSelection<int> copiedCtor(a);
        GridSelection<int> copiedAssign;
        copiedAssign = a;
        REQUIRE(copiedCtor.GetPoints().Points == a.GetPoints().Points);
        REQUIRE(copiedAssign.GetPoints().Points == a.GetPoints().Points);
        Translate(copiedCtor, 1, 0);
        REQUIRE(copiedCtor.GetPoints().Points != a.GetPoints().Points);

        auto copy = a.Duplicate();
        REQUIRE(copy.GetPoints().Points == a.GetPoints().Points);
        Translate(copy, 2, 1);
        // (0,0)->(2,1), (1,0)->(3,1), (2,0)->(4,1 out of bounds), (1,0)->(3,1)
        REQUIRE(copy.GetPoints() == Points{{2, 1}, {3, 1}, {3, 1}});
        Translate(copy, Point(-3, 0));
        // Only (3,1)->(0,1) remains inside [0,4) x [0,3)
        REQUIRE(copy.GetPoints() == Points{{0, 1}, {0, 1}});

        // Large selections (> 32 points)
        Grid<int> big(10, 10, 0);
        std::vector<Point> ptsA, ptsB;
        for(int i = 0; i < 60; ++i) {
            ptsA.push_back({i % 10, i / 10});
        }
        for(int i = 40; i < 90; ++i) {
            ptsB.push_back({i % 10, i / 10});
        }
        GridSelection<int> la(big.GetView(), std::move(ptsA));
        GridSelection<int> lb(big.GetView(), std::move(ptsB));
        REQUIRE(Union(la, lb).GetSize() == 90);
        REQUIRE(Intersect(la, lb).GetSize() == 20);
        REQUIRE(Difference(la, lb).GetSize() == 40);
    }

    SECTION("GridView Translate, Intersect, Difference, and Union") {
        Grid<int> mat(6, 5);
        for(int y = 0; y < 5; ++y) {
            for(int x = 0; x < 6; ++x) {
                mat(x, y) = y * 10 + x;
            }
        }

        // Translate
        auto s1 = mat.Slice(1, 1, 3, 2); // (1,1)..(3,2)
        auto s1Moved = Translate(s1, 1, 1); // (2,2)..(4,3)
        REQUIRE(s1Moved.GetSize() == Size(3, 2));
        REQUIRE(s1Moved(0, 0) == mat(2, 2));
        REQUIRE(s1Moved(2, 1) == mat(4, 3));
        auto s1Back = Translate(s1Moved, Point(-1, -1));
        REQUIRE(s1Back.GetData() == s1.GetData());

        // Intersect overlapping (mutable + mutable, mutable + const, symmetric)
        auto s2 = mat.Slice(2, 2, 3, 2); // (2,2)..(4,3)
        auto hit = Intersect(s1, s2);
        REQUIRE(hit.GetSize() == Size(2, 1));
        REQUIRE(hit(0, 0) == mat(2, 2));
        REQUIRE(hit(1, 0) == mat(3, 2));

        auto hitSym = Intersect(s2, static_cast<GridView<const int>>(s1));
        static_assert(std::is_same_v<decltype(hitSym), GridView<const int>>);
        REQUIRE(hitSym.GetSize() == Size(2, 1));
        REQUIRE(hitSym(0, 0) == mat(2, 2));

        // Intersect disjoint -> empty GridView
        auto sDisjoint = mat.Slice(4, 3, 2, 2);
        auto noHit = Intersect(mat.Slice(0, 0, 2, 2), sDisjoint);
        REQUIRE(noHit.GetTotalSize() == 0);

        // Intersect on transposed views
        auto t1 = mat.TransposedView().Slice(1, 1, 2, 3);
        auto t2 = mat.TransposedView().Slice(2, 2, 2, 3);
        auto tHit = Intersect(t1, t2);
        REQUIRE(tHit.GetSize() == Size(1, 2));
        REQUIRE(tHit(0, 0) == mat.TransposedView()(2, 2));
        REQUIRE(tHit(0, 1) == mat.TransposedView()(2, 3));

        // Intersect on different image channels -> empty (non-overlapping stride lattice)
        Image img(Size(4, 4), ColorMode::RGBA);
        REQUIRE(Intersect(img.GetGridView(0), img.GetGridView(1)).GetTotalSize() == 0);

        // Difference (partial overlap, full containment, disjoint)
        auto diff = Difference(s1, s2);
        REQUIRE(diff.GetSize() == 4); // 6 - 2
        int diffSum = 0;
        for(int v : diff) {
            diffSum += v;
        }
        REQUIRE(diffSum == mat(1, 1) + mat(2, 1) + mat(3, 1) + mat(1, 2));
        REQUIRE(Difference(s1, mat.GetView()).IsEmpty());
        REQUIRE(Difference(mat.Slice(0, 0, 2, 2), sDisjoint).GetSize() == 4);

        // Union (overlapping positive offset, negative offset, disjoint, empty, mutable+const)
        auto uPos = Union(s1, s2);
        REQUIRE(uPos.GetSize() == 10); // 6 + 6 - 2
        auto uNeg = Union(s2, static_cast<GridView<const int>>(s1));
        static_assert(std::is_same_v<decltype(uNeg), GridSelection<const int>>);
        REQUIRE(uNeg.GetSize() == 10);

        int uPosSum = 0, uNegSum = 0;
        for(int v : uPos) uPosSum += v;
        for(int v : uNeg) uNegSum += v;
        REQUIRE(uPosSum == uNegSum);

        // Disjoint union preserves both regions' exact cells
        auto dA = mat.Slice(0, 0, 2, 2);
        auto dB = mat.Slice(4, 3, 2, 2);
        auto uDisj = Union(dA, dB);
        REQUIRE(uDisj.GetSize() == 8);
        int expectedDisj = 0;
        for(int v : dA) expectedDisj += v;
        for(int v : dB) expectedDisj += v;
        int actualDisj = 0;
        for(int v : uDisj) actualDisj += v;
        REQUIRE(actualDisj == expectedDisj);

        // Empty union
        auto uEmpty = Union(GridView<int>{}, dA);
        REQUIRE(uEmpty.GetSize() == 4);

        // GridView::IsCompatible checks
        REQUIRE(s1.IsCompatible(s2));
        REQUIRE(s1.IsCompatible(static_cast<GridView<const int>>(s2)));
        REQUIRE(t1.IsCompatible(t2));
        REQUIRE_FALSE(s1.IsCompatible(t1)); // normal vs transposed (different stride)
        Grid<int> otherSameSize(6, 5);
        REQUIRE_FALSE(mat.GetView().IsCompatible(otherSameSize.GetView())); // different buffer, same size/stride
        Grid<int> otherWidth(4, 4);
        REQUIRE_FALSE(s1.IsCompatible(otherWidth.GetView())); // different grid width/stride
        Grid<float> floatGrid(6, 5);
        REQUIRE_FALSE(s1.IsCompatible(floatGrid.GetView())); // different element type
        REQUIRE(img.GetGridView(0).Slice(0, 0, 2, 2).IsCompatible(img.GetGridView(0).Slice(1, 1, 2, 2)));
        REQUIRE_FALSE(img.GetGridView(0).IsCompatible(img.GetGridView(1))); // different RGBA channel
        REQUIRE_FALSE(s1.IsCompatible(GridView<int>{})); // null view
        REQUIRE_FALSE(GridView<int>{}.IsCompatible(s1));

        // Origin & Bounds propagation across Slice, GetRow, GetColumn, Rows, Columns, TransposedView, Intersect
        REQUIRE(mat.GetView().GetOrigin() == Point(0, 0));
        REQUIRE(mat.GetView().GetBounds() == Bounds(0, 0, 6, 5));
        REQUIRE(s1.GetOrigin() == Point(1, 1));
        REQUIRE(s1.GetBounds() == Bounds(1, 1, 4, 3));
        REQUIRE(s1.Slice(1, 1, 2, 1).GetOrigin() == Point(2, 2));
        REQUIRE(s1.GetRow(1).GetOrigin() == Point(1, 2));
        REQUIRE(s1.GetColumn(2).GetOrigin() == Point(3, 1));
        REQUIRE(s1.Rows()[1].GetOrigin() == Point(1, 2));
        REQUIRE(s1.Columns()[2].GetOrigin() == Point(3, 1));
        REQUIRE(s1.TransposedView().GetOrigin() == Point(1, 1));
        REQUIRE(hit.GetOrigin() == Point(2, 2));
        REQUIRE(hit.GetBounds() == Bounds(2, 2, 4, 3));
        REQUIRE(mat.GetColumn(4).TransposedView().GetOrigin() == Point(0, 4));

        // Disjoint Union across wrapped coordinates (no wrap-around ambiguity with origin metadata)
        Grid<int> wide(10, 3);
        for(int y = 0; y < 3; ++y) {
            for(int x = 0; x < 10; ++x) {
                wide(x, y) = y * 10 + x;
            }
        }
        auto wA = wide.Slice(8, 0, 2, 2);
        auto wB = wide.Slice(1, 1, 2, 2);
        auto wU = Union(wA, wB);
        REQUIRE(wU.GetSize() == 8);
        int wExpected = 0, wActual = 0;
        for(int v : wA) wExpected += v;
        for(int v : wB) wExpected += v;
        for(int v : wU) wActual += v;
        REQUIRE(wActual == wExpected);

        // Clamped Translate with parent Grid and Size (sliding-window scan)
        auto win = mat.Slice(0, 0, 2, 2);
        const size_t initial = win.GetTotalSize();
        int fullSteps = 0;
        for(auto cur = win; cur.GetTotalSize() == initial; cur = Translate(cur, 1, 0, mat)) {
            ++fullSteps;
        }
        REQUIRE(fullSteps == 5); // x = 0, 1, 2, 3, 4

        int anySteps = 0;
        for(auto cur = win; cur.GetTotalSize() > 0; cur = Translate(cur, Point(1, 0), mat.GetSize())) {
            ++anySteps;
        }
        REQUIRE(anySteps == 6); // x = 0..4 full (2x2), x = 5 clipped (1x2)

        auto negClip = Translate(win, -1, -1, mat);
        REQUIRE(negClip.GetOrigin() == Point(0, 0));
        REQUIRE(negClip.GetSize() == Size(1, 1));
        REQUIRE(negClip(0, 0) == mat(0, 0));

        auto outClip = Translate(win, 10, 10, mat);
        REQUIRE(outClip.GetTotalSize() == 0);
    }

    SECTION("Neighbors (4-way and 8-way) at center, edge, corner, 1x1, and out-of-bounds") {
        auto n4 = g.Neighbors(1, 1, Connectivity::Four);
        REQUIRE(n4.GetPoints() == Points{{1, 0}, {0, 1}, {2, 1}, {1, 2}});

        auto n8 = g.Neighbors(Point(1, 1), Connectivity::Eight);
        REQUIRE(n8.GetPoints() == Points{
            {0, 0}, {1, 0}, {2, 0},
            {0, 1},         {2, 1},
            {0, 2}, {1, 2}, {2, 2}
        });

        REQUIRE(g.Neighbors(0, 0, Connectivity::Four).GetSize() == 2);
        REQUIRE(g.Neighbors(0, 0, Connectivity::Eight).GetSize() == 3);
        REQUIRE(g.Neighbors(1, 0, Connectivity::Four).GetSize() == 3);
        REQUIRE(g.Neighbors(1, 0, Connectivity::Eight).GetSize() == 5);
        REQUIRE(g.Neighbors(10, 10, Connectivity::Eight).IsEmpty());

        const Grid<int> &cg = g;
        auto cn4 = cg.Neighbors(0, 0);
        REQUIRE(cn4.GetPoints() == Points{{1, 0}, {0, 1}});

        // Mutating through Neighbors
        n4.Fill(55);
        REQUIRE(g(1, 0) == 55);
        REQUIRE(g(0, 1) == 55);
        REQUIRE(g(2, 1) == 55);
        REQUIRE(g(1, 2) == 55);
        REQUIRE(g(1, 1) == 11);

        // 1x1 grid has no neighbors
        Grid<int> one(1, 1, 7);
        REQUIRE(one.Neighbors(0, 0, Connectivity::Eight).IsEmpty());
    }
}

TEST_CASE("Grid algorithms: ForEach, FindRows/FindColumns, RandomFill, Shuffle", "[Grid][GridAlgorithms]") {
    SECTION("ForEach supports (T&), (x, y, T&), and (Point, T&) on Grid, Slice, and GridSelection") {
        Grid<int> g = {
            {1, 2, 3},
            {4, 5, 6}
        };

        int sum = 0;
        g.ForEach([&](int v) { sum += v; });
        REQUIRE(sum == 21);

        g.ForEach([](int x, int y, int &v) { v = x + y * 10; });
        REQUIRE(g(2, 1) == 12);

        g.Slice(1, 0, 2, 2).ForEach([](Point p, int &v) { v += p.X * 100 + p.Y * 1000; });
        REQUIRE(g(0, 0) == 0);
        REQUIRE(g(1, 0) == 1);
        REQUIRE(g(2, 0) == 102);
        REQUIRE(g(2, 1) == 1112);

        auto sel = g.Neighbors(1, 1);
        int selSum = 0;
        sel.ForEach([&](Point, int v) { selSum += v; });
        REQUIRE(selSum == g(1, 0) + g(0, 1) + g(2, 1));
    }

    SECTION("FindRows and FindColumns (view predicate, cell predicate, value match, All/Any/None)") {
        Grid<int> g = {
            {1, 1, 1},
            {0, 2, 0},
            {1, 0, 1},
            {0, 0, 0}
        };

        REQUIRE(g.FindRows(1, MatchMode::All).GetIndices() == std::vector<int>{0});
        REQUIRE(g.FindRows(1, MatchMode::Any).GetIndices() == std::vector<int>{0, 2});
        REQUIRE(g.FindRows(1, MatchMode::None).GetIndices() == std::vector<int>{1, 3});
        REQUIRE(g.FindRows([](int v) { return v == 0; }, MatchMode::All).GetIndices() == std::vector<int>{3});
        REQUIRE(g.FindRows([](GridView<const int> row) {
            int s = 0;
            for(int v : row) s += v;
            return s >= 2;
        }).GetIndices() == std::vector<int>{0, 1, 2});

        REQUIRE(g.FindColumns(0, MatchMode::Any).GetIndices() == std::vector<int>{0, 1, 2});
        REQUIRE(g.FindColumns([](int v) { return v == 2; }, MatchMode::Any).GetIndices() == std::vector<int>{1});
        REQUIRE(g.FindColumns([](int v) { return v == 2; }, MatchMode::None).GetIndices() == std::vector<int>{0, 2});
        REQUIRE(g.FindColumns([](GridView<const int> col) { return col(0, 0) == 1 && col(0, 2) == 1; }).GetIndices() == std::vector<int>{0, 2});
    }

    SECTION("RandomFill (generator, int, Byte, float, choices, GridSelection)") {
        std::mt19937 rng(12345);

        Grid<int> g(5, 4);
        int counter = 0;
        g.RandomFill([&]() { return ++counter; });
        REQUIRE(g(0, 0) == 1);
        REQUIRE(g(4, 3) == 20);

        g.RandomFill(10, 20, rng);
        for(int v : g.GetData()) {
            REQUIRE((v >= 10 && v <= 20));
        }

        // 1-byte integral type (MSVC-safe distribution widening)
        Grid<Gorgon::Byte> bg(4, 4);
        bg.RandomFill(Gorgon::Byte(5), Gorgon::Byte(15), rng);
        for(Gorgon::Byte v : bg.GetData()) {
            REQUIRE((v >= 5 && v <= 15));
        }

        Grid<float> fg(4, 4);
        fg.RandomFill(0.5f, 1.5f, rng);
        for(float v : fg.GetData()) {
            REQUIRE((v >= 0.5f && v <= 1.5f));
        }

        g.RandomFill({2, 4, 8}, rng);
        for(int v : g.GetData()) {
            REQUIRE((v == 2 || v == 4 || v == 8));
        }

        auto sel = g.Neighbors(2, 2, Connectivity::Eight);
        sel.RandomFill(100, 105, rng);
        for(int v : sel) {
            REQUIRE((v >= 100 && v <= 105));
        }
        REQUIRE(g(0, 0) < 100);
    }

    SECTION("Shuffle on Grid, Slice, Rows, Columns, and GridSelection") {
        std::mt19937 rng(42);

        Grid<int> g(4, 4);
        for(int y = 0; y < 4; ++y) {
            for(int x = 0; x < 4; ++x) {
                g(x, y) = y * 10 + x;
            }
        }

        // Shuffle Rows: every row must remain internally consistent (same tens digit, same x offsets)
        auto rows = g.Rows();
        rows.Shuffle(rng);
        for(int y = 0; y < 4; ++y) {
            const int base = g(0, y);
            REQUIRE(base % 10 == 0);
            for(int x = 1; x < 4; ++x) {
                REQUIRE(g(x, y) == base + x);
            }
        }

        // Shuffle Columns: every column must remain internally consistent (same ones digit)
        g.Columns().Shuffle(rng);
        for(int x = 0; x < 4; ++x) {
            const int unit = g(x, 0) % 10;
            for(int y = 1; y < 4; ++y) {
                REQUIRE(g(x, y) % 10 == unit);
            }
        }

        // Shuffle GridSelection: unselected cells untouched, multiset preserved
        GridSelection<int> sel(g.GetView(), {{0, 0}, {3, 0}, {0, 3}, {3, 3}});
        std::vector<int> before(sel.begin(), sel.end());
        const int untouched = g(1, 1);
        sel.Shuffle(rng);
        std::vector<int> after(sel.begin(), sel.end());
        std::sort(before.begin(), before.end());
        std::sort(after.begin(), after.end());
        REQUIRE(before == after);
        REQUIRE(g(1, 1) == untouched);

        // Shuffle entire grid preserves multiset
        std::vector<int> allBefore = g.GetData();
        Shuffle(g, rng);
        std::vector<int> allAfter = g.GetData();
        std::sort(allBefore.begin(), allBefore.end());
        std::sort(allAfter.begin(), allAfter.end());
        REQUIRE(allBefore == allAfter);
    }
}

TEST_CASE("Grid iterative FloodFind and FloodFill", "[Grid][GridSelection][GridAlgorithms]") {
    SECTION("FloodFind 4-way vs 8-way diagonal bridge and set ops") {
        Grid<int> g = {
            {1, 0, 0, 2},
            {0, 1, 2, 0},
            {0, 2, 1, 0},
            {2, 0, 0, 1}
        };

        auto f4 = g.FloodFind(0, 0, Connectivity::Four);
        REQUIRE(f4.GetSize() == 1);
        REQUIRE(f4.Contains(0, 0));

        auto f8 = g.FloodFind(Point(0, 0), Connectivity::Eight);
        REQUIRE(f8.GetSize() == 4);
        REQUIRE(f8.Contains(3, 3));

        // Predicate-based FloodFind (all values <= 1 from (0, 0))
        auto fp = g.FloodFind(0, 0, [](int v) { return v <= 1; }, Connectivity::Four);
        REQUIRE(fp.Contains(0, 0));
        REQUIRE(fp.Contains(1, 0));
        REQUIRE_FALSE(fp.Contains(3, 0));

        // Set ops between two FloodFind regions
        auto diff = fp - f4;
        REQUIRE(diff.GetSize() == fp.GetSize() - 1);
        REQUIRE_FALSE(diff.Contains(0, 0));

        // Out-of-bounds start returns empty selection
        REQUIRE(g.FloodFind(-1, 0).IsEmpty());
        REQUIRE(g.FloodFind(10, 10, Connectivity::Eight).IsEmpty());

        // Shuffling a FloodFind region leaves other cells untouched
        std::mt19937 rng(7);
        const int untouched = g(3, 0);
        fp.Shuffle(rng);
        REQUIRE(g(3, 0) == untouched);
    }

    SECTION("FloodFill 4-way, 8-way, same-color safety, predicate, slice containment, and 200x200") {
        Grid<int> g = {
            {1, 1, 0, 0},
            {1, 0, 1, 0},
            {0, 1, 1, 0},
            {0, 0, 0, 2}
        };

        // 4-way fills only top-left cluster of 3 ones
        size_t filled = g.FloodFill(0, 0, 9, Connectivity::Four);
        REQUIRE(filled == 3);
        REQUIRE(g(0, 0) == 9);
        REQUIRE(g(1, 0) == 9);
        REQUIRE(g(0, 1) == 9);
        REQUIRE(g(2, 1) == 1);

        // Same-color replacement terminates cleanly and reports region size
        size_t same = g.FloodFill(0, 0, 9, Connectivity::Four);
        REQUIRE(same == 3);

        // 8-way fills remaining ones across diagonal
        REQUIRE(g.FloodFill(2, 1, 7, Connectivity::Eight) == 3);
        REQUIRE(g(1, 2) == 7);

        // Predicate fill contained within slice
        Grid<int> big(5, 5, 0);
        size_t sliceFilled = big.Slice(1, 1, 3, 3).FloodFill(1, 1, 5, [](int v) { return v == 0; });
        REQUIRE(sliceFilled == 9);
        REQUIRE(big(0, 0) == 0);
        REQUIRE(big(4, 4) == 0);
        REQUIRE(big(2, 2) == 5);

        // Large 200x200 grid (iterative BFS avoids stack overflow)
        Grid<int> huge(200, 200, 1);
        REQUIRE(huge.FloodFill(100, 100, 2, Connectivity::Four) == 40000);
        REQUIRE(huge(0, 0) == 2);
        REQUIRE(huge(199, 199) == 2);
    }
}

TEST_CASE("Grid Shift, Rotate, and RemoveWithShift", "[Grid][GridView][GridAlgorithms]") {
    SECTION("ShiftUp, ShiftDown, ShiftLeft, ShiftRight (normal, negative, 0, >= dim, slice)") {
        Grid<int> g = {
            {1, 2, 3},
            {4, 5, 6},
            {7, 8, 9}
        };

        g.ShiftUp(1, 0);
        REQUIRE(g == Grid<int>{{4, 5, 6}, {7, 8, 9}, {0, 0, 0}});

        g.ShiftUp(-1, -1); // delegates to ShiftDown(1, -1)
        REQUIRE(g == Grid<int>{{-1, -1, -1}, {4, 5, 6}, {7, 8, 9}});

        g.ShiftLeft(2, 9);
        REQUIRE(g == Grid<int>{{-1, 9, 9}, {6, 9, 9}, {9, 9, 9}});

        g.ShiftRight(0, 5); // no-op
        REQUIRE(g(0, 1) == 6);

        g.ShiftRight(1, 3);
        REQUIRE(g == Grid<int>{{3, -1, 9}, {3, 6, 9}, {3, 9, 9}});

        g.ShiftDown(5, 7); // >= height fills whole grid
        REQUIRE(g == Grid<int>{{7, 7, 7}, {7, 7, 7}, {7, 7, 7}});

        // Shift inside a slice leaves outside untouched
        Grid<int> big(4, 4, 0);
        big(1, 1) = 1; big(2, 1) = 2;
        big(1, 2) = 3; big(2, 2) = 4;
        big.Slice(1, 1, 2, 2).ShiftRight(1, 9);
        REQUIRE(big(1, 1) == 9);
        REQUIRE(big(2, 1) == 1);
        REQUIRE(big(1, 2) == 9);
        REQUIRE(big(2, 2) == 3);
        REQUIRE(big(0, 1) == 0);
        REQUIRE(big(3, 1) == 0);
    }

    SECTION("RotateUp, RotateDown, RotateLeft, RotateRight (wrap, negative, > dim, slice)") {
        Grid<int> g = {
            {1, 2, 3},
            {4, 5, 6},
            {7, 8, 9}
        };

        g.RotateUp(1);
        REQUIRE(g == Grid<int>{{4, 5, 6}, {7, 8, 9}, {1, 2, 3}});

        g.RotateDown(4); // 4 % 3 == 1
        REQUIRE(g == Grid<int>{{1, 2, 3}, {4, 5, 6}, {7, 8, 9}});

        g.RotateLeft(2);
        REQUIRE(g == Grid<int>{{3, 1, 2}, {6, 4, 5}, {9, 7, 8}});

        g.RotateRight(-1); // delegates to RotateLeft(1)
        REQUIRE(g == Grid<int>{{1, 2, 3}, {4, 5, 6}, {7, 8, 9}});

        // Slice rotate
        g.Slice(0, 0, 2, 2).RotateLeft(1);
        REQUIRE(g == Grid<int>{{2, 1, 3}, {5, 4, 6}, {7, 8, 9}});
    }

    SECTION("RemoveRowWithShift, RemoveColumnWithShift, and Tetris multi-line clear") {
        Grid<int> board = {
            {0, 1, 0},
            {9, 9, 9},
            {2, 0, 3},
            {8, 8, 8}
        };

        auto fullRows = board.FindRows([](int v) { return v != 0; }, MatchMode::All);
        REQUIRE(fullRows.GetIndices() == std::vector<int>{1, 3});
        board.RemoveRowsWithShift(fullRows, ShiftDirection::Down, 0);
        REQUIRE(board == Grid<int>{
            {0, 0, 0},
            {0, 0, 0},
            {0, 1, 0},
            {2, 0, 3}
        });

        board.RemoveRowWithShift(2, ShiftDirection::Up, 7);
        REQUIRE(board == Grid<int>{
            {0, 0, 0},
            {0, 0, 0},
            {2, 0, 3},
            {7, 7, 7}
        });

        Grid<int> cols = {
            {1, 2, 3, 4},
            {5, 6, 7, 8}
        };
        cols.RemoveColumnWithShift(1, ShiftDirection::Left, 0);
        REQUIRE(cols == Grid<int>{
            {1, 3, 4, 0},
            {5, 7, 8, 0}
        });
        cols.RemoveColumnsWithShift({0, 2}, ShiftDirection::Right, 9);
        REQUIRE(cols == Grid<int>{
            {9, 9, 3, 0},
            {9, 9, 7, 0}
        });
    }

    SECTION("RemoveWithShift with FloodFind selection, predicate, and value (all 4 directions)") {
        // Match-3 gravity collapse (Down)
        Grid<int> m = {
            {1, 2, 3},
            {4, 2, 2},
            {5, 6, 7}
        };
        auto cluster = m.FloodFind(1, 0, Connectivity::Four);
        REQUIRE(cluster.GetSize() == 3);
        size_t removed = m.RemoveWithShift(cluster, ShiftDirection::Down, 0);
        REQUIRE(removed == 3);
        REQUIRE(m == Grid<int>{
            {1, 0, 0},
            {4, 0, 3},
            {5, 6, 7}
        });

        // Up direction with predicate
        Grid<int> u = {
            {1, 0, 3},
            {4, 5, 0},
            {7, 8, 9}
        };
        REQUIRE(u.RemoveWithShift([](int v) { return v == 0; }, ShiftDirection::Up, -1) == 2);
        REQUIRE(u == Grid<int>{
            {1, 5, 3},
            {4, 8, 9},
            {7, -1, -1}
        });

        // Left direction with value
        Grid<int> l = {
            {1, 9, 2, 9},
            {3, 4, 9, 5}
        };
        REQUIRE(l.RemoveWithShift(9, ShiftDirection::Left, 0) == 3);
        REQUIRE(l == Grid<int>{
            {1, 2, 0, 0},
            {3, 4, 5, 0}
        });

        // Right direction with value
        Grid<int> r = {
            {1, 9, 2, 9},
            {3, 4, 9, 5}
        };
        REQUIRE(r.RemoveWithShift(9, ShiftDirection::Right, 0) == 3);
        REQUIRE(r == Grid<int>{
            {0, 0, 1, 2},
            {0, 3, 4, 5}
        });
    }
}

namespace {
    struct TestTile {
        int id = 0;
        int x = -1;
        int y = -1;

        bool operator==(const TestTile &o) const {
            return id == o.id && x == o.x && y == o.y;
        }
    };

    inline bool operator==(const TestTile &t, int id) {
        return t.id == id;
    }

    inline bool operator==(int id, const TestTile &t) {
        return t.id == id;
    }
}

TEST_CASE("Grid::TransposedView and cross-type operations", "[Grid][GridView]") {
    SECTION("Grid::TransposedView mutable and const") {
        Grid<int> rect = {
            {1, 2, 3},
            {4, 5, 6}
        };

        auto tv = rect.TransposedView();
        REQUIRE(tv.GetSize() == Size(2, 3));
        REQUIRE(tv == Grid<int>{{1, 4}, {2, 5}, {3, 6}});

        tv(1, 2) = 99;
        REQUIRE(rect(2, 1) == 99);

        const Grid<int> &crect = rect;
        auto ctv = crect.TransposedView();
        REQUIRE(ctv.GetSize() == Size(2, 3));
        REQUIRE(ctv(1, 2) == 99);

        rect.Transpose();
        Grid<int> expected = {{1, 4}, {2, 5}, {3, 99}};
        REQUIRE(rect == expected);
    }

    SECTION("Heterogeneous equality and inequality operators") {
        Grid<int> gi = {{1, 2}, {3, 4}};
        Grid<short> gs = {{1, 2}, {3, 4}};
        Grid<short> gsDiff = {{1, 2}, {3, 5}};
        Grid<double> gd = {{1.0, 2.0}, {3.0, 4.0}};

        REQUIRE(gi == gs);
        REQUIRE_FALSE(gi != gs);
        REQUIRE(gi != gsDiff);
        REQUIRE(gi == gs.GetView());
        REQUIRE(gs.GetView() == gi);
        REQUIRE(gi.GetView() == gd.GetView());
        REQUIRE(gi.GetView() != gsDiff.GetView());
        REQUIRE(static_cast<GridView<const int>>(gi.GetView()) == gd.GetView());

        // Symmetric cross-type comparison with custom struct
        Grid<TestTile> tiles = {
            {TestTile{1, 0, 0}, TestTile{2, 1, 0}},
            {TestTile{3, 0, 1}, TestTile{4, 1, 1}}
        };
        REQUIRE(tiles == gi);
        REQUIRE(gi == tiles);
        REQUIRE(tiles == gi.GetView());
        REQUIRE(gi.GetView() == tiles);
    }

    SECTION("Cross-type CopyFrom (direct assignable and converters)") {
        Grid<uint8_t> srcBytes = {
            {1, 2, 3},
            {4, 5, 6}
        };
        Grid<int> dst(4, 3, 0);

        // Direct assignable from Grid (contiguous & offset)
        dst.CopyFrom(srcBytes);
        REQUIRE(dst(0, 0) == 1);
        REQUIRE(dst(2, 1) == 6);
        REQUIRE(dst(3, 0) == 0);

        // Direct assignable from strided slice with offset
        dst.Fill(0);
        dst.CopyFrom(srcBytes.Slice(1, 0, 2, 2), 1, 1);
        REQUIRE(dst(1, 1) == 2);
        REQUIRE(dst(2, 2) == 6);
        REQUIRE(dst(0, 0) == 0);

        // Direct assignable into GridView from Grid
        dst.Fill(0);
        dst.Slice(1, 0, 3, 2).CopyFrom(srcBytes);
        REQUIRE(dst(1, 0) == 1);
        REQUIRE(dst(3, 1) == 6);

        // Converter taking (const O_&) at (0, 0)
        Grid<TestTile> tileGrid(3, 2);
        tileGrid.CopyFrom(srcBytes, [](uint8_t id) { return TestTile{id * 10, 0, 0}; });
        REQUIRE(tileGrid(2, 1) == TestTile{60, 0, 0});

        // Converter taking (Point srcPos, const O_&) with Point destination
        Grid<TestTile> offsetTiles(4, 3);
        offsetTiles.CopyFrom(srcBytes, Point(1, 1), [](Point p, uint8_t id) {
            return TestTile{id, p.X, p.Y};
        });
        REQUIRE(offsetTiles(1, 1) == TestTile{1, 0, 0});
        REQUIRE(offsetTiles(3, 2) == TestTile{6, 2, 1});
        REQUIRE(offsetTiles(0, 0) == TestTile{0, -1, -1});

        // Converter taking (int x, int y, const O_&) with (x, y) destination and clipping
        offsetTiles.Fill(TestTile{0, -1, -1});
        offsetTiles.CopyFrom(srcBytes.GetView(), -1, -1, [](int x, int y, uint8_t id) {
            return TestTile{id, x, y};
        });
        REQUIRE(offsetTiles(0, 0) == TestTile{5, 1, 1});
        REQUIRE(offsetTiles(1, 0) == TestTile{6, 2, 1});
        REQUIRE(offsetTiles(2, 0) == TestTile{0, -1, -1});

        // Overlapping same-type CopyFrom with converter
        Grid<int> self = {
            {1, 2, 3},
            {4, 5, 6},
            {7, 8, 9}
        };
        self.CopyFrom(self.Slice(0, 0, 2, 2), 1, 1, [](int v) { return v * 10; });
        REQUIRE(self(1, 1) == 10);
        REQUIRE(self(2, 1) == 20);
        REQUIRE(self(1, 2) == 40);
        REQUIRE(self(2, 2) == 50);
    }

    SECTION("Cross-type Assign (direct, self-aliasing slice, and converter)") {
        Grid<short> src = {
            {1, 2, 3},
            {4, 5, 6}
        };
        Grid<int> dst;
        dst.Assign(src);
        REQUIRE(dst.GetSize() == Size(3, 2));
        REQUIRE(dst == src);

        dst.Assign(src.TransposedView());
        REQUIRE(dst.GetSize() == Size(2, 3));
        REQUIRE(dst == Grid<int>{{1, 4}, {2, 5}, {3, 6}});

        // Self-aliasing slice Assign
        Grid<int> self = {
            {1, 2, 3},
            {4, 5, 6},
            {7, 8, 9}
        };
        self.Assign(self.Slice(0, 1, 3, 2));
        REQUIRE(self.GetSize() == Size(3, 2));
        REQUIRE(self == Grid<int>{{4, 5, 6}, {7, 8, 9}});

        // Converter Assign from Grid and GridView
        Grid<TestTile> tiles;
        tiles.Assign(src, [](Point p, short id) { return TestTile{id, p.X, p.Y}; });
        REQUIRE(tiles.GetSize() == Size(3, 2));
        REQUIRE(tiles(2, 1) == TestTile{6, 2, 1});

        tiles.Assign(src.GetView(), [](short id) { return TestTile{id + 100, 0, 0}; });
        REQUIRE(tiles(0, 0) == TestTile{101, 0, 0});
    }

    SECTION("Cross-type ToGrid on Grid and GridView") {
        Grid<int> src = {
            {1, 2, 3},
            {4, 5, 6}
        };

        auto asFloat = src.ToGrid<float>();
        REQUIRE(asFloat.GetSize() == Size(3, 2));
        REQUIRE(asFloat(2, 1) == 6.0f);

        auto tvFloat = src.TransposedView().ToGrid<float>();
        REQUIRE(tvFloat.GetSize() == Size(2, 3));
        REQUIRE(tvFloat(1, 2) == 6.0f);

        auto deduced = src.ToGrid([](int v) { return double(v) * 0.5; });
        static_assert(std::is_same_v<decltype(deduced), Grid<double>>);
        REQUIRE(deduced(1, 1) == 2.5);

        auto explicitTiles = src.Slice(1, 0, 2, 2).ToGrid<TestTile>([](Point p, int id) {
            return TestTile{id, p.X, p.Y};
        });
        REQUIRE(explicitTiles.GetSize() == Size(2, 2));
        REQUIRE(explicitTiles(0, 0) == TestTile{2, 0, 0});
        REQUIRE(explicitTiles(1, 1) == TestTile{6, 1, 1});
    }
}

TEST_CASE("RowSelection and ColumnSelection", "[Grid][GridSelection][GridAlgorithms]") {
    using RowSelIt = RowSelection<int>::Iterator;
    using ColSelIt = ColumnSelection<int>::Iterator;
    static_assert(std::is_same_v<std::iterator_traits<RowSelIt>::iterator_category, std::random_access_iterator_tag>);
    static_assert(std::is_same_v<std::iterator_traits<ColSelIt>::iterator_category, std::random_access_iterator_tag>);

    SECTION("RowSelection Tetris workflow: FindRows, GetTotalSize, Fill, RemoveRowsWithShift") {
        Grid<int> board = {
            {0, 1, 0},
            {9, 9, 9},
            {2, 0, 3},
            {8, 8, 8}
        };

        auto found = board.FindRows([](int v) { return v != 0; }, MatchMode::All);
        REQUIRE(found.GetCount() == 2);
        REQUIRE(found.GetTotalSize() == 6);
        REQUIRE(found.Contains(1));
        REQUIRE(found.Contains(3));
        REQUIRE_FALSE(found.Contains(2));

        size_t score = 0;
        score += found.GetTotalSize();
        found.Fill(0);
        REQUIRE(score == 6);
        REQUIRE(board(1, 1) == 0);
        REQUIRE(board(2, 3) == 0);
        REQUIRE(board(0, 2) == 2);

        board.RemoveRowsWithShift(found, ShiftDirection::Down, -1);
        REQUIRE(board == Grid<int>{
            {-1, -1, -1},
            {-1, -1, -1},
            {0, 1, 0},
            {2, 0, 3}
        });
    }

    SECTION("RowSelection iteration, ForEach, RandomFill, Shuffle, set ops, Translate, and GridSelection conversion") {
        Grid<int> g = {
            {10, 11, 12},
            {20, 21, 22},
            {30, 31, 32},
            {40, 41, 42}
        };

        RowSelection<int> rA(g.GetView(), {0, 2});
        RowSelection<const int> rB(g.GetView(), {2, 3});

        // Iteration and origin preservation
        std::vector<int> firstCells;
        for(auto row : rA) {
            firstCells.push_back(row(0, 0));
        }
        REQUIRE(firstCells == std::vector<int>{10, 30});
        REQUIRE(rA[1].GetOrigin() == Point(0, 2));

        // Convert to GridSelection (explicit and implicit)
        GridSelection<int> gs = rA;
        REQUIRE(gs.GetSize() == 6);
        REQUIRE(gs.Contains(2, 0));
        REQUIRE(gs.Contains(1, 2));
        REQUIRE_FALSE(gs.Contains(0, 1));
        GridSelection<const int> cgs = rB.ToSelection();
        REQUIRE(cgs.GetSize() == 6);

        // Set ops
        auto rU = rA | rB;
        static_assert(std::is_same_v<decltype(rU), RowSelection<const int>>);
        REQUIRE(rU.GetIndices() == std::vector<int>{0, 2, 3});
        REQUIRE((rA & rB).GetIndices() == std::vector<int>{2});
        REQUIRE((rA - rB).GetIndices() == std::vector<int>{0});

        // Translate with clipping
        RowSelection<int> rCopy = rA;
        Translate(rCopy, 2); // {0, 2} -> {2, 4 (clipped)}
        REQUIRE(rCopy.GetIndices() == std::vector<int>{2});

        // ForEach, RandomFill, Shuffle
        int sum = 0;
        rA.ForEach([&](int v) { sum += v; });
        REQUIRE(sum == (10 + 11 + 12 + 30 + 31 + 32));

        std::mt19937 rng(99);
        rA.Shuffle(rng);
        REQUIRE((g(0, 0) == 10 || g(0, 0) == 30));
        REQUIRE(g(0, 1) == 20); // unselected row untouched

        rA.RandomFill({7, 8}, rng);
        for(auto row : rA) {
            for(int v : row) {
                REQUIRE((v == 7 || v == 8));
            }
        }
        REQUIRE(g(0, 1) == 20);
    }

    SECTION("ColumnSelection ops, RemoveColumnsWithShift, RemoveWithShift, and GridSelection conversion") {
        Grid<int> g = {
            {1, 2, 3, 4},
            {5, 6, 7, 8},
            {9, 10, 11, 12}
        };

        auto cols = g.FindColumns([](GridView<const int> c) { return c(0, 0) % 2 == 0; }); // cols 1, 3
        REQUIRE(cols.GetIndices() == std::vector<int>{1, 3});
        REQUIRE(cols.GetCount() == 2);
        REQUIRE(cols.GetTotalSize() == 6);
        REQUIRE(cols[0].GetOrigin() == Point(1, 0));

        // Conversion to GridSelection
        auto gs = cols.ToGridSelection();
        REQUIRE(gs.GetSize() == 6);
        REQUIRE(gs.Contains(1, 2));
        REQUIRE(gs.Contains(3, 0));
        REQUIRE_FALSE(gs.Contains(0, 0));

        // Set ops and Translate
        ColumnSelection<int> cOther(g.GetView(), {0, 1});
        REQUIRE(Union(cols, cOther).GetIndices() == std::vector<int>{1, 3, 0});
        REQUIRE(Intersect(cols, cOther).GetIndices() == std::vector<int>{1});
        REQUIRE(Difference(cols, cOther).GetIndices() == std::vector<int>{3});
        Translate(cOther, -1); // {0, 1} -> {-1 (clipped), 0}
        REQUIRE(cOther.GetIndices() == std::vector<int>{0});

        // Fill & RemoveColumnsWithShift
        cols.Fill(0);
        REQUIRE(g(1, 1) == 0);
        REQUIRE(g(3, 2) == 0);
        REQUIRE(g(0, 0) == 1);

        g.RemoveColumnsWithShift(cols, ShiftDirection::Left, -1);
        REQUIRE(g == Grid<int>{
            {1, 3, -1, -1},
            {5, 7, -1, -1},
            {9, 11, -1, -1}
        });

        // RemoveWithShift accepting RowSelection directly
        Grid<int> r = {
            {1, 2},
            {9, 9},
            {3, 4}
        };
        auto matchRows = r.FindRows(9, MatchMode::All);
        REQUIRE(r.RemoveWithShift(matchRows, ShiftDirection::Down, 0) == 2);
        REQUIRE(r == Grid<int>{
            {0, 0},
            {1, 2},
            {3, 4}
        });
    }
}

TEST_CASE("Grid element-wise arithmetic operators", "[Grid][GridView][GridAlgorithms]") {
    SECTION("Binary Grid/GridView ops and cross-type results") {
        Grid<int> a = {
            {1, 2, 3},
            {4, 5, 6}
        };
        Grid<int> b = {
            {10, 20, 30},
            {40, 50, 60}
        };
        Grid<float> f = {
            {0.5f, 1.5f, 2.5f},
            {3.5f, 4.5f, 5.5f}
        };

        REQUIRE((a + b) == Grid<int>{{11, 22, 33}, {44, 55, 66}});
        REQUIRE((b - a) == Grid<int>{{9, 18, 27}, {36, 45, 54}});
        REQUIRE((a * b) == Grid<int>{{10, 40, 90}, {160, 250, 360}});
        REQUIRE((b / a) == Grid<int>{{10, 10, 10}, {10, 10, 10}});
        REQUIRE((b % Grid<int>{{3, 3, 3}, {3, 3, 3}}) == Grid<int>{{1, 2, 0}, {1, 2, 0}});

        // Grid + GridView, GridView + Grid, GridView + GridView
        auto sliceA = a.Slice(1, 0, 2, 2); // {{2,3},{5,6}}
        auto sliceB = b.Slice(0, 0, 2, 2); // {{10,20},{40,50}}
        REQUIRE((sliceA + sliceB) == Grid<int>{{12, 23}, {45, 56}});
        REQUIRE((sliceA + sliceB.ToGrid()) == Grid<int>{{12, 23}, {45, 56}});
        REQUIRE((sliceA.ToGrid() + sliceB) == Grid<int>{{12, 23}, {45, 56}});

        // Cross-type result deduction
        auto mixed = a + f;
        static_assert(std::is_same_v<decltype(mixed), Grid<float>>);
        REQUIRE(mixed(0, 0) == 1.5f);
        REQUIRE(mixed(2, 1) == 11.5f);

        // Transposed/strided views
        Grid<int> sq = {{1, 2}, {3, 4}};
        REQUIRE((sq + sq.TransposedView()) == Grid<int>{{2, 5}, {5, 8}});
    }

    SECTION("Scalar left/right and unary operators") {
        Grid<int> g = {{1, 2}, {3, 4}};

        REQUIRE((g + 5) == Grid<int>{{6, 7}, {8, 9}});
        REQUIRE((5 + g) == Grid<int>{{6, 7}, {8, 9}});
        REQUIRE((10 - g) == Grid<int>{{9, 8}, {7, 6}});
        REQUIRE((g * 3) == Grid<int>{{3, 6}, {9, 12}});
        REQUIRE((3 * g) == Grid<int>{{3, 6}, {9, 12}});
        REQUIRE((12 / g) == Grid<int>{{12, 6}, {4, 3}});
        REQUIRE((g % 3) == Grid<int>{{1, 2}, {0, 1}});

        auto scaled = g * 0.5f;
        static_assert(std::is_same_v<decltype(scaled), Grid<float>>);
        REQUIRE(scaled(1, 1) == 2.0f);

        // Unary + and -
        REQUIRE((+g) == g);
        REQUIRE((-g) == Grid<int>{{-1, -2}, {-3, -4}});
        REQUIRE((-g.GetRow(1)) == Grid<int>{{-3, -4}});
    }

    SECTION("Compound assignment on Grid, GridView, selections, and overlapping self-ops") {
        Grid<int> g = {{1, 2, 3}, {4, 5, 6}};
        g += 10;
        REQUIRE(g == Grid<int>{{11, 12, 13}, {14, 15, 16}});
        g -= 10;
        REQUIRE(g == Grid<int>{{1, 2, 3}, {4, 5, 6}});
        g *= 2;
        REQUIRE(g == Grid<int>{{2, 4, 6}, {8, 10, 12}});
        g /= 2;
        REQUIRE(g == Grid<int>{{1, 2, 3}, {4, 5, 6}});
        g %= 4;
        REQUIRE(g == Grid<int>{{1, 2, 3}, {0, 1, 2}});

        // Rvalue slice compound assignment
        g.Slice(1, 0, 2, 2) += 10;
        REQUIRE(g == Grid<int>{{1, 12, 13}, {0, 11, 12}});

        // GridSelection, RowSelection, ColumnSelection scalar compound assignment
        g.Neighbors(0, 0) += 100;
        REQUIRE(g(1, 0) == 112);
        REQUIRE(g(0, 1) == 100);
        REQUIRE(g(0, 0) == 1);

        auto rows = g.FindRows(1, MatchMode::Any); // row 0 only
        rows += 1;
        REQUIRE(g(0, 0) == 2);
        REQUIRE(g(0, 1) == 100);

        auto cols = g.FindColumns([](GridView<const int> c) { return c(0, 0) == 2; }); // col 0
        cols *= 2;
        REQUIRE(g(0, 0) == 4);
        REQUIRE(g(0, 1) == 200);
        REQUIRE(g(1, 0) == 113);

        // Overlapping self-ops: identical, transposed, and shifted slice
        Grid<int> sq = {{1, 2}, {3, 4}};
        sq += sq;
        REQUIRE(sq == Grid<int>{{2, 4}, {6, 8}});

        sq += sq.TransposedView();
        REQUIRE(sq == Grid<int>{{4, 10}, {10, 16}});

        Grid<int> shift = {{1, 2, 3}, {4, 5, 6}};
        shift.Slice(1, 0, 2, 2) += shift.Slice(0, 0, 2, 2);
        REQUIRE(shift == Grid<int>{{1, 3, 5}, {4, 9, 11}});
    }

    SECTION("Non-numeric types and SFINAE checks") {
        Grid<Point> pts = {{Point(1, 2), Point(3, 4)}};
        pts += Point(10, 20);
        REQUIRE(pts(0, 0) == Point(11, 22));
        REQUIRE((pts + Point(-1, -2))(1, 0) == Point(12, 22));

        Grid<std::string> strs = {{"a", "b"}};
        REQUIRE((strs + std::string("!")) == Grid<std::string>{{"a!", "b!"}});

        static_assert(Gorgon::Containers::internal::HasAdd<std::string, std::string>::value);
        static_assert(!Gorgon::Containers::internal::HasSub<std::string, std::string>::value);
        static_assert(!Gorgon::Containers::internal::HasMul<std::string, std::string>::value);
    }

#if !defined(NDEBUG) && defined(TEST)
    SECTION("Debug ASSERT triggers on dimension mismatch") {
        Grid<int> a(2, 2, 1);
        Grid<int> b(3, 2, 1);
        REQUIRE_THROWS_AS(a + b, Gorgon::Utils::AssertationException);
        REQUIRE_THROWS_AS(a += b, Gorgon::Utils::AssertationException);
    }
#endif
}

namespace {
    struct DungeonTraits : GridTraits<int, DungeonTraits> {
        static constexpr Connectivity DefaultConnectivity = Connectivity::Eight;
        static int EmptyValue() { return -99; }
        static bool IsWalkable(int cell) { return cell == 0 || cell > 0; }
        static bool IsOpaque(int cell) { return cell == -2; }
    };
}

TEST_CASE("GridTraits, custom traits propagation, Clear, and default connectivity", "[Grid][GridTraits]") {
    SECTION("Default GridTraits<int> semantics and Clear") {
        using DefaultTraits = GridTraits<int>;
        static_assert(std::is_same_v<DefaultTraits::ValueType, int>);
        static_assert(DefaultTraits::DefaultConnectivity == Connectivity::Four);
        REQUIRE(DefaultTraits::EmptyValue() == 0);
        REQUIRE(DefaultTraits::IsEmpty(0));
        REQUIRE(!DefaultTraits::IsEmpty(5));
        REQUIRE(DefaultTraits::IsWalkable(0));
        REQUIRE(!DefaultTraits::IsWalkable(5));
        REQUIRE(DefaultTraits::MoveCost(0) == 1.0f);
        REQUIRE(!DefaultTraits::IsOpaque(0));
        REQUIRE(DefaultTraits::IsOpaque(5));

        Grid<int> g = {{1, 2}, {3, 4}};
        static_assert(std::is_same_v<decltype(g)::Traits, GridTraits<int>>);
        REQUIRE(g.Get(-1, -1) == 0);

        g.Clear();
        REQUIRE(g == Grid<int>{{0, 0}, {0, 0}});
    }

    SECTION("Custom DungeonTraits defaults on Grid") {
        Grid<int, DungeonTraits> dungeon(3, 3);
        static_assert(std::is_same_v<decltype(dungeon)::Traits, DungeonTraits>);
        for(int v : dungeon) {
            REQUIRE(v == -99);
        }

        // Semantic helpers
        REQUIRE(DungeonTraits::IsEmpty(-99));
        REQUIRE(!DungeonTraits::IsEmpty(0));
        REQUIRE(DungeonTraits::IsWalkable(0));
        REQUIRE(DungeonTraits::IsWalkable(3));
        REQUIRE(!DungeonTraits::IsWalkable(-2));
        REQUIRE(DungeonTraits::IsOpaque(-2));
        REQUIRE(!DungeonTraits::IsOpaque(0));

        // Get defaults to EmptyValue()
        REQUIRE(dungeon.Get(-1, 0) == -99);
        REQUIRE(dungeon.Get(Point{10, 10}) == -99);
        REQUIRE(dungeon.GetView().Get(-1, 0) == -99);

        // Resize / Recreate / ResizeCanvas default to EmptyValue()
        dungeon.Resize(4, 3);
        REQUIRE(dungeon(3, 0) == -99);
        dungeon.ResizeCanvas(5, 4, 1, 1);
        REQUIRE(dungeon(0, 0) == -99);
        REQUIRE(dungeon(4, 3) == -99);
        dungeon.Recreate(3, 3);
        for(int v : dungeon) {
            REQUIRE(v == -99);
        }
    }

    SECTION("Clear across all 5 grid-like types") {
        Grid<int, DungeonTraits> dungeon = {
            {1, 2, 3},
            {4, 5, 6},
            {7, 8, 9}
        };

        auto sel = dungeon.Neighbors(1, 1, Connectivity::Four);
        sel.Clear();
        REQUIRE(dungeon(1, 0) == -99);
        REQUIRE(dungeon(0, 1) == -99);
        REQUIRE(dungeon(2, 1) == -99);
        REQUIRE(dungeon(1, 2) == -99);
        REQUIRE(dungeon(1, 1) == 5);

        auto rows = dungeon.FindRows(5, MatchMode::Any);
        static_assert(std::is_same_v<decltype(rows)::Traits, DungeonTraits>);
        rows.Clear();
        REQUIRE(dungeon(0, 1) == -99);
        REQUIRE(dungeon(1, 1) == -99);
        REQUIRE(dungeon(2, 1) == -99);
        REQUIRE(dungeon(0, 0) == 1);

        auto cols = dungeon.FindColumns(7, MatchMode::Any);
        static_assert(std::is_same_v<decltype(cols)::Traits, DungeonTraits>);
        cols.Clear();
        REQUIRE(dungeon(0, 0) == -99);
        REQUIRE(dungeon(0, 2) == -99);
        REQUIRE(dungeon(2, 2) == 9);

        auto sub = dungeon.Slice(1, 0, 2, 1);
        static_assert(std::is_same_v<decltype(sub)::Traits, DungeonTraits>);
        sub.Clear();
        REQUIRE(dungeon(1, 0) == -99);
        REQUIRE(dungeon(2, 0) == -99);
        REQUIRE(dungeon(2, 2) == 9);

        dungeon.Clear();
        for(int v : dungeon) {
            REQUIRE(v == -99);
        }
    }

    SECTION("Default connectivity (Eight) in Neighbors, FloodFind, FloodFill") {
        Grid<int, DungeonTraits> map = {
            {1, 0, 0},
            {0, 1, 0},
            {0, 0, 1}
        };

        // Center has 8 neighbors by default (DungeonTraits::DefaultConnectivity == Eight)
        auto nb = map.Neighbors(1, 1);
        static_assert(std::is_same_v<decltype(nb)::Traits, DungeonTraits>);
        REQUIRE(nb.GetCount() == 8);
        REQUIRE(map.GetView().Neighbors(1, 1).GetCount() == 8);
        // Explicit override to Four still works
        REQUIRE(map.Neighbors(1, 1, Connectivity::Four).GetCount() == 4);

        // Diagonal 1s connect under default Eight connectivity
        auto found = map.FloodFind(0, 0);
        static_assert(std::is_same_v<decltype(found)::Traits, DungeonTraits>);
        REQUIRE(found.GetCount() == 3);
        REQUIRE(map.FloodFind(0, 0, Connectivity::Four).GetCount() == 1);

        size_t filled = map.FloodFill(0, 0, 7);
        REQUIRE(filled == 3);
        REQUIRE(map(0, 0) == 7);
        REQUIRE(map(1, 1) == 7);
        REQUIRE(map(2, 2) == 7);
        REQUIRE(map(1, 0) == 0);
    }

    SECTION("Shift and RemoveWithShift default fillValue uses EmptyValue()") {
        Grid<int, DungeonTraits> g = {
            {1, 2, 3},
            {4, 5, 6},
            {7, 8, 9}
        };
        g.ShiftUp(1);
        REQUIRE(g == Grid<int>{{4, 5, 6}, {7, 8, 9}, {-99, -99, -99}});

        g.RemoveRowWithShift(1, ShiftDirection::Down);
        REQUIRE(g == Grid<int>{{-99, -99, -99}, {4, 5, 6}, {-99, -99, -99}});

        g.RemoveColumnWithShift(0, ShiftDirection::Left);
        REQUIRE(g(2, 1) == -99);
        REQUIRE(g(0, 1) == 5);
        REQUIRE(g(1, 1) == 6);
    }

    SECTION("Traits propagation, plain GridView conversion, and arithmetic traits preservation") {
        Grid<int, DungeonTraits> dungeon = {
            {1, 2},
            {3, 4}
        };

        auto v = dungeon.GetView();
        auto sv = dungeon.Slice(0, 0, 2, 1);
        auto sel = dungeon.Neighbors(0, 0);
        auto rows = dungeon.FindRows(1, MatchMode::Any);
        auto cols = dungeon.FindColumns(2, MatchMode::Any);
        auto copy = dungeon.ToGrid();
        auto viewCopy = v.ToGrid();

        static_assert(std::is_same_v<decltype(v)::Traits, DungeonTraits>);
        static_assert(std::is_same_v<decltype(sv)::Traits, DungeonTraits>);
        static_assert(std::is_same_v<decltype(sel)::Traits, DungeonTraits>);
        static_assert(std::is_same_v<decltype(rows)::Traits, DungeonTraits>);
        static_assert(std::is_same_v<decltype(cols)::Traits, DungeonTraits>);
        static_assert(std::is_same_v<decltype(copy)::Traits, DungeonTraits>);
        static_assert(std::is_same_v<decltype(viewCopy)::Traits, DungeonTraits>);

        // Implicit conversion of custom-traits GridView to plain GridView<const int>
        auto sumPlain = [](GridView<const int> plain) {
            int s = 0;
            for(int x : plain) s += x;
            return s;
        };
        REQUIRE(sumPlain(v) == 10);
        REQUIRE(sumPlain(static_cast<const decltype(dungeon) &>(dungeon).GetView()) == 10);
        static_assert(std::is_convertible_v<GridView<int, DungeonTraits>, GridView<int>>);
        static_assert(std::is_convertible_v<GridView<int, DungeonTraits>, GridView<const int>>);
        static_assert(std::is_convertible_v<const GridView<int, DungeonTraits>, GridView<const int>>);
        static_assert(std::is_convertible_v<GridView<const int, DungeonTraits>, GridView<const int>>);

        // Arithmetic preserves traits when result type matches A_
        auto plusOne = dungeon + 1;
        static_assert(std::is_same_v<decltype(plusOne)::Traits, DungeonTraits>);
        REQUIRE(plusOne == Grid<int>{{2, 3}, {4, 5}});

        auto plusDouble = dungeon + 0.5;
        static_assert(std::is_same_v<decltype(plusDouble)::Traits, GridTraits<double>>);
        REQUIRE(plusDouble(0, 0) == 1.5);

        // Cross-traits comparison and CopyFrom
        Grid<int> plain = {{2, 3}, {4, 5}};
        REQUIRE(plusOne == plain);
        REQUIRE(dungeon != plain);
    }
}

namespace {
    struct HexPointyOddTraits : GridTraits<int, HexPointyOddTraits> {
        static constexpr Connectivity DefaultConnectivity = Connectivity::HexPointyOdd;
    };

    struct HexFlatEvenTraits : GridTraits<int, HexFlatEvenTraits> {
        static constexpr Connectivity DefaultConnectivity = Connectivity::HexFlatEven;
    };
}


TEST_CASE("Hexagonal 6-neighborhood connectivity (Pointy/Flat, Odd/Even, Slice origin, FloodFind/FloodFill, Traits)",
          "[Grid][GridView][GridSelection][Hex]") {
    SECTION("Enum aliases and IsHexConnectivity") {
        static_assert(Connectivity::HexPointy == Connectivity::HexPointyOdd);
        static_assert(Connectivity::HexFlat == Connectivity::HexFlatOdd);
        static_assert(!IsHexConnectivity(Connectivity::Four));
        static_assert(!IsHexConnectivity(Connectivity::Eight));
        static_assert(IsHexConnectivity(Connectivity::HexPointyOdd));
        static_assert(IsHexConnectivity(Connectivity::HexPointyEven));
        static_assert(IsHexConnectivity(Connectivity::HexFlatOdd));
        static_assert(IsHexConnectivity(Connectivity::HexFlatEven));
    }

    SECTION("Exact row-major neighbors for all 4 hex modes, clipping, and const overload") {
        Grid<int> g(5, 5, 0);
        const Grid<int> &cg = g;

        // Pointy-top odd-r
        REQUIRE(g.Neighbors(2, 2, Connectivity::HexPointyOdd).GetPoints() == Points{
            {1, 1}, {2, 1},
            {1, 2}, {3, 2},
            {1, 3}, {2, 3}
        });
        REQUIRE(cg.Neighbors(2, 1, Connectivity::HexPointyOdd).GetPoints() == Points{
            {2, 0}, {3, 0},
            {1, 1}, {3, 1},
            {2, 2}, {3, 2}
        });

        // Pointy-top even-r
        REQUIRE(g.Neighbors(2, 2, Connectivity::HexPointyEven).GetPoints() == Points{
            {2, 1}, {3, 1},
            {1, 2}, {3, 2},
            {2, 3}, {3, 3}
        });
        REQUIRE(cg.Neighbors(2, 1, Connectivity::HexPointyEven).GetPoints() == Points{
            {1, 0}, {2, 0},
            {1, 1}, {3, 1},
            {1, 2}, {2, 2}
        });

        // Flat-top odd-q
        REQUIRE(g.Neighbors(2, 2, Connectivity::HexFlatOdd).GetPoints() == Points{
            {1, 1}, {2, 1}, {3, 1},
            {1, 2},         {3, 2},
                    {2, 3}
        });
        REQUIRE(cg.Neighbors(1, 2, Connectivity::HexFlatOdd).GetPoints() == Points{
                    {1, 1},
            {0, 2},         {2, 2},
            {0, 3}, {1, 3}, {2, 3}
        });

        // Flat-top even-q
        REQUIRE(g.Neighbors(2, 2, Connectivity::HexFlatEven).GetPoints() == Points{
                    {2, 1},
            {1, 2},         {3, 2},
            {1, 3}, {2, 3}, {3, 3}
        });
        REQUIRE(cg.Neighbors(1, 2, Connectivity::HexFlatEven).GetPoints() == Points{
            {0, 1}, {1, 1}, {2, 1},
            {0, 2},         {2, 2},
                    {1, 3}
        });

        // Corner/edge clipping and out-of-bounds
        REQUIRE(g.Neighbors(0, 0, Connectivity::HexPointyOdd).GetPoints() == Points{{1, 0}, {0, 1}});
        REQUIRE(g.Neighbors(0, 0, Connectivity::HexPointyEven).GetPoints() == Points{{1, 0}, {0, 1}, {1, 1}});
        REQUIRE(g.Neighbors(0, 0, Connectivity::HexFlatOdd).GetPoints() == Points{{1, 0}, {0, 1}});
        REQUIRE(g.Neighbors(0, 0, Connectivity::HexFlatEven).GetPoints() == Points{{1, 0}, {0, 1}, {1, 1}});
        REQUIRE(g.Neighbors(10, 10, Connectivity::HexPointyOdd).IsEmpty());
    }

    SECTION("Bidirectional adjacency symmetry across all 4 hex modes") {
        Grid<int> g(6, 6, 0);
        const Connectivity modes[] = {
            Connectivity::HexPointyOdd,
            Connectivity::HexPointyEven,
            Connectivity::HexFlatOdd,
            Connectivity::HexFlatEven
        };

        for(auto mode : modes) {
            for(int y = 0; y < g.GetHeight(); ++y) {
                for(int x = 0; x < g.GetWidth(); ++x) {
                    const Point a{x, y};
                    auto na = g.Neighbors(a, mode);
                    REQUIRE(na.GetCount() <= 6);
                    REQUIRE_FALSE(na.Contains(a));
                    for(const Point &b : na.GetPoints()) {
                        REQUIRE(g.Neighbors(b, mode).Contains(a));
                    }
                }
            }
        }
    }

    SECTION("Transpose duality between pointy and flat layouts") {
        Grid<int> g(6, 5, 0);
        auto tv = g.TransposedView();
        auto checkDuality = [](auto viewA, auto viewB, Connectivity modeA, Connectivity modeB) {
            for(int y = 0; y < viewA.GetHeight(); ++y) {
                for(int x = 0; x < viewA.GetWidth(); ++x) {
                    auto nbA = viewA.Neighbors(x, y, modeA);
                    auto nbB = viewB.Neighbors(y, x, modeB);
                    REQUIRE(nbA.GetCount() == nbB.GetCount());
                    for(const Point &p : nbA.GetPoints()) {
                        REQUIRE(nbB.Contains(p.Y, p.X));
                    }
                }
            }
        };

        checkDuality(g.GetView(), tv, Connectivity::HexPointyOdd, Connectivity::HexFlatOdd);
        checkDuality(g.GetView(), tv, Connectivity::HexPointyEven, Connectivity::HexFlatEven);

        // Sliced view transposed duality (odd origin)
        auto sub = g.Slice(1, 1, 4, 3);
        checkDuality(sub, sub.TransposedView(), Connectivity::HexPointyOdd, Connectivity::HexFlatOdd);
        checkDuality(sub, sub.TransposedView(), Connectivity::HexPointyEven, Connectivity::HexFlatEven);
    }

    SECTION("Slice preserves parent-grid hex parity for Neighbors and FloodFind") {
        Grid<int> g(6, 6, 0);
        auto sub = g.Slice(1, 1, 4, 4);
        const Point origin = sub.GetOrigin();
        REQUIRE(origin == Point(1, 1));

        const Connectivity modes[] = {
            Connectivity::HexPointyOdd,
            Connectivity::HexPointyEven,
            Connectivity::HexFlatOdd,
            Connectivity::HexFlatEven
        };

        for(auto mode : modes) {
            for(int y = 0; y < sub.GetHeight(); ++y) {
                for(int x = 0; x < sub.GetWidth(); ++x) {
                    const Point local{x, y};
                    const Point parent{x + origin.X, y + origin.Y};

                    auto subNb = sub.Neighbors(local, mode);
                    auto parentNb = g.Neighbors(parent, mode);

                    std::vector<Point> expected;
                    for(const Point &pp : parentNb.GetPoints()) {
                        const Point lp{pp.X - origin.X, pp.Y - origin.Y};
                        if(sub.IsInside(lp)) {
                            expected.push_back(pp);
                        }
                    }

                    std::vector<Point> actual;
                    for(const Point &lp : subNb.GetPoints()) {
                        actual.push_back({lp.X + origin.X, lp.Y + origin.Y});
                    }
                    REQUIRE(actual == expected);
                }
            }
        }

        // FloodFind inside odd-origin slice follows parent parity, not 0-based local parity
        g(2, 1) = 1; // local (1, 0) -> parent Y=1 (odd)
        g(2, 2) = 1; // local (1, 1) -> parent Y=2 (even)
        g(3, 3) = 1; // local (2, 2) -> parent Y=3 (odd)
        REQUIRE(sub.FloodFind(1, 0, Connectivity::HexPointyOdd).GetCount() == 2);
        REQUIRE(sub.FloodFind(1, 0, Connectivity::HexPointyEven).GetCount() == 3);
    }

    SECTION("FloodFind and FloodFill along hex diagonal chains") {
        // Pointy-odd chain: (1,0) -> (1,1) -> (2,2) -> (2,3)
        Grid<int> pointy = {
            {0, 1, 0, 0},
            {0, 1, 0, 0},
            {0, 0, 1, 0},
            {0, 0, 1, 0}
        };
        REQUIRE(pointy.FloodFind(1, 0, Connectivity::HexPointyOdd).GetCount() == 4);
        REQUIRE(pointy.FloodFind(1, 0, Connectivity::HexPointyEven).GetCount() == 2);
        REQUIRE(pointy.FloodFind(1, 0, Connectivity::Four).GetCount() == 2);
        REQUIRE(pointy.FloodFind(1, 0, [](int v) { return v == 1; }, Connectivity::HexPointyOdd).GetCount() == 4);

        REQUIRE(pointy.FloodFill(1, 0, 9, Connectivity::HexPointyOdd) == 4);
        REQUIRE(pointy(1, 0) == 9);
        REQUIRE(pointy(2, 3) == 9);

        // Pointy-even chain: (0,0) -> (1,1) -> (1,2) -> (2,3)
        Grid<int> pointyEven = {
            {1, 0, 0, 0},
            {0, 1, 0, 0},
            {0, 1, 0, 0},
            {0, 0, 1, 0}
        };
        REQUIRE(pointyEven.FloodFind(0, 0, Connectivity::HexPointyEven).GetCount() == 4);
        REQUIRE(pointyEven.FloodFind(0, 0, Connectivity::HexPointyOdd).GetCount() == 1);

        // Flat-odd chain: (0,1) -> (1,1) -> (2,2) -> (3,2)
        Grid<int> flat = {
            {0, 0, 0, 0},
            {1, 1, 0, 0},
            {0, 0, 1, 1},
            {0, 0, 0, 0}
        };
        REQUIRE(flat.FloodFind(0, 1, Connectivity::HexFlatOdd).GetCount() == 4);
        REQUIRE(flat.FloodFind(0, 1, Connectivity::HexFlatEven).GetCount() == 2);
        REQUIRE(flat.FloodFind(0, 1, Connectivity::Four).GetCount() == 2);
        REQUIRE(flat.FloodFill(0, 1, 7, Connectivity::HexFlatOdd) == 4);
        REQUIRE(flat(3, 2) == 7);
    }

    SECTION("Custom GridTraits with default hex connectivity") {
        Grid<int, HexPointyOddTraits> pointyMap = {
            {0, 1, 0, 0},
            {0, 1, 0, 0},
            {0, 0, 1, 0},
            {0, 0, 1, 0}
        };
        REQUIRE(pointyMap.Neighbors(2, 2).GetCount() == 6);
        REQUIRE(pointyMap.FloodFind(1, 0).GetCount() == 4);
        REQUIRE(pointyMap.FloodFill(1, 0, 5) == 4);
        REQUIRE(pointyMap(2, 3) == 5);

        Grid<int, HexFlatEvenTraits> flatMap = {
            {1, 0, 0, 0},
            {0, 1, 0, 0},
            {0, 1, 1, 0},
            {0, 0, 0, 0}
        };
        // Flat-even chain: (0,0) [X=0 shifted down] -> (1,1) -> (1,2) -> (2,2)
        REQUIRE(flatMap.Neighbors(2, 1).GetCount() == 6);
        REQUIRE(flatMap.FloodFind(0, 0).GetCount() == 4);
        REQUIRE(flatMap.FloodFill(0, 0, 8) == 4);
        REQUIRE(flatMap(2, 2) == 8);
    }
}

namespace {
    int NextMonsterId() {
        static int id = 100;
        return ++id;
    }

    int MakeEmptySentinel() {
        return -99;
    }

    struct FilterDungeonTraits : GridTraits<int, FilterDungeonTraits> {
        static int EmptyValue() { return -99; }
    };
}

TEST_CASE("Grid filtering, KeepEmpty/KeepNotEmpty, Remove*, FilterRandomly, and Generate",
          "[Grid][GridSelection][GridAlgorithms]") {
    SECTION("Grid and GridView Filter, KeepEmpty, KeepNotEmpty, and const overloads") {
        Grid<int, FilterDungeonTraits> map = {
            {-99,   1, -99},
            {  2, -99,   3},
            {-99,   4, -99}
        };
        const auto &cmap = map;

        REQUIRE(map.KeepEmpty().GetCount() == 5);
        REQUIRE(cmap.KeepEmpty().GetCount() == 5);
        REQUIRE(map.KeepNotEmpty().GetCount() == 4);
        REQUIRE(cmap.KeepNotEmpty().GetCount() == 4);

        auto gtTwo = map.Filter([](int v) { return v > 2; });
        REQUIRE(gtTwo.GetPoints() == Points{{2, 1}, {1, 2}});

        auto topHalf = map.Filter([](Point p, int v) { return p.Y == 0 && v != -99; });
        REQUIRE(topHalf.GetPoints() == Points{{1, 0}});

        auto exactOne = cmap.Filter(1);
        REQUIRE(exactOne.GetPoints() == Points{{1, 0}});

        auto sliceEmpty = map.Slice(0, 0, 2, 2).KeepEmpty();
        REQUIRE(sliceEmpty.GetPoints() == Points{{0, 0}, {1, 1}});
    }

    SECTION("GridSelection lvalue and rvalue chaining: Filter, Remove, Keep*, Remove*, FilterRandomly") {
        Grid<int> g = {
            {0, 1, 2, 0},
            {3, 0, 0, 4},
            {0, 5, 6, 0}
        };

        // Lvalue filtering returns a copy without mutating the source selection
        auto sel = g.GetView().ToSelection();
        auto nonEmpty = sel.RemoveEmpty();
        REQUIRE(sel.GetCount() == 12); // original untouched
        REQUIRE(nonEmpty.GetCount() == 6);

        // Const lvalue filtering also works
        const auto &cSel = sel;
        REQUIRE(cSel.RemoveEmpty().GetCount() == 6);

        // Explicit self-assignment and chaining
        sel = sel.RemoveEmpty().Remove([](int v) { return v > 4; });
        REQUIRE(sel.GetPoints() == Points{{1, 0}, {2, 0}, {0, 1}, {3, 1}});

        sel = sel.Filter([](Point p, int) { return p.Y == 0; });
        REQUIRE(sel.GetPoints() == Points{{1, 0}, {2, 0}});

        sel = sel.Remove(2);
        REQUIRE(sel.GetPoints() == Points{{1, 0}});

        // Rvalue chaining with KeepNotEmpty / RemoveNotEmpty / KeepEmpty
        auto onlyZeros = g.GetView().ToSelection().RemoveNotEmpty();
        REQUIRE(onlyZeros.GetCount() == 6);
        auto stillZeros = std::move(onlyZeros).KeepEmpty();
        REQUIRE(stillZeros.GetCount() == 6);
        REQUIRE(std::move(stillZeros).KeepNotEmpty().IsEmpty());

        // FilterRandomly(ratio) boundary and seeded checks
        std::mt19937 rng(42);
        REQUIRE(g.KeepEmpty().FilterRandomly(0.0, rng).IsEmpty());
        REQUIRE(g.KeepEmpty().FilterRandomly(-0.5, rng).IsEmpty());
        REQUIRE(g.KeepEmpty().FilterRandomly(1.0, rng).GetCount() == 6);
        REQUIRE(g.KeepEmpty().FilterRandomly(2.5, rng).GetCount() == 6);

        auto ratioSel = g.GetView().ToSelection().FilterRandomly(0.5, rng);
        REQUIRE(ratioSel.GetCount() > 0);
        REQUIRE(ratioSel.GetCount() < 12);

        // FilterRandomly(count) boundary, uniqueness, and order preservation
        REQUIRE(g.KeepEmpty().FilterRandomly(0, rng).IsEmpty());
        REQUIRE(g.KeepEmpty().FilterRandomly(-3, rng).IsEmpty());
        REQUIRE(g.KeepEmpty().FilterRandomly(100, rng).GetCount() == 6);

        auto countSel = g.KeepEmpty().FilterRandomly(2, rng);
        REQUIRE(countSel.GetCount() == 2);
        REQUIRE(countSel.GetPoint(0) != countSel.GetPoint(1));
        REQUIRE(g.KeepEmpty().Contains(countSel.GetPoint(0)));
        REQUIRE(g.KeepEmpty().Contains(countSel.GetPoint(1)));
        // Order preserved in row-major order
        const Point p0 = countSel.GetPoint(0);
        const Point p1 = countSel.GetPoint(1);
        REQUIRE((p0.Y < p1.Y || (p0.Y == p1.Y && p0.X < p1.X)));
    }

    SECTION("RowRange, ColumnRange, RowSelection, and ColumnSelection filtering") {
        Grid<int> g = {
            {0, 0, 0},
            {1, 0, 2},
            {0, 0, 0},
            {3, 4, 5}
        };

        // RowRange returns RowSelection (identical to FindRows)
        auto emptyRows = g.Rows().KeepEmpty();
        REQUIRE(emptyRows.GetIndices() == std::vector<int>{0, 2});
        REQUIRE(g.Rows().Filter([](int v) { return v == 0; }, MatchMode::All).GetIndices() == std::vector<int>{0, 2});

        auto nonEmptyRows = g.Rows().KeepNotEmpty();
        REQUIRE(nonEmptyRows.GetIndices() == std::vector<int>{1, 3});

        // RowSelection chaining: Remove, Filter, Keep*, Remove*, FilterRandomly
        auto fullRows = g.Rows().KeepNotEmpty().Filter([](int v) { return v > 0; }, MatchMode::All);
        REQUIRE(fullRows.GetIndices() == std::vector<int>{3});

        auto rmRows = g.Rows().Filter([](GridView<const int>) { return true; }).RemoveEmpty();
        REQUIRE(rmRows.GetIndices() == std::vector<int>{1, 3});
        auto partialRows = rmRows.RemoveNotEmpty(MatchMode::All);
        REQUIRE(rmRows.GetIndices() == std::vector<int>{1, 3}); // original untouched
        REQUIRE(partialRows.GetIndices() == std::vector<int>{1});
        rmRows = rmRows.RemoveNotEmpty(MatchMode::All);
        REQUIRE(rmRows.GetIndices() == std::vector<int>{1});

        std::mt19937 rng(7);
        REQUIRE(g.Rows().FilterRandomly(2, rng).GetCount() == 2);
        REQUIRE(g.Rows().FilterRandomly(0.0, rng).IsEmpty());
        REQUIRE(g.Rows().FilterRandomly(1.0, rng).GetCount() == 4);

        // ColumnRange and ColumnSelection
        Grid<int> cg = {
            {0, 1, 0, 4},
            {0, 0, 0, 5}
        };
        REQUIRE(cg.Columns().KeepEmpty().GetIndices() == std::vector<int>{0, 2});
        REQUIRE(cg.Columns().KeepNotEmpty().GetIndices() == std::vector<int>{1, 3});
        REQUIRE(cg.Columns().KeepNotEmpty().Remove(5, MatchMode::Any).GetIndices() == std::vector<int>{1});
        REQUIRE(cg.Columns().FilterRandomly(2, rng).GetCount() == 2);
        REQUIRE(cg.Columns().Filter([](GridView<const int>) { return true; }).RemoveEmpty().GetIndices() == std::vector<int>{1, 3});
    }

    SECTION("Generate on Grid, GridView, GridSelection, RowSelection, ColumnSelection") {
        Grid<int> g(3, 3, 0);
        g.Generate(&MakeEmptySentinel);
        for(int v : g) { REQUIRE(v == -99); }

        g.Slice(1, 0, 2, 2).Generate([](Point p) { return p.X * 10 + p.Y; });
        REQUIRE(g(1, 0) == 0);
        REQUIRE(g(2, 0) == 10);
        REQUIRE(g(1, 1) == 1);
        REQUIRE(g(2, 1) == 11);

        g.Rows().Filter([](GridView<const int> r) { return r.GetOrigin().Y == 2; }).Generate([](int x, int y) { return x + y; });
        REQUIRE(g(0, 2) == 2);
        REQUIRE(g(1, 2) == 3);
        REQUIRE(g(2, 2) == 4);

        g.Columns().Filter([](GridView<const int> c) { return c.GetOrigin().X == 0; }).Generate([]() { return 77; });
        REQUIRE(g(0, 0) == 77);
        REQUIRE(g(0, 1) == 77);
        REQUIRE(g(0, 2) == 77);
    }

    SECTION("Real-world chaining workflows") {
        constexpr int POTION_TILE = 42;
        Grid<int> map(5, 5, 0);
        std::mt19937 rng(123);

        // Place exactly 2 potions on empty tiles
        map.KeepEmpty().FilterRandomly(2, rng).Fill(POTION_TILE);
        REQUIRE(map.Filter(POTION_TILE).GetCount() == 2);

        // Spawn monsters on empty tiles outside player's immediate neighbors
        const Point player{2, 2};
        auto spawned = Difference(map.KeepEmpty(), map.Neighbors(player, Connectivity::Eight));
        spawned = spawned.Remove([&](Point p, int) { return p == player; });
        const size_t beforeCount = spawned.GetCount();
        REQUIRE(beforeCount == 25 - 2 - 9);

        auto chosen = spawned.FilterRandomly(0.5, rng);
        REQUIRE(spawned.GetCount() == beforeCount); // original untouched
        chosen.Generate(&NextMonsterId);
        int monsterCount = 0;
        for(int v : map) {
            if(v >= 100) { ++monsterCount; }
        }
        REQUIRE(monsterCount == static_cast<int>(chosen.GetCount()));
    }
}

TEST_CASE("GridView and Selection rebinding (On / Rebind)", "[Grid][GridView][GridSelection][Rebind]") {
    SECTION("GridView::On preserves slice origin across types and constness") {
        Grid<int> map = {
            { 1,  2,  3,  4},
            { 5,  6,  7,  8},
            { 9, 10, 11, 12}
        };
        Grid<float> overlay(4, 3, 0.0f);
        const Grid<uint8_t> mask = {
            {0, 1, 1, 0},
            {0, 1, 1, 0},
            {0, 0, 0, 0}
        };

        auto sub = map.Slice(1, 0, 2, 2);
        auto ovSub = sub.On(overlay);
        REQUIRE(ovSub.GetOrigin() == Point(1, 0));
        REQUIRE(ovSub.GetSize() == Size(2, 2));
        ovSub.Fill(2.5f);
        REQUIRE(overlay(1, 0) == 2.5f);
        REQUIRE(overlay(2, 1) == 2.5f);
        REQUIRE(overlay(0, 0) == 0.0f);
        REQUIRE(overlay(3, 2) == 0.0f);

        auto mSub = sub.On(mask);
        REQUIRE(mSub.GetOrigin() == Point(1, 0));
        for(uint8_t v : mSub) { REQUIRE(v == 1); }

        // On onto GridView directly
        auto ovSub2 = sub.On(overlay.GetView());
        REQUIRE(ovSub2(0, 0) == 2.5f);

        // In-place Rebind mutates *this (returns void)
        Grid<int> other(4, 3, 0);
        sub.Rebind(other);
        sub.Fill(77);
        REQUIRE(other(1, 0) == 77);
        REQUIRE(other(2, 1) == 77);
        REQUIRE(map(1, 0) == 2); // original grid untouched

        // Const GridView can Rebind onto both mutable and const Grids of same value type
        GridView<const int> cSub = map.Slice(1, 0, 2, 2);
        const Grid<int> &cOther = other;
        cSub.Rebind(cOther);
        REQUIRE(cSub(0, 0) == 77);
        cSub.Rebind(map);
        REQUIRE(cSub(0, 0) == 2);
    }

    SECTION("GridSelection::On cross-type lvalue copy, rvalue move, and chaining") {
        constexpr int PREVIEW_TILE = 99;
        Grid<int> map = {
            {1, 0, 0, 1},
            {0, 0, 1, 0},
            {0, 1, 0, 0}
        };
        Grid<int> blueprint(4, 3, 0);
        Grid<uint8_t> fogOfWar(4, 3, 0);
        std::mt19937 rng(7);

        // Rvalue chain into another Grid of same type
        map.KeepEmpty().FilterRandomly(3, rng).On(blueprint).Fill(PREVIEW_TILE);
        REQUIRE(blueprint.Filter(PREVIEW_TILE).GetCount() == 3);
        REQUIRE(map.Filter(PREVIEW_TILE).GetCount() == 0);

        // Lvalue copy into a different element type (int -> uint8_t)
        auto sel = map.Filter(1);
        auto fogSel = sel.On(fogOfWar);
        fogSel.Fill(1);
        REQUIRE(sel.GetCount() == 4); // original preserved
        REQUIRE(fogOfWar.Filter(uint8_t(1)).GetCount() == 4);
        REQUIRE(fogOfWar(0, 0) == 1);
        REQUIRE(fogOfWar(2, 1) == 1);

        // On onto const Grid
        const Grid<uint8_t> &cFog = fogOfWar;
        auto constSel = sel.On(cFog);
        for(uint8_t v : constSel) { REQUIRE(v == 1); }

        // In-place Rebind mutates *this without changing coordinates (returns void)
        Grid<int> dest(4, 3, 0);
        sel.Rebind(dest);
        sel.Fill(42);
        REQUIRE(dest(0, 0) == 42);
        REQUIRE(dest(2, 1) == 42);
        REQUIRE(map(0, 0) == 1); // original grid untouched

        // Const GridSelection can Rebind onto const Grid
        GridSelection<const int> cSel = map.Filter(1);
        const Grid<int> &cDest = dest;
        cSel.Rebind(cDest);
        for(int v : cSel) { REQUIRE(v == 42); }
    }

    SECTION("RowSelection and ColumnSelection On / Rebind") {
        Grid<int> map = {
            {0, 0, 0, 0},
            {1, 2, 3, 4},
            {0, 0, 0, 0}
        };
        Grid<float> target(6, 3, 0.0f); // different width, same height allowed for RowSelection
        auto emptyRows = map.Rows().KeepEmpty();
        emptyRows.On(target).Fill(1.5f);
        REQUIRE(target(5, 0) == 1.5f);
        REQUIRE(target(0, 1) == 0.0f);
        REQUIRE(target(5, 2) == 1.5f);

        Grid<float> colTarget(4, 5, 0.0f); // same width, different height allowed for ColumnSelection
        map.Columns().Filter(2, MatchMode::Any).On(colTarget).Fill(3.0f);
        REQUIRE(colTarget(1, 0) == 3.0f);
        REQUIRE(colTarget(1, 4) == 3.0f);
        REQUIRE(colTarget(0, 0) == 0.0f);

        // In-place Rebind on RowSelection and ColumnSelection (returns void)
        Grid<int> rowDest(6, 3, 0);
        emptyRows.Rebind(rowDest);
        emptyRows.Fill(7);
        REQUIRE(rowDest(5, 0) == 7);
        REQUIRE(rowDest(0, 1) == 0);
        REQUIRE(map(0, 0) == 0);

        auto cols = map.Columns().Filter(2, MatchMode::Any);
        Grid<int> colDest(4, 5, 0);
        cols.Rebind(colDest);
        cols.Fill(9);
        REQUIRE(colDest(1, 0) == 9);
        REQUIRE(colDest(1, 4) == 9);
        REQUIRE(map(1, 1) == 2);
    }

#if !defined(NDEBUG) && defined(TEST)
    SECTION("Debug ASSERT triggers on incompatible target dimensions") {
        Grid<int> a(4, 3, 1);
        Grid<int> small(2, 2, 0);
        auto sel = a.Filter(1);
        REQUIRE_THROWS_AS(sel.On(small), Gorgon::Utils::AssertationException);
        REQUIRE_THROWS_AS(a.GetView().On(small), Gorgon::Utils::AssertationException);
        REQUIRE_THROWS_AS(a.Rows().KeepNotEmpty().On(small), Gorgon::Utils::AssertationException);
        REQUIRE_THROWS_AS(a.Columns().KeepNotEmpty().On(small), Gorgon::Utils::AssertationException);
    }
#endif
}

TEST_CASE("DistanceMetric and Circle selection", "[Grid][GridView][GridSelection][Circle]") {
    SECTION("All square metrics, includeOrigin, radius edge cases, and clipping") {
        Grid<int> g(7, 7, 0);
        const Point c{3, 3};

        // Euclidean radius 2: 1 + 4 + 4 + 4 = 13 cells
        REQUIRE(g.Circle(c, 2.0f, DistanceMetric::Euclidean, true).GetCount() == 13);
        REQUIRE(g.Circle(c, 2.0f, DistanceMetric::Euclidean, false).GetCount() == 12);

        // Manhattan radius 2: 1 + 4 + 8 = 13 cells
        REQUIRE(g.Circle(c, 2.0f, DistanceMetric::Manhattan, true).GetCount() == 13);
        REQUIRE_FALSE(g.Circle(c, 1.0f, DistanceMetric::Manhattan).Contains(2, 2));
        REQUIRE(g.Circle(c, 1.0f, DistanceMetric::Manhattan).GetCount() == 5);

        // Chebyshev radius 2: 5x5 = 25 cells
        REQUIRE(g.Circle(c, 2.0f, DistanceMetric::Chebyshev, true).GetCount() == 25);
        REQUIRE(g.Circle(c, 1.0f, DistanceMetric::Chebyshev, false).GetCount() == 8);

        // Octile radius 1.5: 3x3 (diagonals are sqrt(2) ~= 1.414 <= 1.5)
        REQUIRE(g.Circle(c, 1.5f, DistanceMetric::Octile, true).GetCount() == 9);
        // Octile radius 1.2: excludes diagonals (sqrt(2) > 1.2)
        REQUIRE(g.Circle(c, 1.2f, DistanceMetric::Octile, true).GetCount() == 5);

        // Walking maps Four->Manhattan, Eight->Octile
        REQUIRE(g.Circle(c, 1.5f, DistanceMetric::Walking, true, Connectivity::Four).GetCount() == 5);
        REQUIRE(g.Circle(c, 1.5f, DistanceMetric::Walking, true, Connectivity::Eight).GetCount() == 9);

        // Radius 0 and negative radius
        REQUIRE(g.Circle(c, 0.0f).GetPoints() == Points{c});
        REQUIRE(g.Circle(c, 0.0f, DistanceMetric::Euclidean, false).IsEmpty());
        REQUIRE(g.Circle(c, -1.0f).IsEmpty());

        // Corner clipping
        REQUIRE(g.Circle(0, 0, 1.0f, DistanceMetric::Manhattan).GetCount() == 3);
        REQUIRE(g.Circle(0, 0, 1.0f, DistanceMetric::Chebyshev).GetCount() == 4);
    }

    SECTION("Hex Circle matches Neighbors at radius 1 across all 4 modes and odd-origin Slice") {
        Grid<int> g(7, 7, 0);
        auto sub = g.Slice(1, 1, 5, 5);
        const Connectivity modes[] = {
            Connectivity::HexPointyOdd,
            Connectivity::HexPointyEven,
            Connectivity::HexFlatOdd,
            Connectivity::HexFlatEven
        };

        for(auto mode : modes) {
            for(int y = 1; y <= 3; ++y) {
                for(int x = 1; x <= 3; ++x) {
                    const Point p{x, y};
                    REQUIRE(sub.Circle(p, 1.0f, DistanceMetric::Hex, false, mode).GetPoints() == sub.Neighbors(p, mode).GetPoints());
                }
            }
            // Ring of radius 2 in interior has 1 + 6 + 12 = 19 cells
            REQUIRE(g.Circle(3, 3, 2.0f, DistanceMetric::Hex, true, mode).GetCount() == 19);
            REQUIRE(g.Circle(3, 3, 2.0f, DistanceMetric::Walking, true, mode).GetCount() == 19);
        }
    }

    SECTION("Difference(map.KeepEmpty(), map.Circle(player, 2)) workflow") {
        Grid<int> map(7, 7, 0);
        const Point player{3, 3};
        auto safe = map.Circle(player, 2.0f, DistanceMetric::Euclidean, true);
        auto outer = Difference(map.KeepEmpty(), safe);
        REQUIRE(outer.GetCount() == 49 - 13);
        REQUIRE_FALSE(outer.Contains(player));
        REQUIRE(outer.Contains(0, 0));
    }

    SECTION("Fractional Pointf and (float, float) Circle overloads") {
        Grid<int> g(7, 7, 0);
        // Half-offset Euclidean center (2.5, 2.5) radius 1.0 selects the 4 surrounding cells symmetrically
        auto half = g.Circle(2.5f, 2.5f, 1.0f, DistanceMetric::Euclidean);
        REQUIRE(half.GetPoints() == Points{{2, 2}, {3, 2}, {2, 3}, {3, 3}});

        // Manhattan half-offset (2.5, 2.5) radius 1.0 also hits the 4 cells (each has dist 0.5 + 0.5 = 1.0)
        REQUIRE(g.Circle(Pointf(2.5f, 2.5f), 1.0f, DistanceMetric::Manhattan).GetPoints() ==
                Points{{2, 2}, {3, 2}, {2, 3}, {3, 3}});

        // Chebyshev half-offset (2.5, 2.5) radius 1.5 -> 4x4 block (cols 1..4, rows 1..4)
        REQUIRE(g.Circle(Pointf(2.5f, 2.5f), 1.5f, DistanceMetric::Chebyshev).GetCount() == 16);

        // Octile half-offset (2.5, 2.5) radius 1.0 -> 4 surrounding cells (0.5 + 0.414*0.5 = 0.707 <= 1.0)
        REQUIRE(g.Circle(Pointf(2.5f, 2.5f), 1.0f, DistanceMetric::Octile).GetCount() == 4);

        // Exact-integer Pointf matches Point, including includeOrigin = false
        REQUIRE(g.Circle(Pointf(3.0f, 3.0f), 2.0f, DistanceMetric::Euclidean, true).GetPoints() ==
                g.Circle(Point(3, 3), 2.0f, DistanceMetric::Euclidean, true).GetPoints());
        REQUIRE(g.Circle(3.0f, 3.0f, 2.0f, DistanceMetric::Euclidean, false).GetPoints() ==
                g.Circle(3, 3, 2.0f, DistanceMetric::Euclidean, false).GetPoints());

        // Hex fractional center matches exact integer Pointf and selects symmetric cells around half offset
        REQUIRE(g.Circle(Pointf(3.0f, 3.0f), 2.0f, DistanceMetric::Hex, true, Connectivity::HexPointyOdd).GetPoints() ==
                g.Circle(Point(3, 3), 2.0f, DistanceMetric::Hex, true, Connectivity::HexPointyOdd).GetPoints());
        auto hexHalf = g.Circle(2.5f, 2.0f, 0.6f, DistanceMetric::Hex, true, Connectivity::HexPointyOdd);
        REQUIRE(hexHalf.Contains(2, 2));
        REQUIRE(hexHalf.Contains(3, 2));

        // Const Grid and GridView overloads
        const Grid<int> &cg = g;
        REQUIRE(cg.Circle(2.5f, 2.5f, 1.0f).GetCount() == 4);
        auto cview = cg.GetView();
        REQUIRE(cview.Circle(Pointf(2.5f, 2.5f), 1.0f).GetCount() == 4);
    }
}

namespace {
    struct HexFovTraits : GridTraits<int, HexFovTraits> {
        static constexpr Connectivity DefaultConnectivity = Connectivity::HexPointyOdd;
    };
}

TEST_CASE("VisibleCells 360-degree and cone field-of-view (square & hex)", "[Grid][GridView][GridSelection][FOV]") {
    using Gorgon::PI;

    SECTION("Open room matches Circle and respects includeOrigin") {
        Grid<int> open(9, 9, 0);
        const Point player{4, 4};

        auto vis = open.VisibleCells(player, 3.0f);
        auto circ = open.Circle(player, 3.0f);
        REQUIRE(vis.GetCount() == circ.GetCount());
        for(const Point &p : circ.GetPoints()) {
            REQUIRE(vis.Contains(p));
        }

        auto noOrigin = open.VisibleCells(player, 3.0f, DistanceMetric::Euclidean, true, false);
        REQUIRE(noOrigin.GetCount() == vis.GetCount() - 1);
        REQUIRE_FALSE(noOrigin.Contains(player));
    }

    SECTION("Opaque wall casts shadow and respects includeWalls and fogOfWar rebind") {
        Grid<int> room(9, 7, 0);
        // Vertical wall blocking East (+X) from (4, 3)
        room(6, 2) = 1;
        room(6, 3) = 1;
        room(6, 4) = 1;

        const Point player{4, 3};
        auto withWalls = room.VisibleCells(player, 4.0f, DistanceMetric::Euclidean, true, true);
        REQUIRE(withWalls.Contains(5, 3));
        REQUIRE(withWalls.Contains(6, 3));
        REQUIRE_FALSE(withWalls.Contains(7, 3));
        REQUIRE_FALSE(withWalls.Contains(8, 3));

        auto withoutWalls = room.VisibleCells(player, 4.0f, DistanceMetric::Euclidean, false, true);
        REQUIRE(withoutWalls.Contains(5, 3));
        REQUIRE_FALSE(withoutWalls.Contains(6, 3));
        REQUIRE_FALSE(withoutWalls.Contains(7, 3));

        // Rebind onto fog-of-war layer
        Grid<uint8_t> fogOfWar(9, 7, 0);
        room.VisibleCells(player, 4.0f).On(fogOfWar).Fill(1);
        REQUIRE(fogOfWar(5, 3) == 1);
        REQUIRE(fogOfWar(6, 3) == 1);
        REQUIRE(fogOfWar(7, 3) == 0);
    }

    SECTION("Cone FOV (cardinal, wrap-around angle, Pointf direction, and custom opacity predicate)") {
        Grid<int> open(9, 9, 0);
        const Point player{4, 4};

        // Looking East (angle 0), 90-degree cone (Pi / 2)
        auto east = open.VisibleCells(player, 0.0f, PI * 0.5f, 3.0f);
        REQUIRE(east.Contains(player));
        REQUIRE(east.Contains(7, 4));
        REQUIRE_FALSE(east.Contains(1, 4));
        REQUIRE_FALSE(east.Contains(4, 1));

        // Wrap-around looking West (angle Pi)
        auto west = open.VisibleCells(player, PI, PI * 0.5f, 3.0f);
        REQUIRE(west.Contains(1, 4));
        REQUIRE_FALSE(west.Contains(7, 4));

        // Pointf direction vector (South = {0, 1})
        auto south = open.VisibleCells(player, Pointf(0.0f, 1.0f), PI * 0.5f, 3.0f);
        REQUIRE(south.Contains(4, 7));
        REQUIRE_FALSE(south.Contains(4, 1));

        // Custom opacity predicate (treat value 2 as opaque, 1 as transparent)
        Grid<int> glass(9, 5, 0);
        glass(5, 2) = 1; // glass
        glass(7, 2) = 2; // stone
        auto vis = glass.VisibleCells(Point(3, 2), 5.0f, [](int v) { return v == 2; });
        REQUIRE(vis.Contains(5, 2));
        REQUIRE(vis.Contains(6, 2));
        REQUIRE(vis.Contains(7, 2));
        REQUIRE_FALSE(vis.Contains(8, 2));
    }

    SECTION("Diagonal corner cutting is blocked by default and allowed when toggled") {
        Grid<int> room(9, 9, 0);
        // Diagonal wall corner directly NW of viewer (4,4): walls at (3,4) and (4,3)
        room(3, 4) = 1;
        room(4, 3) = 1;
        const Point player{4, 4};

        // Default allowCornerCutting = false blocks cells behind the closed corner and diagonal beam
        auto blocked = room.VisibleCells(player, 5.0f, DistanceMetric::Euclidean, true, true, Connectivity::Eight, false);
        REQUIRE(blocked.Contains(3, 4));
        REQUIRE(blocked.Contains(4, 3));
        REQUIRE_FALSE(blocked.Contains(3, 3));
        REQUIRE_FALSE(blocked.Contains(2, 2));
        REQUIRE_FALSE(blocked.Contains(1, 1));

        // Open corner (only one wall) remains visible even with allowCornerCutting = false
        Grid<int> openCorner(9, 9, 0);
        openCorner(3, 4) = 1;
        auto openVis = openCorner.VisibleCells(player, 5.0f, DistanceMetric::Euclidean, true, true, Connectivity::Eight, false);
        REQUIRE(openVis.Contains(3, 3));

        // allowCornerCutting = true lets sight slip diagonally past the touching walls
        auto allowed = room.VisibleCells(player, 5.0f, DistanceMetric::Euclidean, true, true, Connectivity::Eight, true);
        REQUIRE(allowed.Contains(3, 3));
        REQUIRE(allowed.Contains(2, 2));

        // Diagonal corner at distance 2 (walls at (2,3) and (3,2)) is also sealed when allowCornerCutting = false
        Grid<int> farCorner(9, 9, 0);
        farCorner(2, 3) = 1;
        farCorner(3, 2) = 1;
        auto farBlocked = farCorner.VisibleCells(player, 5.0f, DistanceMetric::Euclidean, true, true, Connectivity::Eight, false);
        REQUIRE_FALSE(farBlocked.Contains(2, 2));
        REQUIRE_FALSE(farBlocked.Contains(1, 1));
    }

    SECTION("Hex VisibleCells behind an opaque hex wall") {
        Grid<int, HexFovTraits> hex(9, 7, 0);
        hex(5, 3) = 1; // blocks East behind it
        auto vis = hex.VisibleCells(Point(3, 3), 4.0f, DistanceMetric::Hex, true, true);
        REQUIRE(vis.Contains(3, 3));
        REQUIRE(vis.Contains(4, 3));
        REQUIRE(vis.Contains(5, 3));
        REQUIRE_FALSE(vis.Contains(6, 3));
        REQUIRE_FALSE(vis.Contains(7, 3));

        auto noWall = hex.VisibleCells(Point(3, 3), 4.0f, DistanceMetric::Hex, false, true);
        REQUIRE_FALSE(noWall.Contains(5, 3));
    }
}

TEST_CASE("RayCast Minimal/Dense traversal, RayPathMode, and angle/endpoint casts", "[Grid][GridView][GridSelection][RayCast]") {
    SECTION("Wall-building workflow with RayCast::Path.Fill") {
        constexpr int WALL_TILE = 9;
        Grid<int> map(6, 4, 0);
        auto hit = map.RayCast(Point(0, 0), Point(5, 0), RayCastMode::Dense, RayPathMode::PathIncludeAll);
        REQUIRE_FALSE(hit.Hit);
        REQUIRE(hit.Point == Point(5, 0));
        hit.Path.Fill(WALL_TILE);
        for(int x = 0; x < 6; ++x) {
            REQUIRE(map(x, 0) == WALL_TILE);
        }
        REQUIRE(map(0, 1) == 0);
    }

    SECTION("Minimal vs Dense across a diagonal wall gap") {
        // Diagonal wall sealing (1,0) and (0,1)
        Grid<int> map = {
            {0, 1, 0},
            {1, 0, 0},
            {0, 0, 0}
        };
        auto minHit = map.RayCast(Point(0, 0), Point(2, 2), RayCastMode::Minimal, RayPathMode::PathIncludeAll);
        REQUIRE_FALSE(minHit.Hit); // Bresenham steps diagonally through (1,1)

        auto denseHit = map.RayCast(Point(0, 0), Point(2, 2), RayCastMode::Dense, RayPathMode::PathIncludeAll);
        REQUIRE(denseHit.Hit); // Supercover catches the orthogonal wall at (1,0)
        REQUIRE(denseHit.Point == Point(1, 0));
    }

    SECTION("All 5 RayPathMode values") {
        Grid<int> map(6, 1, 0);
        map(4, 0) = 1; // wall at (4, 0)

        auto pNone = map.RayCast(Point(0, 0), Point(5, 0), RayCastMode::Minimal, RayPathMode::None);
        REQUIRE(pNone.Hit);
        REQUIRE(pNone.Point == Point(4, 0));
        REQUIRE(std::abs(pNone.Distance - 4.0f) < 1e-4f);
        REQUIRE(pNone.Path.IsEmpty());

        auto pTaken = map.RayCast(Point(0, 0), Point(5, 0), RayCastMode::Minimal, RayPathMode::PathTaken);
        REQUIRE(pTaken.Path.GetPoints() == Points{{1, 0}, {2, 0}, {3, 0}});

        auto pStart = map.RayCast(Point(0, 0), Point(5, 0), RayCastMode::Minimal, RayPathMode::PathIncludingStart);
        REQUIRE(pStart.Path.GetPoints() == Points{{0, 0}, {1, 0}, {2, 0}, {3, 0}});

        auto pHit = map.RayCast(Point(0, 0), Point(5, 0), RayCastMode::Minimal, RayPathMode::PathIncludingHit);
        REQUIRE(pHit.Path.GetPoints() == Points{{1, 0}, {2, 0}, {3, 0}, {4, 0}});

        auto pAll = map.RayCast(Point(0, 0), Point(5, 0), RayCastMode::Minimal, RayPathMode::PathIncludeAll);
        REQUIRE(pAll.Path.GetPoints() == Points{{0, 0}, {1, 0}, {2, 0}, {3, 0}, {4, 0}});
    }

    SECTION("Angle cast, maxDistance capping, custom predicate, and const Grid") {
        Grid<int> map(8, 5, 0);
        map(6, 2) = 2;
        map(3, 2) = 1;

        // Default inf maxDistance hits first opaque cell (3, 2)
        auto hit = map.RayCast(Point(0, 2), 0.0f);
        REQUIRE(hit.Hit);
        REQUIRE(hit.Point == Point(3, 2));

        // Shorter maxDistance stops before wall
        auto capped = map.RayCast(Point(0, 2), 0.0f, RayCastMode::Minimal, RayPathMode::PathIncludeAll, 2.0f);
        REQUIRE_FALSE(capped.Hit);
        REQUIRE(capped.Point == Point(2, 2));

        // Custom predicate ignores value 1 and hits value 2
        const auto &cmap = map;
        auto custom = cmap.RayCast(Point(0, 2), Point(7, 2), [](int v) { return v == 2; });
        REQUIRE(custom.Hit);
        REQUIRE(custom.Point == Point(6, 2));

        // Start->end with shorter maxDistance
        auto shortEnd = map.RayCast(Point(0, 2), Point(7, 2), RayCastMode::Dense, RayPathMode::PathIncludeAll, 2.0f);
        REQUIRE_FALSE(shortEnd.Hit);
        REQUIRE(shortEnd.Point == Point(2, 2));

        // Out-of-bounds start returns empty miss
        auto oob = map.RayCast(Point(-1, -1), 0.0f);
        REQUIRE_FALSE(oob.Hit);
        REQUIRE(oob.Path.IsEmpty());
    }
}

namespace {
    struct WeightedPathTraits : GridTraits<int, WeightedPathTraits> {
        static bool IsWalkable(int cell) { return cell >= 0; } // -1 = wall, >= 0 walkable
        static float MoveCost(int cell) { return cell == 2 ? 10.0f : 1.0f; } // 2 = mud
    };

    struct HexPathTraits : GridTraits<int, HexPathTraits> {
        static constexpr Connectivity DefaultConnectivity = Connectivity::HexPointyOdd;
    };

    struct CliffPathTraits : GridTraits<int, CliffPathTraits> {
        static bool IsWalkable(int) { return true; }
        // Elevation-aware: climbing > 1 is impassable (-1), descending or flat costs 1
        static float MoveCost(int from, int to) { return (to - from > 1) ? -1.0f : 1.0f; }
    };
}

TEST_CASE("A* FindPath with 4/6/8-way connectivity, corner cutting, MoveCost, and Rebind",
          "[Grid][GridView][GridSelection][PathFinding]") {
    SECTION("4-way maze, start == goal, and unreachable goal") {
        Grid<int> maze = {
            {0, 1, 0, 0, 0},
            {0, 1, 0, 1, 0},
            {0, 0, 0, 1, 0}
        };
        auto path = maze.FindPath(Point(0, 0), Point(4, 2));
        REQUIRE_FALSE(path.IsEmpty());
        REQUIRE(path.GetPoint(0) == Point(0, 0));
        REQUIRE(path.GetPoint(path.GetCount() - 1) == Point(4, 2));
        REQUIRE(path.GetCount() == 11);
        for(int v : path) { REQUIRE(v == 0); }

        // start == goal
        REQUIRE(maze.FindPath(Point(0, 0), Point(0, 0)).GetPoints() == Points{{0, 0}});

        // Unreachable goal (wall or sealed room)
        REQUIRE(maze.FindPath(Point(0, 0), Point(1, 0)).IsEmpty());
        maze(3, 0) = 1;
        REQUIRE(maze.FindPath(Point(0, 0), Point(4, 2)).IsEmpty());
    }

    SECTION("8-way diagonal corner cutting prevented by default and allowed when toggled") {
        Grid<int> map = {
            {0, 1, 0},
            {1, 0, 0},
            {0, 0, 0}
        };
        // Blocked from squeezing diagonally between (1,0) and (0,1)
        REQUIRE(map.FindPath(Point(0, 0), Point(1, 1), Connectivity::Eight, false).IsEmpty());

        // Allowed when allowCornerCutting = true
        auto cut = map.FindPath(Point(0, 0), Point(1, 1), Connectivity::Eight, true);
        REQUIRE(cut.GetPoints() == Points{{0, 0}, {1, 1}});
    }

    SECTION("Weighted MoveCost detours around expensive mud tiles") {
        Grid<int, WeightedPathTraits> terrain = {
            {0, 2, 2, 0},
            {0, 0, 0, 0}
        };
        auto path = terrain.FindPath(Point(0, 0), Point(3, 0));
        REQUIRE_FALSE(path.IsEmpty());
        REQUIRE_FALSE(path.Contains(1, 0));
        REQUIRE_FALSE(path.Contains(2, 0));
        REQUIRE(path.GetCount() == 6);

        // Rebind path onto an overlay layer
        Grid<uint8_t> overlay(4, 2, 0);
        terrain.FindPath(0, 0, 3, 0).On(overlay).Fill(1);
        REQUIRE(overlay(0, 0) == 1);
        REQUIRE(overlay(1, 1) == 1);
        REQUIRE(overlay(1, 0) == 0);
    }

    SECTION("Custom walkability/cost predicates and hex FindPath on odd-origin Slice") {
        Grid<int, HexPathTraits> hex(6, 6, 0);
        // Block vertical barrier leaving opening at row 4
        hex(2, 0) = 1;
        hex(2, 1) = 1;
        hex(2, 2) = 1;
        hex(2, 3) = 1;

        auto hp = hex.FindPath(Point(0, 1), Point(4, 1));
        REQUIRE_FALSE(hp.IsEmpty());
        REQUIRE(hp.GetPoint(0) == Point(0, 1));
        REQUIRE(hp.GetPoint(hp.GetCount() - 1) == Point(4, 1));
        for(int v : hp) { REQUIRE(v == 0); }

        // Custom predicate treating value 1 as walkable too
        auto through = hex.FindPath(Point(0, 1), Point(4, 1), [](int) { return true; });
        REQUIRE(through.GetCount() < hp.GetCount());

        // Odd-origin Slice respects parent hex parity
        Grid<int> g(6, 6, 1);
        g(2, 1) = 0; // local (1,0) -> parent Y=1 (odd)
        g(2, 2) = 0; // local (1,1) -> parent Y=2 (even)
        g(3, 3) = 0; // local (2,2) -> parent Y=3 (odd)
        auto sub = g.Slice(1, 1, 4, 4);
        REQUIRE(sub.FindPath(Point(1, 0), Point(2, 2), Connectivity::HexPointyOdd).IsEmpty());
        REQUIRE(sub.FindPath(Point(1, 0), Point(2, 2), Connectivity::HexPointyEven).GetCount() == 3);
    }

    SECTION("(from, to) MoveCost traits and negative-cost impassable edges") {
        // Elevation cliff: direct climb 0 -> 3 is blocked by MoveCost(from, to) == -1
        Grid<int, CliffPathTraits> hills = {
            {0, 3, 3},
            {0, 1, 2}
        };
        auto uphill = hills.FindPath(Point(0, 0), Point(2, 0));
        REQUIRE_FALSE(uphill.IsEmpty());
        REQUIRE_FALSE(uphill.Contains(1, 0));
        REQUIRE(uphill.GetPoints() == Points{{0, 0}, {0, 1}, {1, 1}, {2, 1}, {2, 0}});

        // Descending straight across the cliff from (2,0) -> (0,0) is allowed
        auto downhill = hills.FindPath(Point(2, 0), Point(0, 0));
        REQUIRE(downhill.GetPoints() == Points{{2, 0}, {1, 0}, {0, 0}});

        // Custom (fromVal, toVal) callable blocking steep climbs with -1.0f
        auto customClimb = hills.FindPath(
            Point(0, 0), Point(2, 0),
            [](int) { return true; },
            [](const int &from, const int &to) { return (to - from > 1) ? -1.0f : 1.0f; }
        );
        REQUIRE(customClimb.GetPoints() == uphill.GetPoints());

        // Custom (fromPos, fromVal, toPos, toVal) creating a one-way barrier at (0,0)->(1,0)
        Grid<int> flat(3, 1, 0);
        auto oneWay = [](Point fromPos, int, Point toPos, int) {
            return (fromPos == Point(0, 0) && toPos == Point(1, 0)) ? -1.0f : 1.0f;
        };
        REQUIRE(flat.FindPath(Point(0, 0), Point(2, 0), [](int) { return true; }, oneWay).IsEmpty());
        REQUIRE(flat.FindPath(Point(2, 0), Point(0, 0), [](int) { return true; }, oneWay).GetCount() == 3);
    }
}

namespace {
    // Tile with member hooks and deliberately NO operator==
    struct RichMemberTile {
        int Kind = 0; // 0 = empty, 1 = mud (cost 10), 2 = glass (unwalkable, transparent), 3 = wall (unwalkable, opaque)
        static RichMemberTile EmptyValue() { return RichMemberTile{0}; }
        bool IsEmpty() const { return Kind == 0; }
        bool IsWalkable() const { return Kind == 0 || Kind == 1; }
        float MoveCost() const { return Kind == 1 ? 10.0f : 1.0f; }
        bool IsOpaque() const { return Kind == 3; }
    };

    // Tile with binary MoveCost(const to&) for elevation-aware edges
    struct ElevationMemberTile {
        int Height = 0;
        bool IsWalkable() const { return true; }
        float MoveCost(const ElevationMemberTile &to) const {
            return (to.Height - Height > 1) ? -1.0f : 1.0f;
        }
    };

    // Tile with only IsEmpty(); IsWalkable and IsOpaque must cascade automatically
    struct MinimalMemberTile {
        bool Occupied = false;
        bool IsEmpty() const { return !Occupied; }
    };
}

TEST_CASE("GridTraits auto-detects struct member functions", "[Grid][GridTraits]") {
    SECTION("Full member hooks without operator== work with Clear, KeepEmpty, VisibleCells, RayCast, and FindPath") {
        static_assert(std::is_same_v<Grid<RichMemberTile>::Traits, GridTraits<RichMemberTile>>);
        Grid<RichMemberTile> map(5, 2, RichMemberTile{0});
        map(1, 0) = RichMemberTile{1}; // expensive mud
        map(2, 0) = RichMemberTile{1};
        map(3, 0) = RichMemberTile{2}; // glass: blocks walking, does NOT block sight
        map(4, 0) = RichMemberTile{3}; // wall: blocks walking AND sight

        REQUIRE(map.KeepEmpty().GetCount() == 6);
        REQUIRE(map.KeepNotEmpty().GetCount() == 4);

        // Visibility passes through glass (3,0) and stops at wall (4,0)
        auto vis = map.VisibleCells(Point(0, 0), 5.0f, DistanceMetric::Euclidean, true, true);
        REQUIRE(vis.Contains(3, 0));
        REQUIRE(vis.Contains(4, 0));

        auto rayToGlass = map.RayCast(Point(0, 0), Point(4, 0), RayCastMode::Dense, RayPathMode::PathIncludeAll);
        REQUIRE(rayToGlass.Hit);
        REQUIRE(rayToGlass.Point == Point(4, 0));

        // FindPath detours around mud and treats glass/wall as unwalkable
        auto path = map.FindPath(Point(0, 0), Point(4, 1));
        REQUIRE_FALSE(path.IsEmpty());
        REQUIRE_FALSE(path.Contains(1, 0));
        REQUIRE_FALSE(path.Contains(3, 0));
        REQUIRE_FALSE(path.Contains(4, 0));

        // Clear uses RichMemberTile::EmptyValue()
        map.Clear();
        REQUIRE(map.KeepEmpty().GetCount() == 10);
    }

    SECTION("Binary MoveCost(const to&) member hook blocks steep climbs") {
        Grid<ElevationMemberTile> hills(3, 2, ElevationMemberTile{0});
        hills(1, 0) = ElevationMemberTile{3};
        hills(2, 0) = ElevationMemberTile{3};
        hills(1, 1) = ElevationMemberTile{1};
        hills(2, 1) = ElevationMemberTile{2};

        auto up = hills.FindPath(Point(0, 0), Point(2, 0));
        REQUIRE(up.GetPoints() == Points{{0, 0}, {0, 1}, {1, 1}, {2, 1}, {2, 0}});

        auto down = hills.FindPath(Point(2, 0), Point(0, 0));
        REQUIRE(down.GetPoints() == Points{{2, 0}, {1, 0}, {0, 0}});
    }

    SECTION("Minimal IsEmpty() cascades to IsWalkable() and IsOpaque()") {
        Grid<MinimalMemberTile> g(3, 1, MinimalMemberTile{false});
        g(1, 0) = MinimalMemberTile{true};
        REQUIRE(GridTraits<MinimalMemberTile>::IsEmpty(g(0, 0)));
        REQUIRE(GridTraits<MinimalMemberTile>::IsWalkable(g(0, 0)));
        REQUIRE_FALSE(GridTraits<MinimalMemberTile>::IsOpaque(g(0, 0)));
        REQUIRE_FALSE(GridTraits<MinimalMemberTile>::IsEmpty(g(1, 0)));
        REQUIRE_FALSE(GridTraits<MinimalMemberTile>::IsWalkable(g(1, 0)));
        REQUIRE(GridTraits<MinimalMemberTile>::IsOpaque(g(1, 0)));
        REQUIRE(g.FindPath(Point(0, 0), Point(2, 0)).IsEmpty());
    }
}

TEST_CASE("Graphics::Bitmap grid views, implicit conversions, and ToGrid interop", "[Grid][GridView][Bitmap][Image]") {
    Bitmap bmp(4, 3, ColorMode::RGBA);
    auto rgbaView = bmp.GetRGBAView();
    REQUIRE(rgbaView.GetSize() == Size(4, 3));
    rgbaView.Fill(RGBA{10, 20, 30, 255});
    rgbaView(2, 1) = RGBA{200, 100, 50, 128};

    // Single-channel and all-channel views
    auto red = bmp.GetGridView(0);
    REQUIRE(red.GetSize() == Size(4, 3));
    REQUIRE(red(0, 0) == 10);
    REQUIRE(red(2, 1) == 200);

    auto allCh = bmp.GetGridView();
    REQUIRE(allCh.GetSize() == Size(16, 3));
    REQUIRE(allCh(8, 1) == 200);

    // Implicit conversions (mutable & const) on Bitmap and Image
    GridView<RGBA> impRgba = bmp;
    REQUIRE(impRgba(2, 1) == RGBA{200, 100, 50, 128});
    GridView<Byte> impBytes = bmp;
    REQUIRE(impBytes.GetSize() == Size(16, 3));

    const Bitmap &cbmp = bmp;
    GridView<const RGBA> impCRgba = cbmp;
    REQUIRE(impCRgba(2, 1) == RGBA{200, 100, 50, 128});
    GridView<const Byte> impCBytes = cbmp;
    REQUIRE(impCBytes.GetSize() == Size(16, 3));
    REQUIRE(cbmp.GetGridView(1)(2, 1) == 100);

    Image &img = bmp.GetData();
    GridView<Byte> imgImpBytes = img;
    REQUIRE(imgImpBytes.GetSize() == Size(16, 3));
    const Image &cimg = img;
    GridView<const Byte> imgImpCBytes = cimg;
    REQUIRE(imgImpCBytes.GetSize() == Size(16, 3));
    GridView<const RGBA> imgImpCRgba = cimg;
    REQUIRE(imgImpCRgba(2, 1) == RGBA{200, 100, 50, 128});

    // Owning ToGrid conversions
    auto gRed = cbmp.ToGrid(0);
    REQUIRE(gRed(2, 1) == 200);
    auto gAll = cbmp.ToGrid();
    REQUIRE(gAll.GetSize() == Size(16, 3));
    auto gRgba = cbmp.ToRGBAGrid();
    REQUIRE(gRgba(2, 1) == RGBA{200, 100, 50, 128});
    auto gRgbaf = cbmp.ToRGBAfGrid();
    REQUIRE(std::abs(gRgbaf(2, 1).R - (200.0f / 255.0f)) < 1e-3f);
}

TEST_CASE("Image and Bitmap FloodFill with CGI crossing lines", "[Grid][GridView][Image][Bitmap][FloodFill]") {
    const RGBA bgColor{255, 255, 255, 255};
    const RGBA lineColor{200, 30, 30, 255};
    const RGBA fillColor{20, 180, 60, 255};
    const Point seed{20, 20};

    auto drawCrossingLines = [&](Image &img) {
        img.Clear();
        img.GetRGBAView().Fill(bgColor);
        const PointList<Pointf> line1{{2.0f, 2.0f}, {38.0f, 38.0f}};
        const PointList<Pointf> line2{{38.0f, 2.0f}, {2.0f, 38.0f}};
        Gorgon::CGI::DrawLines(img, line1, Gorgon::CGI::StrokeSettings{3.0f}, Gorgon::CGI::SolidFill<>{lineColor});
        Gorgon::CGI::DrawLines(img, line2, Gorgon::CGI::StrokeSettings{3.0f}, Gorgon::CGI::SolidFill<>{lineColor});
    };

    SECTION("Exact-color FloodFill on Image using only GridView") {
        Image img(Size(40, 40), ColorMode::RGBA);
        drawCrossingLines(img);

        GridView<RGBA> view = img.GetRGBAView();
        REQUIRE(view(seed) == lineColor);

        const size_t exactFilled = FloodFill(view, seed, fillColor);
        REQUIRE(exactFilled > 50);

        // Both crossing lines near their ends are filled, while background corners stay untouched
        REQUIRE(view(seed) == fillColor);
        REQUIRE(view(6, 6) == fillColor);
        REQUIRE(view(34, 34) == fillColor);
        REQUIRE(view(34, 6) == fillColor);
        REQUIRE(view(6, 34) == fillColor);
        REQUIRE(view(0, 0) == bgColor);
        REQUIRE(view(39, 0) == bgColor);
        REQUIRE(view(0, 39) == bgColor);
        REQUIRE(view(39, 39) == bgColor);
        REQUIRE(view(20, 0) == bgColor);
    }

    SECTION("Tolerance-based lambda FloodFill captures anti-aliased CGI edge pixels") {
        Image exactImg(Size(40, 40), ColorMode::RGBA);
        Image tolImg(Size(40, 40), ColorMode::RGBA);
        drawCrossingLines(exactImg);
        drawCrossingLines(tolImg);

        GridView<RGBA> exactView = exactImg.GetRGBAView();
        const size_t exactFilled = FloodFill(exactView, seed, fillColor);

        GridView<RGBA> tolView = tolImg.GetRGBAView();
        const RGBA target = tolView(seed);
        const int tolerance = 350; // Manhattan RGBA distance captures anti-aliased red-to-white edges
        auto withinTolerance = [&](const RGBA &px) {
            const int diff =
                std::abs(int(px.R) - int(target.R)) +
                std::abs(int(px.G) - int(target.G)) +
                std::abs(int(px.B) - int(target.B)) +
                std::abs(int(px.A) - int(target.A));
            return diff <= tolerance;
        };

        const size_t tolFilled = FloodFill(tolView, seed, fillColor, withinTolerance);
        REQUIRE(tolFilled > exactFilled);
        REQUIRE(tolView(seed) == fillColor);
        REQUIRE(tolView(6, 6) == fillColor);
        REQUIRE(tolView(34, 6) == fillColor);
        REQUIRE(tolView(0, 0) == bgColor);
        REQUIRE(tolView(39, 39) == bgColor);
        REQUIRE(tolView(20, 0) == bgColor);
    }

    SECTION("FloodFill directly on Graphics::Bitmap via GridView") {
        Bitmap bmp(40, 40, ColorMode::RGBA);
        drawCrossingLines(bmp.GetData());

        GridView<RGBA> view = bmp;
        const size_t filled = FloodFill(view, seed, fillColor);
        REQUIRE(filled > 50);
        REQUIRE(bmp.GetRGBAView()(seed) == fillColor);
        REQUIRE(bmp.GetRGBAView()(0, 0) == bgColor);
    }
}

TEST_CASE("Grid::ToSelection, Remove filters, FilterRandomly fix, and Grid free-function overloads",
          "[Grid][GridView][GridSelection][Algorithms]") {
    SECTION("Grid::ToSelection (mutable and const)") {
        Grid<int> g = {{1, 2}, {3, 4}};
        auto sel = g.ToSelection();
        REQUIRE(sel.GetCount() == 4);
        sel.Fill(9);
        const Grid<int> &cg = g;
        auto csel = cg.ToSelection();
        REQUIRE(csel.GetCount() == 4);
        for(int v : csel) { REQUIRE(v == 9); }
    }

    SECTION("Remove, RemoveEmpty, RemoveNotEmpty on Grid, GridView, RowRange, ColumnRange") {
        Grid<int> g = {
            {0, 1, 0},
            {0, 0, 0},
            {2, 0, 3}
        };
        const Grid<int> &cg = g;

        REQUIRE(g.RemoveEmpty().GetCount() == 3);
        REQUIRE(cg.RemoveEmpty().GetCount() == 3);
        REQUIRE(g.RemoveNotEmpty().GetCount() == 6);
        REQUIRE(cg.RemoveNotEmpty().GetCount() == 6);
        REQUIRE(g.Remove(1).GetCount() == 8);
        REQUIRE(g.Remove([](int v) { return v >= 2; }).GetCount() == 7);
        REQUIRE(Remove(g, 2).GetCount() == 8);
        REQUIRE(RemoveEmpty(cg).GetCount() == 3);
        REQUIRE(RemoveNotEmpty(g.GetView()).GetCount() == 6);

        REQUIRE(g.Rows().RemoveEmpty().GetIndices() == std::vector<int>{0, 2});
        REQUIRE(g.Rows().RemoveNotEmpty(MatchMode::Any).GetIndices() == std::vector<int>{1});
        REQUIRE(g.Rows().Remove(2, MatchMode::Any).GetIndices() == std::vector<int>{0, 1});
        REQUIRE(cg.Columns().RemoveEmpty().GetIndices() == std::vector<int>{0, 1, 2});
        REQUIRE(cg.Columns().Remove(3, MatchMode::Any).GetIndices() == std::vector<int>{0, 1});
        REQUIRE(cg.Columns().RemoveNotEmpty(MatchMode::Any).IsEmpty());
    }

    SECTION("Free-function overloads accept Grid directly (and FilterRandomly regression test)") {
        Grid<int> g(5, 5, 0);
        const Grid<int> &cg = g;
        std::mt19937 rng(99);

        // Regression test: Containers::FilterRandomly(view/grid, ...) must actually filter!
        REQUIRE(FilterRandomly(g, 3, rng).GetCount() == 3);
        REQUIRE(FilterRandomly(cg, 0.0, rng).IsEmpty());
        REQUIRE(g.FilterRandomly(4, rng).GetCount() == 4);

        REQUIRE(Neighbors(g, 2, 2).GetCount() == 4);
        REQUIRE(Neighbors(cg, 2, 2, Connectivity::Eight).GetCount() == 8);
        REQUIRE(FindRows(g, 0, MatchMode::All).GetCount() == 5);
        REQUIRE(FindColumns(cg, 0, MatchMode::All).GetCount() == 5);

        RandomFill(g, {1, 2, 3}, rng);
        g.Clear();
        REQUIRE(FloodFind(cg, 0, 0).GetCount() == 25);
        REQUIRE(FloodFill(g, 0, 0, 1) == 25);
        g.Clear();

        g(2, 2) = 5;
        ShiftUp(g, 1);
        REQUIRE(g(2, 1) == 5);
        RotateLeft(g, 1);
        REQUIRE(g(1, 1) == 5);
        RemoveRowWithShift(g, 1, ShiftDirection::Up);
        REQUIRE(g(1, 1) == 0);

        REQUIRE(Circle(g, 2, 2, 1.0f, DistanceMetric::Manhattan).GetCount() == 5);
        REQUIRE(Circle(cg, 2.5f, 2.5f, 1.0f).GetCount() == 4);
        REQUIRE(VisibleCells(cg, Point(2, 2), 2.0f).GetCount() > 0);
        REQUIRE_FALSE(RayCast(cg, Point(0, 0), Point(4, 0)).Hit);
        REQUIRE(FindPath(cg, Point(0, 0), Point(4, 0)).GetCount() == 5);
    }
}

TEST_CASE("Grid<bool> 1-byte storage, views, selections, algorithms, and logical operators",
          "[Grid][GridView][GridSelection][Bool]") {
    SECTION("Real 1-byte bool storage, references, construction, and lifecycle") {
        Grid<bool> empty;
        REQUIRE(empty.GetTotalSize() == 0);

        Grid<bool> g = {
            {true,  false, true},
            {false, true,  false}
        };
        REQUIRE(g.GetSize() == Size(3, 2));
        REQUIRE(sizeof(decltype(*g.GetData().data())) == 1);

        // Real bool& reference and pointer access (no std::vector<bool> proxy)
        static_assert(std::is_same_v<decltype(g(0, 0)), bool &>);
        static_assert(std::is_same_v<decltype(g.GetData().data()), bool *>);
        bool &cellRef = g(1, 0);
        cellRef = true;
        REQUIRE(g(1, 0) == true);
        for(bool &b : g) { b = !b; }
        REQUIRE(g(0, 0) == false);
        REQUIRE(g(1, 0) == false);
        REQUIRE(g(0, 1) == true);

        auto copy = g.Duplicate();
        REQUIRE(copy == g);

        g.Recreate(2, 2, true);
        REQUIRE(g.GetTotalSize() == 4);
        REQUIRE(g.KeepNotEmpty().GetCount() == 4);

        g.Resize(3, 3, false);
        REQUIRE(g(0, 0) == true);
        REQUIRE(g(2, 2) == false);

        g.ResizeCanvas(4, 4, Placement::BottomRight, false);
        REQUIRE(g(3, 3) == false);
        REQUIRE(g(1, 1) == true);

        // Assign from std::vector<bool>
        std::vector<bool> bits = {true, false, false, true};
        g.Assign(bits, 2, 2);
        REQUIRE(g.GetSize() == Size(2, 2));
        REQUIRE(g(0, 0) == true);
        REQUIRE(g(1, 0) == false);
        REQUIRE(g(1, 1) == true);

        // Assign cross-type from Grid<int> with converter
        Grid<int> ints = {{0, 5}, {3, 0}};
        g.Assign(ints, [](int v) { return v != 0; });
        REQUIRE(g(0, 0) == false);
        REQUIRE(g(1, 0) == true);
        REQUIRE(g(0, 1) == true);
        REQUIRE(g(1, 1) == false);
    }

    SECTION("Views, slices, transforms, overlapping CopyFrom, and fog-of-war rebinding") {
        Grid<bool> g = {
            {true,  false, false},
            {false, true,  false},
            {false, false, true}
        };
        REQUIRE(g.Slice(0, 0, 2, 2).ToGrid().GetSize() == Size(2, 2));
        REQUIRE(g.GetRow(1)(1, 0) == true);
        REQUIRE(g.GetColumn(2)(0, 2) == true);
        REQUIRE(g.Rows().KeepNotEmpty().GetCount() == 3);
        REQUIRE(g.Columns().KeepEmpty().IsEmpty());
        REQUIRE(g.ToSelection().GetCount() == 9);

        // Overlapping CopyFrom
        auto src = g.Slice(0, 0, 2, 2);
        auto dst = g.Slice(1, 1, 2, 2);
        dst.CopyFrom(src);
        REQUIRE(g(1, 1) == true);
        REQUIRE(g(2, 2) == true);
        REQUIRE(g(2, 1) == false);

        // Transforms
        Grid<bool> r = {
            {true,  false, false},
            {false, false, true}
        };
        r.Transpose();
        REQUIRE(r.GetSize() == Size(2, 3));
        REQUIRE(r(0, 0) == true);
        REQUIRE(r(1, 2) == true);
        r.Rotate90();
        REQUIRE(r.GetSize() == Size(3, 2));
        r.Rotate270();
        REQUIRE(r.GetSize() == Size(2, 3));
        r.FlipHorizontal();
        r.FlipVertical();
        r.Rotate180();

        // Cross-type On() onto Grid<bool> fog-of-war layer
        Grid<int> map(5, 5, 0);
        map(2, 1) = 1;
        Grid<bool> fogOfWar(5, 5, false);
        map.VisibleCells(Point(2, 2), 2.0f).On(fogOfWar).Fill(true);
        REQUIRE(fogOfWar(2, 2) == true);
        REQUIRE(fogOfWar(2, 1) == true);
        REQUIRE(fogOfWar(2, 0) == false); // occluded by wall at (2, 1)
    }

    SECTION("Algorithms on Grid<bool>") {
        Grid<bool> g(5, 5, false);
        std::mt19937 rng(42);
        g.RandomFill(false, true, rng);
        g.RandomFill({false, true}, rng);
        g.Shuffle(rng);
        g.Clear();
        REQUIRE(g.KeepEmpty().GetCount() == 25);

        g.Generate([](int x, int y) { return (x == 2 && y >= 1 && y <= 3); });
        REQUIRE(g.KeepNotEmpty().GetCount() == 3);
        REQUIRE(g.RemoveEmpty().GetCount() == 3);
        REQUIRE(g.FloodFind(0, 0).GetCount() == 22);
        REQUIRE(g.FloodFill(0, 0, true) == 22);
        REQUIRE(g.KeepEmpty().IsEmpty());

        // Restore 3-cell vertical wall at x = 2, y = 1..3 for Circle / FOV / RayCast / FindPath
        g.Generate([](int x, int y) { return (x == 2 && y >= 1 && y <= 3); });

        // False is empty/walkable/transparent, true is solid/opaque
        REQUIRE(g.Circle(2, 2, 1.0f, DistanceMetric::Manhattan).GetCount() == 5);
        REQUIRE(g.VisibleCells(Point(0, 2), 5.0f).Contains(2, 2));
        REQUIRE_FALSE(g.VisibleCells(Point(0, 2), 5.0f).Contains(3, 2));
        REQUIRE(g.RayCast(Point(0, 2), Point(4, 2)).Hit);
        auto path = g.FindPath(Point(0, 2), Point(4, 2));
        REQUIRE_FALSE(path.IsEmpty());
        REQUIRE_FALSE(path.Contains(2, 2));

        g.ShiftDown(1);
        g.RotateRight(1);
        g.RemoveRowWithShift(0, ShiftDirection::Up);
        REQUIRE(g.GetSize() == Size(5, 5));
    }

    SECTION("Element-wise logical/bitwise operators (!, &, |, ^, &=, |=, ^=)") {
        Grid<bool> a = {
            {true,  false},
            {true,  false}
        };
        Grid<bool> b = {
            {true,  true},
            {false, false}
        };

        auto neg = !a;
        static_assert(std::is_same_v<decltype(neg), Grid<bool>>);
        REQUIRE(neg(0, 0) == false);
        REQUIRE(neg(1, 0) == true);

        auto andG = a & b;
        REQUIRE(andG == Grid<bool>{{true, false}, {false, false}});

        auto orG = a | b;
        REQUIRE(orG == Grid<bool>{{true, true}, {true, false}});

        auto xorG = a ^ b;
        REQUIRE(xorG == Grid<bool>{{false, true}, {true, false}});

        // Scalar L/R
        REQUIRE((a & false) == Grid<bool>{{false, false}, {false, false}});
        REQUIRE((false | a) == a);
        REQUIRE((true ^ a) == !a);

        // Compound ops on Grid<bool>
        auto c = a.Duplicate();
        c &= b;
        REQUIRE(c == andG);
        c |= b;
        REQUIRE(c == b);
        c ^= a;
        REQUIRE(c == xorG);

        // Compound ops on overlapping GridView<bool>
        Grid<bool> overlap = {
            {true,  false, true},
            {false, true,  false}
        };
        overlap.Slice(1, 0, 2, 2) |= overlap.Slice(0, 0, 2, 2);
        REQUIRE(overlap(1, 0) == true);
        REQUIRE(overlap(2, 0) == true);
        REQUIRE(overlap(1, 1) == true);
        REQUIRE(overlap(2, 1) == true);

        // Compound scalar ops on bool selections
        Grid<bool> mask(3, 2, false);
        mask.Rows()[0].ToSelection() |= true;
        REQUIRE(mask(0, 0) == true);
        REQUIRE(mask(2, 0) == true);
        REQUIRE(mask(0, 1) == false);

        auto sel = mask.ToSelection();
        sel ^= true;
        REQUIRE(mask(0, 0) == false);
        REQUIRE(mask(0, 1) == true);

        auto rowSel = mask.Rows().Filter([](GridView<const bool>) { return true; });
        rowSel &= false;
        REQUIRE(mask.KeepNotEmpty().IsEmpty());

        auto colSel = mask.Columns().Filter([](GridView<const bool>) { return true; });
        colSel |= true;
        REQUIRE(mask.KeepEmpty().IsEmpty());
    }
}

TEST_CASE("ForEachTrue walks truthy cells across Grid, views, and selections", "[Grid][GridView][GridSelection][Bool]") {
    Grid<bool> g = {
        {false, true,  false, true },
        {false, false, false, false},
        {true,  false, true,  false},
    };
    const Grid<bool> &cg = g;

    SECTION("Callback signatures on Grid and const Grid") {
        std::vector<Point> byXY;
        cg.ForEachTrue([&](int x, int y) { byXY.push_back({x, y}); });
        REQUIRE(byXY == std::vector<Point>{{1, 0}, {3, 0}, {0, 2}, {2, 2}});

        std::vector<Point> byPt;
        cg.ForEachTrue([&](Point p) { byPt.push_back(p); });
        REQUIRE(byPt == byXY);

        std::vector<Point> byAutoXY;
        cg.ForEachTrue([&](auto x, auto y) { byAutoXY.push_back({x, y}); });
        REQUIRE(byAutoXY == byXY);

        std::vector<Point> byAutoPt;
        cg.ForEachTrue([&](auto p) { byAutoPt.push_back(p); });
        REQUIRE(byAutoPt == byXY);

        std::vector<Point> byPtVal;
        cg.ForEachTrue([&](Point p, const bool &v) {
            REQUIRE(v == true);
            byPtVal.push_back(p);
        });
        REQUIRE(byPtVal == byXY);

        std::vector<Point> byXYVal;
        cg.ForEachTrue([&](int x, int y, const bool &v) {
            REQUIRE(v == true);
            byXYVal.push_back({x, y});
        });
        REQUIRE(byXYVal == byXY);

        int countOnly = 0;
        cg.ForEachTrue([&](const bool &v) {
            REQUIRE(v == true);
            ++countOnly;
        });
        REQUIRE(countOnly == 4);

        // Mutating via (int, int, bool &)
        Grid<bool> mut = g.Duplicate();
        mut.ForEachTrue([](int x, int y, bool &v) {
            if(y == 0 && x == 1) {
                v = false;
            }
        });
        REQUIRE(mut(1, 0) == false);
        REQUIRE(mut(3, 0) == true);
        REQUIRE(mut(0, 2) == true);
        REQUIRE(mut(2, 2) == true);
    }

    SECTION("GridView and Slice local coordinates") {
        auto view = g.GetView();
        std::vector<Point> fromView;
        view.ForEachTrue([&](int x, int y) { fromView.push_back({x, y}); });
        REQUIRE(fromView == std::vector<Point>{{1, 0}, {3, 0}, {0, 2}, {2, 2}});

        const auto cview = cg.Slice(1, 0, 3, 3);
        std::vector<Point> fromSlice;
        cview.ForEachTrue([&](int x, int y) { fromSlice.push_back({x, y}); });
        REQUIRE(fromSlice == std::vector<Point>{{0, 0}, {2, 0}, {1, 2}});

        auto mutSlice = g.Slice(1, 0, 3, 3);
        mutSlice.ForEachTrue([](int x, int y, bool &v) {
            if(x == 2 && y == 0) {
                v = false;
            }
        });
        REQUIRE(g(3, 0) == false);
        g(3, 0) = true;
    }

    SECTION("GridSelection, RowSelection, and ColumnSelection") {
        GridSelection<bool> sel(g, {{0, 0}, {1, 0}, {2, 1}, {2, 2}});
        const auto &csel = sel;
        std::vector<Point> fromSel;
        csel.ForEachTrue([&](Point p) { fromSel.push_back(p); });
        REQUIRE(fromSel == std::vector<Point>{{1, 0}, {2, 2}});

        sel.ForEachTrue([](int x, int y, bool &v) {
            if(x == 2 && y == 2) {
                v = false;
            }
        });
        REQUIRE(g(2, 2) == false);
        g(2, 2) = true;

        RowSelection<bool> rsel(g, {0, 1});
        const auto &crsel = rsel;
        std::vector<Point> fromRows;
        crsel.ForEachTrue([&](int x, int y) { fromRows.push_back({x, y}); });
        REQUIRE(fromRows == std::vector<Point>{{1, 0}, {3, 0}});

        rsel.ForEachTrue([](int x, int y, bool &v) {
            if(x == 1 && y == 0) {
                v = false;
            }
        });
        REQUIRE(g(1, 0) == false);
        g(1, 0) = true;

        ColumnSelection<bool> colsel(g, {0, 2});
        const auto &ccols = colsel;
        std::vector<Point> fromCols;
        ccols.ForEachTrue([&](int x, int y) { fromCols.push_back({x, y}); });
        REQUIRE(fromCols == std::vector<Point>{{0, 2}, {2, 2}});

        colsel.ForEachTrue([](int x, int y, bool &v) {
            if(x == 0 && y == 2) {
                v = false;
            }
        });
        REQUIRE(g(0, 2) == false);
        g(0, 2) = true;
    }

    SECTION("Free function Gorgon::Containers::ForEachTrue") {
        std::vector<Point> out;
        Gorgon::Containers::ForEachTrue(g, [&](Point p) { out.push_back(p); });
        REQUIRE(out == std::vector<Point>{{1, 0}, {3, 0}, {0, 2}, {2, 2}});

        out.clear();
        Gorgon::Containers::ForEachTrue(cg, [&](int x, int y) { out.push_back({x, y}); });
        REQUIRE(out == std::vector<Point>{{1, 0}, {3, 0}, {0, 2}, {2, 2}});

        out.clear();
        Gorgon::Containers::ForEachTrue(g.GetView(), [&](int x, int y) { out.push_back({x, y}); });
        REQUIRE(out == std::vector<Point>{{1, 0}, {3, 0}, {0, 2}, {2, 2}});

        GridSelection<bool> sel(g, {{0, 0}, {1, 0}, {2, 2}});
        out.clear();
        Gorgon::Containers::ForEachTrue(sel, [&](Point p) { out.push_back(p); });
        REQUIRE(out == std::vector<Point>{{1, 0}, {2, 2}});

        RowSelection<bool> rsel(g, {2});
        out.clear();
        Gorgon::Containers::ForEachTrue(rsel, [&](int x, int y) { out.push_back({x, y}); });
        REQUIRE(out == std::vector<Point>{{0, 2}, {2, 2}});

        ColumnSelection<bool> colsel(g, {3});
        out.clear();
        Gorgon::Containers::ForEachTrue(colsel, [&](int x, int y) { out.push_back({x, y}); });
        REQUIRE(out == std::vector<Point>{{3, 0}});
    }

    SECTION("Truthy non-bool grid (Grid<int>)") {
        Grid<int> ints = {
            {0, 5, 0},
            {-2, 0, 9},
        };
        std::vector<std::pair<Point, int>> visited;
        ints.ForEachTrue([&](int x, int y, int &v) {
            visited.push_back({{x, y}, v});
        });
        REQUIRE(visited.size() == 3);
        REQUIRE(visited[0].first == Point{1, 0});
        REQUIRE(visited[0].second == 5);
        REQUIRE(visited[1].first == Point{0, 1});
        REQUIRE(visited[1].second == -2);
        REQUIRE(visited[2].first == Point{2, 1});
        REQUIRE(visited[2].second == 9);
    }
}

namespace GridJSONTest {
    enum class Terrain {
        Empty,
        Grass,
        Wall,
        Water,
    };

    DefineEnumStrings(Terrain,
        {Terrain::Empty, "Empty"},
        {Terrain::Grass, "Grass"},
        {Terrain::Wall,  "Wall"},
        {Terrain::Water, "Water"},
    );

    enum class PlainCode {
        Zero = 0,
        One = 1,
        Two = 2,
    };

    struct ReflectedTile {
        Terrain terrain = Terrain::Empty;
        int hp = 0;
        bool visited = false;

        DefineStructMembers(ReflectedTile, terrain, hp, visited)

        bool operator ==(const ReflectedTile &other) const {
            return terrain == other.terrain && hp == other.hp && visited == other.visited;
        }
    };

    struct CustomMemberTile {
        int id = 0;
        std::string label;

        Gorgon::Encoding::JSON::Value ToJSON() const {
            return Gorgon::Encoding::JSON::Value{
                {"id", id},
                {"label", label}
            };
        }

        static CustomMemberTile FromJSON(const Gorgon::Encoding::JSON::Value &val) {
            return CustomMemberTile{val["id"].Get<int>(), val["label"].Get<std::string>()};
        }

        bool operator ==(const CustomMemberTile &other) const {
            return id == other.id && label == other.label;
        }
    };

    struct TraitTile {
        int value = 0;

        bool operator ==(const TraitTile &other) const {
            return value == other.value;
        }
    };

    struct TraitTileTraits : GridTraits<TraitTile, TraitTileTraits> {
        static Gorgon::Encoding::JSON::Value ToJSON(const TraitTile &t) {
            return Gorgon::Encoding::JSON::Value(t.value * 10);
        }

        static TraitTile FromJSON(const Gorgon::Encoding::JSON::Value &val) {
            return TraitTile{val.Get<int>() / 10};
        }
    };
}

TEST_CASE("Grid JSON serialization", "[Grid][JSON]") {
    using Gorgon::Encoding::JSON;
    using Gorgon::Encoding::Json;

    SECTION("Primitives, bool, string, Point, and empty grid") {
        Grid<int> ints = {
            {1, 2, 3},
            {4, 5, 6},
        };
        auto intsJson = ToJSON(ints);
        REQUIRE(intsJson.IsObject());
        REQUIRE(intsJson["Width"].Get<int>() == 3);
        REQUIRE(intsJson["Height"].Get<int>() == 2);
        REQUIRE(intsJson["Data"].IsArray());
        REQUIRE(intsJson["Data"].GetCount() == 2);
        REQUIRE(intsJson["Data"][0].GetCount() == 3);
        REQUIRE(intsJson["Data"][1][2].Get<int>() == 6);

        auto intsOut = GridFromJSON<int>(intsJson);
        REQUIRE(intsOut == ints);

        Grid<int> intsInPlace;
        FromJSON(intsInPlace, intsJson);
        REQUIRE(intsInPlace == ints);

        // Encode/parse text roundtrip
        std::string encoded = Json.Encode(intsJson);
        auto parsed = Json.Parse(encoded);
        REQUIRE(GridFromJSON<int>(parsed) == ints);

        // Encoding::ToValue forwarding
        auto viaToValue = Gorgon::Encoding::ToValue(ints);
        REQUIRE(GridFromJSON<int>(viaToValue) == ints);
        REQUIRE(GridFromJSON<int>(Gorgon::Encoding::ToValue(ints.GetView())) == ints);

        // GridView Slice encoding
        auto sliceJson = ToJSON(ints.Slice(1, 0, 2, 2));
        REQUIRE(sliceJson["Width"].Get<int>() == 2);
        REQUIRE(sliceJson["Height"].Get<int>() == 2);
        auto sliceOut = GridFromJSON<int>(sliceJson);
        REQUIRE(sliceOut == Grid<int>{{2, 3}, {5, 6}});

        // Float grid
        Grid<float> floats = {{1.5f, -2.25f}};
        REQUIRE(GridFromJSON<float>(ToJSON(floats)) == floats);

        // Bool grid
        Grid<bool> bools = {
            {true, false},
            {false, true},
        };
        REQUIRE(GridFromJSON<bool>(ToJSON(bools)) == bools);

        // String grid
        Grid<std::string> strs = {{"a", "b"}, {"hello", ""}};
        REQUIRE(GridFromJSON<std::string>(ToJSON(strs)) == strs);

        // Geometry::Point grid
        Grid<Point> pts = {{{1, 2}, {3, 4}}};
        REQUIRE(GridFromJSON<Point>(ToJSON(pts)) == pts);

        // Empty 0x0 grid
        Grid<int> empty;
        auto emptyJson = ToJSON(empty);
        REQUIRE(emptyJson["Width"].Get<int>() == 0);
        REQUIRE(emptyJson["Height"].Get<int>() == 0);
        REQUIRE(emptyJson["Data"].GetCount() == 0);
        auto emptyOut = GridFromJSON<int>(emptyJson);
        REQUIRE(emptyOut.GetWidth() == 0);
        REQUIRE(emptyOut.GetHeight() == 0);
    }

    SECTION("Lowercase keys accepted on decode") {
        auto val = Json.Parse(R"({"width": 2, "height": 2, "data": [[10, 20], [30, 40]]})");
        auto g = GridFromJSON<int>(val);
        REQUIRE(g == Grid<int>{{10, 20}, {30, 40}});
    }

    SECTION("Upgraded and plain enums") {
        Grid<GridJSONTest::Terrain> map = {
            {GridJSONTest::Terrain::Empty, GridJSONTest::Terrain::Grass},
            {GridJSONTest::Terrain::Wall,  GridJSONTest::Terrain::Water},
        };
        auto val = ToJSON(map);
        REQUIRE(val["Data"][0][0].Get<std::string>() == "Empty");
        REQUIRE(val["Data"][0][1].Get<std::string>() == "Grass");
        REQUIRE(val["Data"][1][0].Get<std::string>() == "Wall");
        REQUIRE(val["Data"][1][1].Get<std::string>() == "Water");
        REQUIRE(GridFromJSON<GridJSONTest::Terrain>(val) == map);

        Grid<GridJSONTest::PlainCode> codes = {{GridJSONTest::PlainCode::Zero, GridJSONTest::PlainCode::Two}};
        auto codesVal = ToJSON(codes);
        REQUIRE(codesVal["Data"][0][0].Get<int>() == 0);
        REQUIRE(codesVal["Data"][0][1].Get<int>() == 2);
        REQUIRE(GridFromJSON<GridJSONTest::PlainCode>(codesVal) == codes);
    }

    SECTION("Reflected struct with upgraded enum field") {
        Grid<GridJSONTest::ReflectedTile> map = {
            {{GridJSONTest::Terrain::Grass, 10, true}, {GridJSONTest::Terrain::Wall, 50, false}},
        };
        auto val = ToJSON(map);
        REQUIRE(val["Data"][0][0]["terrain"].Get<std::string>() == "Grass");
        REQUIRE(val["Data"][0][0]["hp"].Get<int>() == 10);
        REQUIRE(val["Data"][0][0]["visited"].Get<bool>() == true);
        REQUIRE(GridFromJSON<GridJSONTest::ReflectedTile>(val) == map);
    }

    SECTION("Member ToJSON/FromJSON and Traits ToJSON/FromJSON hooks") {
        Grid<GridJSONTest::CustomMemberTile> members = {
            {{1, "alpha"}, {2, "beta"}},
        };
        auto mVal = ToJSON(members);
        REQUIRE(mVal["Data"][0][1]["label"].Get<std::string>() == "beta");
        REQUIRE(GridFromJSON<GridJSONTest::CustomMemberTile>(mVal) == members);

        Grid<GridJSONTest::TraitTile, GridJSONTest::TraitTileTraits> traitsGrid = {
            {{3}, {7}},
        };
        auto tVal = ToJSON(traitsGrid);
        REQUIRE(tVal["Data"][0][0].Get<int>() == 30);
        REQUIRE(tVal["Data"][0][1].Get<int>() == 70);
        auto tOut = GridFromJSON<GridJSONTest::TraitTile, GridJSONTest::TraitTileTraits>(tVal);
        REQUIRE(tOut == traitsGrid);
    }

    SECTION("Custom converter lambda overloads") {
        Grid<int> g = {{1, 2}, {3, 4}};
        auto enc = ToJSON(g, [](int x, int y, const int &v) {
            return JSON::Value(v + x * 10 + y * 100);
        });
        REQUIRE(enc["Data"][1][1].Get<int>() == 114);

        auto dec = GridFromJSON<int>(enc, [](int x, int y, const JSON::Value &v) {
            return v.Get<int>() - x * 10 - y * 100;
        });
        REQUIRE(dec == g);

        Grid<int> inPlace;
        FromJSON(inPlace, enc, [](Point p, const JSON::Value &v) {
            return v.Get<int>() - p.X * 10 - p.Y * 100;
        });
        REQUIRE(inPlace == g);
    }

    SECTION("SaveJSON and LoadJSON file roundtrip") {
        const auto tmpPath = (std::filesystem::temp_directory_path() / "gorgon_grid_json_test.json").string();
        Grid<GridJSONTest::Terrain> map = {
            {GridJSONTest::Terrain::Grass, GridJSONTest::Terrain::Wall},
            {GridJSONTest::Terrain::Empty, GridJSONTest::Terrain::Water},
        };
        SaveJSON(map, tmpPath, 2);

        auto loaded = LoadJSON<GridJSONTest::Terrain>(tmpPath);
        REQUIRE(loaded == map);

        Grid<GridJSONTest::Terrain> loadedInto;
        LoadJSON(loadedInto, tmpPath);
        REQUIRE(loadedInto == map);

        std::filesystem::remove(tmpPath);
    }

    SECTION("Validation errors and strong exception guarantee") {
        REQUIRE_THROWS_AS(GridFromJSON<int>(JSON::Value(42)), JSON::Error);
        REQUIRE_THROWS_AS(GridFromJSON<int>(Json.Parse(R"({"Height": 1, "Data": [[1]]})")), JSON::Error);
        REQUIRE_THROWS_AS(GridFromJSON<int>(Json.Parse(R"({"Width": 1, "Data": [[1]]})")), JSON::Error);
        REQUIRE_THROWS_AS(GridFromJSON<int>(Json.Parse(R"({"Width": 1, "Height": 1})")), JSON::Error);
        REQUIRE_THROWS_AS(GridFromJSON<int>(Json.Parse(R"({"Width": -1, "Height": 1, "Data": [[]]})")), JSON::Error);
        REQUIRE_THROWS_AS(GridFromJSON<int>(Json.Parse(R"({"Width": 1, "Height": 2, "Data": [[1]]})")), JSON::Error);
        REQUIRE_THROWS_AS(GridFromJSON<int>(Json.Parse(R"({"Width": 2, "Height": 1, "Data": [[1]]})")), JSON::Error);
        REQUIRE_THROWS_AS(GridFromJSON<GridJSONTest::Terrain>(Json.Parse(R"({"Width": 1, "Height": 1, "Data": [["Bogus"]]})")), JSON::Error);

        Grid<int> existing = {{7, 8}};
        REQUIRE_THROWS_AS(FromJSON(existing, Json.Parse(R"({"Width": 2, "Height": 1, "Data": [[1, "bad"]]})")), JSON::Error);
        REQUIRE(existing == Grid<int>{{7, 8}});
    }
}

TEST_CASE("FindPath totalCost output parameter", "[Grid][FindPath]") {
    constexpr float Sqrt2 = 1.4142135623730950488f;
    Grid<int> map = {
        {0, 0, 0, 0},
        {0, 1, 1, 0},
        {0, 0, 0, 0},
    };
    const Grid<int> &cmap = map;

    SECTION("4-way, 8-way diagonal, and coordinate overloads") {
        float cost = -1.0f;
        auto path4 = map.FindPath(Point{0, 0}, Point{3, 0}, cost, Connectivity::Four);
        REQUIRE(path4.GetCount() == 4);
        REQUIRE(std::abs(cost - 3.0f) < 1e-4f);

        cost = -1.0f;
        auto path4xy = cmap.FindPath(0, 0, 3, 0, cost, Connectivity::Four);
        REQUIRE(path4xy.GetCount() == 4);
        REQUIRE(std::abs(cost - 3.0f) < 1e-4f);

        Grid<int> open(3, 3, 0);
        cost = -1.0f;
        auto path8 = open.FindPath(Point{0, 0}, Point{2, 2}, cost, Connectivity::Eight);
        REQUIRE(path8.GetCount() == 3);
        REQUIRE(std::abs(cost - 2.0f * Sqrt2) < 1e-4f);
    }

    SECTION("Custom walkability and weighted MoveCost overloads") {
        Grid<int> weights = {
            {1, 5, 1},
            {1, 1, 1},
        };
        float cost = -1.0f;
        auto pWalk = weights.FindPath(Point{0, 0}, Point{2, 0}, [](int v) { return v > 0; }, cost, Connectivity::Four);
        REQUIRE(pWalk.GetCount() == 3);
        REQUIRE(std::abs(cost - 2.0f) < 1e-4f);

        cost = -1.0f;
        auto pWeighted = weights.FindPath(
            Point{0, 0}, Point{2, 0},
            [](int v) { return v > 0; },
            [](int, int to) { return float(to); },
            cost, Connectivity::Four
        );
        // Going down-right-right-up costs 1 + 1 + 1 + 1 = 4 vs straight across 5 + 1 = 6
        REQUIRE(pWeighted.GetCount() == 5);
        REQUIRE(std::abs(cost - 4.0f) < 1e-4f);
    }

    SECTION("Start equals goal, unreachable, blocked, out-of-bounds, and chaining") {
        float cost = 99.0f;
        auto same = map.FindPath(Point{0, 0}, Point{0, 0}, cost);
        REQUIRE(same.GetCount() == 1);
        REQUIRE(cost == 0.0f);

        // Blocked goal
        cost = 0.0f;
        auto blocked = map.FindPath(Point{0, 0}, Point{1, 1}, cost);
        REQUIRE(blocked.IsEmpty());
        REQUIRE(std::isinf(cost));
        REQUIRE(cost > 0.0f);
        REQUIRE_FALSE(cost <= 10.0f);

        // Out of bounds
        cost = 0.0f;
        auto oob = map.FindPath(Point{0, 0}, Point{10, 10}, cost);
        REQUIRE(oob.IsEmpty());
        REQUIRE(std::isinf(cost));

        // Completely walled off
        Grid<int> walled = {
            {0, 1, 0},
            {1, 1, 0},
            {0, 0, 0},
        };
        cost = 0.0f;
        auto unreach = walled.FindPath(Point{0, 0}, Point{2, 2}, cost, Connectivity::Four);
        REQUIRE(unreach.IsEmpty());
        REQUIRE(std::isinf(cost));

        // Chaining still works with cost output parameter
        Grid<bool> hl(map.GetSize(), false);
        cost = -1.0f;
        map.FindPath(Point{0, 0}, Point{3, 0}, cost, Connectivity::Four).On(hl).Fill(true);
        REQUIRE(std::abs(cost - 3.0f) < 1e-4f);
        REQUIRE(hl(0, 0) == true);
        REQUIRE(hl(3, 0) == true);
    }
}

TEST_CASE("ReachableCells single-pass Dijkstra movement range", "[Grid][ReachableCells]") {
    SECTION("4-way, 8-way diagonal cost, and corner cutting") {
        Grid<int> open(5, 5, 0);
        const Grid<int> &copen = open;

        auto r4 = open.ReachableCells(Point{2, 2}, 1.0f, Connectivity::Four);
        REQUIRE(r4.GetCount() == 5);
        REQUIRE(r4.Contains({2, 2}));
        REQUIRE(r4.Contains({1, 2}));
        REQUIRE(r4.Contains({3, 2}));
        REQUIRE(r4.Contains({2, 1}));
        REQUIRE(r4.Contains({2, 3}));

        auto r4NoOrigin = copen.ReachableCells(2, 2, 1.0f, Connectivity::Four, false);
        REQUIRE(r4NoOrigin.GetCount() == 4);
        REQUIRE_FALSE(r4NoOrigin.Contains({2, 2}));

        // Diagonal cost is sqrt(2) > 1.0, so budget 1.0 only reaches orthogonal neighbors
        auto r8Budget1 = open.ReachableCells(Point{2, 2}, 1.0f, Connectivity::Eight);
        REQUIRE(r8Budget1.GetCount() == 5);

        // Budget 1.5 includes all 4 diagonals too (9 cells total)
        auto r8Budget15 = open.ReachableCells(Point{2, 2}, 1.5f, Connectivity::Eight);
        REQUIRE(r8Budget15.GetCount() == 9);

        // Corner cutting blocked vs allowed
        Grid<int> corner = {
            {0, 1, 0},
            {1, 0, 0},
            {0, 0, 0},
        };
        auto noCut = corner.ReachableCells(Point{1, 1}, 2.0f, Connectivity::Eight, true, false);
        REQUIRE_FALSE(noCut.Contains({0, 0}));
        auto cut = corner.ReachableCells(Point{1, 1}, 2.0f, Connectivity::Eight, true, true);
        REQUIRE(cut.Contains({0, 0}));
    }

    SECTION("Weighted, fractional road (< 1.0), and negative blocking MoveCost") {
        // 0 = normal (1.0), 2 = road (0.5), 3 = mud (2.0), -1 = impassable
        Grid<int> terrain = {
            {0, 2, 2, 2, 2, 2},
            {0, 3, -1, 0, 0, 0},
        };
        auto isWalk = [](int v) { return v >= 0; };
        auto costFn = [](int, int to) {
            if(to == 2) return 0.5f;
            if(to == 3) return 2.0f;
            return 1.0f;
        };

        // With budget 2.0, road reaches (4, 0) at cost 2.0 (4 steps!), mud at (1, 1) costs 0.5 + 2.0 = 2.5
        auto reachable = terrain.ReachableCells(Point{0, 0}, 2.0f, isWalk, costFn, Connectivity::Four);
        REQUIRE(reachable.Contains({0, 0}));
        REQUIRE(reachable.Contains({1, 0}));
        REQUIRE(reachable.Contains({2, 0}));
        REQUIRE(reachable.Contains({3, 0}));
        REQUIRE(reachable.Contains({4, 0}));
        REQUIRE_FALSE(reachable.Contains({5, 0}));
        REQUIRE(reachable.Contains({0, 1}));
        REQUIRE_FALSE(reachable.Contains({1, 1}));
        REQUIRE_FALSE(reachable.Contains({2, 1}));

        auto reachable25 = terrain.ReachableCells(Point{0, 0}, 2.5f, isWalk, costFn, Connectivity::Four);
        REQUIRE(reachable25.Contains({5, 0}));
        REQUIRE(reachable25.Contains({1, 1}));
        REQUIRE_FALSE(reachable25.Contains({2, 1}));

        // Negative MoveCost blocks movement even if isWalkable returns true
        auto blockedByCost = terrain.ReachableCells(
            Point{0, 0}, 5.0f,
            [](int) { return true; },
            [](int, int to) { return to == -1 ? -1.0f : (to == 2 ? 0.5f : 1.0f); },
            Connectivity::Four
        );
        REQUIRE_FALSE(blockedByCost.Contains({2, 1}));
    }

    SECTION("Edge cases, unwalkable origin, Slice, hex connectivity, and chaining") {
        Grid<int> map = {
            {1, 0, 0},
            {0, 0, 1},
            {0, 0, 0},
        };
        // Unwalkable origin still expands to walkable neighbors
        auto fromBlocked = map.ReachableCells(Point{0, 0}, 1.0f, Connectivity::Four);
        REQUIRE(fromBlocked.Contains({0, 0}));
        REQUIRE(fromBlocked.Contains({1, 0}));
        REQUIRE(fromBlocked.Contains({0, 1}));

        // maxCost == 0
        auto zeroBudget = map.ReachableCells(Point{1, 0}, 0.0f, Connectivity::Four, true);
        REQUIRE(zeroBudget.GetCount() == 1);
        REQUIRE(zeroBudget.Contains({1, 0}));
        auto zeroNoOrigin = map.ReachableCells(Point{1, 0}, 0.0f, Connectivity::Four, false);
        REQUIRE(zeroNoOrigin.IsEmpty());

        // maxCost < 0 and out of bounds
        REQUIRE(map.ReachableCells(Point{1, 0}, -1.0f).IsEmpty());
        REQUIRE(map.ReachableCells(Point{9, 9}, 5.0f).IsEmpty());

        // Free function on Grid & GridView Slice
        Grid<int> big(6, 6, 0);
        auto slice = big.Slice(2, 2, 3, 3);
        auto sliceReach = ReachableCells(slice, Point{0, 0}, 1.0f, Connectivity::Four);
        REQUIRE(sliceReach.GetCount() == 3);
        REQUIRE(sliceReach.Contains({0, 0}));
        REQUIRE(sliceReach.Contains({1, 0}));
        REQUIRE(sliceReach.Contains({0, 1}));

        auto hexReach = ReachableCells(big, Point{2, 2}, 1.0f, Connectivity::HexPointyOdd);
        REQUIRE(hexReach.GetCount() == 7); // origin + 6 hex neighbors

        // Chaining
        Grid<bool> hl(map.GetSize(), false);
        map.ReachableCells(Point{1, 0}, 1.0f, Connectivity::Four).On(hl).Fill(true);
        REQUIRE(hl(1, 0) == true);
        REQUIRE(hl(2, 0) == true);
        REQUIRE(hl(1, 1) == true);
        REQUIRE(hl(0, 0) == false);
    }

    SECTION("Matches FindPath cost <= maxCost across every cell of a weighted obstacle map") {
        // 0 = blocked, 1 = normal, 2 = heavy, 3 = road (0.5)
        Grid<int> map = {
            {1, 1, 0, 1, 1, 1},
            {1, 3, 3, 3, 2, 1},
            {0, 2, 0, 1, 0, 1},
            {1, 1, 1, 1, 1, 1},
            {1, 0, 2, 2, 1, 1},
        };
        auto isWalk = [](int v) { return v > 0; };
        auto costFn = [](int, int to) {
            if(to == 3) return 0.5f;
            if(to == 2) return 2.0f;
            return 1.0f;
        };
        const Point origin{0, 0};
        const float maxCost = 3.5f;

        for(auto conn : {Connectivity::Four, Connectivity::Eight}) {
            auto reachable = map.ReachableCells(origin, maxCost, isWalk, costFn, conn, true, false);
            for(int y = 0; y < map.GetHeight(); ++y) {
                for(int x = 0; x < map.GetWidth(); ++x) {
                    const Point p{x, y};
                    float cost = 0.0f;
                    map.FindPath(origin, p, isWalk, costFn, cost, conn, false);
                    const bool expected = (p == origin) || (cost <= maxCost + 1e-5f);
                    REQUIRE(reachable.Contains(p) == expected);
                }
            }
        }
    }
}

TEST_CASE("Min, Max, MinMax, MinLocation, and MaxLocation algorithms", "[Grid][GridView][GridSelection][MinMax]") {
    Grid<int> g = {
        {5,  -3, 12},
        {8,   0,  4},
        {1,   9, -3},
    };

    SECTION("Grid and GridView Slice") {
        REQUIRE(g.Min() == -3);
        REQUIRE(g.Max() == 12);
        auto [mn, mx] = g.MinMax();
        REQUIRE(mn == -3);
        REQUIRE(mx == 12);
        REQUIRE(g.MinLocation() == Point{1, 0});
        REQUIRE(g.MaxLocation() == Point{2, 0});

        // Free functions
        REQUIRE(Min(g) == -3);
        REQUIRE(Max(g) == 12);
        REQUIRE(MinMax(g) == std::pair<int, int>{-3, 12});
        REQUIRE(MinLocation(g) == Point{1, 0});
        REQUIRE(MaxLocation(g) == Point{2, 0});

        // Slice sub-view (local coordinates)
        auto s = g.Slice(0, 1, 2, 2); // {{8, 0}, {1, 9}}
        REQUIRE(s.Min() == 0);
        REQUIRE(s.Max() == 9);
        REQUIRE(s.MinMax() == std::pair<int, int>{0, 9});
        REQUIRE(s.MinLocation() == Point{1, 0});
        REQUIRE(s.MaxLocation() == Point{1, 1});
    }

    SECTION("Float and bool grids") {
        Grid<float> f = {{1.5f, -2.5f}, {3.25f, 0.0f}};
        REQUIRE(f.Min() == -2.5f);
        REQUIRE(f.Max() == 3.25f);
        REQUIRE(f.MinLocation() == Point{1, 0});
        REQUIRE(f.MaxLocation() == Point{0, 1});

        Grid<bool> b = {{false, true}, {false, false}};
        REQUIRE(b.Min() == false);
        REQUIRE(b.Max() == true);
        REQUIRE(b.MinMax() == std::pair<bool, bool>{false, true});
    }

    SECTION("GridSelection, RowSelection, and ColumnSelection") {
        GridSelection<int> sel(g, {{0, 0}, {2, 1}, {0, 2}}); // 5, 4, 1
        REQUIRE(sel.Min() == 1);
        REQUIRE(sel.Max() == 5);
        REQUIRE(sel.MinMax() == std::pair<int, int>{1, 5});
        REQUIRE(sel.MinLocation() == Point{0, 2});
        REQUIRE(sel.MaxLocation() == Point{0, 0});

        RowSelection<int> rs(g, {1, 2});
        REQUIRE(rs.Min() == -3);
        REQUIRE(rs.Max() == 9);
        REQUIRE(rs.MinMax() == std::pair<int, int>{-3, 9});
        REQUIRE(rs.MinLocation() == Point{2, 2});
        REQUIRE(rs.MaxLocation() == Point{1, 2});

        ColumnSelection<int> cs(g, {0, 1});
        REQUIRE(cs.Min() == -3);
        REQUIRE(cs.Max() == 9);
        REQUIRE(cs.MinMax() == std::pair<int, int>{-3, 9});
        REQUIRE(cs.MinLocation() == Point{1, 0});
        REQUIRE(cs.MaxLocation() == Point{1, 2});
    }

    SECTION("Custom comparator on structs") {
        struct Item { int score; };
        Grid<Item> items = {{{30}, {10}}, {{50}, {20}}};
        auto cmp = [](const Item &a, const Item &b) { return a.score < b.score; };
        REQUIRE(items.Min(cmp).score == 10);
        REQUIRE(items.Max(cmp).score == 50);
        auto [mn, mx] = items.MinMax(cmp);
        REQUIRE(mn.score == 10);
        REQUIRE(mx.score == 50);
        REQUIRE(items.MinLocation(cmp) == Point{1, 0});
        REQUIRE(items.MaxLocation(cmp) == Point{0, 1});
    }

    SECTION("Empty grid and selections assert in Debug") {
#ifndef NDEBUG
        Grid<int> empty;
        REQUIRE_THROWS(empty.Min());
        REQUIRE_THROWS(empty.Max());
        REQUIRE_THROWS(empty.MinMax());
        REQUIRE_THROWS(empty.MinLocation());
        REQUIRE_THROWS(empty.MaxLocation());

        GridSelection<int> emptySel(g, {});
        REQUIRE_THROWS(emptySel.Min());
        REQUIRE_THROWS(emptySel.MinMax());

        RowSelection<int> emptyRows(g, {});
        REQUIRE_THROWS(emptyRows.Min());

        ColumnSelection<int> emptyCols(g, {});
        REQUIRE_THROWS(emptyCols.Max());
#endif
    }
}

namespace GridResourceTest {
    struct MultiLayerTile {
        std::vector<GridJSONTest::Terrain> tiles;
        bool walkable = false;
        int runtimeTemp = 99;

        DefineStructMembers(MultiLayerTile, tiles, walkable)
    };

    struct MemberBinaryTile {
        int a = 0;
        std::string name;

        void WriteBinary(Gorgon::Resource::GridBinaryWriter &w) const {
            w.WriteVarInt(a);
            w.WriteString(name);
        }

        static MemberBinaryTile ReadBinary(Gorgon::Resource::GridBinaryReader &r) {
            MemberBinaryTile t;
            t.a = static_cast<int>(r.ReadVarInt());
            t.name = r.ReadString();
            return t;
        }

        bool operator ==(const MemberBinaryTile &other) const {
            return a == other.a && name == other.name;
        }
    };

    struct TraitsBinaryTile {
        int id = 0;

        bool operator ==(const TraitsBinaryTile &other) const {
            return id == other.id;
        }
    };

    struct TraitsBinaryTileTraits : GridTraits<TraitsBinaryTile, TraitsBinaryTileTraits> {
        static void WriteBinary(Gorgon::Resource::GridBinaryWriter &w, const TraitsBinaryTile &t) {
            w.WriteVarInt(t.id * 3);
        }

        static TraitsBinaryTile ReadBinary(Gorgon::Resource::GridBinaryReader &r) {
            return TraitsBinaryTile{static_cast<int>(r.ReadVarInt()) / 3};
        }
    };

    struct RichTile {
        GridJSONTest::Terrain terrain = GridJSONTest::Terrain::Empty;
        int elevation = 0;
        bool visible = false;
        float temp = 0.0f;
        std::string tag;
        std::vector<GridJSONTest::Terrain> layers;
    };
}

TEST_CASE("Resource::Grid binary serialization, auto-narrowing, LZMA, and JSON bridge", "[Grid][Resource]") {
    namespace Res = Gorgon::Resource;
    using StorageFormat = Res::Grid::StorageFormat;

    SECTION("Auto-narrowing integral formats, cross-type load, and overflow check") {
        Res::Grid res;

        Grid<int> u8 = {{0, 10}, {200, 255}};
        res.FromGrid(u8);
        REQUIRE(res.GetStorageFormat() == StorageFormat::UInt8);
        REQUIRE(res.GetRawData().size() == 4);
        REQUIRE(res.ToGrid<int>() == u8);
        REQUIRE(res.ToGrid<size_t>() == Grid<size_t>{{0, 10}, {200, 255}});
        REQUIRE(res.ToGrid<uint8_t>() == Grid<uint8_t>{{0, 10}, {200, 255}});

        Grid<int> i8 = {{-50, 0}, {50, 127}};
        res.FromGrid(i8);
        REQUIRE(res.GetStorageFormat() == StorageFormat::Int8);
        REQUIRE(res.GetRawData().size() == 4);
        REQUIRE(res.ToGrid<int>() == i8);
        REQUIRE_THROWS_AS(res.ToGrid<uint8_t>(), std::runtime_error);

        Grid<int> u16 = {{0, 300}, {50000, 65535}};
        res.FromGrid(u16);
        REQUIRE(res.GetStorageFormat() == StorageFormat::UInt16);
        REQUIRE(res.GetRawData().size() == 8);
        REQUIRE(res.ToGrid<uint16_t>() == Grid<uint16_t>{{0, 300}, {50000, 65535}});
        REQUIRE_THROWS_AS(res.ToGrid<uint8_t>(), std::runtime_error);

        Grid<int> i16 = {{-1000, 0}, {1000, 32767}};
        res.FromGrid(i16);
        REQUIRE(res.GetStorageFormat() == StorageFormat::Int16);
        REQUIRE(res.ToGrid<int>() == i16);

        Grid<int> i32 = {{-100000, 0}, {100000, 2000000000}};
        res.FromGrid(i32);
        REQUIRE(res.GetStorageFormat() == StorageFormat::Int32);
        REQUIRE(res.ToGrid<int>() == i32);

        Grid<int64_t> i64 = {{int64_t(-5000000000LL), int64_t(5000000000LL)}};
        res.FromGrid(i64);
        REQUIRE(res.GetStorageFormat() == StorageFormat::Int64);
        REQUIRE(res.ToGrid<int64_t>() == i64);
        REQUIRE_THROWS_AS(res.ToGrid<int32_t>(), std::runtime_error);
    }

    SECTION("Enums, bool, float, double, string, Point, and empty grid") {
        Res::Grid res;

        Grid<GridJSONTest::Terrain> terrain = {
            {GridJSONTest::Terrain::Empty, GridJSONTest::Terrain::Grass},
            {GridJSONTest::Terrain::Wall,  GridJSONTest::Terrain::Water},
        };
        res.FromGrid(terrain);
        REQUIRE(res.GetStorageFormat() == StorageFormat::UInt8);
        REQUIRE(res.GetRawData().size() == 4);
        REQUIRE(res.ToGrid<GridJSONTest::Terrain>() == terrain);

        Grid<bool> bools = {{true, false}, {false, true}};
        res.FromGrid(bools);
        REQUIRE(res.GetStorageFormat() == StorageFormat::Bool);
        REQUIRE(res.GetRawData().size() == 4);
        REQUIRE(res.ToGrid<bool>() == bools);

        Grid<float> floats = {{1.5f, -2.25f}};
        res.FromGrid(floats);
        REQUIRE(res.GetStorageFormat() == StorageFormat::Float32);
        REQUIRE(res.ToGrid<float>() == floats);

        Grid<double> doubles = {{3.141592653589793, -12345.6789}};
        res.FromGrid(doubles);
        REQUIRE(res.GetStorageFormat() == StorageFormat::Float64);
        REQUIRE(res.ToGrid<double>() == doubles);

        Grid<std::string> strs = {{"hello", ""}, {"world", "tile_42"}};
        res.FromGrid(strs);
        REQUIRE(res.GetStorageFormat() == StorageFormat::Custom);
        REQUIRE(res.ToGrid<std::string>() == strs);

        Grid<Point> pts = {{{1, -2}, {300, 400}}};
        res.FromGrid(pts);
        REQUIRE(res.ToGrid<Point>() == pts);

        Grid<int> empty;
        res.FromGrid(empty);
        REQUIRE(res.GetWidth() == 0);
        REQUIRE(res.GetHeight() == 0);
        REQUIRE(res.GetRawData().empty());
        auto emptyOut = res.ToGrid<int>();
        REQUIRE(emptyOut.GetWidth() == 0);
        REQUIRE(emptyOut.GetHeight() == 0);
    }

    SECTION("Multi-layer vector<enum> and reflected struct with temporary field") {
        using T = GridJSONTest::Terrain;
        Res::Grid res;

        Grid<std::vector<T>> layers = {
            {{T::Empty}, {T::Grass, T::Wall}},
            {{}, {T::Water, T::Grass, T::Wall}},
        };
        res.FromGrid(layers);
        REQUIRE(res.GetStorageFormat() == StorageFormat::VectorInt);
        // 2-byte header (lenFmt, valFmt) + 4 length bytes + 6 value bytes = 12 bytes
        REQUIRE(res.GetRawData().size() == 12);
        auto layersOut = res.ToGrid<std::vector<T>>();
        REQUIRE((layersOut == layers));

        Grid<GridResourceTest::MultiLayerTile> structs(2, 1);
        structs(0, 0).tiles = {T::Grass, T::Wall};
        structs(0, 0).walkable = false;
        structs(0, 0).runtimeTemp = 777;
        structs(1, 0).tiles = {T::Empty};
        structs(1, 0).walkable = true;
        structs(1, 0).runtimeTemp = 888;

        res.FromGrid(structs);
        REQUIRE(res.GetStorageFormat() == StorageFormat::Custom);
        auto out = res.ToGrid<GridResourceTest::MultiLayerTile>();
        REQUIRE((out(0, 0).tiles == structs(0, 0).tiles));
        REQUIRE(out(0, 0).walkable == false);
        REQUIRE(out(0, 0).runtimeTemp == 99);
        REQUIRE((out(1, 0).tiles == structs(1, 0).tiles));
        REQUIRE(out(1, 0).walkable == true);
        REQUIRE(out(1, 0).runtimeTemp == 99);
    }

    SECTION("Member hooks, Traits hooks, and custom lambda overloads") {
        Res::Grid res;

        Grid<GridResourceTest::MemberBinaryTile> members = {
            {{10, "north"}, {-42, "south"}},
        };
        res.FromGrid(members);
        REQUIRE(res.ToGrid<GridResourceTest::MemberBinaryTile>() == members);

        Grid<GridResourceTest::TraitsBinaryTile, GridResourceTest::TraitsBinaryTileTraits> traitsGrid = {
            {{5}, {-9}},
        };
        res.FromGrid(traitsGrid);
        REQUIRE((res.ToGrid<GridResourceTest::TraitsBinaryTile, GridResourceTest::TraitsBinaryTileTraits>()) == traitsGrid);

        Grid<int> custom = {{1, 2}, {3, 4}};
        res.FromGrid(custom, [](Res::GridBinaryWriter &w, const int &v) {
            w.WriteVarInt(v * 100);
        });
        auto customOut = res.ToGrid<int>([](Res::GridBinaryReader &r) {
            return static_cast<int>(r.ReadVarInt()) / 100;
        });
        REQUIRE(customOut == custom);
    }

    SECTION("Resource::File .gor roundtrip (LZMA, None, late loading, Discard)") {
        const auto tmpGor = (std::filesystem::temp_directory_path() / "gorgon_grid_res_test.gor").string();

        Grid<int> map(16, 16);
        for(int y = 0; y < 16; ++y) {
            for(int x = 0; x < 16; ++x) {
                map(x, y) = (x + y) % 5;
            }
        }

        {
            Res::File f;
            auto &rLzma = *new Res::Grid();
            rLzma.SetName("map_lzma");
            rLzma.SetCompression(Res::GID::LZMA);
            rLzma.SetFormatVersion(3);
            rLzma.SetTypeTag("TileMap");
            rLzma.FromGrid(map);
            f.Root().Add(rLzma);

            auto &rRaw = *new Res::Grid();
            rRaw.SetName("map_raw");
            rRaw.SetCompression(Res::GID::None);
            rRaw.SetLateLoading(true);
            rRaw.FromGrid(map);
            f.Root().Add(rRaw);

            f.Save(tmpGor);
        }

        {
            Res::File f2;
            f2.LoadFile(tmpGor);

            auto &rLzma = f2.Root().Get<Res::Grid>(0);
            REQUIRE(rLzma.IsLoaded());
            REQUIRE(rLzma.GetFormatVersion() == 3);
            REQUIRE(rLzma.GetTypeTag() == "TileMap");
            REQUIRE(rLzma.GetStorageFormat() == StorageFormat::UInt8);
            REQUIRE(rLzma.ToGrid<int>() == map);

            auto &rRaw = f2.Root().Get<Res::Grid>(1);
            REQUIRE_FALSE(rRaw.IsLoaded());
            // ToGrid triggers late Load() automatically
            REQUIRE(rRaw.ToGrid<int>() == map);
            REQUIRE(rRaw.IsLoaded());

            rRaw.Discard();
            REQUIRE_FALSE(rRaw.IsLoaded());
            REQUIRE(rRaw.GetRawData().empty());
        }

        std::filesystem::remove(tmpGor);
    }

    SECTION("ImportJSON -> .gor -> ExportJSON end-to-end roundtrip") {
        const auto tmpJsonIn  = (std::filesystem::temp_directory_path() / "gorgon_grid_in.json").string();
        const auto tmpGor     = (std::filesystem::temp_directory_path() / "gorgon_grid_json.gor").string();
        const auto tmpJsonOut = (std::filesystem::temp_directory_path() / "gorgon_grid_out.json").string();

        Grid<GridJSONTest::Terrain> map = {
            {GridJSONTest::Terrain::Grass, GridJSONTest::Terrain::Wall},
            {GridJSONTest::Terrain::Empty, GridJSONTest::Terrain::Water},
        };
        SaveJSON(map, tmpJsonIn, 2);

        {
            Res::File f;
            auto &r = *new Res::Grid();
            r.SetName("baked");
            Res::ImportJSON<GridJSONTest::Terrain>(r, tmpJsonIn);
            f.Root().Add(r);
            f.Save(tmpGor);
        }

        {
            Res::File f2;
            f2.LoadFile(tmpGor);
            auto &r = f2.Root().Get<Res::Grid>(0);
            Res::ExportJSON<GridJSONTest::Terrain>(r, tmpJsonOut, 2);
        }

        REQUIRE(LoadJSON<GridJSONTest::Terrain>(tmpJsonOut) == map);

        std::filesystem::remove(tmpJsonIn);
        std::filesystem::remove(tmpGor);
        std::filesystem::remove(tmpJsonOut);
    }

    SECTION("Zero-copy projection FromGrid/ToGrid preserves auto-packing") {
        using T = GridJSONTest::Terrain;
        Res::Grid res;

        using RichTile = GridResourceTest::RichTile;

        Grid<RichTile> map(3, 2);
        map(0, 0) = {T::Grass, -10, true,  1.5f,  "a", {T::Empty, T::Grass}};
        map(1, 0) = {T::Wall,   50, false, -2.0f, "b", {T::Wall}};
        map(2, 0) = {T::Water,   0, true,  0.25f, "",  {}};
        map(0, 1) = {T::Empty, -50, false, 3.0f,  "c", {T::Water, T::Grass, T::Wall}};
        map(1, 1) = {T::Grass, 120, true,  4.5f,  "d", {T::Grass}};
        map(2, 1) = {T::Wall,   12, false, 0.0f,  "e", {T::Empty}};

        // Struct -> enum (auto-packed to UInt8, 1 byte/cell)
        res.FromGrid(map, [](const RichTile &t) { return t.terrain; });
        REQUIRE(res.GetStorageFormat() == StorageFormat::UInt8);
        REQUIRE(res.GetRawData().size() == 6);
        auto outTerrain = res.ToGrid<RichTile>([](T t) {
            RichTile r;
            r.terrain = t;
            return r;
        });
        REQUIRE(outTerrain(0, 0).terrain == T::Grass);
        REQUIRE(outTerrain(1, 0).terrain == T::Wall);
        REQUIRE(outTerrain(2, 0).terrain == T::Water);
        REQUIRE(outTerrain(0, 1).terrain == T::Empty);

        // Struct -> vector<enum> by const reference (auto-packed to VectorInt)
        res.FromGrid(map, [](const RichTile &t) -> const std::vector<T> & { return t.layers; });
        REQUIRE(res.GetStorageFormat() == StorageFormat::VectorInt);
        auto outLayers = res.ToGrid<RichTile>([](std::vector<T> v) {
            RichTile r;
            r.layers = std::move(v);
            return r;
        });
        REQUIRE((outLayers(0, 0).layers == map(0, 0).layers));
        REQUIRE((outLayers(2, 0).layers == map(2, 0).layers));
        REQUIRE((outLayers(0, 1).layers == map(0, 1).layers));

        // Struct -> int (auto-packed to Int8)
        res.FromGrid(map, [](const RichTile &t) { return t.elevation; });
        REQUIRE(res.GetStorageFormat() == StorageFormat::Int8);
        REQUIRE(res.GetRawData().size() == 6);
        auto outElev = res.ToGrid<RichTile>([](int e) {
            RichTile r;
            r.elevation = e;
            return r;
        });
        REQUIRE(outElev(0, 1).elevation == -50);
        REQUIRE(outElev(1, 1).elevation == 120);

        // Struct -> bool (Bool)
        res.FromGrid(map, [](const RichTile &t) { return t.visible; });
        REQUIRE(res.GetStorageFormat() == StorageFormat::Bool);
        REQUIRE(res.GetRawData().size() == 6);
        auto outVis = res.ToGrid<RichTile>([](bool v) {
            RichTile r;
            r.visible = v;
            return r;
        });
        REQUIRE(outVis(0, 0).visible == true);
        REQUIRE(outVis(1, 0).visible == false);

        // Struct -> float (Float32)
        res.FromGrid(map, [](const RichTile &t) { return t.temp; });
        REQUIRE(res.GetStorageFormat() == StorageFormat::Float32);
        auto outTemp = res.ToGrid<RichTile>([](float f) {
            RichTile r;
            r.temp = f;
            return r;
        });
        REQUIRE(outTemp(2, 0).temp == 0.25f);
        REQUIRE(outTemp(1, 1).temp == 4.5f);

        // Struct -> string (Custom)
        res.FromGrid(map, [](const RichTile &t) -> const std::string & { return t.tag; });
        REQUIRE(res.GetStorageFormat() == StorageFormat::Custom);
        auto outTag = res.ToGrid<RichTile>([](std::string s) {
            RichTile r;
            r.tag = std::move(s);
            return r;
        });
        REQUIRE(outTag(0, 0).tag == "a");
        REQUIRE(outTag(2, 0).tag == "");
        REQUIRE(outTag(2, 1).tag == "e");

        // .gor save/load roundtrip with projected enum
        const auto tmpGor = (std::filesystem::temp_directory_path() / "gorgon_grid_proj_test.gor").string();
        {
            Res::File f;
            auto &r = f.Root().CreateNew<Res::Grid>();
            r.FromGrid(map, [](const RichTile &t) { return t.terrain; });
            f.Save(tmpGor);
        }
        {
            Res::File f2;
            f2.LoadFile(tmpGor);
            auto &r = f2.Root().Get<Res::Grid>(0);
            REQUIRE(r.GetStorageFormat() == StorageFormat::UInt8);
            auto loaded = r.ToGrid<RichTile>([](T t) {
                RichTile rt;
                rt.terrain = t;
                return rt;
            });
            REQUIRE(loaded(1, 1).terrain == T::Grass);
            REQUIRE(loaded(2, 1).terrain == T::Wall);
        }
        std::filesystem::remove(tmpGor);
    }
}

TEST_CASE("Grid NeighborMask and NeighborMasks autotiling", "[Grid][NeighborMask]") {
    SECTION("4-way bit positions and outOfBoundsMatches") {
        Grid<int> g(3, 3, 0);
        g(1, 1) = 1;
        g(1, 0) = 1; // N
        g(2, 1) = 1; // E
        REQUIRE(g.NeighborMask(1, 1, Connectivity::Four) ==
                (NeighborBit::Four::North | NeighborBit::Four::East));
        // (0,0)=0, (1,0)=1 (E != 0), (0,1)=0 (S == 0)
        REQUIRE(g.NeighborMask(Gorgon::Geometry::Point{0, 0}, Connectivity::Four, false) ==
                NeighborBit::Four::South);
        REQUIRE(g.NeighborMask(Gorgon::Geometry::Point{0, 0}, Connectivity::Four, true) ==
                (NeighborBit::Four::North | NeighborBit::Four::South | NeighborBit::Four::West));
        REQUIRE(g.NeighborMask(-1, 0, Connectivity::Four, true) == 0);

        g(1, 2) = 1; // S
        g(0, 1) = 1; // W
        REQUIRE(g.NeighborMask(1, 1, Connectivity::Four) == 0b1111);
        REQUIRE(g.NeighborMask(1, 0, Connectivity::Four, true) ==
                (NeighborBit::Four::North | NeighborBit::Four::South));
        REQUIRE(g.NeighborMask(1, 0, Connectivity::Four, false) ==
                NeighborBit::Four::South);
    }

    SECTION("8-way clockwise bits") {
        Grid<int> g(3, 3, 0);
        g(1, 1) = 1;
        g(1, 0) = 1; // N
        g(2, 0) = 1; // NE
        g(2, 2) = 1; // SE
        g(0, 2) = 1; // SW
        g(0, 0) = 1; // NW
        const uint8_t expected =
            NeighborBit::Eight::N | NeighborBit::Eight::NE |
            NeighborBit::Eight::SE | NeighborBit::Eight::SW |
            NeighborBit::Eight::NW;
        REQUIRE(g.NeighborMask(1, 1, Connectivity::Eight) == expected);

        g.Fill(1);
        REQUIRE(g.NeighborMask(1, 1, Connectivity::Eight) == 0xFF);
        REQUIRE(g.NeighborMask(0, 0, Connectivity::Eight, true) == 0xFF);
    }

    SECTION("6-way hex connectivity and sliced view origin parity") {
        // Pointy-top odd-r: row 1 is shifted right by +0.5
        Grid<int> g(5, 5, 0);
        g(2, 1) = 1;
        g(3, 0) = 1; // NE of (2,1)
        g(3, 1) = 1; // E  of (2,1)
        g(2, 2) = 1; // SW of (2,1)
        const uint8_t expectedPointy =
            NeighborBit::HexPointy::NE | NeighborBit::HexPointy::E | NeighborBit::HexPointy::SW;
        REQUIRE(g.NeighborMask(2, 1, Connectivity::HexPointyOdd) == expectedPointy);
        // Slice starting at (1, 1) makes (1, 0) in slice == (2, 1) in parent (shifted row)
        REQUIRE(g.Slice(1, 1, 3, 3).NeighborMask(1, 0, Connectivity::HexPointyOdd, false) ==
                (NeighborBit::HexPointy::E | NeighborBit::HexPointy::SW));

        // Flat-top odd-q: col 1 is shifted down by +0.5
        Grid<int> f(5, 5, 0);
        f(1, 2) = 1;
        f(1, 1) = 1; // N  of (1,2)
        f(2, 3) = 1; // SE of (1,2)
        f(0, 2) = 1; // NW of (1,2)
        const uint8_t expectedFlat =
            NeighborBit::HexFlat::N | NeighborBit::HexFlat::SE | NeighborBit::HexFlat::NW;
        REQUIRE(f.NeighborMask(1, 2, Connectivity::HexFlatOdd) == expectedFlat);

        // Even-r and even-q smoke check: center in all-1s grid has all 6 bits set (0x3F)
        Grid<int> ones(4, 4, 1);
        REQUIRE(ones.NeighborMask(1, 1, Connectivity::HexPointyEven) == 0x3F);
        REQUIRE(ones.NeighborMask(1, 1, Connectivity::HexFlatEven) == 0x3F);
    }

    SECTION("Custom predicates and NeighborMasks grid output") {
        Grid<int> g(3, 3, 0);
        g(1, 1) = 5;
        g(1, 0) = 6; // N: > center
        g(2, 1) = 5; // E: == center
        g(0, 1) = 3; // W: < center
        g(1, 2) = 8; // S: > center

        // (neighbor) predicate
        REQUIRE(g.NeighborMask(1, 1, [](int n) { return n >= 5; }, Connectivity::Four) ==
                (NeighborBit::Four::North | NeighborBit::Four::East | NeighborBit::Four::South));
        // (center, neighbor) predicate
        REQUIRE(g.NeighborMask(1, 1, [](int c, int n) { return n > c; }, Connectivity::Four) ==
                (NeighborBit::Four::North | NeighborBit::Four::South));
        // (Point, neighbor) predicate
        REQUIRE(g.NeighborMask(1, 1, [](Gorgon::Geometry::Point p, int) { return p.X == 0; }, Connectivity::Four) ==
                NeighborBit::Four::West);

        // Whole-grid NeighborMasks
        auto masks = g.NeighborMasks([](int c, int n) { return n > c; }, Connectivity::Four);
        REQUIRE(masks.GetSize() == g.GetSize());
        REQUIRE(masks(1, 1) == (NeighborBit::Four::North | NeighborBit::Four::South));
        REQUIRE(masks(1, 0) == 0);

        auto viewMasks = NeighborMasks(g.GetView(), Connectivity::Four, true);
        // (0,0)=0, (1,0)=6 (E != 0), (0,1)=3 (S != 0) -> only out-of-bounds N and W match
        REQUIRE(viewMasks(0, 0) == (NeighborBit::Four::North | NeighborBit::Four::West));
        REQUIRE(NeighborMask(g, 1, 1, Connectivity::Four) == NeighborBit::Four::East);
    }
}

TEST_CASE("Free-function selection filters and Bitmap range/size helpers", "[Grid][Filters][Bitmap]") {
    SECTION("Free-function filters on GridSelection, RowSelection, and ColumnSelection") {
        Grid<int> g(4, 3, 0);
        g(0, 0) = 1; g(1, 0) = 2;
        g(2, 1) = 3;
        // row 2 is all 0; col 3 is all 0

        // GridSelection (lvalue and rvalue)
        auto all = g.ToSelection();
        REQUIRE(KeepEmpty(all).GetCount() == 9);
        REQUIRE(KeepNotEmpty(all).GetCount() == 3);
        REQUIRE(RemoveEmpty(all).GetCount() == 3);
        REQUIRE(RemoveNotEmpty(all).GetCount() == 9);
        REQUIRE(Filter(all, [](int v) { return v >= 2; }).GetCount() == 2);
        REQUIRE(Remove(all, [](int v) { return v >= 2; }).GetCount() == 10);
        REQUIRE(FilterRandomly(all, 4).GetCount() == 4);
        REQUIRE(KeepNotEmpty(g.ToSelection()).GetCount() == 3);
        REQUIRE(RemoveEmpty(g.ToSelection()).GetCount() == 3);
        REQUIRE(Filter(g.ToSelection(), 2).GetCount() == 1);
        REQUIRE(Remove(g.ToSelection(), 0).GetCount() == 3);
        REQUIRE(FilterRandomly(g.ToSelection(), 2).GetCount() == 2);

        // RowSelection (lvalue and rvalue)
        auto rows = g.FindRows([](int) { return true; }, MatchMode::Any);
        REQUIRE(KeepEmpty(rows).GetCount() == 1);
        REQUIRE(KeepNotEmpty(rows).GetCount() == 2);
        REQUIRE(RemoveEmpty(rows).GetCount() == 2);
        REQUIRE(RemoveNotEmpty(rows).GetCount() == 1);
        REQUIRE(Filter(rows, [](int v) { return v == 3; }, MatchMode::Any).GetCount() == 1);
        REQUIRE(Remove(rows, [](int v) { return v == 3; }, MatchMode::Any).GetCount() == 2);
        REQUIRE(FilterRandomly(rows, 2).GetCount() == 2);
        REQUIRE(KeepNotEmpty(g.FindRows([](int) { return true; }, MatchMode::Any)).GetCount() == 2);

        // ColumnSelection (lvalue and rvalue)
        auto cols = g.FindColumns([](int) { return true; }, MatchMode::Any);
        REQUIRE(KeepEmpty(cols).GetCount() == 1);
        REQUIRE(KeepNotEmpty(cols).GetCount() == 3);
        REQUIRE(RemoveEmpty(cols).GetCount() == 3);
        REQUIRE(RemoveNotEmpty(cols).GetCount() == 1);
        REQUIRE(Filter(cols, [](int v) { return v == 2; }, MatchMode::Any).GetCount() == 1);
        REQUIRE(Remove(cols, [](int v) { return v == 2; }, MatchMode::Any).GetCount() == 3);
        REQUIRE(FilterRandomly(cols, 2).GetCount() == 2);
        REQUIRE(KeepEmpty(g.FindColumns([](int) { return true; }, MatchMode::Any)).GetCount() == 1);
    }

    SECTION("Image and Bitmap GetTotalSize/begin/end") {
        Image img({3, 2}, Gorgon::Graphics::ColorMode::RGBA);
        REQUIRE(img.GetTotalSize() == 24);
        size_t imgCount = 0;
        for(auto &b : img) {
            b = static_cast<Byte>(imgCount++);
        }
        REQUIRE(imgCount == 24);
        const Image &cimg = img;
        REQUIRE(cimg.end() - cimg.begin() == 24);
        REQUIRE(cimg.begin()[5] == 5);

        Gorgon::Graphics::Bitmap bmp({4, 2}, Gorgon::Graphics::ColorMode::RGBA);
        REQUIRE(bmp.GetTotalSize() == 32);
        std::fill(bmp.begin(), bmp.end(), Byte(42));
        const Gorgon::Graphics::Bitmap &cbmp = bmp;
        REQUIRE(cbmp.end() - cbmp.begin() == 32);
        REQUIRE(std::all_of(cbmp.begin(), cbmp.end(), [](Byte b) { return b == 42; }));
    }
}

TEST_CASE("GridSelection, RowSelection, and ColumnSelection StoreCount", "[Grid][GridSelection][StoreCount]") {
    Grid<int> g(4, 3, 0);
    g(0, 0) = 1;
    g(1, 0) = 1;
    g(0, 1) = 1;
    g(3, 2) = 2;

    SECTION("GridSelection rvalue chaining with int and size_t") {
        int removed = -1;
        g.FloodFind(Point{0, 0}).StoreCount(removed).Clear();
        REQUIRE(removed == 3);
        REQUIRE(g(0, 0) == 0);
        REQUIRE(g(1, 0) == 0);
        REQUIRE(g(0, 1) == 0);
        REQUIRE(g(3, 2) == 2);

        size_t remaining = 99;
        auto sel = g.Filter(2).StoreCount(remaining);
        REQUIRE(remaining == 1);
        REQUIRE(sel.GetCount() == 1);
    }

    SECTION("GridSelection lvalue, const lvalue, and empty selection") {
        auto sel = g.Filter(1);
        int n = -1;
        auto &ref = sel.StoreCount(n);
        REQUIRE(&ref == &sel);
        REQUIRE(n == 3);

        const auto &csel = sel;
        size_t cn = 0;
        const auto &cref = csel.StoreCount(cn);
        REQUIRE(&cref == &csel);
        REQUIRE(cn == 3);

        int emptyCount = 42;
        g.Filter(99).StoreCount(emptyCount).Clear();
        REQUIRE(emptyCount == 0);
    }

    SECTION("RowSelection and ColumnSelection StoreCount") {
        int rowCount = -1;
        auto rows = g.FindRows(1, MatchMode::Any).StoreCount(rowCount);
        REQUIRE(rowCount == 2);
        REQUIRE(rows.GetCount() == 2);

        const auto &crows = rows;
        size_t crowCount = 0;
        crows.StoreCount(crowCount);
        REQUIRE(crowCount == 2);

        int colCount = -1;
        g.FindColumns(2, MatchMode::Any).StoreCount(colCount).Fill(5);
        REQUIRE(colCount == 1);
        REQUIRE(g(3, 0) == 5);
        REQUIRE(g(3, 2) == 5);

        auto cols = g.FindColumns(99, MatchMode::Any);
        int emptyCols = 7;
        cols.StoreCount(emptyCols);
        REQUIRE(emptyCols == 0);
    }
}

TEST_CASE("Grid selections Reject, RejectFewer, and RejectOver", "[Grid][GridSelection][Reject]") {
    SECTION("Match-3 chain with RejectFewer and StoreCount") {
        Grid<int> map(3, 4, 0);
        // Column 0: [1, 1, 2, 2] (top to bottom) -> pair of 2s at bottom, pair of 1s above
        map(0, 0) = 1;
        map(0, 1) = 1;
        map(0, 2) = 2;
        map(0, 3) = 2;
        // Column 1: [9, 3, 3, 3] -> triple of 3s at bottom
        map(1, 0) = 9;
        map(1, 1) = 3;
        map(1, 2) = 3;
        map(1, 3) = 3;

        int score = -1;
        map.RemoveWithShift(map.FloodFind(Point{0, 3}).RejectFewer(3).StoreCount(score), ShiftDirection::Down);
        REQUIRE(score == 0);
        REQUIRE(map(0, 3) == 2);
        REQUIRE(map(0, 2) == 2);

        map.RemoveWithShift(map.FloodFind(Point{1, 3}).RejectFewer(3).StoreCount(score), ShiftDirection::Down);
        REQUIRE(score == 3);
        REQUIRE(map(1, 3) == 9);
        REQUIRE(map(1, 2) == 0);
        REQUIRE(map(1, 1) == 0);
        REQUIRE(map(1, 0) == 0);
    }

    SECTION("RejectFewer, RejectOver, Reject(bool), predicate, and value on GridSelection") {
        Grid<int> g(4, 2, 1);
        g(0, 0) = 2;
        g(1, 0) = 3;

        auto all = g.ToSelection();
        REQUIRE(all.RejectFewer(8).GetCount() == 8);
        REQUIRE(all.RejectFewer(9).IsEmpty());
        REQUIRE(all.RejectOver(8).GetCount() == 8);
        REQUIRE(all.RejectOver(7).IsEmpty());
        REQUIRE(all.GetCount() == 8); // const & does not mutate

        REQUIRE(all.Reject(false).GetCount() == 8);
        REQUIRE(all.Reject(true).IsEmpty());

        // Predicate with MatchMode
        REQUIRE(all.Reject([](int v) { return v == 2; }).IsEmpty()); // default Any
        REQUIRE(all.Reject([](int v) { return v == 2; }, MatchMode::All).GetCount() == 8);
        REQUIRE(all.Reject([](int v) { return v > 0; }, MatchMode::All).IsEmpty());
        REQUIRE(all.Reject([](int v) { return v == 99; }, MatchMode::None).IsEmpty());
        REQUIRE(all.Reject([](int v) { return v == 2; }, MatchMode::None).GetCount() == 8);
        // Point + value predicate
        REQUIRE(all.Reject([](Point p, int v) { return p == Point{0, 0} && v == 2; }).IsEmpty());

        // Value overload (non-bool)
        REQUIRE(all.Reject(3).IsEmpty());
        REQUIRE(all.Reject(99).GetCount() == 8);
        REQUIRE(all.Reject(1, MatchMode::All).GetCount() == 8);
        REQUIRE(all.Reject(99, MatchMode::None).IsEmpty());

        // Free functions
        REQUIRE(RejectFewer(all, 9).IsEmpty());
        REQUIRE(RejectOver(all, 7).IsEmpty());
        REQUIRE(Reject(all, true).IsEmpty());
        REQUIRE(Reject(g.ToSelection(), [](int v) { return v == 2; }).IsEmpty());
        REQUIRE(Reject(all, 3, MatchMode::Any).IsEmpty());

        // Empty stays empty for all MatchModes
        auto empty = g.Filter(99);
        REQUIRE(empty.Reject([](int) { return false; }, MatchMode::None).IsEmpty());
    }

    SECTION("Grid<bool> disambiguates Reject(bool) from Reject(value, MatchMode)") {
        Grid<bool> mask(2, 2, false);
        mask(0, 0) = true;
        auto sel = mask.ToSelection();
        REQUIRE(sel.Reject(true).IsEmpty());
        REQUIRE(sel.Reject(false).GetCount() == 4);
    }

    SECTION("RowSelection and ColumnSelection Reject variants") {
        Grid<int> g(3, 3, 1);
        g(1, 1) = 5;

        auto rows = g.FindRows([](int) { return true; }, MatchMode::All);
        REQUIRE(rows.RejectFewer(3).GetCount() == 3);
        REQUIRE(rows.RejectFewer(4).IsEmpty());
        REQUIRE(rows.RejectOver(3).GetCount() == 3);
        REQUIRE(rows.RejectOver(2).IsEmpty());
        REQUIRE(rows.Reject(true).IsEmpty());
        REQUIRE(rows.Reject(false).GetCount() == 3);
        REQUIRE(rows.Reject(5).IsEmpty());
        REQUIRE(rows.Reject(5, MatchMode::All).GetCount() == 3);
        REQUIRE(rows.Reject([](int v) { return v == 5; }).IsEmpty());
        REQUIRE(rows.Reject([](GridView<const int> row) { return row(1, 0) == 5; }).IsEmpty());
        REQUIRE(RejectFewer(rows, 4).IsEmpty());
        REQUIRE(RejectOver(rows, 2).IsEmpty());
        REQUIRE(Reject(rows, 5).IsEmpty());

        auto cols = g.FindColumns([](int) { return true; }, MatchMode::All);
        REQUIRE(cols.RejectFewer(4).IsEmpty());
        REQUIRE(cols.RejectOver(2).IsEmpty());
        REQUIRE(cols.Reject(true).IsEmpty());
        REQUIRE(cols.Reject(false).GetCount() == 3);
        REQUIRE(cols.Reject(5).IsEmpty());
        REQUIRE(cols.Reject([](GridView<const int> col) { return col(0, 1) == 5; }).IsEmpty());
        REQUIRE(RejectFewer(cols, 4).IsEmpty());
        REQUIRE(RejectOver(cols, 2).IsEmpty());
        REQUIRE(Reject(cols, 5).IsEmpty());
    }
}

TEST_CASE("Grid morphological operations (Erode, Dilate, Open, Close, HitOrMiss)", "[Grid][Morphology]") {
    SECTION("Connectivity default, Four, Eight, and outOfBounds") {
        Grid<bool> g(5, 5, false);
        // 3x3 solid square centered at (2, 2)
        for(int y = 1; y <= 3; ++y)
            for(int x = 1; x <= 3; ++x)
                g(x, y) = true;

        auto e4 = g.Erode(Connectivity::Four);
        REQUIRE(e4.GetCount() == 1);
        REQUIRE(e4.Contains(Point{2, 2}));

        auto e8 = g.Erode(Connectivity::Eight);
        REQUIRE(e8.GetCount() == 1);
        REQUIRE(e8.Contains(Point{2, 2}));

        // Default connectivity (Four for GridTraits<bool>)
        auto eDef = g.Erode();
        REQUIRE(eDef.GetCount() == 1);

        auto d4 = g.Dilate(Connectivity::Four);
        // 3x3 square + 4 cardinal edges of length 3 = 9 + 12 = 21
        REQUIRE(d4.GetCount() == 21);

        auto d8 = g.Dilate(Connectivity::Eight);
        REQUIRE(d8.GetCount() == 25);

        // Selection erosion & dilation
        auto sel = g.Filter(true);
        REQUIRE(sel.Erode(Connectivity::Four).GetCount() == 1);
        REQUIRE(sel.Dilate(Connectivity::Four).GetCount() == 21);
        REQUIRE(Erode(sel, Connectivity::Four).GetCount() == 1);
        REQUIRE(Dilate(sel, Connectivity::Four).GetCount() == 21);

        // Out-of-bounds foreground test on corner cell
        Grid<bool> corner(3, 3, true);
        REQUIRE(corner.Erode(Connectivity::Four, false).GetCount() == 1);
        REQUIRE(corner.Erode(Connectivity::Four, true).GetCount() == 9);
        REQUIRE(corner.Filter(true).Erode(Connectivity::Four, true).GetCount() == 9);
    }

    SECTION("Circular radius and rectangular box kernels") {
        Grid<bool> g(7, 7, false);
        g(3, 3) = true;

        // Radius 1.0 -> 5-cell plus
        auto dPlus = g.Dilate(1.0f);
        REQUIRE(dPlus.GetCount() == 5);
        // Double literal 1.5 -> 3x3 (dx^2 + dy^2 <= 2.25)
        auto dCircle = g.Dilate(1.5);
        REQUIRE(dCircle.GetCount() == 9);
        // Box size 3 -> 3x3
        auto dBox3 = g.Dilate(3);
        REQUIRE(dBox3.GetCount() == 9);
        // Non-square Geometry::Size {3, 1} -> horizontal bar of length 3
        auto dBar = g.Dilate(Size{3, 1});
        REQUIRE(dBar.GetCount() == 3);
        REQUIRE(dBar.Contains(Point{2, 3}));
        REQUIRE(dBar.Contains(Point{3, 3}));
        REQUIRE(dBar.Contains(Point{4, 3}));
    }

    SECTION("Open and Close cleanup and asymmetric kernel duality") {
        Grid<bool> noisy(8, 8, false);
        // 3x3 solid block
        for(int y = 3; y <= 5; ++y)
            for(int x = 3; x <= 5; ++x)
                noisy(x, y) = true;
        // Single isolated interior noise pixel
        noisy(1, 1) = true;
        // Single hole inside the block
        noisy(4, 4) = false;

        auto opened = noisy.Open(Connectivity::Four);
        REQUIRE(!opened.Contains(Point{1, 1})); // isolated speck removed

        auto closed = noisy.Close(Connectivity::Four);
        REQUIRE(closed.Contains(Point{4, 4})); // hole filled
        REQUIRE(closed.Contains(Point{1, 1})); // interior speck preserved

        // Border speck is eroded away when outOfBounds is false, preserved when true
        Grid<bool> cornerSpeck(5, 5, false);
        cornerSpeck(0, 0) = true;
        REQUIRE(!cornerSpeck.Close(Connectivity::Four, false).Contains(Point{0, 0}));
        REQUIRE(cornerSpeck.Close(Connectivity::Four, true).Contains(Point{0, 0}));

        // Asymmetric kernel: 1x2 horizontal [center=(0,0), right=(1,0)]
        Grid<bool> asym(2, 1, true);
        Grid<bool> img(5, 3, false);
        img(2, 1) = true;
        img(3, 1) = true;
        auto openedAsym = img.Open(asym, Point{0, 0});
        // Erode keeps (2,1); Dilate with p-d hits (2,1) and (3,1) -> exact restoration
        REQUIRE(openedAsym.GetCount() == 2);
        REQUIRE(openedAsym.Contains(Point{2, 1}));
        REQUIRE(openedAsym.Contains(Point{3, 1}));
    }

    SECTION("Custom Grid, GridView, and GridSelection kernels with default centers") {
        Grid<bool> img(7, 7, false);
        img(3, 3) = true;

        // Grid kernel defaults to size / 2
        Grid<bool> k(3, 3, false);
        k(1, 0) = true;
        k(1, 1) = true;
        k(1, 2) = true;
        auto dv = img.Dilate(k);
        REQUIRE(dv.GetCount() == 3);
        REQUIRE(dv.Contains(Point{3, 2}));
        REQUIRE(dv.Contains(Point{3, 3}));
        REQUIRE(dv.Contains(Point{3, 4}));

        // GridView kernel
        auto dvView = img.Dilate(k.GetView());
        REQUIRE(dvView.GetCount() == 3);

        // GridSelection kernel defaults to bounding-box center
        Grid<bool> big(10, 10, false);
        big(7, 7) = true;
        big(8, 7) = true;
        big(9, 7) = true;
        auto kSel = big.Filter(true); // bbox [7..9, 7..7], center (8, 7)
        auto dSel = img.Dilate(kSel);
        REQUIRE(dSel.GetCount() == 3);
        REQUIRE(dSel.Contains(Point{2, 3}));
        REQUIRE(dSel.Contains(Point{3, 3}));
        REQUIRE(dSel.Contains(Point{4, 3}));
    }

    SECTION("Predicate overload on non-bool Grid and slice GridView") {
        Grid<int> g(5, 5, 0);
        g(2, 2) = 5;
        g(2, 1) = 5;
        g(2, 3) = 5;
        g(1, 2) = 5;
        g(3, 2) = 5;
        g(0, 0) = 1; // ignored by predicate

        auto e = g.Erode([](int v) { return v == 5; }, Connectivity::Four);
        REQUIRE(e.GetCount() == 1);
        REQUIRE(e.Contains(Point{2, 2}));

        auto slice = g.Slice(1, 1, 3, 3);
        auto se = slice.Erode([](int v) { return v == 5; }, Connectivity::Four);
        REQUIRE(se.GetCount() == 1);
        REQUIRE(se.Contains(Point{1, 1}));
    }

    SECTION("HitOrMiss with single GridSelection, two GridSelections, and Grid kernel") {
        Grid<bool> img(5, 5, false);
        // Isolated pixel at (1, 1) and L-corner at (3, 3)
        img(1, 1) = true;
        img(3, 3) = true;
        img(4, 3) = true;
        img(3, 4) = true;

        // Detect isolated pixel using 3x3 Grid<bool> kernel (center=true, all 8 neighbors=false)
        Grid<bool> isoKernel(3, 3, false);
        isoKernel(1, 1) = true;
        auto isoHits = img.HitOrMiss(isoKernel);
        REQUIRE(isoHits.GetCount() == 1);
        REQUIRE(isoHits.Contains(Point{1, 1}));

        // Single GridSelection with don't-care corners (only 4-neighbors checked)
        auto plusSel = isoKernel.Circle(Point{1, 1}, 1.0f, DistanceMetric::Manhattan);
        auto iso4Hits = img.HitOrMiss(plusSel);
        REQUIRE(iso4Hits.GetCount() == 1);
        REQUIRE(iso4Hits.Contains(Point{1, 1}));

        // Two-selection HitOrMiss: hit={(0,0)}, miss={(-1,0), (1,0), (0,-1), (0,1)} with explicit center
        Grid<bool> kBase(3, 3, false);
        auto hitSel = kBase.Filter([](Point p, bool) { return p == Point{1, 1}; });
        auto missSel = kBase.Filter([](Point p, bool) {
            return p == Point{1, 0} || p == Point{1, 2} || p == Point{0, 1} || p == Point{2, 1};
        });
        auto twoSelHits = img.HitOrMiss(hitSel, missSel);
        REQUIRE(twoSelHits.GetCount() == 1);
        REQUIRE(twoSelHits.Contains(Point{1, 1}));
        REQUIRE(HitOrMiss(img.Filter(true), hitSel, missSel, Point{1, 1}).GetCount() == 1);
    }
}

TEST_CASE("Grid SearchPattern with Grid, GridView, GridSelection, and custom predicates", "[Grid][SearchPattern]") {
    Grid<int> g = {
        {1, 2, 1, 2, 1},
        {3, 4, 3, 4, 3},
        {1, 2, 1, 2, 1},
        {3, 4, 9, 4, 3}
    };

    SECTION("Exact Grid and GridView patterns including overlapping matches") {
        Grid<int> pat = {
            {1, 2},
            {3, 4}
        };
        auto matches = g.SearchPattern(pat);
        REQUIRE(matches.GetCount() == 3);
        REQUIRE(matches.GetPoint(0) == Point{0, 0});
        REQUIRE(matches.GetPoint(1) == Point{2, 0});
        REQUIRE(matches.GetPoint(2) == Point{0, 2});

        // GridView pattern & const Grid
        const Grid<int> &cg = g;
        auto viewMatches = cg.SearchPattern(pat.GetView());
        REQUIRE(viewMatches.GetCount() == 3);

        // Slice view
        auto sliceMatches = g.Slice(1, 0, 4, 3).SearchPattern(pat);
        REQUIRE(sliceMatches.GetCount() == 1);
        REQUIRE(sliceMatches.GetPoint(0) == Point{1, 0});

        // Overlapping 1x3 pattern
        Grid<int> rowPat = {{1, 2, 1}};
        auto ov = g.SearchPattern(rowPat);
        REQUIRE(ov.GetCount() == 4); // (0,0), (2,0), (0,2), (2,2)

        // Empty pattern & pattern larger than grid
        Grid<int> emptyPat(0, 0);
        REQUIRE(g.SearchPattern(emptyPat).IsEmpty());
        Grid<int> hugePat(6, 2, 1);
        REQUIRE(g.SearchPattern(hugePat).IsEmpty());
    }

    SECTION("GridSelection pattern with don't-care cells and bbox normalization") {
        // Template with corners only (center/edges are don't-care)
        Grid<int> tmpl(5, 5, 0);
        tmpl(2, 1) = 1;
        tmpl(4, 1) = 1;
        tmpl(3, 2) = 4;
        auto patSel = tmpl.Filter([](int v) { return v != 0; });
        // Normalized bbox is 3x2: (0,0)=1, (2,0)=1, (1,1)=4
        auto hits = g.SearchPattern(patSel);
        REQUIRE(hits.GetCount() == 4);
        REQUIRE(hits.GetPoint(0) == Point{0, 0});
        REQUIRE(hits.GetPoint(1) == Point{2, 0});
        REQUIRE(hits.GetPoint(2) == Point{0, 2});
        REQUIRE(hits.GetPoint(3) == Point{2, 2});

        // Empty selection pattern
        REQUIRE(g.SearchPattern(tmpl.Filter(99)).IsEmpty());
    }

    SECTION("Custom predicate and cross-type pattern matching") {
        Grid<bool> patMask = {
            {true, false},
            {true, false}
        };
        auto matches = g.SearchPattern(patMask, [](int cell, bool wantOdd) {
            return ((cell % 2) != 0) == wantOdd;
        });
        REQUIRE(matches.GetCount() == 6); // y=0, y=1, y=2 at x=0 and x=2 (9 is odd too!)

        // 3-arg predicate receiving gridPos
        auto posMatches = SearchPattern(g, patMask, [](Point pos, int cell, bool wantOdd) {
            return pos.Y >= 2 && (((cell % 2) != 0) == wantOdd);
        });
        REQUIRE(posMatches.GetCount() == 2);
        REQUIRE(posMatches.GetPoint(0) == Point{0, 2});
        REQUIRE(posMatches.GetPoint(1) == Point{2, 2});
    }
}

TEST_CASE("Grid slide and RemoveWithShift lambda callbacks", "[Grid][Shift][Callback]") {
    SECTION("void observer callback records tile coordinates and shift amount") {
        Grid<int> g = {
            {1},
            {9},
            {2},
            {9},
            {3}
        };
        std::vector<std::tuple<Point, int, int>> log;
        g.RemoveWithShift(9, ShiftDirection::Down, [&](Point p, int &val, int amount) {
            log.emplace_back(p, val, amount);
        });
        REQUIRE(g(0, 4) == 3);
        REQUIRE(g(0, 3) == 2);
        REQUIRE(g(0, 2) == 1);
        REQUIRE(g(0, 1) == 0);
        REQUIRE(g(0, 0) == 0);
        REQUIRE(log.size() == 2);
        REQUIRE(log[0] == std::make_tuple(Point{0, 2}, 2, 1));
        REQUIRE(log[1] == std::make_tuple(Point{0, 0}, 1, 2));
    }

    SECTION("bool callback false stops current tile while shift can grow again above") {
        Grid<int> g = {
            {1},
            {9},
            {5}, // frozen tile!
            {9},
            {3}
        };
        g.RemoveWithShift(9, ShiftDirection::Down, [](int &val, int) -> bool {
            return val != 5;
        });
        // Row 4 stays 3, row 3 cleared, row 2 stays 5 (frozen), row 1 cleared,
        // then row 0 (1) sees currentShift == 1 (grew from removed row 1) -> drops to row 1!
        REQUIRE(g(0, 4) == 3);
        REQUIRE(g(0, 3) == 0);
        REQUIRE(g(0, 2) == 5);
        REQUIRE(g(0, 1) == 1);
        REQUIRE(g(0, 0) == 0);
    }

    SECTION("int callback replaces shift amount and negative stops rest of column") {
        Grid<int> g = {
            {1},
            {2},
            {9},
            {9},
            {3}
        };
        // Tile 2 reduces shift from 2 to 1; tile 1 inherits currentShift == 1
        g.RemoveWithShift(9, ShiftDirection::Down, [](int x, int y, int &val, int amount) -> int {
            (void)x; (void)y;
            return (val == 2) ? 1 : amount;
        });
        REQUIRE(g(0, 4) == 3);
        REQUIRE(g(0, 3) == 0);
        REQUIRE(g(0, 2) == 2);
        REQUIRE(g(0, 1) == 1);
        REQUIRE(g(0, 0) == 0);

        // Negative return stops the rest of the column while still clearing removed cells
        Grid<int> g2 = {
            {9},
            {1},
            {5}, // returns -1 -> stops everything above including 1
            {9},
            {3}
        };
        g2.RemoveWithShift(9, ShiftDirection::Down, -1, [](int &val, int amount) -> int {
            return (val == 5) ? -1 : amount;
        });
        REQUIRE(g2(0, 4) == 3);
        REQUIRE(g2(0, 3) == -1);
        REQUIRE(g2(0, 2) == 5);
        REQUIRE(g2(0, 1) == 1);
        REQUIRE(g2(0, 0) == -1);
    }

    SECTION("ShiftUp, ShiftDown, ShiftLeft, ShiftRight and RemoveRow/Column with callbacks") {
        Grid<int> g = {
            {1, 2, 3, 4}
        };
        // ShiftRight with frozen tile 3
        g.ShiftRight(1, 0, [](int &val, int amount) -> bool {
            return val != 3;
        });
        REQUIRE(g(0, 0) == 1);
        REQUIRE(g(1, 0) == 2);
        REQUIRE(g(2, 0) == 3);
        REQUIRE(g(3, 0) == 0);

        Grid<int> g2 = {
            {1, 2, 3, 4}
        };
        g2.ShiftLeft(1, [](Point p, int amount) -> bool {
            (void)amount;
            return p.X != 1;
        });
        REQUIRE(g2(0, 0) == 0);
        REQUIRE(g2(1, 0) == 2);
        REQUIRE(g2(2, 0) == 3);
        REQUIRE(g2(3, 0) == 4);

        Grid<int> g3 = {
            {1},
            {2},
            {3},
            {4}
        };
        int calls = 0;
        g3.ShiftUp(1, [&](int, int, int) { ++calls; });
        REQUIRE(calls == 4);
        REQUIRE(g3(0, 0) == 2);
        REQUIRE(g3(0, 3) == 0);

        Grid<int> g4 = {
            {1, 2},
            {3, 4},
            {5, 6}
        };
        g4.RemoveRowWithShift(2, ShiftDirection::Down, [](int &v, int) { return v != 3; });
        REQUIRE(g4(0, 0) == 1);
        REQUIRE(g4(0, 1) == 3);
        REQUIRE(g4(0, 2) == 0);
        REQUIRE(g4(1, 0) == 0);
        REQUIRE(g4(1, 1) == 2);
        REQUIRE(g4(1, 2) == 4);

        Grid<int> g5 = {
            {1, 2, 3}
        };
        g5.RemoveColumnWithShift(0, ShiftDirection::Left, [](int &v, int) { return v != 2; });
        REQUIRE(g5(0, 0) == 0);
        REQUIRE(g5(1, 0) == 2);
        REQUIRE(g5(2, 0) == 3);
    }

    SECTION("GridView slice and free-function callback overloads") {
        Grid<int> g = {
            {1, 1},
            {9, 9},
            {2, 2}
        };
        int seen = 0;
        RemoveWithShift(g.Slice(0, 0, 1, 3), 9, ShiftDirection::Down, [&](Point, int &, int) {
            ++seen;
        });
        REQUIRE(seen == 1);
        REQUIRE(g(0, 0) == 0);
        REQUIRE(g(0, 1) == 1);
        REQUIRE(g(0, 2) == 2);
        REQUIRE(g(1, 1) == 9); // untouched outside slice
    }
}
