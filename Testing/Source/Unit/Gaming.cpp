#include <Gorgon/Main.h>
#include <Gorgon/UI.h>
#include <Gorgon/Filesystem.h>
#include <Gorgon/Scene/SceneManager.h>
#include <Gorgon/Gaming/Scene.h>
#include <Gorgon/Gaming/Object.h>
#include <Gorgon/Gaming/Components.h>
#include <Gorgon/Gaming/ECS.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <string>
#include <type_traits>
#include <vector>

using namespace Gorgon;
using Catch::Matchers::WithinAbs;
using Geometry::Pointf;
using Geometry::Sizef;
using Geometry::Rectanglef;
namespace Keycodes = Input::Keyboard::Keycodes;
namespace Component = Gaming::Component;

namespace {

    void EnsureInitialized() {
        static bool initialized = false;
        if(!initialized) {
            Initialize("Unittestgaming");
            UI::Initialize();
            initialized = true;
        }
    }

    void RequirePoint(const Pointf &actual, const Pointf &expected, float tolerance = 0.01f) {
        REQUIRE_THAT(actual.X, WithinAbs(expected.X, tolerance));
        REQUIRE_THAT(actual.Y, WithinAbs(expected.Y, tolerance));
    }

    // Provides access to the surfaces that are queued to be drawn.
    struct LayerAccess : Gaming::Layer {
        static auto &Surfaces(Graphics::Layer &layer) {
            return layer.*(&LayerAccess::surfaces);
        }
    };

    // Exposes the parts of the scene that are normally called by the manager.
    class TestScene : public Gaming::Scene {
    public:
        using Scene::Scene;
        using Scene::doframe;
        using Scene::render;
        using Scene::keyevent;
        using Scene::gameLayers;
        using Scene::graphics;
        using Scene::mouse;

        void Frame(unsigned delta = 0) {
            doframe(delta);
            render();
        }

        size_t DrawCount(int layer = 0) {
            return LayerAccess::Surfaces(gameLayers[layer]).size();
        }

        // Corners of the drawn surface, camera is not applied. Order is tl, tr, bl, br
        std::vector<Pointf> Drawn(int index = 0, int layer = 0) {
            auto quad = LayerAccess::Surfaces(gameLayers[layer]).at(index).GetVertices(Geometry::Transform3D());
            std::vector<Pointf> ret;
            for(int i = 0; i < 4; i++)
                ret.push_back({quad[i].X, quad[i].Y});
            return ret;
        }
    };

    // Every tile of the atlas has a different color: red is column * 10, green is row * 10.
    Graphics::Bitmap MakeAtlas(int columns = 4, int rows = 2, int size = 8) {
        Graphics::Bitmap bmp({columns * size, rows * size}, Graphics::ColorMode::RGBA);
        for(int y = 0; y < rows * size; y++)
            for(int x = 0; x < columns * size; x++)
                bmp.SetRGBAAt(x, y, Graphics::RGBA(Byte(x / size * 10), Byte(y / size * 10), 200, 255));

        return bmp;
    }

    // Creates an empty directory for the test and removes it at the end.
    struct TempDir {
        TempDir(const std::string &name) : path(Filesystem::Join(TESTDIR, "gaming_" + name)) {
            Filesystem::Delete(path);
            REQUIRE(Filesystem::CreateDirectory(path));
        }

        ~TempDir() {
            Filesystem::Delete(path);
        }

        std::string file(const std::string &name) const {
            return Filesystem::Join(path, name);
        }

        std::string path;
    };

    // A scene with "atlas" (animation with 4 frames, 100ms each) and "static" (single frame).
    struct SceneFixture {
        SceneFixture() {
            EnsureInitialized();
            auto atlas = MakeAtlas();
            scene.assetManager.LoadAnimation("walk", atlas, Sizef(8, 8), 0, 0, 4, 100);
            scene.assetManager.LoadAnimation("jump", atlas, Sizef(8, 8), 1, 0, 2, 50);
        }

        TestScene scene;
    };
}

// ---------------------------------------------------------------- Camera

TEST_CASE("Camera defaults to identity", "[Gaming][Camera]") {
    Gaming::Camera camera;

    RequirePoint(camera.GetWorldToScreen({12, -7}), {12, -7});
    RequirePoint(camera.GetScreenToWorld({12, -7}), {12, -7});
}

