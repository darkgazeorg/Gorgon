/**
 * @file Main.cpp
 * @brief A small coin collecting game that uses every utility in Gorgon::Gaming.
 *
 *   Step 1. Create the image files (a real game would ship with them)
 *   Step 2. Scripts: Player, Coin and Sparkle
 *   Step 3. GameScene: load the assets, create the objects, control the camera
 *   Step 4. Run the scene using SceneManager
 *
 * See Basics/ECS for a step-by-step introduction to entities, components and scripts.
 */

#include <Gorgon/Main.h>
#include <Gorgon/UI.h>
#include <Gorgon/Filesystem.h>
#include <Gorgon/Scene/SceneManager.h>
#include <Gorgon/Gaming/Scene.h>
#include <Gorgon/Gaming/Object.h>
#include <Gorgon/Gaming/Components.h>
#include <Gorgon/Gaming/ECS.h>
#include <Gorgon/Graphics/Bitmap.h>
#include <Gorgon/Input/Keyboard.h>
#include <Gorgon/Widgets/Registry.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>

using namespace Gorgon;
using Geometry::Pointf;
using Geometry::Sizef;
namespace Keycodes = Input::Keyboard::Keycodes;
namespace Component = Gaming::Component;

constexpr float TileSize = 64;
constexpr int WorldTiles = 20;
constexpr float WorldSize = TileSize * WorldTiles;

// Transform::order selects one of the 16 layers of the scene, higher ones are drawn on top.
enum DrawOrder { GroundOrder, CoinOrder, PlayerOrder, SparkleOrder };


// ============================================================================
// Step 1: Create the image files
// ============================================================================
// Fills a circle in the bitmap. Horizontal radius can be different to create ellipses.
void FillEllipse(Graphics::Bitmap &bmp, Pointf center, float rx, float ry, Graphics::RGBA color) {
    for(int y = 0; y < bmp.GetHeight(); y++) {
        for(int x = 0; x < bmp.GetWidth(); x++) {
            float dx = (x + 0.5f - center.X) / rx, dy = (y + 0.5f - center.Y) / ry;
            if(dx * dx + dy * dy <= 1) bmp.SetRGBAAt(x, y, color);
        }
    }
}

// Creates an atlas of 32x32 tiles and separate images for the frames of the coin.
bool CreateImages(const std::string &folder) {
    if(!Filesystem::CreateDirectory(folder)) return false;

    Graphics::Bitmap atlas({128, 96}, Graphics::ColorMode::RGBA);
    atlas.Clear();

    // Row 0: player standing (2 frames), row 1: player walking (4 frames)
    auto player = [&](int column, int row, float bob, float leg) {
        Pointf c(column * 32 + 16.f, row * 32 + 14 + bob);
        FillEllipse(atlas, {c.X - 5 + leg, row * 32 + 28.f}, 4, 3, {60, 50, 90, 255});
        FillEllipse(atlas, {c.X + 5 - leg, row * 32 + 28.f}, 4, 3, {60, 50, 90, 255});
        FillEllipse(atlas, c, 11, 12, {90, 170, 250, 255});
        FillEllipse(atlas, {c.X + 5, c.Y - 3}, 3, 4, {255, 255, 255, 255});
        FillEllipse(atlas, {c.X + 6, c.Y - 3}, 1.5f, 2, {20, 20, 40, 255});
    };
    player(0, 0, 0, 0);
    player(1, 0, 1, 0);
    player(0, 1, 0, 4);
    player(1, 1, -1, 0);
    player(2, 1, 0, -4);
    player(3, 1, -1, 0);

    // Row 2: two ground tiles and a sparkle
    for(int y = 0; y < 32; y++) {
        for(int x = 0; x < 32; x++) {
            int noise = (x * 7 + y * 13 + x * y) % 11;
            atlas.SetRGBAAt(x, 64 + y, Graphics::RGBA(Byte(48 + noise), Byte(92 + noise), Byte(62), 255));
            atlas.SetRGBAAt(32 + x, 64 + y, Graphics::RGBA(Byte(54 + noise), Byte(102 + noise), Byte(66), 255));
        }
    }
    FillEllipse(atlas, {80, 80}, 12, 2, {255, 255, 210, 255});
    FillEllipse(atlas, {80, 80}, 2, 12, {255, 255, 210, 255});

    if(!atlas.ExportPNG(Filesystem::Join(folder, "atlas.png"))) return false;

    // coin1.png, coin2.png... The coin gets narrower to look like it is spinning.
    const float widths[] = {11, 8, 3, 8};
    for(int i = 0; i < 4; i++) {
        Graphics::Bitmap coin({32, 32}, Graphics::ColorMode::RGBA);
        coin.Clear();
        FillEllipse(coin, {16, 16}, widths[i], 11, {200, 140, 20, 255});
        FillEllipse(coin, {16, 16}, widths[i] * 0.7f, 8, {255, 215, 70, 255});
        if(!coin.ExportPNG(Filesystem::Join(folder, "coin" + std::to_string(i + 1) + ".png"))) return false;
    }

    return true;
}


