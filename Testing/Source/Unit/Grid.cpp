#define CATCH_CONFIG_MAIN

#include <catch2/catch_test_macros.hpp>

#include <Gorgon/Containers/Grid.h>
#include <Gorgon/Containers/GridView.h>
#include <Gorgon/Containers/Image.h>
#include <string>
#include <vector>

using namespace Gorgon::Containers;
using namespace Gorgon::Geometry;
using namespace Gorgon::Graphics;

namespace {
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
