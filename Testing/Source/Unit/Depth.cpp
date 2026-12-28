#include <catch2/catch_test_macros.hpp>

#include <Gorgon/GL.h>
#include <Gorgon/Gaming/Layer.h>
#include <Gorgon/Graphics/Layer.h>
#include <Gorgon/Graphics/Texture.h>

#include <array>
#include <vector>

using namespace Gorgon;
using namespace Gorgon::Graphics;
using Geometry::Point3D;
using Geometry::Pointf;
using Geometry::Rectanglef;
using Geometry::Sizef;

using Quad = std::array<Point3D, 4>;

//These run without a window. Rendered results are tested by the manual test DepthVSync.

/// Records what reaches to the functions that a texture target should implement
class RecordingTarget : public TextureTarget {
public:
	struct Call {
		Quad  points;
		RGBAf color;
		bool  is3d;
	};

	using TextureTarget::Draw;

	void Draw(const TextureSource &, const Pointf &p1, const Pointf &p2, const Pointf &p3, const Pointf &p4, RGBAf color) override {
		calls.push_back({{p1, p2, p3, p4}, color, false});
	}

	void Draw(const Pointf &p1, const Pointf &p2, const Pointf &p3, const Pointf &p4, RGBAf color) override {
		calls.push_back({{p1, p2, p3, p4}, color, false});
	}

	void Draw(const TextureSource &, const Point3D &p1, const Point3D &p2, const Point3D &p3, const Point3D &p4, RGBAf color) override {
		calls.push_back({{p1, p2, p3, p4}, color, true});
	}

	void Draw(const Point3D &p1, const Point3D &p2, const Point3D &p3, const Point3D &p4, RGBAf color) override {
		calls.push_back({{p1, p2, p3, p4}, color, true});
	}

	void Draw(const TextureSource &, const Pointf &p1, const Pointf &p2, const Pointf &p3, const Pointf &p4,
			  const Pointf &, const Pointf &, const Pointf &, const Pointf &, RGBAf color) override {
		calls.push_back({{p1, p2, p3, p4}, color, false});
	}

	void Draw(const TextureSource &, const Point3D &p1, const Point3D &p2, const Point3D &p3, const Point3D &p4,
			  const Pointf &, const Pointf &, const Pointf &, const Pointf &, RGBAf color) override {
		calls.push_back({{p1, p2, p3, p4}, color, true});
	}

	void Draw(const TextureSource &, Tiling, const Rectanglef &, RGBAf) override { }

	void Clear() override { calls.clear(); }
	Geometry::Size GetTargetSize() const override { return {200, 100}; }
	DrawMode GetDrawMode() const override { return mode; }
	void SetDrawMode(DrawMode value) override { mode = value; }
	void NewMask() override { }

	std::vector<Call> calls;
	DrawMode mode = Normal;
};

/// Allows access to the surfaces and depth tracking
template<class L_>
class Exposed : public L_ {
public:
	using L_::L_;
	using L_::surfaces;
	using L_::depthused;
	using L_::preparedepth;
};

using TestLayer = Exposed<Graphics::Layer>;

static void check(const Point3D &value, const Point3D &expected) {
	CHECK(value.X == expected.X);
	CHECK(value.Y == expected.Y);
	CHECK(value.Z == expected.Z);
}

static void check(const RGBAf &value, const RGBAf &expected) {
	CHECK(value.R == expected.R);
	CHECK(value.G == expected.G);
	CHECK(value.B == expected.B);
	CHECK(value.A == expected.A);
}

static void checkrectangle(const RecordingTarget::Call &call, float x, float y, float w, float h, float z) {
	CHECK(call.is3d);

	check(call.points[0], {x,     y,     z});
	check(call.points[1], {x + w, y,     z});
	check(call.points[2], {x + w, y + h, z});
	check(call.points[3], {x,     y + h, z});
}

static void check(Graphics::internal::Surface &surface, const Quad &expected) {
	auto vertices = surface.GetVertices(Geometry::Transform3D());

	for(int i = 0; i < 4; i++)
		check(vertices[i], expected[i]);
}

//every corner is different to catch any mix up
static const Quad corners = {Point3D{1, 2, .1f}, Point3D{11, 3, .2f}, Point3D{12, 13, .3f}, Point3D{2, 14, .4f}};

static const RGBAf red(1.f, 0.f, 0.f, 1.f);