// ============================================================================
// Step 2: Scripts
// ============================================================================
// Moves its object with the keyboard. inputManager holds the state of the keys.
class Player : public Gaming::ECS::Script<Player> {
public:
    using Script::Script;

    void frame(unsigned int delta) {
        auto &input = scene.inputManager;

        // isKeyDown is true as long as the key is held
        Pointf direction(0, 0);
        if(input.isKeyDown(Keycodes::Left)  || input.isKeyDown(Keycodes::A)) direction.X -= 1;
        if(input.isKeyDown(Keycodes::Right) || input.isKeyDown(Keycodes::D)) direction.X += 1;
        if(input.isKeyDown(Keycodes::Up)    || input.isKeyDown(Keycodes::W)) direction.Y -= 1;
        if(input.isKeyDown(Keycodes::Down)  || input.isKeyDown(Keycodes::S)) direction.Y += 1;

        const bool moving = direction.X != 0 || direction.Y != 0;

        // Changing the clip restarts the animation, so do it only when necessary
        if(moving != walking) {
            walking = moving;
            object.GetComponent<Component::AnimationPlayer>()->SetClip(walking ? "player-walk" : "player-idle");
        }

        if(!moving) return;

        // Images look to the right
        if(direction.X != 0)
            object.GetComponent<Component::RectangleDrawer>()->SetFlip(direction.X < 0);

        const float length = std::sqrt(direction.X * direction.X + direction.Y * direction.Y);
        const float distance = speed * delta / 1000.f / length;
        auto &position = object.GetComponent<Component::Transform>()->position;
        position.X = std::clamp(position.X + direction.X * distance, 0.f, WorldSize - TileSize);
        position.Y = std::clamp(position.Y + direction.Y * distance, 0.f, WorldSize - TileSize);
    }

    Pointf Center() {
        return object.GetComponent<Component::Transform>()->position + Pointf(TileSize / 2, TileSize / 2);
    }

private:
    float speed = 260;
    bool walking = false;
};

// Fades out and destroys its object.
class Sparkle : public Gaming::ECS::Script<Sparkle> {
public:
    using Script::Script;

    void frame(unsigned int delta) {
        age += delta;
        if(age >= Duration) {
            object.Destroy();
            return;
        }

        const float left = 1 - float(age) / Duration;
        object.GetComponent<Component::RectangleDrawer>()->SetTint(Graphics::RGBAf(1.f, 1.f, 1.f, left));
        object.GetComponent<Component::Transform>()->position.Y -= delta * 0.04f;
    }

private:
    static constexpr unsigned Duration = 600;
    unsigned age = 0;
};

class GameScene;