TEST_CASE("Camera transformations", "[Gaming][Camera]") {
    Gaming::Camera camera;
    camera.Target = {100, 50};
    camera.Offset = {400, 300};

    SECTION("target is displayed at the offset") {
        camera.Zoom = 3;
        camera.Rotation = 33;
        RequirePoint(camera.GetWorldToScreen(camera.Target), camera.Offset);
        RequirePoint(camera.GetScreenToWorld(camera.Offset), camera.Target);
    }

    SECTION("zoom") {
        camera.Zoom = 2;
        RequirePoint(camera.GetWorldToScreen({110, 45}), {420, 290});
        RequirePoint(camera.GetScreenToWorld({420, 290}), {110, 45});
    }

    SECTION("rotation is in degrees, clockwise on the screen") {
        camera.Rotation = 90;
        RequirePoint(camera.GetWorldToScreen({110, 50}), {400, 310});
        RequirePoint(camera.GetScreenToWorld({400, 310}), {110, 50});
    }

    SECTION("conversions are the inverse of each other and match the matrix") {
        for(float zoom : {0.25f, 1.f, 4.f}) {
            for(float rotation : {-120.f, 0.f, 45.f, 200.f}) {
                camera.Zoom = zoom;
                camera.Rotation = rotation;

                for(Pointf p : {Pointf(0, 0), Pointf(100, 50), Pointf(-35, 270)}) {
                    INFO("zoom " << zoom << " rotation " << rotation << " point " << p);
                    auto screen = camera.GetWorldToScreen(p);
                    RequirePoint(camera.GetScreenToWorld(screen), p, 0.05f);
                    RequirePoint(camera.GetMatrix() * p, screen, 0.05f);
                }
            }
        }
    }

    SECTION("reset") {
        camera.Zoom = 2;
        camera.Rotation = 10;
        camera.ResetCamera();
        REQUIRE(camera.Target == Pointf(0, 0));
        REQUIRE(camera.Offset == Pointf(0, 0));
        REQUIRE(camera.Zoom == 1.f);
        REQUIRE(camera.Rotation == 0.f);
    }
}

// ---------------------------------------------------------------- InputManager

TEST_CASE("Input manager", "[Gaming][Input]") {
    Gaming::InputManager input;

    REQUIRE_FALSE(input.isKeyDown(Keycodes::Space));
    REQUIRE(input.isKeyUp(Keycodes::Space));
    REQUIRE_FALSE(input.isKeyPressed(Keycodes::Space));
    REQUIRE_FALSE(input.isKeyReleased(Keycodes::Space));

    input.DetectKeys(Keycodes::Space, 1.f);
    REQUIRE(input.isKeyDown(Keycodes::Space));
    REQUIRE_FALSE(input.isKeyUp(Keycodes::Space));
    REQUIRE(input.isKeyPressed(Keycodes::Space));
    REQUIRE_FALSE(input.isKeyReleased(Keycodes::Space));
    REQUIRE_FALSE(input.isKeyDown(Keycodes::Enter));

    // key is still held in the next frame but it is not newly pressed
    input.Clear();
    REQUIRE(input.isKeyDown(Keycodes::Space));
    REQUIRE_FALSE(input.isKeyPressed(Keycodes::Space));

    input.DetectKeys(Keycodes::Space, 0.f);
    REQUIRE(input.isKeyUp(Keycodes::Space));
    REQUIRE(input.isKeyReleased(Keycodes::Space));

    input.Clear();
    REQUIRE_FALSE(input.isKeyReleased(Keycodes::Space));

    // a tap that is shorter than a frame should not be missed
    input.DetectKeys(Keycodes::Enter, 1.f);
    input.DetectKeys(Keycodes::Enter, 0.f);
    REQUIRE(input.isKeyPressed(Keycodes::Enter));
    REQUIRE(input.isKeyReleased(Keycodes::Enter));
    REQUIRE(input.isKeyUp(Keycodes::Enter));
}

// ---------------------------------------------------------------- Layer