TEST_CASE("Filling with depth", "[Depth]") {
	RecordingTarget target;

	SECTION("x, y, z and size") {
		target.Draw(10.f, 20.f, .5f, Sizef(30, 40), red);
		REQUIRE(target.calls.size() == 1);
		checkrectangle(target.calls[0], 10, 20, 30, 40, .5f);
	}

	SECTION("Point3D, width and height") {
		target.Draw(Point3D(10, 20, -.5f), 30.f, 40.f, red);
		REQUIRE(target.calls.size() == 1);
		checkrectangle(target.calls[0], 10, 20, 30, 40, -.5f);
	}

	SECTION("Point3D and size") {
		target.Draw(Point3D(10, 20, .25f), Sizef(30, 40), red);
		REQUIRE(target.calls.size() == 1);
		checkrectangle(target.calls[0], 10, 20, 30, 40, .25f);
	}

	SECTION("z and rectangle") {
		target.Draw(.75f, Rectanglef(10, 20, 30, 40), red);
		REQUIRE(target.calls.size() == 1);
		checkrectangle(target.calls[0], 10, 20, 30, 40, .75f);
	}

	SECTION("Entire target") {
		target.Draw(red, .125f);
		REQUIRE(target.calls.size() == 1);
		checkrectangle(target.calls[0], 0, 0, 200, 100, .125f);
	}

	check(target.calls[0].color, red);
}

TEST_CASE("Default color with depth", "[Depth]") {
	RecordingTarget target;

	target.Draw(10.f, 20.f, .5f, Sizef(30, 40));
	target.Draw(Point3D(10, 20, .5f), 30.f, 40.f);
	target.Draw(Point3D(10, 20, .5f), Sizef(30, 40));
	target.Draw(.5f, Rectanglef(10, 20, 30, 40));

	REQUIRE(target.calls.size() == 4);

	for(auto &call : target.calls) {
		checkrectangle(call, 10, 20, 30, 40, .5f);
		check(call.color, RGBAf(1.f));
	}
}

TEST_CASE("Variants without depth are not affected", "[Depth]") {
	RecordingTarget target;

	//the last value is the color, not the depth
	target.Draw(10.f, 20.f, 30.f, 40.f, .5f);
	target.Draw(10, 20, 30, 40, red);
	target.Draw(Pointf(10, 20), Sizef(30, 40), red);
	target.Draw(Rectanglef(10, 20, 30, 40), red);

	REQUIRE(target.calls.size() == 4);

	for(auto &call : target.calls) {
		CHECK_FALSE(call.is3d);
		check(call.points[0], {10, 20, 0});
		check(call.points[2], {40, 60, 0});
	}

	check(target.calls[0].color, RGBAf(.5f));
}

TEST_CASE("Surface depth", "[Depth]") {
	auto make = [](float z1, float z2, float z3, float z4) {
		return Graphics::internal::Surface(Point3D(0, 0, z1), Point3D(1, 0, z2), Point3D(1, 1, z3), Point3D(0, 1, z4), red, TextureTarget::Normal);
	};

	CHECK_FALSE(make(0, 0, 0, 0).HasDepth());
	CHECK(make(.5f, .5f, .5f, .5f).HasDepth());
	CHECK(make(-.5f, -.5f, -.5f, -.5f).HasDepth());

	//a single corner is enough
	CHECK(make(.1f, 0, 0, 0).HasDepth());
	CHECK(make(0, .1f, 0, 0).HasDepth());
	CHECK(make(0, 0, .1f, 0).HasDepth());
	CHECK(make(0, 0, 0, .1f).HasDepth());

	CHECK_FALSE(Graphics::internal::Surface(Pointf(0, 0), Pointf(1, 0), Pointf(1, 1), Pointf(0, 1), red, TextureTarget::Normal).HasDepth());
}