// Waits for the player to come close.
class Coin : public Gaming::ECS::Script<Coin> {
public:
    using Script::Script;

    // Defined after GameScene
    void frame(unsigned int delta);
    void destroyed();
};


// ============================================================================
// Step 3: Game scene
// ============================================================================
class GameScene : public Gaming::Scene {
public:
    GameScene(SceneManager &manager, SceneID id, const std::string &imagefolder) :
        Scene(manager, id), folder(imagefolder)
    {
        // `graphics` is below the objects, so the texts need their own layer.
        // It is not a Gaming::Layer, therefore it is not affected by the camera.
        main.Add(hud);

        // Mouse gives screen coordinates, the camera converts them to the world.
        mouse.SetClick([this](Geometry::Point location, Input::Mouse::Button) {
            AddCoin(gameLayers[CoinOrder].GetCamera().GetScreenToWorld(Pointf(location)));
        });
    }

    void AddCoin(Pointf center) {
        auto coin = CreateAnimatedObject(center - Pointf(16, 16), {1, 1}, "coin", true);
        coin.GetComponent<Component::Transform>()->order = CoinOrder;
        coin.AddScript<Coin>();
    }

    void AddSparkle(Pointf center) {
        auto sparkle = CreateSpriteObject(center - Pointf(16, 16), {1, 1}, "sparkle", {});
        sparkle.GetComponent<Component::Transform>()->order = SparkleOrder;
        sparkle.AddScript<Sparkle>();
    }

    // Scripts are activated at the end of the frame, returns nullptr until then
    Player *GetPlayer() {
        return player ? player->GetScript<Player>() : nullptr;
    }

    int collected = 0;

protected:
    // Called once, when the scene is shown for the first time
    virtual void first_activation() override {
        const Sizef tile(32, 32);

        // Entire file
        if(!assetManager.LoadBitmap("atlas", Filesystem::Join(folder, "atlas.png")))
            std::cerr << "Cannot load the atlas" << std::endl;
        // Single tiles of an already loaded bitmap: size, row, column
        assetManager.LoadBitmap("ground-dark",  "atlas", tile, 2, 0);
        assetManager.LoadBitmap("ground-light", "atlas", tile, 2, 1);
        assetManager.LoadBitmap("sparkle",      "atlas", tile, 2, 2);
        // Animations from the rows of the atlas: size, row, first column, end column (excluded), frame duration
        assetManager.LoadAnimation("player-idle", "atlas", tile, 0, 0, 2, 400);
        assetManager.LoadAnimation("player-walk", "atlas", tile, 1, 0, 4, 100);
        // Numbered files in a folder: coin1.png, coin2.png...
        if(!assetManager.LoadAnimationFromFolder("coin", folder, "coin", 120))
            std::cerr << "Cannot load the coin animation" << std::endl;

        for(int y = 0; y < WorldTiles; y++) {
            for(int x = 0; x < WorldTiles; x++) {
                // Order of the new objects is 0, which is GroundOrder
                CreateSpriteObject({x * TileSize, y * TileSize}, {2, 2},
                                   (x + y) % 2 ? "ground-light" : "ground-dark", {});
            }
        }

        for(int i = 0; i < 25; i++)
            AddCoin(RandomPoint());

        player = CreateAnimatedObject({WorldSize / 2, WorldSize / 2}, {2, 2}, "player-idle", true);
        player->SetTag("player");
        player->GetComponent<Component::Transform>()->order = PlayerOrder;
        player->AddScript<Player>();

        // Camera is also an object, it needs a Transform to be active.
        camera.emplace(this);
        camera->AddComponent(Component::Transform(*camera));
        camera->AddComponent(Component::Camera2D(*camera));
        camera->GetComponent<Component::Camera2D>()->target = {WorldSize / 2, WorldSize / 2};
    }