TEST_CASE("Gaming layer", "[Gaming][Layer]") {
    static_assert(!std::is_copy_constructible_v<Gaming::Layer>);

    SECTION("construction") {
        Gaming::Layer covering;
        Gaming::Layer sized(Geometry::Bounds(10, 20, 110, 70));

        REQUIRE(covering.GetLocation() == Geometry::Point(0, 0));
        REQUIRE(sized.GetLocation() == Geometry::Point(10, 20));
        REQUIRE(sized.GetSize() == Geometry::Size(100, 50));
        REQUIRE(sized.GetTargetSize() == Geometry::Size(100, 50));
        REQUIRE(covering.GetCamera().Zoom == 1.f);
    }

    SECTION("camera can be modified") {
        Gaming::Layer layer;
        layer.GetCamera().Zoom = 2;
        REQUIRE(layer.GetCamera().Zoom == 2.f);
    }

    SECTION("properties") {
        Gaming::Layer layer;
        layer.SetTintColor(Graphics::RGBAf(1.f, 0.f, 0.f));
        layer.SetColor(Graphics::RGBAf(0.f, 1.f, 0.f));
        REQUIRE(layer.GetTintColor().R == 1.f);
        REQUIRE(layer.GetTintColor().G == 0.f);
        REQUIRE(layer.GetColor().G == 1.f);
        REQUIRE(layer.GetColor().R == 0.f);

        REQUIRE_FALSE(layer.IsClippingEnabled());
        layer.EnableClipping();
        REQUIRE(layer.IsClippingEnabled());
        layer.DisableClipping();
        REQUIRE_FALSE(layer.IsClippingEnabled());

        layer.SetDrawMode(Gaming::Layer::ToMask);
        REQUIRE(layer.GetDrawMode() == Gaming::Layer::ToMask);
    }

    SECTION("drawing and clearing") {
        Gaming::Layer layer(Geometry::Bounds(0, 0, 100, 100));
        layer.Draw(Pointf(0, 0), Pointf(10, 0), Pointf(0, 10), Pointf(10, 10), Graphics::RGBAf(1.f));
        REQUIRE(LayerAccess::Surfaces(layer).size() == 1);

        auto bmp = MakeAtlas();
        bmp.Prepare();
        bmp.Draw(layer, 10, 10);
        REQUIRE(LayerAccess::Surfaces(layer).size() == 2);

        layer.Clear();
        REQUIRE(LayerAccess::Surfaces(layer).empty());
    }

    SECTION("moving transfers the contents") {
        Gaming::Layer layer(Geometry::Bounds(0, 0, 100, 100));
        layer.Draw(Pointf(0, 0), Pointf(10, 0), Pointf(0, 10), Pointf(10, 10), Graphics::RGBAf(1.f));

        Gaming::Layer moved(std::move(layer));
        REQUIRE(moved.GetSize() == Geometry::Size(100, 100));
        REQUIRE(LayerAccess::Surfaces(moved).size() == 1);
    }
}

TEST_CASE("Swapping gaming layers swaps their cameras", "[Gaming][Layer]") {
    Gaming::Layer a, b;
    a.GetCamera().Zoom = 2;
    a.Swap(b);
    REQUIRE(b.GetCamera().Zoom == 2.f);
    REQUIRE(a.GetCamera().Zoom == 1.f);
}

// ---------------------------------------------------------------- AssetManager

TEST_CASE("Asset manager bitmaps", "[Gaming][AssetManager]") {
    EnsureInitialized();
    TempDir dir("bitmaps");
    REQUIRE(MakeAtlas().ExportPNG(dir.file("atlas.png")));

    Gaming::AssetManager assets;
    REQUIRE(assets.Get("atlas") == nullptr);

    REQUIRE(assets.LoadBitmap("atlas", dir.file("atlas.png")));
    REQUIRE(assets.Get("atlas") != nullptr);
    REQUIRE(assets.Get("atlas")->GetSize() == Geometry::Size(32, 16));

    SECTION("typed access") {
        REQUIRE(assets.Get<Graphics::Bitmap>("atlas") != nullptr);
        REQUIRE(assets.Get<Graphics::BitmapAnimationProvider>("atlas") == nullptr);
        REQUIRE(assets.Get<Graphics::Bitmap>("missing") == nullptr);
    }

    SECTION("tile of an atlas") {
        assets.LoadBitmap("tile", "atlas", Sizef(8, 8), 1, 2);

        auto *tile = assets.Get<Graphics::Bitmap>("tile");
        REQUIRE(tile != nullptr);
        REQUIRE(tile->GetSize() == Geometry::Size(8, 8));
        for(auto p : {Geometry::Point(0, 0), Geometry::Point(7, 7)}) {
            REQUIRE(tile->GetRGBAAt(p).R == 20);
            REQUIRE(tile->GetRGBAAt(p).G == 10);
        }
    }

    SECTION("missing file does not change the assets") {
        REQUIRE_FALSE(assets.LoadBitmap("new", dir.file("missing.png")));
        REQUIRE(assets.Get("new") == nullptr);
        REQUIRE_FALSE(assets.LoadBitmap("atlas", dir.file("missing.png")));
        REQUIRE(assets.Get("atlas")->GetSize() == Geometry::Size(32, 16));
    }

    SECTION("missing atlas is ignored") {
        assets.LoadBitmap("tile", "missing", Sizef(8, 8), 0, 0);
        REQUIRE(assets.Get("tile") == nullptr);
    }

    SECTION("loading to the same tag replaces the asset") {
        assets.LoadBitmap("atlas", "atlas", Sizef(8, 8), 0, 0);
        REQUIRE(assets.Get("atlas")->GetSize() == Geometry::Size(8, 8));
    }
}