TEST_CASE("Layer keeps depth of surfaces", "[Depth]") {
	TestLayer layer;
	Texture texture(1, ColorMode::RGBA, {16, 16}); //not owned, never sent to GL

	auto &c = corners;

	SECTION("Fill") {
		layer.Draw(c[0], c[1], c[2], c[3], red);

		REQUIRE(layer.surfaces.size() == 1);
		CHECK_FALSE(layer.surfaces[0].IsSet());
		check(layer.surfaces[0].GetColor(), red);
	}

	SECTION("Texture") {
		layer.Draw(texture, c[0], c[1], c[2], c[3], red);

		REQUIRE(layer.surfaces.size() == 1);
		REQUIRE(layer.surfaces[0].IsSet());
		CHECK(layer.surfaces[0].TextureID() == 1);
		CHECK(layer.surfaces[0].ClampUV());
		check(layer.surfaces[0].GetColor(), red);
	}

	SECTION("Texture with coordinates") {
		layer.Draw(texture, c[0], c[1], c[2], c[3], Pointf(0, 0), Pointf(.5f, 0), Pointf(.5f, .25f), Pointf(0, .25f), red);

		REQUIRE(layer.surfaces.size() == 1);
		REQUIRE(layer.surfaces[0].IsSet());
		CHECK(layer.surfaces[0].ClampUV());

		auto tex = layer.surfaces[0].GetTextureCoords();
		CHECK(tex[0] == Pointf(0, 0));
		CHECK(tex[1] == Pointf(.5f, 0));
		CHECK(tex[2] == Pointf(.5f, .25f));
		CHECK(tex[3] == Pointf(0, .25f));
	}

	SECTION("Repeating texture is not clamped") {
		layer.Draw(texture, c[0], c[1], c[2], c[3], Pointf(0, 0), Pointf(2, 0), Pointf(2, 2), Pointf(0, 2), red);

		REQUIRE(layer.surfaces.size() == 1);
		CHECK_FALSE(layer.surfaces[0].ClampUV());
	}

	check(layer.surfaces[0], corners);
	CHECK(layer.surfaces[0].HasDepth());
}

TEST_CASE("Layer color and draw mode with depth", "[Depth]") {
	TestLayer layer;

	layer.SetColor(RGBAf(.5f, 1.f, 1.f, .5f));
	layer.SetDrawMode(TextureTarget::ToMask);
	layer.Draw(Point3D(10, 20, .5f), Sizef(30, 40), RGBAf(1.f, .5f, 0.f, 1.f));

	REQUIRE(layer.surfaces.size() == 1);
	check(layer.surfaces[0].GetColor(), RGBAf(.5f, .5f, 0.f, .5f));
	CHECK(layer.surfaces[0].GetDrawMode() == TextureTarget::ToMask);

	layer.Clear();
	CHECK(layer.surfaces.empty());
}

TEST_CASE("Gaming layer keeps depth of surfaces", "[Depth]") {
	Exposed<Gaming::Layer> layer;
	auto &c = corners;

	layer.Draw(c[0], c[1], c[2], c[3], red);
	layer.Draw(Point3D(10, 20, .5f), Sizef(30, 40), red);

	REQUIRE(layer.surfaces.size() == 2);
	check(layer.surfaces[0], corners);
	check(layer.surfaces[1], {Point3D{10, 20, .5f}, Point3D{40, 20, .5f}, Point3D{40, 60, .5f}, Point3D{10, 60, .5f}});
}

TEST_CASE("Drawing order is kept", "[Depth]") {
	TestLayer layer;

	//sorting is done by the depth buffer, surfaces with the same z rely on the order
	layer.Draw(.5f,  Rectanglef(0, 0, 1, 1), red);
	layer.Draw(-.5f, Rectanglef(0, 0, 1, 1), red);
	layer.Draw(.1f,  Rectanglef(0, 0, 1, 1), red);

	REQUIRE(layer.surfaces.size() == 3);
	CHECK(layer.surfaces[0].GetVertices(Geometry::Transform3D())[0].Z == .5f);
	CHECK(layer.surfaces[1].GetVertices(Geometry::Transform3D())[0].Z == -.5f);
	CHECK(layer.surfaces[2].GetVertices(Geometry::Transform3D())[0].Z == .1f);
}

#ifdef GORGON_GL_VULKAN
//OpenGL functions cannot be called without a context

TEST_CASE("Clearing depth without a window", "[Depth]") {
	REQUIRE_NOTHROW(GL::ClearDepth());
}

TEST_CASE("Depth usage is tracked between layers", "[Depth]") {
	TestLayer flat, deep, empty;

	flat.Draw(0.f, 0.f, 10.f, 10.f, red);
	deep.Draw(.5f, Rectanglef(0, 0, 10, 10), red);

	TestLayer::depthused = false;

	flat.preparedepth();
	CHECK_FALSE(TestLayer::depthused);

	deep.preparedepth();
	CHECK(TestLayer::depthused);

	//nothing is drawn, thus depth of the previous layer is still there
	empty.preparedepth();
	CHECK(TestLayer::depthused);

	//should clear the depth left by the previous layer
	flat.preparedepth();
	CHECK_FALSE(TestLayer::depthused);

	//a single surface with depth is enough
	flat.Draw(-.5f, Rectanglef(0, 0, 10, 10), red);
	flat.preparedepth();
	CHECK(TestLayer::depthused);

	TestLayer::depthused = false;
}
#endif