    virtual void doframe(unsigned int delta) override {
        auto &cam = *camera->GetComponent<Component::Camera2D>();

        // Input should be read before calling the base, it clears pressed and released states.
        if(inputManager.isKeyDown(Keycodes::E)) cam.zoom = std::min(cam.zoom * (1 + delta * 0.001f), 3.f);
        if(inputManager.isKeyDown(Keycodes::Q)) cam.zoom = std::max(cam.zoom * (1 - delta * 0.001f), 0.5f);
        if(inputManager.isKeyDown(Keycodes::Z)) cam.rotation -= delta * 0.06f;
        if(inputManager.isKeyDown(Keycodes::X)) cam.rotation += delta * 0.06f;

        // isKeyPressed is true only in the first frame, holding the key does not repeat
        if(inputManager.isKeyPressed(Keycodes::R)) {
            cam.zoom = 1;
            cam.rotation = 0;
        }
        if(inputManager.isKeyPressed(Keycodes::Space)) {
            for(int i = 0; i < 5; i++) AddCoin(RandomPoint());
        }

        // Smoothly follow the player and keep it at the center of the window
        if(auto *p = GetPlayer())
            cam.target = cam.target + (p->Center() - cam.target) * std::min(1.f, delta * 0.006f);

        auto size = parent->GetInteriorSize();
        cam.offset = {size.Width / 2.f, size.Height / 2.f};

        // Runs the scripts, destroys the objects and updates the cameras of the layers
        Scene::doframe(delta);
    }

    virtual void render() override {
        // Draws the objects
        Scene::render();

        // Components can be processed together without using scripts
        int coins = 0;
        world.Each<Component::Transform>([&](Component::Transform &t) {
            if(t.order == CoinOrder) coins++;
        });

        std::ostringstream text;
        text << "Collected: " << collected << "   Remaining: " << coins << "\n"
             << "[WASD / Arrows] Move   [Space] Add coins   [Click] Place a coin\n"
             << "[Q / E] Zoom   [Z / X] Rotate   [R] Reset camera   [Esc] Quit";

        hud.Clear();
        hud.Draw(0, 0, 480, 72, Graphics::RGBAf(0.f, 0.f, 0.f, 0.6f));
        auto printer = Widgets::Registry::Active().Printer(Graphics::NamedFont::Normal);
        printer.SetColor(Graphics::RGBAf(1.f));
        printer.Print(hud, text.str(), 10, 8);
    }

private:
    static Pointf RandomPoint() {
        auto random = [] { return 32 + std::rand() / float(RAND_MAX) * (WorldSize - 64); };
        float x = random(), y = random();
        return {x, y};
    }

    std::string folder;
    Graphics::Layer hud;

    // An Object always refers to an entity, so these are empty until first_activation
    std::optional<Gaming::Object> player, camera;
};

void Coin::frame(unsigned int) {
    auto *player = static_cast<GameScene &>(scene).GetPlayer();
    if(!player) return;

    auto center = object.GetComponent<Component::Transform>()->position + Pointf(16, 16);
    if(center.Distance(player->Center()) < 40) object.Destroy();
}

// Components of the object are still available in this function
void Coin::destroyed() {
    auto &game = static_cast<GameScene &>(scene);
    game.collected++;
    game.AddSparkle(object.GetComponent<Component::Transform>()->position + Pointf(16, 16));
}


// ============================================================================
// Step 4: Run
// ============================================================================
int main() {
    Gorgon::Initialize("GamingExample");

    const std::string folder = Filesystem::Join(Filesystem::ExeDirectory(), "GamingExampleImages");
    if(!CreateImages(folder)) {
        std::cerr << "Cannot create images in " << folder << std::endl;
        return 1;
    }

    SceneManager manager({960, 640}, "Gaming Example");
    UI::Initialize();

    enum { SCENE_GAME };
    manager.NewScene<GameScene>(SCENE_GAME, folder);
    manager.SwitchScene(SCENE_GAME);
    manager.Run();

    return 0;
}