TEST_CASE("Asset manager atlas animations", "[Gaming][AssetManager]") {
    EnsureInitialized();
    Gaming::AssetManager assets;
    auto atlas = MakeAtlas();

    SECTION("column end is excluded") {
        assets.LoadAnimation("anim", atlas, Sizef(8, 8), 1, 1, 3, 40);

        auto *anim = assets.Get<Graphics::BitmapAnimationProvider>("anim");
        REQUIRE(anim != nullptr);
        REQUIRE(anim->GetCount() == 2);
        REQUIRE(anim->GetDuration() == 80);
        REQUIRE(anim->GetSize() == Geometry::Size(8, 8));

        auto &first = (*anim)[0], &second = (*anim)[1];
        REQUIRE(first.GetRGBAAt(0, 0).R == 10);
        REQUIRE(second.GetRGBAAt(0, 0).R == 20);
        REQUIRE(first.GetRGBAAt(0, 0).G == 10);
    }

    SECTION("frames outside the atlas are skipped") {
        assets.LoadAnimation("anim", atlas, Sizef(8, 8), 0, 2, 10, 40);
        REQUIRE(assets.Get<Graphics::BitmapAnimationProvider>("anim")->GetCount() == 2);

        assets.LoadAnimation("anim", atlas, Sizef(8, 8), 2, 0, 4, 40);
        REQUIRE(assets.Get<Graphics::BitmapAnimationProvider>("anim")->GetCount() == 0);
    }

    SECTION("from a loaded atlas") {
        TempDir dir("atlas");
        REQUIRE(atlas.ExportPNG(dir.file("atlas.png")));
        assets.LoadBitmap("atlas", dir.file("atlas.png"));

        assets.LoadAnimation("anim", "atlas", Sizef(8, 8), 0, 0, 4, 40);
        REQUIRE(assets.Get<Graphics::BitmapAnimationProvider>("anim")->GetCount() == 4);

        assets.LoadAnimation("other", "missing", Sizef(8, 8), 0, 0, 4, 40);
        REQUIRE(assets.Get("other") == nullptr);

        // an animation cannot be used as an atlas
        assets.LoadAnimation("other", "anim", Sizef(8, 8), 0, 0, 1, 40);
        REQUIRE(assets.Get("other") == nullptr);
    }
}

TEST_CASE("Asset manager folder animations", "[Gaming][AssetManager]") {
    EnsureInitialized();
    TempDir dir("folder");
    Gaming::AssetManager assets;

    auto frame = [&](const std::string &name, Byte red) {
        Graphics::Bitmap bmp({4, 4}, Graphics::ColorMode::RGBA);
        for(int y = 0; y < 4; y++)
            for(int x = 0; x < 4; x++)
                bmp.SetRGBAAt(x, y, Graphics::RGBA(red, 0, 0, 255));
        REQUIRE(bmp.ExportPNG(dir.file(name)));
    };

    SECTION("frames are sorted by number, unrelated files are ignored") {
        frame("run10.png", 100);
        frame("run2.png", 20);
        frame("run1.png", 10);
        frame("run.png", 1);
        frame("runner1.png", 2);
        frame("idle1.png", 3);
        REQUIRE(Filesystem::Save(dir.file("run3.txt"), "not an image"));

        REQUIRE(assets.LoadAnimationFromFolder("run", dir.path, "run", 50));

        auto *anim = assets.Get<Graphics::BitmapAnimationProvider>("run");
        REQUIRE(anim != nullptr);
        REQUIRE(anim->GetCount() == 3);
        REQUIRE(anim->GetDuration() == 150);
        REQUIRE((*anim)[0].GetRGBAAt(0, 0).R == 10);
        REQUIRE((*anim)[1].GetRGBAAt(0, 0).R == 20);
        REQUIRE((*anim)[2].GetRGBAAt(0, 0).R == 100);
    }

    SECTION("failures do not create an asset") {
        frame("run1.png", 10);

        REQUIRE_FALSE(assets.LoadAnimationFromFolder("a", dir.file("missing"), "run", 50));
        REQUIRE_FALSE(assets.LoadAnimationFromFolder("a", dir.path, "walk", 50));
        REQUIRE_FALSE(assets.LoadAnimationFromFolder("a", dir.path, "run", 50, "jpg"));
        REQUIRE(assets.Get("a") == nullptr);
    }

    SECTION("extension is not case sensitive") {
        frame("run1.png", 10);
        REQUIRE(assets.LoadAnimationFromFolder("a", dir.path, "run", 50, "PNG"));
    }
}

// ---------------------------------------------------------------- Object

TEST_CASE("Object", "[Gaming][Object]") {
    SceneFixture f;

    SECTION("invalid construction throws") {
        REQUIRE_THROWS_AS(Gaming::Object(nullptr), std::runtime_error);
        REQUIRE_THROWS_AS(Gaming::Object(nullptr, Gaming::ECS::Entity{0, 0}), std::runtime_error);
        REQUIRE_THROWS_AS(Gaming::Object(&f.scene, Gaming::ECS::Entity{1000, 0}), std::runtime_error);
    }

    SECTION("components") {
        Gaming::Object obj(&f.scene);
        REQUIRE(obj.GetScene() == &f.scene);
        REQUIRE_FALSE(obj.HasComponent<Component::Transform>());
        REQUIRE(obj.GetComponent<Component::Transform>() == nullptr);

        Component::Transform t(obj);
        t.position = {3, 4};
        obj.AddComponent(t);
        REQUIRE(obj.HasComponent<Component::Transform>());
        REQUIRE(obj.GetComponent<Component::Transform>()->position == Pointf(3, 4));
    }

    SECTION("copies and wrappers refer to the same entity") {
        auto entity = f.scene.GetWorld().CreateEntity();
        Gaming::Object obj(&f.scene, entity);
        Gaming::Object copy = obj;

        copy.AddComponent(Component::Transform(copy));
        obj.GetComponent<Component::Transform>()->position = {1, 2};
        REQUIRE(copy.GetComponent<Component::Transform>()->position == Pointf(1, 2));
    }

    SECTION("tag is stored in the handle") {
        Gaming::Object obj(&f.scene);
        obj.SetTag("player");
        Gaming::Object copy = obj;
        copy.SetTag("other");
        REQUIRE(obj.GetTag() == "player");
        REQUIRE(copy.GetTag() == "other");
    }

    SECTION("destroyed at the end of the frame") {
        Gaming::Object obj(&f.scene);
        obj.AddComponent(Component::Transform(obj));
        obj.Destroy();
        REQUIRE(obj.HasComponent<Component::Transform>());

        f.scene.Frame();
        REQUIRE_FALSE(obj.HasComponent<Component::Transform>());

        // outdated handle is safe to use
        REQUIRE_NOTHROW(obj.AddComponent(Component::Transform(obj)));
        REQUIRE_FALSE(obj.HasComponent<Component::Transform>());
        REQUIRE_NOTHROW(obj.Destroy());
        f.scene.Frame();
    }
}

// ---------------------------------------------------------------- Components

TEST_CASE("Component defaults", "[Gaming][Component]") {
    SceneFixture f;
    Gaming::Object obj(&f.scene);
    obj.SetTag("owner");

    Component::Transform t(obj);
    REQUIRE(t.owner().GetTag() == "owner");
    REQUIRE(t.position == Pointf(0, 0));
    REQUIRE(t.scale == Sizef(1, 1));
    REQUIRE(t.order == 0);

    Component::Camera2D c(obj);
    REQUIRE(c.target == Pointf(0, 0));
    REQUIRE(c.offset == Pointf(0, 0));
    REQUIRE(c.zoom == 1.f);
    REQUIRE(c.rotation == 0.f);

    Component::RectangleDrawer d(obj);
    REQUIRE(d.Drawable() == nullptr);
    REQUIRE(d.Visible());
    REQUIRE_FALSE(d.Flip());
    REQUIRE(d.Size() == Sizef(0, 0));
}

TEST_CASE("Rectangle drawer", "[Gaming][Component]") {
    static_assert(!std::is_copy_constructible_v<Component::RectangleDrawer>);

    SceneFixture f;
    Gaming::Object obj(&f.scene);
    Component::RectangleDrawer d(obj);

    d.SetDrawable("walk");
    REQUIRE(d.Drawable() != nullptr);
    REQUIRE(d.Size() == Sizef(8, 8));

    SECTION("properties") {
        d.SetFlip(true);
        d.SetVisible(false);
        d.SetSize({20, 30});
        d.SetTint(Graphics::RGBAf(1.f, 0.f, 0.f));
        REQUIRE(d.Flip());
        REQUIRE_FALSE(d.Visible());
        REQUIRE(d.Size() == Sizef(20, 30));
        REQUIRE(d.Tint().G == 0.f);
        d.Size().Width = 5;
        REQUIRE(d.Size() == Sizef(5, 30));
    }

    SECTION("missing asset clears the drawable") {
        d.SetDrawable("missing");
        REQUIRE(d.Drawable() == nullptr);
    }

    SECTION("clearing") {
        d.ClearDrawable();
        REQUIRE(d.Drawable() == nullptr);
        REQUIRE_NOTHROW(d.ClearDrawable());
    }

    SECTION("moving transfers the drawable") {
        d.SetFlip(true);
        auto *drawable = d.Drawable();

        Component::RectangleDrawer moved(std::move(d));
        REQUIRE(moved.Drawable() == drawable);
        REQUIRE(moved.Flip());
        REQUIRE(d.Drawable() == nullptr);

        Component::RectangleDrawer assigned(obj);
        assigned.SetDrawable("jump");
        assigned = std::move(moved);
        REQUIRE(assigned.Drawable() == drawable);
        REQUIRE(moved.Drawable() == nullptr);
    }
}

TEST_CASE("Animation player", "[Gaming][Component]") {
    static_assert(!std::is_copy_constructible_v<Component::AnimationPlayer>);

    SceneFixture f;

    SECTION("requires a RectangleDrawer") {
        Gaming::Object obj(&f.scene);
        REQUIRE_THROWS_AS(Component::AnimationPlayer(obj), std::runtime_error);
    }

    // Frame of the animation after the given time
    auto advance = [](Gaming::Object &obj, unsigned time) {
        obj.GetComponent<Component::AnimationPlayer>()->GetController().Progress(time);
        auto *anim = dynamic_cast<Graphics::DiscreteAnimation *>(obj.GetComponent<Component::RectangleDrawer>()->Drawable());
        REQUIRE(anim != nullptr);
        return anim->CurrentFrame();
    };

    SECTION("looping") {
        auto obj = f.scene.CreateAnimatedObject({0, 0}, {1, 1}, "walk", true);
        auto &controller = obj.GetComponent<Component::AnimationPlayer>()->GetController();

        REQUIRE(controller.IsLooping());
        REQUIRE(advance(obj, 50) == 0);
        REQUIRE(advance(obj, 100) == 1);
        REQUIRE(advance(obj, 200) == 3);
        REQUIRE(advance(obj, 100) == 0);
        REQUIRE(controller.IsPlaying());
    }

    SECTION("playing once stops at the last frame") {
        auto obj = f.scene.CreateAnimatedObject({0, 0}, {1, 1}, "walk", false);
        auto &controller = obj.GetComponent<Component::AnimationPlayer>()->GetController();

        REQUIRE_FALSE(controller.IsLooping());
        REQUIRE(advance(obj, 1000) == 3);
        REQUIRE(controller.IsFinished());
    }

    SECTION("changing the clip restarts the animation") {
        auto obj = f.scene.CreateAnimatedObject({0, 0}, {1, 1}, "walk", true);
        advance(obj, 250);

        obj.GetComponent<Component::AnimationPlayer>()->SetClip("jump");
        REQUIRE(obj.GetComponent<Component::AnimationPlayer>()->GetController().GetProgress() == 0);
        REQUIRE(advance(obj, 60) == 1);
        REQUIRE(advance(obj, 50) == 0);
    }

    SECTION("destroying the last object keeps the others") {
        auto a = f.scene.CreateAnimatedObject({0, 0}, {1, 1}, "walk", true);
        auto b = f.scene.CreateAnimatedObject({0, 0}, {1, 1}, "walk", true);
        b.Destroy();
        f.scene.Frame();
        REQUIRE(advance(a, 150) == 1);
    }

    SECTION("animations continue after another object is destroyed") {
        auto a = f.scene.CreateAnimatedObject({0, 0}, {1, 1}, "walk", true);
        auto b = f.scene.CreateAnimatedObject({0, 0}, {1, 1}, "walk", true);
        a.Destroy();
        f.scene.Frame();
        REQUIRE(advance(b, 150) == 1);
        REQUIRE(f.scene.DrawCount() == 1);
    }
}

TEST_CASE("Clip can be changed after another object is destroyed", "[Gaming][Component]") {
    SceneFixture f;
    auto a = f.scene.CreateAnimatedObject({0, 0}, {1, 1}, "walk", true);
    auto b = f.scene.CreateAnimatedObject({0, 0}, {1, 1}, "walk", true);

    // b's player is moved to the place of a's player in the pool
    a.Destroy();
    f.scene.Frame();

    REQUIRE_NOTHROW(b.GetComponent<Component::AnimationPlayer>()->SetClip("jump"));
}

TEST_CASE("Missing clips throw", "[Gaming][Component]") {
    SceneFixture f;
    auto obj = f.scene.CreateAnimatedObject({0, 0}, {1, 1}, "walk", true);
    auto *drawable = obj.GetComponent<Component::RectangleDrawer>()->Drawable();

    REQUIRE_THROWS_AS(obj.GetComponent<Component::AnimationPlayer>()->SetClip("missing"), std::runtime_error);
    REQUIRE(obj.GetComponent<Component::RectangleDrawer>()->Drawable() == drawable);

    REQUIRE_THROWS_AS(f.scene.CreateAnimatedObject({0, 0}, {1, 1}, "missing", true), std::runtime_error);
    REQUIRE(f.scene.GetWorld().GetPool<Component::Transform>()->size() == 1);
}

TEST_CASE("Move assigning an animation player", "[Gaming][Component]") {
    SceneFixture f;
    auto a = f.scene.CreateAnimatedObject({0, 0}, {1, 1}, "walk", true);
    auto b = f.scene.CreateAnimatedObject({0, 0}, {1, 1}, "walk", true);
    auto &player = *a.GetComponent<Component::AnimationPlayer>();

    // drawable of a would refer to a destroyed controller if it was kept
    player = std::move(*b.GetComponent<Component::AnimationPlayer>());
    REQUIRE(a.GetComponent<Component::RectangleDrawer>()->Drawable() == nullptr);

    auto *drawable = b.GetComponent<Component::RectangleDrawer>()->Drawable();
    REQUIRE(drawable != nullptr);
    REQUIRE(&drawable->GetController() == &player.GetController());
}

// ---------------------------------------------------------------- Scene

TEST_CASE("Gaming scene drawing", "[Gaming][Scene]") {
    SceneFixture f;
    auto &scene = f.scene;

    auto obj = scene.CreateSpriteObject({10, 20}, {2, 3}, "walk", {});
    REQUIRE(obj.GetComponent<Component::Transform>()->position == Pointf(10, 20));
    REQUIRE(obj.GetComponent<Component::Transform>()->scale == Sizef(2, 3));

    SECTION("size is multiplied by the scale") {
        scene.Frame();
        REQUIRE(scene.DrawCount() == 1);
        auto p = scene.Drawn();
        RequirePoint(p[0], {10, 20});
        REQUIRE_THAT(std::max(p[1].X, p[2].X), WithinAbs(26, 0.01));
        REQUIRE_THAT(std::max(p[1].Y, p[2].Y), WithinAbs(44, 0.01));

        // previous frame is cleared
        scene.Frame();
        REQUIRE(scene.DrawCount() == 1);
    }

    SECTION("flipping mirrors horizontally in place") {
        obj.GetComponent<Component::RectangleDrawer>()->SetFlip(true);
        scene.Frame();
        auto p = scene.Drawn();
        RequirePoint(p[0], {26, 20});
        REQUIRE_THAT(std::min(p[1].X, p[2].X), WithinAbs(10, 0.01));
        REQUIRE_THAT(std::max(p[1].Y, p[2].Y), WithinAbs(44, 0.01));
    }

    SECTION("invisible objects are not drawn") {
        obj.GetComponent<Component::RectangleDrawer>()->SetVisible(false);
        scene.Frame();
        REQUIRE(scene.DrawCount() == 0);
    }

    SECTION("order selects the layer") {
        obj.GetComponent<Component::Transform>()->order = 5;
        scene.Frame();
        REQUIRE(scene.DrawCount(0) == 0);
        REQUIRE(scene.DrawCount(5) == 1);

        obj.GetComponent<Component::Transform>()->order = 16;
        REQUIRE_NOTHROW(scene.Frame());
        for(int i = 0; i < 16; i++)
            REQUIRE(scene.DrawCount(i) == 0);
    }

    SECTION("tint") {
        obj.GetComponent<Component::RectangleDrawer>()->SetTint(Graphics::RGBAf(1.f, 0.5f, 0.f));
        scene.Frame();
        auto color = LayerAccess::Surfaces(scene.gameLayers[0])[0].GetColor();
        REQUIRE(color.G == 0.5f);
        REQUIRE(color.B == 0.f);
    }

    SECTION("destroyed objects are not drawn") {
        obj.Destroy();
        scene.Frame();
        REQUIRE(scene.DrawCount() == 0);
    }

    SECTION("missing asset is not drawn") {
        scene.CreateSpriteObject({0, 0}, {1, 1}, "missing", {});
        REQUIRE_NOTHROW(scene.Frame());
        REQUIRE(scene.DrawCount() == 1);
    }
}

TEST_CASE("Gaming scene camera", "[Gaming][Scene]") {
    SceneFixture f;

    Gaming::Object obj(&f.scene);
    obj.AddComponent(Component::Transform(obj));
    obj.AddComponent(Component::Camera2D(obj));

    auto *camera = obj.GetComponent<Component::Camera2D>();
    camera->target = {50, 60};
    camera->offset = {400, 300};
    camera->zoom = 2;
    camera->rotation = 15;
    f.scene.Frame();

    for(auto &layer : f.scene.gameLayers) {
        REQUIRE(layer.GetCamera().Target == Pointf(50, 60));
        REQUIRE(layer.GetCamera().Offset == Pointf(400, 300));
        REQUIRE(layer.GetCamera().Zoom == 2.f);
        REQUIRE(layer.GetCamera().Rotation == 15.f);
    }
}

namespace {
    // Records the key state and the draw order as seen from a script.
    class Observer : public Gaming::ECS::Script<Observer> {
    public:
        using Script::Script;

        void frame(unsigned int dt) {
            pressed = scene.inputManager.isKeyPressed(Keycodes::Space);
            down = scene.inputManager.isKeyDown(Keycodes::Space);
            time += dt;
        }

        void render() {
            drawn = static_cast<TestScene &>(scene).DrawCount();
        }

        bool pressed = false, down = false;
        unsigned time = 0;
        size_t drawn = 0;
    };
}

TEST_CASE("Gaming scene scripts and input", "[Gaming][Scene]") {
    SceneFixture f;
    auto obj = f.scene.CreateSpriteObject({0, 0}, {1, 1}, "walk", {});

    obj.AddScript<Observer>();
    REQUIRE(obj.GetScript<Observer>() == nullptr);
    f.scene.Frame();

    auto *script = obj.GetScript<Observer>();
    REQUIRE(script != nullptr);
    REQUIRE(script->time == 0);
    REQUIRE(script->drawn == 1); // called after components are drawn

    f.scene.keyevent(Keycodes::Space, 1.f);
    f.scene.Frame(10);
    REQUIRE(script->pressed);
    REQUIRE(script->down);

    f.scene.Frame(10);
    REQUIRE_FALSE(script->pressed);
    REQUIRE(script->down);
    REQUIRE(script->time == 20);

    f.scene.keyevent(Keycodes::Space, 0.f);
    f.scene.Frame(10);
    REQUIRE_FALSE(script->down);
}

TEST_CASE("Gaming scene in a manager", "[Gaming][Scene]") {
    EnsureInitialized();
    SceneManager manager({200, 200}, "Gaming");

    auto &scene = manager.NewScene<TestScene>(1);
    REQUIRE(scene.GetManager() == &manager);
    REQUIRE(scene.GetID() == 1);
    REQUIRE(scene.RequiresKeyInput());

    auto atlas = MakeAtlas();
    scene.assetManager.LoadAnimation("walk", atlas, Sizef(8, 8), 0, 0, 4, 100);
    auto obj = scene.CreateAnimatedObject({0, 0}, {1, 1}, "walk", true);
    obj.AddScript<Observer>();

    // Only the active scene is updated
    manager.Step();
    REQUIRE(obj.GetScript<Observer>() == nullptr);

    manager.SwitchScene(1);
    manager.Step();
    REQUIRE(obj.GetScript<Observer>() != nullptr);
    REQUIRE(scene.DrawCount() == 1);

    REQUIRE(scene.DispatchKey(Keycodes::Space, 1.f));
    REQUIRE(scene.inputManager.isKeyPressed(Keycodes::Space));
    manager.Step();
    REQUIRE(obj.GetScript<Observer>()->pressed);
    REQUIRE_FALSE(scene.inputManager.isKeyPressed(Keycodes::Space));

    manager.SwitchScene(NoSceneID);
    REQUIRE_NOTHROW(manager.DeleteScene(1));
}

TEST_CASE("Gaming scene mouse input", "[Gaming][Scene]") {
    EnsureInitialized();
    SceneManager manager({200, 200}, "Gaming");
    auto &withmouse = manager.NewScene<TestScene>(1);
    auto &nomouse = manager.NewScene<TestScene>(2, false);

    int clicks = 0;
    withmouse.mouse.SetClick([&] { clicks++; });
    nomouse.mouse.SetClick([&] { clicks++; });

    // Step is not called on purpose: it processes the events of the actual window, which means
    // the actual mouse can interfere with the simulated one.
    auto click = [&] {
        MouseHandler mh;
        manager.propagate_mouseevent(Input::Mouse::EventType::HitCheck, {50, 50}, Input::Mouse::Button::Left, 1.f, mh);
        manager.propagate_mouseevent(Input::Mouse::EventType::Click, {50, 50}, Input::Mouse::Button::Left, 1.f, mh);
    };

    manager.SwitchScene(1);
    click();
    REQUIRE(clicks == 1);

    manager.SwitchScene(2);
    click();
    REQUIRE(clicks == 1);
}
